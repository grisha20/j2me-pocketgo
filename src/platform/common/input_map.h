/*
 * input_map.h - shared physical button -> MIDP keycode mapper with
 * synchronous D-Pad rotation for ROT90 CCW, presets, and custom remaps.
 */
#ifndef NJ_INPUT_MAP_H
#define NJ_INPUT_MAP_H

#include <stdbool.h>

typedef enum PgButton {
    PG_BTN_UP = 0,
    PG_BTN_DOWN,
    PG_BTN_LEFT,
    PG_BTN_RIGHT,
    PG_BTN_A,
    PG_BTN_B,
    PG_BTN_X,
    PG_BTN_Y,
    PG_BTN_L1,
    PG_BTN_R1,
    PG_BTN_L2,
    PG_BTN_R2,
    PG_BTN_START,
    PG_BTN_SELECT,
    PG_BTN_MENU,
    PG_BTN_COUNT
} PgButton;

typedef enum PgKeyPreset {
    PG_PRESET_NOKIA = 0,
    PG_PRESET_SE = 1,
    PG_PRESET_ACTION = 2,
    PG_PRESET_CUSTOM = 3
} PgKeyPreset;

/* Standard MIDP / Nokia keycodes expected by Nano-Java classlib. */
#define NJ_KEY_NONE    (0)
#define NJ_KEY_UP      (-1)
#define NJ_KEY_DOWN    (-2)
#define NJ_KEY_LEFT    (-3)
#define NJ_KEY_RIGHT   (-4)
#define NJ_KEY_FIRE    (-5)
#define NJ_KEY_SOFT1   (-6)
#define NJ_KEY_SOFT2   (-7)
#define NJ_KEY_CLEAR   (-8)
#define NJ_KEY_NUMPAD  (-100) /* Virtual action: toggle virtual 0-9*# numpad */

void        input_map_init(PgKeyPreset preset);
void        input_map_set(PgButton btn, int midp_keycode);
int         input_map_get(PgButton btn);
PgKeyPreset input_map_get_preset(void);
void        input_map_set_preset_tag(PgKeyPreset preset);

const char *input_map_preset_name(PgKeyPreset preset);
PgKeyPreset input_map_parse_preset(const char *s, PgKeyPreset fallback);
const char *input_map_button_name(PgButton btn);
const char *input_map_keycode_name(int kc);

/* Cycle through selectable keycodes for the in-game remapper (dir = +1 / -1). */
int         input_map_cycle_keycode(int current_kc, int dir);

/* Rotate D-Pad direction synchronously when ROT90 CCW is active. */
PgButton    input_map_rotate_dpad(PgButton btn, bool rotate90_ccw);

/* Translate physical button event into MIDP keycode (returns 0 if none).
 * Sets *out_quit = true on SELECT+START chord. */
int         input_map_translate(PgButton btn, bool pressed, bool rotate90_ccw, bool *out_quit);

/* Release all currently held physical buttons and return any active MIDP
 * keycodes into out_codes[max_out] so the game never sees stuck keys. */
int         input_map_release_all(int *out_codes, int max_out);

#endif /* NJ_INPUT_MAP_H */
