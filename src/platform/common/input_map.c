/*
 * input_map.c - PocketGo v1 physical button mapper with ROT90 CCW D-Pad sync,
 * presets (Nokia, Sony Ericsson, Action, Custom) and keycode label tables.
 */
#include "input_map.h"

#include <stdio.h>
#include <string.h>

static int         g_bind[PG_BTN_COUNT];
static int         g_active_code[PG_BTN_COUNT];
static bool        g_held[PG_BTN_COUNT];
static PgKeyPreset g_preset = PG_PRESET_NOKIA;

static const int g_remap_choices[] = {
    NJ_KEY_NONE,
    NJ_KEY_FIRE,
    NJ_KEY_SOFT1,
    NJ_KEY_SOFT2,
    NJ_KEY_CLEAR,
    NJ_KEY_UP,
    NJ_KEY_DOWN,
    NJ_KEY_LEFT,
    NJ_KEY_RIGHT,
    '0', '1', '2', '3', '4', '5', '6', '7', '8', '9', '*', '#',
    NJ_KEY_NUMPAD
};

void input_map_init(PgKeyPreset preset)
{
    memset(g_bind, 0, sizeof g_bind);
    memset(g_active_code, 0, sizeof g_active_code);
    memset(g_held, 0, sizeof g_held);
    g_preset = preset;

    g_bind[PG_BTN_UP]     = NJ_KEY_UP;
    g_bind[PG_BTN_DOWN]   = NJ_KEY_DOWN;
    g_bind[PG_BTN_LEFT]   = NJ_KEY_LEFT;
    g_bind[PG_BTN_RIGHT]  = NJ_KEY_RIGHT;
    g_bind[PG_BTN_A]      = NJ_KEY_FIRE;
    g_bind[PG_BTN_B]      = NJ_KEY_SOFT2;
    g_bind[PG_BTN_X]      = NJ_KEY_SOFT1;
    g_bind[PG_BTN_Y]      = '0';
    g_bind[PG_BTN_L1]     = NJ_KEY_SOFT1;
    g_bind[PG_BTN_R1]     = NJ_KEY_SOFT2;
    g_bind[PG_BTN_L2]     = '*';
    g_bind[PG_BTN_R2]     = '#';
    g_bind[PG_BTN_START]  = NJ_KEY_NUMPAD;
    g_bind[PG_BTN_SELECT] = NJ_KEY_NONE;
    g_bind[PG_BTN_MENU]   = NJ_KEY_NONE;

    if (preset == PG_PRESET_SE) {
        g_bind[PG_BTN_Y]  = NJ_KEY_CLEAR;
        g_bind[PG_BTN_L2] = '0';
        g_bind[PG_BTN_R2] = '#';
    } else if (preset == PG_PRESET_ACTION) {
        g_bind[PG_BTN_B]  = '5';
        g_bind[PG_BTN_X]  = '0';
        g_bind[PG_BTN_Y]  = '9';
        g_bind[PG_BTN_L1] = NJ_KEY_SOFT1;
        g_bind[PG_BTN_R1] = NJ_KEY_SOFT2;
    }
}

void input_map_set(PgButton btn, int midp_keycode)
{
    if (btn >= 0 && btn < PG_BTN_COUNT)
        g_bind[btn] = midp_keycode;
}

int input_map_get(PgButton btn)
{
    if (btn >= 0 && btn < PG_BTN_COUNT)
        return g_bind[btn];
    return 0;
}

PgKeyPreset input_map_get_preset(void) { return g_preset; }
void        input_map_set_preset_tag(PgKeyPreset preset) { g_preset = preset; }

const char *input_map_preset_name(PgKeyPreset preset)
{
    switch (preset) {
    case PG_PRESET_NOKIA:  return "Nokia";
    case PG_PRESET_SE:     return "Sony Ericsson";
    case PG_PRESET_ACTION: return "Action";
    case PG_PRESET_CUSTOM: return "Custom";
    default:               return "Nokia";
    }
}

