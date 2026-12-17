/*
 * overlay.c - Pause Menu, Button Remapper, Virtual 0-9*# Numpad, and Toasts.
 */
#include "overlay.h"
#include "ui_draw.h"
#include "../audio/mixer.h"

#include <stdio.h>
#include <string.h>

enum {
    PM_RESUME = 0,
    PM_NUMPAD,
    PM_SCALE,
    PM_SCREEN,
    PM_PRESET,
    PM_REMAP,
    PM_VOLUME,
    PM_HUD,
    PM_SAVE,
    PM_RESTART,
    PM_EXIT,
    PM_COUNT
};

static const PgButton g_remap_btns[] = {
    PG_BTN_A, PG_BTN_B, PG_BTN_X, PG_BTN_Y,
    PG_BTN_L1, PG_BTN_R1, PG_BTN_L2, PG_BTN_R2, PG_BTN_START
};
#define REMAP_BTN_COUNT ((int)(sizeof(g_remap_btns) / sizeof(g_remap_btns[0])))

static const char *const g_numpad_labels[4][3] = {
    {"1", "2", "3"},
    {"4", "5", "6"},
    {"7", "8", "9"},
    {"*", "0", "#"}
};
static const int g_numpad_codes[4][3] = {
    {'1', '2', '3'},
    {'4', '5', '6'},
    {'7', '8', '9'},
    {'*', '0', '#'}
};

void overlay_init(OverlayState *st, GameConfig *cfg, const char *base_dir,
                  const char *title, int active_w, int active_h, bool has_launcher)
{
    memset(st, 0, sizeof *st);
    st->cfg = cfg;
    st->has_launcher = has_launcher;
    st->active_screen_w = active_w;
    st->active_screen_h = active_h;
    st->numpad_row = 1;
    st->numpad_col = 1; /* starts on '5' (center) */
    snprintf(st->title, sizeof st->title, "%s", title && title[0] ? title : "J2ME Game");
    snprintf(st->base_dir, sizeof st->base_dir, "%s", base_dir && base_dir[0] ? base_dir : ".");
}

bool overlay_is_paused(const OverlayState *st)
{
    return st && (st->mode == OVL_PAUSE || st->mode == OVL_REMAP);
}

bool overlay_needs_draw(const OverlayState *st, int64_t now_ms)
{
    if (!st) return false;
    if (st->mode != OVL_NONE) return true;
    return st->toast[0] != '\0' && now_ms < st->toast_until_ms;
}

void overlay_toast(OverlayState *st, int64_t now_ms, int duration_ms, const char *msg)
{
    if (!st || !msg) return;
    snprintf(st->toast, sizeof st->toast, "%s", msg);
    st->toast_until_ms = now_ms + duration_ms;
}

static void apply_volume(OverlayState *st, int delta, int64_t now_ms, bool show_toast)
{
    int v = st->cfg->volume + delta;
    if (v < 0) v = 0;
    if (v > 100) v = 100;
    st->cfg->volume = v;
    st->cfg->dirty = true;
    mixer_set_volume(v);
    if (show_toast) {
        char buf[32];
        if (v == 0) snprintf(buf, sizeof buf, "Audio: MUTED");
        else        snprintf(buf, sizeof buf, "Volume: %d%%", v);
        overlay_toast(st, now_ms, 1500, buf);
    }
}

static void cycle_scale(OverlayState *st, int dir, int64_t now_ms, bool show_toast)
{
    int m = ((int)st->cfg->scale_mode + (dir >= 0 ? 1 : 3)) & 3;
    st->cfg->scale_mode = (PresentMode)m;
    st->cfg->scale_explicit = true;
    st->cfg->dirty = true;
    present_set_mode(st->cfg->scale_mode);
    if (show_toast) {
        char buf[40];
        snprintf(buf, sizeof buf, "Display: %s", present_mode_name(st->cfg->scale_mode));
        overlay_toast(st, now_ms, 1500, buf);
    }
}

static void cycle_screen(OverlayState *st, int dir)
{
    int n = game_config_screen_preset_count();
    int idx = game_config_screen_preset_find(st->cfg->screen_w, st->cfg->screen_h);
    idx = (idx + (dir >= 0 ? 1 : -1) + n) % n;
    game_config_screen_preset_get(idx, &st->cfg->screen_w, &st->cfg->screen_h, NULL);
    st->cfg->dirty = true;
    st->screen_changed = (st->cfg->screen_w != 0 &&
                          (st->cfg->screen_w != st->active_screen_w ||
                           st->cfg->screen_h != st->active_screen_h));
}

