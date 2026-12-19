/*
 * launcher.c - built-in JAR/JAD launcher with lazy MANIFEST.MF + PNG icons.
 */
#include "launcher.h"
#include "ui_draw.h"
#include "../platform/common/jad_util.h"
#include "../util/zip.h"
#include "../util/png.h"
#include "../midp/gfx.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#include <windows.h>
#include <io.h>
#define ACCESS_R(p) (_access((p), 4) == 0)
#else
#include <dirent.h>
#include <strings.h>
#include <sys/stat.h>
#include <unistd.h>
#define ACCESS_R(p) (access((p), R_OK) == 0)
#endif

#define LNCH_VISIBLE_ROWS 7

static bool dir_exists(const char *path)
{
    if (!path || !path[0]) return false;
#ifdef _WIN32
    DWORD a = GetFileAttributesA(path);
    return a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_DIRECTORY) != 0;
#else
    struct stat st;
    return stat(path, &st) == 0 && S_ISDIR(st.st_mode);
#endif
}

static bool has_ext_ci(const char *name, const char *ext)
{
    return jad_ends_with_ci(name, ext);
}

static int cmp_entries(const void *pa, const void *pb)
{
    const LauncherEntry *a = (const LauncherEntry *)pa;
    const LauncherEntry *b = (const LauncherEntry *)pb;
    if (a->is_dir != b->is_dir)
        return a->is_dir ? -1 : 1;
    const char *sa = a->filename, *sb = b->filename;
    while (*sa && *sb) {
        int ca = tolower((unsigned char)*sa++);
        int cb = tolower((unsigned char)*sb++);
        if (ca != cb) return ca - cb;
    }
    return (unsigned char)*sa - (unsigned char)*sb;
}

static void rebuild_visible(LauncherState *ls, const GlobalConfig *gc)
{
    ls->n_vis = 0;
    for (int i = 0; i < ls->n_entries; i++) {
        if (ls->favs_only && !ls->entries[i].is_dir &&
            !global_config_is_fav(gc, ls->entries[i].slug))
            continue;
        ls->vis_idx[ls->n_vis++] = i;
    }
    if (ls->cursor >= ls->n_vis)
        ls->cursor = ls->n_vis > 0 ? ls->n_vis - 1 : 0;
    if (ls->cursor < 0)
        ls->cursor = 0;
    if (ls->scroll > ls->cursor)
        ls->scroll = ls->cursor;
    if (ls->cursor >= ls->scroll + LNCH_VISIBLE_ROWS)
        ls->scroll = ls->cursor - LNCH_VISIBLE_ROWS + 1;
    if (ls->scroll < 0)
        ls->scroll = 0;
}

static void clear_icon_cache(LauncherState *ls)
{
    for (int i = 0; i < LNCH_ICON_SLOTS; i++)
        ls->icons[i].owner_entry = -1;
    ls->next_icon_slot = 0;
}

