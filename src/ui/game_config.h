/*
 * game_config.h - per-game .ini settings, global launcher .ini (last game,
 * favorites, roms dir), built-in game quirks, and per-game persistent RMS path.
 */
#ifndef NJ_GAME_CONFIG_H
#define NJ_GAME_CONFIG_H

#include "../platform/common/present.h"
#include "../platform/common/input_map.h"

#include <stdbool.h>
#include <stddef.h>

#define GC_MAX_FAVS 64

typedef struct GameConfig {
    char        slug[96];
    int         screen_w;       /* 0 = auto-detect */
    int         screen_h;       /* 0 = auto-detect */
    PresentMode scale_mode;
    bool        scale_explicit;
    PgKeyPreset preset;
    int         volume;         /* 0..100 */
    bool        debug_hud;
    bool        has_custom_binds;
    int         bind[PG_BTN_COUNT];
    bool        loaded_from_ini;
    bool        dirty;
} GameConfig;

typedef struct GlobalConfig {
    char roms_dir[256];
    char last_game[256];        /* full path of last launched jar/jad */
    int  volume;                /* 0..100 */
    bool debug_hud;
    int  n_favs;
    char favs[GC_MAX_FAVS][96];
} GlobalConfig;

/* Create a filesystem-safe slug from a JAR/JAD file path. */
void game_config_make_slug(const char *path, char *out, size_t out_sz);

/* Ensure directory (and one parent level) exists. */
void game_config_mkdirs(const char *path);

/* Build per-game RMS directory path: <base_dir>/rms/<slug> */
void game_config_rms_path(const char *base_dir, const char *slug, char *out, size_t out_sz);

/* Load/save global settings (<base_dir>/j2me.ini). */
void global_config_defaults(GlobalConfig *gc);
void global_config_load(GlobalConfig *gc, const char *base_dir);
bool global_config_save(const GlobalConfig *gc, const char *base_dir);
bool global_config_is_fav(const GlobalConfig *gc, const char *slug);
bool global_config_toggle_fav(GlobalConfig *gc, const char *slug);

/* Initialize defaults (from global + quirks + jad/filename heuristics), then
 * overlay <base_dir>/configs/<slug>.ini if present. */
void game_config_init(GameConfig *cfg, const GlobalConfig *gc,
                      const char *jar_path, const char *midlet_name,
                      const char *jad_text);
bool game_config_load(GameConfig *cfg, const char *base_dir);
bool game_config_save(const GameConfig *cfg, const char *base_dir);

/* Apply config's input preset & custom binds to input_map. */
void game_config_apply_input(const GameConfig *cfg);

/* Snapshot current input_map bindings back into cfg. */
void game_config_capture_input(GameConfig *cfg);

/* Effective screen size (resolves 0x0 auto via heuristics). */
void game_config_effective_screen(const GameConfig *cfg, const char *jar_path,
                                  const char *jad_text, int *out_w, int *out_h);

/* Resolution presets cycler for pause menu (index 0 = Auto). */
int         game_config_screen_preset_count(void);
void        game_config_screen_preset_get(int idx, int *w, int *h, const char **label);
int         game_config_screen_preset_find(int w, int h);

#endif /* NJ_GAME_CONFIG_H */