static void cycle_preset(OverlayState *st, int dir)
{
    int p = ((int)st->cfg->preset + (dir >= 0 ? 1 : 3)) & 3;
    st->cfg->preset = (PgKeyPreset)p;
    st->cfg->dirty = true;
    if (st->cfg->preset != PG_PRESET_CUSTOM) {
        st->cfg->has_custom_binds = false;
        input_map_init(st->cfg->preset);
        game_config_capture_input(st->cfg);
    } else {
        st->cfg->has_custom_binds = true;
        game_config_apply_input(st->cfg);
    }
}

static void toggle_hud(OverlayState *st, int64_t now_ms, bool show_toast)
{
    st->cfg->debug_hud = !st->cfg->debug_hud;
    st->cfg->dirty = true;
    present_set_debug_hud(st->cfg->debug_hud);
    if (show_toast)
        overlay_toast(st, now_ms, 1400, st->cfg->debug_hud ? "Debug HUD: ON" : "Debug HUD: OFF");
}

static OverlayAction handle_numpad(OverlayState *st, PgButton btn, bool pressed,
                                   int64_t now_ms, int *out_keycode)
{
    bool rot90 = (present_get_mode() == PRESENT_ROT90);
    PgButton dbtn = input_map_rotate_dpad(btn, rot90);

    if (btn == PG_BTN_A) {
        if (pressed) {
            int kc = g_numpad_codes[st->numpad_row][st->numpad_col];
            st->numpad_held_kc = kc;
            *out_keycode = kc;
            return OVL_ACT_KEY_DOWN;
        } else if (st->numpad_held_kc != 0) {
            *out_keycode = st->numpad_held_kc;
            st->numpad_held_kc = 0;
            return OVL_ACT_KEY_UP;
        }
        return OVL_ACT_NONE;
    }

    if (btn == PG_BTN_L1 || btn == PG_BTN_R1) {
        *out_keycode = (btn == PG_BTN_L1) ? NJ_KEY_SOFT1 : NJ_KEY_SOFT2;
        return pressed ? OVL_ACT_KEY_DOWN : OVL_ACT_KEY_UP;
    }

    if (!pressed)
        return OVL_ACT_NONE;

    switch (dbtn) {
    case PG_BTN_UP:    st->numpad_row = (st->numpad_row + 3) % 4; return OVL_ACT_NONE;
    case PG_BTN_DOWN:  st->numpad_row = (st->numpad_row + 1) % 4; return OVL_ACT_NONE;
    case PG_BTN_LEFT:  st->numpad_col = (st->numpad_col + 2) % 3; return OVL_ACT_NONE;
    case PG_BTN_RIGHT: st->numpad_col = (st->numpad_col + 1) % 3; return OVL_ACT_NONE;
    default: break;
    }

    if (btn == PG_BTN_X) {
        /* Quick tap & close: press key now, auto-release after 110ms. */
        int kc = g_numpad_codes[st->numpad_row][st->numpad_col];
        st->mode = OVL_NONE;
        st->numpad_tap_kc = kc;
        st->numpad_tap_end = now_ms + 110;
        *out_keycode = kc;
        return OVL_ACT_KEY_DOWN;
    }

    if (btn == PG_BTN_B || btn == PG_BTN_START || btn == PG_BTN_Y) {
        st->mode = OVL_NONE;
        if (st->numpad_held_kc != 0) {
            *out_keycode = st->numpad_held_kc;
            st->numpad_held_kc = 0;
            return OVL_ACT_KEY_UP;
        }
        return OVL_ACT_NONE;
    }
    return OVL_ACT_NONE;
}

