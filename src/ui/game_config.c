/*
 * game_config.c - per-game .ini settings, global launcher .ini, and quirks.
 */
#include "game_config.h"
#include "../platform/common/jad_util.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#include <direct.h>
#define MKDIR(p) _mkdir(p)
#else
#include <sys/stat.h>
#define MKDIR(p) mkdir((p), 0755)
#endif

typedef struct ScreenPreset {
    int         w, h;
    const char *label;
} ScreenPreset;

static const ScreenPreset g_screen_presets[] = {
    {0,   0,   "Auto"},
    {320, 240, "320x240"},
    {240, 320, "240x320"},
    {208, 208, "208x208"},
    {176, 220, "176x220"},
    {176, 208, "176x208"},
    {128, 160, "128x160"},
    {128, 128, "128x128"},
    {360, 400, "360x400"}
};

typedef struct QuirkRule {
    const char *needle;
    int         w, h;
    PresentMode scale;
    PgKeyPreset preset;
} QuirkRule;

static const QuirkRule g_quirks[] = {
    {"2-fast-2-furious", 208, 208, PRESENT_FIT,   PG_PRESET_NOKIA},
    {"2 fast 2 furious", 208, 208, PRESENT_FIT,   PG_PRESET_NOKIA},
    {"2fast",            208, 208, PRESENT_FIT,   PG_PRESET_NOKIA},
    {"bounce",           176, 208, PRESENT_FIT,   PG_PRESET_NOKIA},
    {"gravity defied",   240, 320, PRESENT_ROT90, PG_PRESET_NOKIA},
    {"gothic",           240, 320, PRESENT_ROT90, PG_PRESET_NOKIA},
    {"tomb_raider",      360, 400, PRESENT_FIT,   PG_PRESET_ACTION},
    {"tr underworld",    360, 400, PRESENT_FIT,   PG_PRESET_ACTION},
    {"gof2",             320, 240, PRESENT_FIT,   PG_PRESET_ACTION},
    {"deep3d",           320, 240, PRESENT_FIT,   PG_PRESET_ACTION},
    {"fishlabs_rmp",     320, 240, PRESENT_FIT,   PG_PRESET_ACTION},
    {"rally master pro", 320, 240, PRESENT_FIT,   PG_PRESET_ACTION},
    {"revival",          320, 240, PRESENT_FIT,   PG_PRESET_NOKIA},
    {"aladdin",          320, 240, PRESENT_FIT,   PG_PRESET_ACTION}
};

static bool contains_ci(const char *hay, const char *needle)
{
    if (!hay || !needle || !needle[0])
        return false;
    size_t nlen = strlen(needle);
    for (const char *p = hay; *p; p++) {
        size_t i = 0;
        while (i < nlen && p[i] &&
               tolower((unsigned char)p[i]) == tolower((unsigned char)needle[i]))
            i++;
        if (i == nlen)
            return true;
    }
    return false;
}

static void trim_crlf(char *s)
{
    size_t n = strlen(s);
    while (n > 0 && (s[n - 1] == '\r' || s[n - 1] == '\n' || s[n - 1] == ' ' || s[n - 1] == '\t'))
        s[--n] = '\0';
}

void game_config_mkdirs(const char *path)
{
    char buf[512];
    snprintf(buf, sizeof buf, "%s", path);
    for (char *p = buf + 1; *p; p++) {
        if (*p == '/' || *p == '\\') {
            char ch = *p;
            *p = '\0';
            MKDIR(buf);
            *p = ch;
        }
    }
    MKDIR(buf);
}

void game_config_make_slug(const char *path, char *out, size_t out_sz)
{
    if (!path || !out || out_sz < 2) {
        if (out && out_sz) out[0] = '\0';
        return;
    }
    const char *base = path;
    for (const char *p = path; *p; p++)
        if (*p == '/' || *p == '\\')
            base = p + 1;

    const char *dot = strrchr(base, '.');
    size_t len = dot ? (size_t)(dot - base) : strlen(base);
    size_t o = 0;
    for (size_t i = 0; i < len && o + 1 < out_sz; i++) {
        unsigned char c = (unsigned char)base[i];
        if (isalnum(c) || c == '-' || c == '_')
            out[o++] = (char)tolower(c);
        else if (o > 0 && out[o - 1] != '_')
            out[o++] = '_';
    }
    while (o > 0 && out[o - 1] == '_')
        o--;
    if (o == 0)
        snprintf(out, out_sz, "game");
    else
        out[o] = '\0';
}