PgKeyPreset input_map_parse_preset(const char *s, PgKeyPreset fallback)
{
    if (!s || !s[0]) return fallback;
    if (strcmp(s, "nokia") == 0 || strcmp(s, "Nokia") == 0) return PG_PRESET_NOKIA;
    if (strcmp(s, "se") == 0 || strcmp(s, "Sony Ericsson") == 0) return PG_PRESET_SE;
    if (strcmp(s, "action") == 0 || strcmp(s, "Action") == 0) return PG_PRESET_ACTION;
    if (strcmp(s, "custom") == 0 || strcmp(s, "Custom") == 0) return PG_PRESET_CUSTOM;
    return fallback;
}

const char *input_map_button_name(PgButton btn)
{
    static const char *const names[PG_BTN_COUNT] = {
        "UP", "DOWN", "LEFT", "RIGHT",
        "A", "B", "X", "Y",
        "L1", "R1", "L2", "R2",
        "START", "SELECT", "MENU"
    };
    if (btn >= 0 && btn < PG_BTN_COUNT)
        return names[btn];
    return "?";
}

const char *input_map_keycode_name(int kc)
{
    static char buf[16];
    switch (kc) {
    case NJ_KEY_NONE:   return "None";
    case NJ_KEY_UP:     return "UP (-1)";
    case NJ_KEY_DOWN:   return "DOWN (-2)";
    case NJ_KEY_LEFT:   return "LEFT (-3)";
    case NJ_KEY_RIGHT:  return "RIGHT (-4)";
    case NJ_KEY_FIRE:   return "FIRE (-5)";
    case NJ_KEY_SOFT1:  return "LSK (-6)";
    case NJ_KEY_SOFT2:  return "RSK (-7)";
    case NJ_KEY_CLEAR:  return "CLEAR (-8)";
    case NJ_KEY_NUMPAD: return "Numpad 0-9";
    case '*':           return "Key *";
    case '#':           return "Key #";
    default:
        if (kc >= '0' && kc <= '9') {
            snprintf(buf, sizeof buf, "Key %c", (char)kc);
            return buf;
        }
        snprintf(buf, sizeof buf, "Code %d", kc);
        return buf;
    }
}

int input_map_cycle_keycode(int current_kc, int dir)
{
    int n = (int)(sizeof(g_remap_choices) / sizeof(g_remap_choices[0]));
    int idx = 0;
    for (int i = 0; i < n; i++) {
        if (g_remap_choices[i] == current_kc) {
            idx = i;
            break;
        }
    }
    idx = (idx + (dir >= 0 ? 1 : -1) + n) % n;
    return g_remap_choices[idx];
}

PgButton input_map_rotate_dpad(PgButton btn, bool rot90)
{
    if (!rot90)
        return btn;
    switch (btn) {
    case PG_BTN_UP:    return PG_BTN_LEFT;
    case PG_BTN_RIGHT: return PG_BTN_UP;
    case PG_BTN_DOWN:  return PG_BTN_RIGHT;
    case PG_BTN_LEFT:  return PG_BTN_DOWN;
    default:           return btn;
    }
}

int input_map_translate(PgButton btn, bool pressed, bool rotate90_ccw, bool *out_quit)
{
    if (out_quit)
        *out_quit = false;
    if (btn < 0 || btn >= PG_BTN_COUNT)
        return 0;

    g_held[btn] = pressed;
    if (pressed && ((btn == PG_BTN_START && g_held[PG_BTN_SELECT]) ||
                    (btn == PG_BTN_SELECT && g_held[PG_BTN_START]))) {
        if (out_quit)
            *out_quit = true;
        return 0;
    }

    if (pressed) {
        PgButton eff = input_map_rotate_dpad(btn, rotate90_ccw);
        int code = g_bind[eff];
        g_active_code[btn] = code;
        return code;
    } else {
        int code = g_active_code[btn];
        g_active_code[btn] = 0;
        return code;
    }
}

int input_map_release_all(int *out_codes, int max_out)
{
    int n = 0;
    for (int i = 0; i < PG_BTN_COUNT; i++) {
        g_held[i] = false;
        int code = g_active_code[i];
        g_active_code[i] = 0;
        if (code != 0 && code != NJ_KEY_NUMPAD && out_codes && n < max_out)
            out_codes[n++] = code;
    }
    return n;
}