static OverlayAction handle_pause(OverlayState *st, PgButton btn, bool pressed, int64_t now_ms)
{
    if (!pressed)
        return OVL_ACT_NONE;

    if (btn == PG_BTN_B || btn == PG_BTN_MENU) {
        st->mode = OVL_NONE;
        return OVL_ACT_NONE;
    }
    if (btn == PG_BTN_UP) {
        st->cursor = (st->cursor + PM_COUNT - 1) % PM_COUNT;
        return OVL_ACT_NONE;
    }
    if (btn == PG_BTN_DOWN) {
        st->cursor = (st->cursor + 1) % PM_COUNT;
        return OVL_ACT_NONE;
    }

    int dir = (btn == PG_BTN_LEFT) ? -1 : (btn == PG_BTN_RIGHT || btn == PG_BTN_A) ? 1 : 0;
    if (dir == 0)
        return OVL_ACT_NONE;

    switch (st->cursor) {
    case PM_RESUME:
        if (btn == PG_BTN_A) st->mode = OVL_NONE;
        break;
    case PM_NUMPAD:
        if (btn == PG_BTN_A) st->mode = OVL_NUMPAD;
        break;
    case PM_SCALE:
        cycle_scale(st, dir, now_ms, false);
        break;
    case PM_SCREEN:
        cycle_screen(st, dir);
        break;
    case PM_PRESET:
        cycle_preset(st, dir);
        break;
    case PM_REMAP:
        if (btn == PG_BTN_A) {
            st->remap_cursor = 0;
            st->mode = OVL_REMAP;
        }
        break;
    case PM_VOLUME:
        apply_volume(st, dir * 10, now_ms, false);
        break;
    case PM_HUD:
        toggle_hud(st, now_ms, false);
        break;
    case PM_SAVE:
        if (btn == PG_BTN_A) {
            game_config_capture_input(st->cfg);
            bool ok = game_config_save(st->cfg, st->base_dir);
            if (ok) st->cfg->dirty = false;
            overlay_toast(st, now_ms, 1500, ok ? "Settings saved!" : "Save failed!");
        }
        break;
    case PM_RESTART:
        if (btn == PG_BTN_A) {
            if (st->cfg->dirty) {
                game_config_capture_input(st->cfg);
                game_config_save(st->cfg, st->base_dir);
                st->cfg->dirty = false;
            }
            st->mode = OVL_NONE;
            return OVL_ACT_RESTART;
        }
        break;
    case PM_EXIT:
        if (btn == PG_BTN_A) {
            if (st->cfg->dirty) {
                game_config_capture_input(st->cfg);
                game_config_save(st->cfg, st->base_dir);
                st->cfg->dirty = false;
            }
            st->mode = OVL_NONE;
            return st->has_launcher ? OVL_ACT_LAUNCHER : OVL_ACT_QUIT;
        }
        break;
    }
    return OVL_ACT_NONE;
}

static OverlayAction handle_remap(OverlayState *st, PgButton btn, bool pressed, int64_t now_ms)
{
    if (!pressed)
        return OVL_ACT_NONE;
    int total = REMAP_BTN_COUNT + 2; /* buttons + Reset + Back */

    if (btn == PG_BTN_B || btn == PG_BTN_MENU) {
        st->mode = OVL_PAUSE;
        return OVL_ACT_NONE;
    }
    if (btn == PG_BTN_UP) {
        st->remap_cursor = (st->remap_cursor + total - 1) % total;
        return OVL_ACT_NONE;
    }
    if (btn == PG_BTN_DOWN) {
        st->remap_cursor = (st->remap_cursor + 1) % total;
        return OVL_ACT_NONE;
    }

    int dir = (btn == PG_BTN_LEFT) ? -1 : (btn == PG_BTN_RIGHT || btn == PG_BTN_A) ? 1 : 0;
    if (dir == 0)
        return OVL_ACT_NONE;

    if (st->remap_cursor < REMAP_BTN_COUNT) {
        PgButton target = g_remap_btns[st->remap_cursor];
        int cur = input_map_get(target);
        int nxt = input_map_cycle_keycode(cur, dir);
        input_map_set(target, nxt);
        input_map_set_preset_tag(PG_PRESET_CUSTOM);
        game_config_capture_input(st->cfg);
        st->cfg->dirty = true;
    } else if (st->remap_cursor == REMAP_BTN_COUNT && btn == PG_BTN_A) {
        input_map_init(PG_PRESET_NOKIA);
        game_config_capture_input(st->cfg);
        st->cfg->dirty = true;
        overlay_toast(st, now_ms, 1200, "Reset to Nokia defaults");
    } else if (btn == PG_BTN_A) {
        st->mode = OVL_PAUSE;
    }
    return OVL_ACT_NONE;
}