void game_config_rms_path(const char *base_dir, const char *slug, char *out, size_t out_sz)
{
    snprintf(out, out_sz, "%s/rms/%s", base_dir && base_dir[0] ? base_dir : ".",
             slug && slug[0] ? slug : "default");
}

void global_config_defaults(GlobalConfig *gc)
{
    memset(gc, 0, sizeof *gc);
    gc->volume = 100;
    gc->debug_hud = false;
}

void global_config_load(GlobalConfig *gc, const char *base_dir)
{
    global_config_defaults(gc);
    char path[512];
    snprintf(path, sizeof path, "%s/j2me.ini", base_dir && base_dir[0] ? base_dir : ".");
    FILE *f = fopen(path, "r");
    if (!f)
        return;
    char line[384];
    while (fgets(line, sizeof line, f)) {
        trim_crlf(line);
        if (!line[0] || line[0] == '#' || line[0] == ';')
            continue;
        char *eq = strchr(line, '=');
        if (!eq)
            continue;
        *eq = '\0';
        const char *k = line;
        const char *v = eq + 1;
        if (strcmp(k, "roms_dir") == 0) {
            snprintf(gc->roms_dir, sizeof gc->roms_dir, "%s", v);
        } else if (strcmp(k, "last_game") == 0) {
            snprintf(gc->last_game, sizeof gc->last_game, "%s", v);
        } else if (strcmp(k, "volume") == 0) {
            int vol = atoi(v);
            if (vol < 0) vol = 0;
            if (vol > 100) vol = 100;
            gc->volume = vol;
        } else if (strcmp(k, "debug_hud") == 0) {
            gc->debug_hud = (v[0] == '1');
        } else if (strcmp(k, "fav") == 0 && v[0] && gc->n_favs < GC_MAX_FAVS) {
            if (!global_config_is_fav(gc, v))
                snprintf(gc->favs[gc->n_favs++], sizeof gc->favs[0], "%s", v);
        }
    }
    fclose(f);
}

bool global_config_save(const GlobalConfig *gc, const char *base_dir)
{
    const char *dir = base_dir && base_dir[0] ? base_dir : ".";
    game_config_mkdirs(dir);
    char path[512];
    snprintf(path, sizeof path, "%s/j2me.ini", dir);
    FILE *f = fopen(path, "w");
    if (!f)
        return false;
    fprintf(f, "# j2me-pocketgo global settings\n");
    if (gc->roms_dir[0])
        fprintf(f, "roms_dir=%s\n", gc->roms_dir);
    if (gc->last_game[0])
        fprintf(f, "last_game=%s\n", gc->last_game);
    fprintf(f, "volume=%d\n", gc->volume);
    fprintf(f, "debug_hud=%d\n", gc->debug_hud ? 1 : 0);
    for (int i = 0; i < gc->n_favs; i++)
        fprintf(f, "fav=%s\n", gc->favs[i]);
    fclose(f);
    return true;
}

bool global_config_is_fav(const GlobalConfig *gc, const char *slug)
{
    if (!gc || !slug || !slug[0])
        return false;
    for (int i = 0; i < gc->n_favs; i++)
        if (strcmp(gc->favs[i], slug) == 0)
            return true;
    return false;
}

bool global_config_toggle_fav(GlobalConfig *gc, const char *slug)
{
    if (!gc || !slug || !slug[0])
        return false;
    for (int i = 0; i < gc->n_favs; i++) {
        if (strcmp(gc->favs[i], slug) == 0) {
            for (int j = i + 1; j < gc->n_favs; j++)
                memcpy(gc->favs[j - 1], gc->favs[j], sizeof gc->favs[0]);
            gc->n_favs--;
            return false;
        }
    }
    if (gc->n_favs < GC_MAX_FAVS) {
        snprintf(gc->favs[gc->n_favs++], sizeof gc->favs[0], "%s", slug);
        return true;
    }
    return false;
}