static void scan_directory(LauncherState *ls, const GlobalConfig *gc, const char *select_full)
{
    ls->n_entries = 0;
    clear_icon_cache(ls);

    if (!ls->entries)
        ls->entries = calloc(LNCH_MAX_ENTRIES, sizeof(LauncherEntry));
    if (!ls->entries)
        return;

    /* Helper lambda-like macro to append one entry. */
    char ini_check[512];

#ifdef _WIN32
    char pattern[320];
    snprintf(pattern, sizeof pattern, "%s\\*", ls->dir);
    WIN32_FIND_DATAA fd;
    HANDLE h = FindFirstFileA(pattern, &fd);
    if (h != INVALID_HANDLE_VALUE) {
        do {
            const char *name = fd.cFileName;
            if (strcmp(name, ".") == 0 || strcmp(name, "..") == 0)
                continue;
            bool is_dir = (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
            if (!is_dir && (!has_ext_ci(name, ".jar") && !has_ext_ci(name, ".jad")))
                continue;
            if (!is_dir && _stricmp(name, "classlib.jar") == 0)
                continue;
            if (ls->n_entries >= LNCH_MAX_ENTRIES)
                break;
            LauncherEntry *e = &ls->entries[ls->n_entries++];
            memset(e, 0, sizeof *e);
            snprintf(e->filename, sizeof e->filename, "%s", name);
            snprintf(e->full_path, sizeof e->full_path, "%s/%s", ls->dir, name);
            e->is_dir = is_dir;
            e->file_size = is_dir ? 0u : (uint32_t)fd.nFileSizeLow;
            e->icon_slot = -1;
        } while (FindNextFileA(h, &fd));
        FindClose(h);
    }
#else
    DIR *dp = opendir(ls->dir);
    if (dp) {
        struct dirent *de;
        while ((de = readdir(dp)) != NULL) {
            const char *name = de->d_name;
            if (name[0] == '.')
                continue;
            char full[320];
            snprintf(full, sizeof full, "%s/%s", ls->dir, name);
            struct stat st;
            if (stat(full, &st) != 0)
                continue;
            bool is_dir = S_ISDIR(st.st_mode);
            if (!is_dir && !has_ext_ci(name, ".jar") && !has_ext_ci(name, ".jad"))
                continue;
            if (!is_dir && strcasecmp(name, "classlib.jar") == 0)
                continue;
            if (ls->n_entries >= LNCH_MAX_ENTRIES)
                break;
            LauncherEntry *e = &ls->entries[ls->n_entries++];
            memset(e, 0, sizeof *e);
            snprintf(e->filename, sizeof e->filename, "%s", name);
            snprintf(e->full_path, sizeof e->full_path, "%s", full);
            e->is_dir = is_dir;
            e->file_size = is_dir ? 0u : (uint32_t)st.st_size;
            e->icon_slot = -1;
        }
        closedir(dp);
    }
#endif

    /* Hide .jar when a sibling .jad with the exact same stem exists (no dupes). */
    for (int i = 0; i < ls->n_entries; i++) {
        if (ls->entries[i].is_dir || !has_ext_ci(ls->entries[i].filename, ".jar"))
            continue;
        char stem[160];
        snprintf(stem, sizeof stem, "%s", ls->entries[i].filename);
        char *dot = strrchr(stem, '.');
        if (!dot) continue;
        snprintf(dot, sizeof stem - (size_t)(dot - stem), ".jad");
        bool has_jad = false;
        for (int j = 0; j < ls->n_entries; j++) {
            if (!ls->entries[j].is_dir && strcmp(ls->entries[j].filename, stem) == 0) {
                has_jad = true;
                break;
            }
        }
        if (has_jad) {
            ls->entries[i] = ls->entries[--ls->n_entries];
            i--;
        }
    }

    if (ls->n_entries > 1)
        qsort(ls->entries, (size_t)ls->n_entries, sizeof(LauncherEntry), cmp_entries);

    for (int i = 0; i < ls->n_entries; i++) {
        LauncherEntry *e = &ls->entries[i];
        game_config_make_slug(e->full_path, e->slug, sizeof e->slug);
        if (e->is_dir) {
            snprintf(e->title, sizeof e->title, "[%s]", e->filename);
            snprintf(e->vendor, sizeof e->vendor, "Folder");
            e->meta_loaded = true;
        } else {
            /* Default title = filename without extension until lazy manifest load. */
            snprintf(e->title, sizeof e->title, "%s", e->filename);
            char *dot = strrchr(e->title, '.');
            if (dot) *dot = '\0';
            snprintf(ini_check, sizeof ini_check, "%s/configs/%s.ini", ls->base_dir, e->slug);
            e->has_ini = ACCESS_R(ini_check);
        }
    }

    ls->cursor = 0;
    ls->scroll = 0;
    rebuild_visible(ls, gc);

    if (select_full && select_full[0]) {
        for (int v = 0; v < ls->n_vis; v++) {
            if (strcmp(ls->entries[ls->vis_idx[v]].full_path, select_full) == 0) {
                ls->cursor = v;
                if (ls->cursor >= LNCH_VISIBLE_ROWS)
                    ls->scroll = ls->cursor - LNCH_VISIBLE_ROWS + 1;
                break;
            }
        }
    }
}

static bool extract_mf_value(const char *mf, const char *key, char *out, size_t out_sz)
{
    size_t klen = strlen(key);
    const char *p = mf;
    while (*p) {
        const char *line = p;
        const char *nl = strchr(p, '\n');
        size_t llen = nl ? (size_t)(nl - line) : strlen(line);
        while (llen > 0 && (line[llen - 1] == '\r' || line[llen - 1] == ' '))
            llen--;
        if (llen > klen + 1 && line[klen] == ':') {
            bool match = true;
            for (size_t i = 0; i < klen; i++) {
                if (tolower((unsigned char)line[i]) != tolower((unsigned char)key[i])) {
                    match = false;
                    break;
                }
            }
            if (match) {
                const char *v = line + klen + 1;
                const char *end = line + llen;
                while (v < end && (*v == ' ' || *v == '\t')) v++;
                size_t n = (size_t)(end - v);
                if (n >= out_sz) n = out_sz - 1;
                memcpy(out, v, n);
                out[n] = '\0';
                return n > 0;
            }
        }
        if (!nl) break;
        p = nl + 1;
    }
    return false;
}

typedef struct IconDecodeCtx {
    IconSlot *slot;
    int       src_w;
    int       src_h;
} IconDecodeCtx;

static void icon_png_row(void *vctx, int y, int x0, int step, const uint32_t *argb, int n)
{
    IconDecodeCtx *c = (IconDecodeCtx *)vctx;
    if (y < 0 || y >= c->src_h || c->src_w <= 0 || c->src_h <= 0)
        return;
    /* Fill any destination rows that map to this source row y. */
    for (int dy = 0; dy < LNCH_ICON_SZ; dy++) {
        if ((dy * c->src_h) / LNCH_ICON_SZ != y)
            continue;
        for (int dx = 0; dx < LNCH_ICON_SZ; dx++) {
            int sx = (dx * c->src_w) / LNCH_ICON_SZ;
            if (sx < x0 || ((sx - x0) % step) != 0)
                continue;
            int idx = (sx - x0) / step;
            if (idx < 0 || idx >= n)
                continue;
            uint32_t px = argb[idx];
            int di = dy * LNCH_ICON_SZ + dx;
            c->slot->px[di] = gfx_pack(px);
            c->slot->alpha[di] = (uint8_t)(px >> 24);
        }
    }
}

static void decode_icon_into_slot(LauncherState *ls, int entry_idx, Zip *z, const char *icon_name)
{
    if (!icon_name || !icon_name[0])
        return;
    while (*icon_name == '/' || *icon_name == ' ')
        icon_name++;
    uint32_t png_len = 0;
    uint8_t *png_data = zip_read_name(z, icon_name, &png_len);
    if (!png_data)
        return;
    PngInfo info;
    if (png_info(png_data, png_len, &info) && info.width > 0 && info.height > 0) {
        int slot = ls->next_icon_slot;
        ls->next_icon_slot = (ls->next_icon_slot + 1) % LNCH_ICON_SLOTS;
        if (ls->icons[slot].owner_entry >= 0 && ls->icons[slot].owner_entry < ls->n_entries)
            ls->entries[ls->icons[slot].owner_entry].icon_slot = -1;
        memset(&ls->icons[slot], 0, sizeof ls->icons[slot]);
        ls->icons[slot].owner_entry = entry_idx;
        IconDecodeCtx ctx = {&ls->icons[slot], info.width, info.height};
        if (png_decode(png_data, png_len, icon_png_row, &ctx))
            ls->entries[entry_idx].icon_slot = slot;
        else
            ls->icons[slot].owner_entry = -1;
    }
    free(png_data);
}

static void ensure_meta(LauncherState *ls, int entry_idx)
{
    LauncherEntry *e = &ls->entries[entry_idx];
    if (e->is_dir)
        return;
    if (e->meta_loaded && (e->icon_slot >= 0 || e->icon_slot == -2))
        return;
    e->meta_loaded = true;
    e->icon_slot = -2; /* mark as attempted (no icon unless decoded) */

    char jar_path[512];
    char *jad_text = NULL;
    size_t jad_len = 0;
    if (has_ext_ci(e->full_path, ".jad")) {
        if (!jad_load_and_resolve_jar(e->full_path, &jad_text, &jad_len, jar_path, sizeof jar_path))
            return;
    } else {
        snprintf(jar_path, sizeof jar_path, "%s", e->full_path);
    }

    Zip *z = zip_open_file(jar_path);
    if (!z) {
        free(jad_text);
        return;
    }

    uint32_t mf_len = 0;
    uint8_t *mf_raw = zip_read_name(z, "META-INF/MANIFEST.MF", &mf_len);
    const char *meta_src = jad_text ? jad_text : (const char *)mf_raw;

    char icon_path[128] = {0};
    if (meta_src) {
        char tmp[128];
        if (extract_mf_value(meta_src, "MIDlet-Name", tmp, sizeof tmp))
            snprintf(e->title, sizeof e->title, "%s", tmp);
        if (extract_mf_value(meta_src, "MIDlet-Vendor", tmp, sizeof tmp))
            snprintf(e->vendor, sizeof e->vendor, "%s", tmp);
        if (!extract_mf_value(meta_src, "MIDlet-Icon", icon_path, sizeof icon_path)) {
            char m1[160];
            if (extract_mf_value(meta_src, "MIDlet-1", m1, sizeof m1)) {
                char *c1 = strchr(m1, ',');
                if (c1) {
                    c1++;
                    while (*c1 == ' ') c1++;
                    char *c2 = strchr(c1, ',');
                    if (c2) *c2 = '\0';
                    size_t n = strlen(c1);
                    while (n > 0 && c1[n - 1] == ' ') c1[--n] = '\0';
                    snprintf(icon_path, sizeof icon_path, "%s", c1);
                }
            }
        }
    }
    if (!icon_path[0] && mf_raw && (const char *)mf_raw != meta_src) {
        extract_mf_value((const char *)mf_raw, "MIDlet-Icon", icon_path, sizeof icon_path);
    }
    if (icon_path[0])
        decode_icon_into_slot(ls, entry_idx, z, icon_path);

    free(mf_raw);
    free(jad_text);
    zip_close(z);
}

void launcher_default_dir(const GlobalConfig *gc, const char *base_dir,
                          char *out, size_t out_sz)
{
    if (gc && gc->roms_dir[0] && dir_exists(gc->roms_dir)) {
        snprintf(out, out_sz, "%s", gc->roms_dir);
        return;
    }
    static const char *const candidates[] = {
        "/mnt/roms/JAVA",
        "/mnt/Roms/JAVA",
        "/mnt/roms/J2ME",
        "/mnt/Roms/J2ME",
        "/mnt/games/j2me",
        "/mnt/games/j2me_test",
        "./roms"
    };
    for (size_t i = 0; i < sizeof(candidates) / sizeof(candidates[0]); i++) {
        if (dir_exists(candidates[i])) {
            snprintf(out, out_sz, "%s", candidates[i]);
            return;
        }
    }
    snprintf(out, out_sz, "%s", base_dir && base_dir[0] ? base_dir : ".");
}

void launcher_init(LauncherState *ls, const GlobalConfig *gc,
                   const char *start_dir, const char *base_dir)
{
    memset(ls, 0, sizeof *ls);
    snprintf(ls->base_dir, sizeof ls->base_dir, "%s", base_dir && base_dir[0] ? base_dir : ".");
    if (start_dir && start_dir[0] && dir_exists(start_dir))
        snprintf(ls->dir, sizeof ls->dir, "%s", start_dir);
    else
        launcher_default_dir(gc, ls->base_dir, ls->dir, sizeof ls->dir);

    /* Trim trailing slash (except root "/"). */
    size_t n = strlen(ls->dir);
    while (n > 1 && (ls->dir[n - 1] == '/' || ls->dir[n - 1] == '\\'))
        ls->dir[--n] = '\0';

    scan_directory(ls, gc, gc ? gc->last_game : NULL);
}

void launcher_free(LauncherState *ls)
{
    if (!ls) return;
    free(ls->entries);
    ls->entries = NULL;
    ls->n_entries = 0;
    ls->n_vis = 0;
}

static void move_cursor(LauncherState *ls, int delta)
{
    if (ls->n_vis <= 0)
        return;
    ls->cursor += delta;
    if (ls->cursor < 0)
        ls->cursor = (delta == -1) ? ls->n_vis - 1 : 0;
    else if (ls->cursor >= ls->n_vis)
        ls->cursor = (delta == 1) ? 0 : ls->n_vis - 1;
    if (ls->cursor < ls->scroll)
        ls->scroll = ls->cursor;
    if (ls->cursor >= ls->scroll + LNCH_VISIBLE_ROWS)
        ls->scroll = ls->cursor - LNCH_VISIBLE_ROWS + 1;
}

LauncherResult launcher_handle_button(LauncherState *ls, PgButton btn, bool pressed,
                                      GlobalConfig *gc, char *out_path, size_t out_sz)
{
    if (!pressed)
        return LNCH_NONE;

    switch (btn) {
    case PG_BTN_UP:    move_cursor(ls, -1); return LNCH_NONE;
    case PG_BTN_DOWN:  move_cursor(ls, 1);  return LNCH_NONE;
    case PG_BTN_LEFT:
    case PG_BTN_L1:    move_cursor(ls, -LNCH_VISIBLE_ROWS); return LNCH_NONE;
    case PG_BTN_RIGHT:
    case PG_BTN_R1:    move_cursor(ls, LNCH_VISIBLE_ROWS);  return LNCH_NONE;
    case PG_BTN_SELECT:
    case PG_BTN_MENU:
        return LNCH_QUIT;
    case PG_BTN_X:
        ls->favs_only = !ls->favs_only;
        rebuild_visible(ls, gc);
        return LNCH_NONE;
    case PG_BTN_Y:
        if (ls->n_vis > 0 && gc) {
            LauncherEntry *e = &ls->entries[ls->vis_idx[ls->cursor]];
            if (!e->is_dir) {
                global_config_toggle_fav(gc, e->slug);
                global_config_save(gc, ls->base_dir);
                if (ls->favs_only)
                    rebuild_visible(ls, gc);
            }
        }
        return LNCH_NONE;
    case PG_BTN_B: {
        char *slash = strrchr(ls->dir, '/');
        if (!slash) slash = strrchr(ls->dir, '\\');
        if (slash && slash != ls->dir) {
            char prev[256];
            snprintf(prev, sizeof prev, "%s", ls->dir);
            *slash = '\0';
            scan_directory(ls, gc, prev);
        }
        return LNCH_NONE;
    }
    case PG_BTN_A:
    case PG_BTN_START:
        if (ls->n_vis <= 0)
            return LNCH_NONE;
        {
            LauncherEntry *e = &ls->entries[ls->vis_idx[ls->cursor]];
            if (e->is_dir) {
                char next[256];
                snprintf(next, sizeof next, "%s", e->full_path);
                snprintf(ls->dir, sizeof ls->dir, "%s", next);
                scan_directory(ls, gc, NULL);
                return LNCH_NONE;
            }
            if (out_path && out_sz > 0)
                snprintf(out_path, out_sz, "%s", e->full_path);
            if (gc) {
                snprintf(gc->roms_dir, sizeof gc->roms_dir, "%s", ls->dir);
                snprintf(gc->last_game, sizeof gc->last_game, "%s", e->full_path);
                global_config_save(gc, ls->base_dir);
            }
            return LNCH_LAUNCH;
        }
    default:
        return LNCH_NONE;
    }
}

static void draw_fallback_icon(uint16_t *fb, int x, int y, bool is_dir)
{
    if (is_dir) {
        ui_fill_rect(fb, x + 1, y + 3, 9, 3, UI_COL_ORANGE);
        ui_panel(fb, x + 1, y + 6, 20, 14, UI_COL_ORANGE, UI_COL_ACCENT);
    } else {
        ui_panel(fb, x + 1, y + 1, 20, 20, UI_COL_HEADER, UI_COL_SEL_BDR);
        ui_text_center(fb, x + 1, y + 6, 20, 0, 1, UI_COL_ACCENT, "J2");
    }
}

void launcher_draw(LauncherState *ls, uint16_t *hw_fb, const GlobalConfig *gc)
{
    ui_fill_rect(hw_fb, 0, 0, UI_W, UI_H, UI_COL_BG);

    /* Top bar (0..21) */
    ui_fill_rect(hw_fb, 0, 0, UI_W, 21, UI_COL_HEADER);
    ui_fill_rect(hw_fb, 0, 21, UI_W, 1, UI_COL_SEL_BDR);
    ui_text(hw_fb, 8, 5, 1, 1, UI_COL_ACCENT, "J2ME PocketGo");

    ui_text_center(hw_fb, 110, 6, 100, 0, 1,
                   ls->favs_only ? UI_COL_ORANGE : UI_COL_MUTED,
                   ls->favs_only ? "[FAVORITES]" : "[ALL GAMES]");

    char cnt[24];
    if (ls->n_vis > 0)
        snprintf(cnt, sizeof cnt, "%d / %d", ls->cursor + 1, ls->n_vis);
    else
        snprintf(cnt, sizeof cnt, "0 / 0");
    ui_text_right(hw_fb, UI_W - 8, 6, 0, 0, UI_COL_TEXT, cnt);

    /* Game list (24..205, 7 rows x 26px) */
    const int list_y = 24;
    const int row_h = 26;
    if (ls->n_vis == 0) {
        ui_text_center(hw_fb, 0, 96, UI_W, 1, 1, UI_COL_MUTED,
                       ls->favs_only ? "No favorites yet (press Y)" : "No .jar / .jad files found");
        ui_text_center(hw_fb, 0, 116, UI_W, 0, 0, UI_COL_MUTED, ls->dir);
    } else {
        int end = ls->scroll + LNCH_VISIBLE_ROWS;
        if (end > ls->n_vis) end = ls->n_vis;
        for (int v = ls->scroll; v < end; v++) {
            int ei = ls->vis_idx[v];
            ensure_meta(ls, ei);
            const LauncherEntry *e = &ls->entries[ei];
            int ry = list_y + (v - ls->scroll) * row_h;
            bool sel = (v == ls->cursor);
            bool fav = !e->is_dir && global_config_is_fav(gc, e->slug);

            int row_w = (ls->n_vis > LNCH_VISIBLE_ROWS) ? UI_W - 14 : UI_W - 8;
            if (sel) {
                ui_fill_rect(hw_fb, 4, ry, row_w, row_h - 2, UI_COL_SEL_BG);
                ui_border(hw_fb, 4, ry, row_w, row_h - 2, UI_COL_SEL_BDR);
            } else if ((v & 1) == 1) {
                ui_fill_rect(hw_fb, 4, ry, row_w, row_h - 2, UI_COL_PANEL);
            }

            if (e->icon_slot >= 0) {
                const IconSlot *ic = &ls->icons[e->icon_slot];
                ui_blit_icon(hw_fb, 8, ry + 1, ic->px, ic->alpha, LNCH_ICON_SZ, LNCH_ICON_SZ);
            } else {
                draw_fallback_icon(hw_fb, 8, ry + 1, e->is_dir);
            }

            int tx = 35;
            int max_tw = row_w - tx - (fav ? 30 : 6);
            ui_text_ellipsis(hw_fb, tx, ry + 2, max_tw, 0, 1,
                             sel ? UI_COL_TEXT : (e->is_dir ? UI_COL_ORANGE : 0xE71Cu), e->title);

            if (fav)
                ui_text_right(hw_fb, 4 + row_w - 6, ry + 2, 0, 1, UI_COL_ACCENT, "FAV");

            char sub[96];
            if (e->is_dir) {
                snprintf(sub, sizeof sub, "Directory");
            } else {
                unsigned kb = (e->file_size + 1023u) >> 10;
                if (e->vendor[0])
                    snprintf(sub, sizeof sub, "%s  (%u KB)%s", e->vendor, kb,
                             e->has_ini ? "  [INI]" : "");
                else
                    snprintf(sub, sizeof sub, "%u KB%s", kb, e->has_ini ? "  [INI]" : "");
            }
            ui_text_ellipsis(hw_fb, tx, ry + 13, row_w - tx - 8, 0, 0,
                             sel ? UI_COL_ACCENT : UI_COL_MUTED, sub);
        }

        /* Scrollbar */
        if (ls->n_vis > LNCH_VISIBLE_ROWS) {
            int track_h = LNCH_VISIBLE_ROWS * row_h - 2;
            int thumb_h = (track_h * LNCH_VISIBLE_ROWS) / ls->n_vis;
            if (thumb_h < 14) thumb_h = 14;
            int max_scroll = ls->n_vis - LNCH_VISIBLE_ROWS;
            int thumb_y = list_y + (ls->scroll * (track_h - thumb_h)) / (max_scroll > 0 ? max_scroll : 1);
            ui_fill_rect(hw_fb, UI_W - 7, list_y, 3, track_h, UI_COL_PANEL);
            ui_fill_rect(hw_fb, UI_W - 7, thumb_y, 3, thumb_h, UI_COL_SEL_BDR);
        }
    }

    /* Bottom info & key legend (208..239) */
    ui_fill_rect(hw_fb, 0, 207, UI_W, 1, UI_COL_BORDER);
    ui_fill_rect(hw_fb, 0, 208, UI_W, 15, UI_COL_PANEL);
    if (ls->n_vis > 0) {
        const LauncherEntry *e = &ls->entries[ls->vis_idx[ls->cursor]];
        ui_text_ellipsis(hw_fb, 6, 210, UI_W - 12, 0, 0, UI_COL_MUTED, e->filename);
    } else {
        ui_text_ellipsis(hw_fb, 6, 210, UI_W - 12, 0, 0, UI_COL_MUTED, ls->dir);
    }

    ui_fill_rect(hw_fb, 0, 223, UI_W, 17, UI_COL_FOOTER);
    ui_text_center(hw_fb, 0, 226, UI_W, 0, 0, UI_COL_TEXT,
                   "A:Play  L/R:Page  Y:Fav  X:Filter  B:Up  SEL:Exit");
}