OverlayAction overlay_handle_button(OverlayState *st, PgButton btn, bool pressed,
                                    int64_t now_ms, bool *out_consumed, int *out_keycode)
{
    *out_consumed = false;
    *out_keycode = 0;

    /* Dedicated MENU/RESET button always toggles Pause Menu. */
    if (btn == PG_BTN_MENU) {
        *out_consumed = true;
        if (pressed) {
            if (st->mode == OVL_PAUSE || st->mode == OVL_REMAP)
                st->mode = OVL_NONE;
            else
                st->mode = OVL_PAUSE;
        }
        return OVL_ACT_NONE;
    }

    /* SELECT tap = Pause Menu; SELECT + key = instant console hotkeys. */
    if (btn == PG_BTN_SELECT) {
        *out_consumed = true;
        if (pressed) {
            st->select_held = true;
            st->select_combo = false;
        } else {
            bool was_combo = st->select_combo;
            st->select_held = false;
            st->select_combo = false;
            if (!was_combo) {
                if (st->mode == OVL_PAUSE || st->mode == OVL_REMAP)
                    st->mode = OVL_NONE;
                else
                    st->mode = OVL_PAUSE;
            }
        }
        return OVL_ACT_NONE;
    }

    if (st->select_held && pressed) {
        st->select_combo = true;
        *out_consumed = true;
        switch (btn) {
        case PG_BTN_START:
            if (st->cfg->dirty) {
                game_config_capture_input(st->cfg);
                game_config_save(st->cfg, st->base_dir);
                st->cfg->dirty = false;
            }
            st->mode = OVL_NONE;
            return st->has_launcher ? OVL_ACT_LAUNCHER : OVL_ACT_QUIT;
        case PG_BTN_R1:
            cycle_scale(st, 1, now_ms, true);
            return OVL_ACT_NONE;
        case PG_BTN_L1:
            toggle_hud(st, now_ms, true);
            return OVL_ACT_NONE;
        case PG_BTN_X:
            st->mode = (st->mode == OVL_NUMPAD) ? OVL_NONE : OVL_NUMPAD;
            return OVL_ACT_NONE;
        case PG_BTN_UP:
            apply_volume(st, 10, now_ms, true);
            return OVL_ACT_NONE;
        case PG_BTN_DOWN:
            apply_volume(st, -10, now_ms, true);
            return OVL_ACT_NONE;
        default:
            return OVL_ACT_NONE;
        }
    }

    if (st->mode == OVL_PAUSE) {
        *out_consumed = true;
        return handle_pause(st, btn, pressed, now_ms);
    }
    if (st->mode == OVL_REMAP) {
        *out_consumed = true;
        return handle_remap(st, btn, pressed, now_ms);
    }
    if (st->mode == OVL_NUMPAD) {
        *out_consumed = true;
        return handle_numpad(st, btn, pressed, now_ms, out_keycode);
    }

    /* Check if physical button is bound to NJ_KEY_NUMPAD (default: START). */
    if (input_map_get(btn) == NJ_KEY_NUMPAD) {
        *out_consumed = true;
        if (pressed)
            st->mode = OVL_NUMPAD;
        return OVL_ACT_NONE;
    }

    return OVL_ACT_NONE;
}

OverlayAction overlay_tick(OverlayState *st, int64_t now_ms, int *out_keycode)
{
    *out_keycode = 0;
    if (st->toast[0] && now_ms >= st->toast_until_ms)
        st->toast[0] = '\0';
    if (st->numpad_tap_kc != 0 && now_ms >= st->numpad_tap_end) {
        *out_keycode = st->numpad_tap_kc;
        st->numpad_tap_kc = 0;
        return OVL_ACT_KEY_UP;
    }
    return OVL_ACT_NONE;
}

/* ------------------------------------------------------------------------ */
/* Drawing                                                                  */