static const char *scale_key(PresentMode m)
{
    switch (m) {
    case PRESENT_FIT:     return "fit";
    case PRESENT_STRETCH: return "stretch";
    case PRESENT_CENTER:  return "center";
    case PRESENT_ROT90:   return "rot90";
    default:              return "fit";
    }
}

void game_config_init(GameConfig *cfg, const GlobalConfig *gc,
                      const char *jar_path, const char *midlet_name,
                      const char *jad_text)
{
    memset(cfg, 0, sizeof *cfg);
    game_config_make_slug(jar_path, cfg->slug, sizeof cfg->slug);
    cfg->scale_mode = PRESENT_FIT;
    cfg->preset = PG_PRESET_NOKIA;
    cfg->volume = gc ? gc->volume : 100;
    cfg->debug_hud = gc ? gc->debug_hud : false;

    /* Apply built-in quirks for known J2ME games before per-game .ini overrides. */
    for (size_t i = 0; i < sizeof(g_quirks) / sizeof(g_quirks[0]); i++) {
        if (contains_ci(jar_path, g_quirks[i].needle) ||
            contains_ci(midlet_name, g_quirks[i].needle)) {
            cfg->screen_w = g_quirks[i].w;
            cfg->screen_h = g_quirks[i].h;
            cfg->scale_mode = g_quirks[i].scale;
            cfg->scale_explicit = true;
            cfg->preset = g_quirks[i].preset;
            break;
        }
    }

    if (!cfg->scale_explicit) {
        int gw = 240, gh = 320;
        jad_guess_screen_size(jar_path, jad_text, &gw, &gh);
        if (gw == 240 && gh == 320)
            cfg->scale_mode = PRESENT_ROT90;
    }

    input_map_init(cfg->preset);
    for (int i = 0; i < PG_BTN_COUNT; i++)
        cfg->bind[i] = input_map_get((PgButton)i);
}

static int parse_btn_key(const char *k)
{
    if (strncmp(k, "btn_", 4) != 0)
        return -1;
    const char *n = k + 4;
    for (int i = 0; i < PG_BTN_COUNT; i++) {
        const char *bn = input_map_button_name((PgButton)i);
        size_t len = strlen(bn);
        if (strlen(n) == len) {
            bool eq = true;
            for (size_t j = 0; j < len; j++)
                if (tolower((unsigned char)n[j]) != tolower((unsigned char)bn[j]))
                    eq = false;
            if (eq)
                return i;
        }
    }
    return -1;
}

bool game_config_load(GameConfig *cfg, const char *base_dir)
{
    char path[512];
    snprintf(path, sizeof path, "%s/configs/%s.ini",
             base_dir && base_dir[0] ? base_dir : ".", cfg->slug);
    FILE *f = fopen(path, "r");
    if (!f)
        return false;

    char line[256];
    while (fgets(line, sizeof line, f)) {
        trim_crlf(line);
        if (!line[0] || line[0] == '#' || line[0] == ';')
            continue;
        char *eq = strchr(line, '=');
        if (!eq)
            continue;
        *eq = '\0';
        const char *k = line;
        const char *v = eq + 1;
        if (strcmp(k, "screen") == 0) {
            int w = 0, h = 0;
            if (strcmp(v, "auto") == 0) {
                cfg->screen_w = cfg->screen_h = 0;
            } else if (sscanf(v, "%dx%d", &w, &h) == 2 && w >= 64 && h >= 64) {
                cfg->screen_w = w;
                cfg->screen_h = h;
            }
        } else if (strcmp(k, "scale") == 0) {
            cfg->scale_mode = present_parse_mode(v, cfg->scale_mode);
            cfg->scale_explicit = true;
        } else if (strcmp(k, "preset") == 0) {
            cfg->preset = input_map_parse_preset(v, cfg->preset);
            if (cfg->preset != PG_PRESET_CUSTOM) {
                input_map_init(cfg->preset);
                for (int i = 0; i < PG_BTN_COUNT; i++)
                    cfg->bind[i] = input_map_get((PgButton)i);
            }
        } else if (strcmp(k, "volume") == 0) {
            int vol = atoi(v);
            if (vol < 0) vol = 0;
            if (vol > 100) vol = 100;
            cfg->volume = vol;
        } else if (strcmp(k, "debug_hud") == 0) {
            cfg->debug_hud = (v[0] == '1');
        } else {
            int bi = parse_btn_key(k);
            if (bi >= 0) {
                cfg->bind[bi] = atoi(v);
                cfg->has_custom_binds = true;
            }
        }
    }
    fclose(f);
    cfg->loaded_from_ini = true;
    cfg->dirty = false;
    return true;
}

