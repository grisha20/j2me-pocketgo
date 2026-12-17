/*
 * launcher.h - fast built-in JAR/JAD file browser with lazy MANIFEST.MF
 * metadata + 24x24 PNG icon decoding, favorites, filters, and last-game recall.
 */
#ifndef NJ_LAUNCHER_H
#define NJ_LAUNCHER_H

#include "game_config.h"
#include "../platform/common/input_map.h"

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

#define LNCH_ICON_SZ     22
#define LNCH_ICON_SLOTS  24
#define LNCH_MAX_ENTRIES 512

typedef enum LauncherResult {
    LNCH_NONE = 0,
    LNCH_LAUNCH,    /* user picked a .jar/.jad (written to out_path) */
    LNCH_QUIT       /* user exited the launcher */
} LauncherResult;

typedef struct LauncherEntry {
    char     filename[160];
    char     full_path[320];
    char     slug[96];
    char     title[80];
    char     vendor[48];
    uint32_t file_size;
    bool     is_dir;
    bool     meta_loaded;
    bool     has_ini;
    int      icon_slot;     /* -1 = none/fallback, 0..LNCH_ICON_SLOTS-1 */
} LauncherEntry;

typedef struct IconSlot {
    int      owner_entry;
    uint16_t px[LNCH_ICON_SZ * LNCH_ICON_SZ];
    uint8_t  alpha[LNCH_ICON_SZ * LNCH_ICON_SZ];
} IconSlot;

typedef struct LauncherState {
    char           dir[256];
    char           base_dir[256];
    LauncherEntry *entries;
    int            n_entries;
    int            vis_idx[LNCH_MAX_ENTRIES];
    int            n_vis;
    int            cursor;
    int            scroll;
    bool           favs_only;
    int            next_icon_slot;
    IconSlot       icons[LNCH_ICON_SLOTS];
} LauncherState;

/* Find a sensible default ROMs directory when none is specified. */
void           launcher_default_dir(const GlobalConfig *gc, const char *base_dir,
                                    char *out, size_t out_sz);

void           launcher_init(LauncherState *ls, const GlobalConfig *gc,
                             const char *start_dir, const char *base_dir);
void           launcher_free(LauncherState *ls);

LauncherResult launcher_handle_button(LauncherState *ls, PgButton btn, bool pressed,
                                      GlobalConfig *gc, char *out_path, size_t out_sz);

void           launcher_draw(LauncherState *ls, uint16_t *hw_fb, const GlobalConfig *gc);

#endif /* NJ_LAUNCHER_H */