static void draw_numpad(uint16_t *fb, const OverlayState *st)
{
    const int cell_w = 32, cell_h = 24, gap = 3;
    const int pad = 6;
    const int header_h = 15;
    const int footer_h = 13;
    const int w = pad * 2 + cell_w * 3 + gap * 2;
    const int h = header_h + pad + cell_h * 4 + gap * 3 + footer_h + 4;
    const int x0 = UI_W - w - 6;
    const int y0 = UI_H - h - 6;

    ui_darken_rect(fb, x0 + 2, y0 + 2, w, h, true);
    ui_panel(fb, x0, y0, w, h, UI_COL_PANEL, UI_COL_SEL_BDR);
    ui_fill_rect(fb, x0 + 1, y0 + 1, w - 2, header_h, UI_COL_HEADER);
    ui_text_center(fb, x0, y0 + 3, w, 0, 1, UI_COL_ACCENT, "NUMPAD");

    int gy = y0 + header_h + pad;
    for (int r = 0; r < 4; r++) {
        for (int c = 0; c < 3; c++) {
            int kx = x0 + pad + c * (cell_w + gap);
            int ky = gy + r * (cell_h + gap);
            bool sel = (r == st->numpad_row && c == st->numpad_col);
            bool down = sel && (st->numpad_held_kc == g_numpad_codes[r][c]);
            uint16_t bg = down ? UI_COL_KEY_DOWN : sel ? UI_COL_KEY_SEL : UI_COL_KEY_BG;
            uint16_t bdr = sel ? UI_COL_SEL_BDR : UI_COL_BORDER;
            ui_panel(fb, kx, ky, cell_w, cell_h, bg, bdr);
            ui_text_center(fb, kx, ky + 6, cell_w, 1, 1,
                           sel ? UI_COL_ACCENT : UI_COL_TEXT, g_numpad_labels[r][c]);
        }
    }
    ui_text_center(fb, x0, y0 + h - footer_h - 1, w, 0, 0, UI_COL_MUTED, "A:Hold X:Tap B:Close");
}

static void draw_pause_menu(uint16_t *fb, const OverlayState *st)
{
    ui_darken_rect(fb, 0, 0, UI_W, UI_H, false);

    const int mx = 22, my = 12, mw = UI_W - 44, mh = UI_H - 24;
    ui_panel(fb, mx, my, mw, mh, UI_COL_PANEL, UI_COL_SEL_BDR);
    ui_fill_rect(fb, mx + 1, my + 1, mw - 2, 20, UI_COL_HEADER);
    ui_text_ellipsis(fb, mx + 8, my + 5, mw - 76, 1, 1, UI_COL_ACCENT, st->title);

    char res_tag[24];
    snprintf(res_tag, sizeof res_tag, "%dx%d", st->active_screen_w, st->active_screen_h);
    ui_text_right(fb, mx + mw - 8, my + 6, 0, 0, UI_COL_MUTED, res_tag);

    const char *scr_lbl = "Auto";
    int sidx = game_config_screen_preset_find(st->cfg->screen_w, st->cfg->screen_h);
    game_config_screen_preset_get(sidx, NULL, NULL, &scr_lbl);

    char val_screen[32], val_vol[24];
    snprintf(val_screen, sizeof val_screen, "%s%s", scr_lbl, st->screen_changed ? " *" : "");
    if (st->cfg->volume == 0)
        snprintf(val_vol, sizeof val_vol, "Muted");
    else
        snprintf(val_vol, sizeof val_vol, "%d%%", st->cfg->volume);

    const char *labels[PM_COUNT] = {
        "Resume Game",
        "Virtual Numpad (0-9 * #)",
        "Display Scale",
        "Virtual Screen",
        "Control Preset",
        "Remap Buttons...",
        "Audio Volume",
        "Debug HUD",
        st->cfg->dirty ? "Save Game Settings *" : "Save Game Settings",
        "Restart Game",
        st->has_launcher ? "Return to Launcher" : "Exit Emulator"
    };
    const char *values[PM_COUNT] = {
        NULL,
        NULL,
        present_mode_name(st->cfg->scale_mode),
        val_screen,
        input_map_preset_name(st->cfg->preset),
        NULL,
        val_vol,
        st->cfg->debug_hud ? "ON" : "OFF",
        NULL,
        NULL,
        NULL
    };

    const int row_h = 16;
    const int list_y = my + 24;
    for (int i = 0; i < PM_COUNT; i++) {
        int ry = list_y + i * row_h;
        bool sel = (i == st->cursor);
        if (sel) {
            ui_fill_rect(fb, mx + 5, ry, mw - 10, row_h - 1, UI_COL_SEL_BG);
            ui_border(fb, mx + 5, ry, mw - 10, row_h - 1, UI_COL_SEL_BDR);
        }
        uint16_t lcol = sel ? UI_COL_TEXT : (i == PM_SAVE && st->cfg->dirty ? UI_COL_GREEN : UI_COL_MUTED);
        ui_text(fb, mx + 12, ry + 3, 0, sel ? 1 : 0, lcol, labels[i]);
        if (values[i]) {
            char vbuf[40];
            if (sel) snprintf(vbuf, sizeof vbuf, "< %s >", values[i]);
            else     snprintf(vbuf, sizeof vbuf, "%s", values[i]);
            ui_text_right(fb, mx + mw - 12, ry + 3, 0, sel ? 1 : 0,
                          sel ? UI_COL_ACCENT : UI_COL_TEXT, vbuf);
        }
    }

    ui_fill_rect(fb, mx + 1, my + mh - 15, mw - 2, 14, UI_COL_FOOTER);
    ui_text_center(fb, mx, my + mh - 13, mw, 0, 0, UI_COL_MUTED,
                   "A:Select  L/R:Change  B:Resume  SEL+R:Scale");
}

