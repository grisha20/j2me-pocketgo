/*
 * miyoo.h - internal interface between main_miyoo.c and pal_miyoo.c.
 */
#ifndef NJ_MIYOO_H
#define NJ_MIYOO_H

#include "../../pal/pal.h"
#include "../common/present.h"
#include "../common/input_map.h"
#include "../../ui/overlay.h"

typedef enum MiyooExitReason {
    MIYOO_EXIT_DONE = 0,
    MIYOO_EXIT_RESTART,
    MIYOO_EXIT_LAUNCHER,
    MIYOO_EXIT_QUIT
} MiyooExitReason;

typedef struct MiyooConfig {
    int             screen_w;
    int             screen_h;
    PresentMode     scale_mode;
    PgKeyPreset     key_preset;
    bool            debug_hud;
    bool            verbose;
    bool            no_audio;
    bool            has_launcher;
    const char     *data_dir;
    const char     *shot_path;
    int64_t         run_ms;
    MiyooExitReason exit_reason;
    OverlayState    overlay;
} MiyooConfig;

extern MiyooConfig g_miyoo;

bool    miyoo_platform_init(void);
void    miyoo_platform_shutdown(void);

/* Configure presenter, audio and timers before starting or restarting a game. */
void    miyoo_begin_game(int w, int h, PresentMode scale, bool debug_hud, int volume);
void    miyoo_end_game(void);

/* Direct push of present_hw_buffer() to /dev/fb0 (or SDL fallback) for UI/launcher. */
void    miyoo_push_hw_fb(void);

/* Poll next physical button for launcher UI (with smooth hold-repeat on D-Pad/L/R). */
bool    miyoo_poll_ui_button(PgButton *out_btn, bool *out_pressed, bool *out_quit);

int64_t miyoo_real_time_ms(void);
void    miyoo_delay_ms(uint32_t ms);
void    miyoo_poll_hook(void);
bool    miyoo_save_screenshot(const char *path);

#endif /* NJ_MIYOO_H */