bool game_config_save(const GameConfig *cfg, const char *base_dir)
{
    char dir[512], path[560];
    snprintf(dir, sizeof dir, "%s/configs", base_dir && base_dir[0] ? base_dir : ".");
    game_config_mkdirs(dir);
    snprintf(path, sizeof path, "%s/%s.ini", dir, cfg->slug);
    FILE *f = fopen(path, "w");
    if (!f)
        return false;
    fprintf(f, "# Per-game settings for %s\n", cfg->slug);
    if (cfg->screen_w > 0 && cfg->screen_h > 0)
        fprintf(f, "screen=%dx%d\n", cfg->screen_w, cfg->screen_h);
    else
        fprintf(f, "screen=auto\n");
    fprintf(f, "scale=%s\n", scale_key(cfg->scale_mode));
    fprintf(f, "preset=%s\n", input_map_preset_name(cfg->preset));
    fprintf(f, "volume=%d\n", cfg->volume);
    fprintf(f, "debug_hud=%d\n", cfg->debug_hud ? 1 : 0);
    if (cfg->preset == PG_PRESET_CUSTOM || cfg->has_custom_binds) {
        static const PgButton save_btns[] = {
            PG_BTN_A, PG_BTN_B, PG_BTN_X, PG_BTN_Y,
            PG_BTN_L1, PG_BTN_R1, PG_BTN_L2, PG_BTN_R2, PG_BTN_START
        };
        for (size_t i = 0; i < sizeof(save_btns) / sizeof(save_btns[0]); i++) {
            PgButton b = save_btns[i];
            char lbuf[16];
            const char *bn = input_map_button_name(b);
            size_t j = 0;
            for (; bn[j] && j + 1 < sizeof lbuf; j++)
                lbuf[j] = (char)tolower((unsigned char)bn[j]);
            lbuf[j] = '\0';
            fprintf(f, "btn_%s=%d\n", lbuf, cfg->bind[b]);
        }
    }
    fclose(f);
    return true;
}

void game_config_apply_input(const GameConfig *cfg)
{
    if (cfg->preset == PG_PRESET_CUSTOM || cfg->has_custom_binds) {
        input_map_init(PG_PRESET_NOKIA);
        for (int i = 0; i < PG_BTN_COUNT; i++)
            input_map_set((PgButton)i, cfg->bind[i]);
        input_map_set_preset_tag(cfg->preset);
    } else {
        input_map_init(cfg->preset);
    }
}

void game_config_capture_input(GameConfig *cfg)
{
    cfg->preset = input_map_get_preset();
    for (int i = 0; i < PG_BTN_COUNT; i++)
        cfg->bind[i] = input_map_get((PgButton)i);
    cfg->has_custom_binds = (cfg->preset == PG_PRESET_CUSTOM);
}

void game_config_effective_screen(const GameConfig *cfg, const char *jar_path,
                                  const char *jad_text, int *out_w, int *out_h)
{
    if (cfg && cfg->screen_w > 0 && cfg->screen_h > 0) {
        *out_w = cfg->screen_w;
        *out_h = cfg->screen_h;
        return;
    }
    int w = 240, h = 320;
    jad_guess_screen_size(jar_path, jad_text, &w, &h);
    *out_w = w;
    *out_h = h;
}

int game_config_screen_preset_count(void)
{
    return (int)(sizeof(g_screen_presets) / sizeof(g_screen_presets[0]));
}

void game_config_screen_preset_get(int idx, int *w, int *h, const char **label)
{
    int n = game_config_screen_preset_count();
    if (idx < 0 || idx >= n) idx = 0;
    if (w) *w = g_screen_presets[idx].w;
    if (h) *h = g_screen_presets[idx].h;
    if (label) *label = g_screen_presets[idx].label;
}

int game_config_screen_preset_find(int w, int h)
{
    int n = game_config_screen_preset_count();
    for (int i = 0; i < n; i++)
        if (g_screen_presets[i].w == w && g_screen_presets[i].h == h)
            return i;
    return 0;
}
