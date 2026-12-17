/*
 * overlay.h - flicker-free in-game UI overlay: Pause Menu, Button Remapper,
 * Virtual 0-9*# Numpad, SELECT hotkeys, and temporary toast banners.
 *
 * Rendered into cached g_hw_fb via present_set_overlay() before a single
 * memcpy to /dev/fb0 (zero flicker on ST7789V).
 */
#ifndef NJ_OVERLAY_H
#define NJ_OVERLAY_H

#include "game_config.h"
#include "../platform/common/input_map.h"

#include <stdint.h>
#include <stdbool.h>

typedef enum OverlayMode {
    OVL_NONE = 0,
    OVL_NUMPAD = 1,
    OVL_PAUSE = 2,
    OVL_REMAP = 3
} OverlayMode;

typedef enum OverlayAction {
    OVL_ACT_NONE = 0,
    OVL_ACT_KEY_DOWN,    /* send out_keycode to game */
    OVL_ACT_KEY_UP,      /* send out_keycode to game */
    OVL_ACT_RESTART,     /* cleanly restart current game */
    OVL_ACT_LAUNCHER,    /* return to JAR launcher (or quit if no launcher) */
    OVL_ACT_QUIT         /* exit emulator */
} OverlayAction;

typedef struct OverlayState {
    OverlayMode mode;
    int         cursor;
    int         remap_cursor;
    int         numpad_row;
    int         numpad_col;
    int         numpad_held_kc; /* non-zero while A is held on a numpad key */
    int         numpad_tap_kc;  /* pending key-up after quick tap (X) */
    int64_t     numpad_tap_end;

    bool        select_held;
    bool        select_combo;   /* true if another key was pressed with SELECT */
    bool        has_launcher;
    bool        screen_changed;

    char        title[64];
    char        base_dir[256];
    int         active_screen_w;
    int         active_screen_h;
    GameConfig *cfg;

    char        toast[64];
    int64_t     toast_until_ms;
} OverlayState;

void overlay_init(OverlayState *st, GameConfig *cfg, const char *base_dir,
                  const char *title, int active_w, int active_h, bool has_launcher);

/* True when the game simulation & audio should be frozen (pause / remap). */
bool overlay_is_paused(const OverlayState *st);

/* True when present.c must stage the frame in RAM and invoke overlay_draw(). */
bool overlay_needs_draw(const OverlayState *st, int64_t now_ms);

/* Show a bottom toast notification for duration_ms (e.g. 1500 ms). */
void overlay_toast(OverlayState *st, int64_t now_ms, int duration_ms, const char *msg);

/* Process a physical PocketGo button press/release.
 * Returns OverlayAction; when OVL_ACT_KEY_DOWN/UP, sets *out_keycode.
 * When returning OVL_ACT_NONE and *out_consumed == false, the caller should
 * forward the button through input_map_translate() to the game. */
OverlayAction overlay_handle_button(OverlayState *st, PgButton btn, bool pressed,
                                    int64_t now_ms, bool *out_consumed, int *out_keycode);

/* Periodic tick (expires toast / releases quick-tap key on numpad). */
OverlayAction overlay_tick(OverlayState *st, int64_t now_ms, int *out_keycode);

/* Draw active overlay (pause menu / remap / numpad / toast) onto 320x240 RGB565. */
void overlay_draw(uint16_t *hw_fb, void *ctx);

#endif /* NJ_OVERLAY_H */