static void draw_remap_menu(uint16_t *fb, const OverlayState *st)
{
    ui_darken_rect(fb, 0, 0, UI_W, UI_H, false);

    const int mx = 26, my = 12, mw = UI_W - 52, mh = UI_H - 24;
    ui_panel(fb, mx, my, mw, mh, UI_COL_PANEL, UI_COL_SEL_BDR);
    ui_fill_rect(fb, mx + 1, my + 1, mw - 2, 20, UI_COL_HEADER);
    ui_text(fb, mx + 8, my + 5, 1, 1, UI_COL_ACCENT, "Remap Buttons");
    ui_text_right(fb, mx + mw - 8, my + 6, 0, 0, UI_COL_MUTED,
                  input_map_preset_name(st->cfg->preset));

    int total = REMAP_BTN_COUNT + 2;
    const int row_h = 16;
    const int list_y = my + 24;
    for (int i = 0; i < total; i++) {
        int ry = list_y + i * row_h;
        bool sel = (i == st->remap_cursor);
        if (sel) {
            ui_fill_rect(fb, mx + 5, ry, mw - 10, row_h - 1, UI_COL_SEL_BG);
            ui_border(fb, mx + 5, ry, mw - 10, row_h - 1, UI_COL_SEL_BDR);
        }
        if (i < REMAP_BTN_COUNT) {
            PgButton b = g_remap_btns[i];
            char lbuf[24];
            snprintf(lbuf, sizeof lbuf, "Button %s", input_map_button_name(b));
            ui_text(fb, mx + 12, ry + 3, 0, sel ? 1 : 0, sel ? UI_COL_TEXT : UI_COL_MUTED, lbuf);
            const char *kname = input_map_keycode_name(input_map_get(b));
            char vbuf[32];
            if (sel) snprintf(vbuf, sizeof vbuf, "< %s >", kname);
            else     snprintf(vbuf, sizeof vbuf, "%s", kname);
            ui_text_right(fb, mx + mw - 12, ry + 3, 0, sel ? 1 : 0,
                          sel ? UI_COL_ACCENT : UI_COL_TEXT, vbuf);
        } else if (i == REMAP_BTN_COUNT) {
            ui_text(fb, mx + 12, ry + 3, 0, sel ? 1 : 0, sel ? UI_COL_ORANGE : UI_COL_MUTED,
                    "Reset to Nokia Defaults");
        } else {
            ui_text(fb, mx + 12, ry + 3, 0, sel ? 1 : 0, sel ? UI_COL_TEXT : UI_COL_MUTED,
                    "Back to Pause Menu");
        }
    }

    ui_fill_rect(fb, mx + 1, my + mh - 15, mw - 2, 14, UI_COL_FOOTER);
    ui_text_center(fb, mx, my + mh - 13, mw, 0, 0, UI_COL_MUTED,
                   "L/R/A:Cycle Keycode  B:Back");
}

void overlay_draw(uint16_t *hw_fb, void *ctx)
{
    const OverlayState *st = (const OverlayState *)ctx;
    if (!st)
        return;
    if (st->mode == OVL_NUMPAD)
        draw_numpad(hw_fb, st);
    else if (st->mode == OVL_PAUSE)
        draw_pause_menu(hw_fb, st);
    else if (st->mode == OVL_REMAP)
        draw_remap_menu(hw_fb, st);

    if (st->toast[0])
        ui_draw_toast(hw_fb, st->toast);
}
