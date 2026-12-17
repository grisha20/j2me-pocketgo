/*
 * ui_draw.c - shared RGB565 UI primitives built on top of midp/gfx.h & font.c.
 */
#include "ui_draw.h"
#include "../midp/gfx.h"

#include <string.h>

static void clip_rect(int *x, int *y, int *w, int *h)
{
    int x1 = *x < 0 ? 0 : *x;
    int y1 = *y < 0 ? 0 : *y;
    int x2 = *x + *w > UI_W ? UI_W : *x + *w;
    int y2 = *y + *h > UI_H ? UI_H : *y + *h;
    *x = x1;
    *y = y1;
    *w = x2 > x1 ? x2 - x1 : 0;
    *h = y2 > y1 ? y2 - y1 : 0;
}

void ui_fill_rect(uint16_t *fb, int x, int y, int w, int h, uint16_t color)
{
    Surface s = {fb, NULL, UI_W, UI_H};
    Clip    c = {0, 0, UI_W, UI_H};
    gfx_fill_rect(&s, &c, x, y, w, h, color);
}

void ui_darken_rect(uint16_t *fb, int x, int y, int w, int h, bool strong)
{
    clip_rect(&x, &y, &w, &h);
    if (w <= 0 || h <= 0)
        return;
    for (int py = y; py < y + h; py++) {
        uint16_t *row = fb + (size_t)py * UI_W + x;
        if (strong) {
            /* 25% brightness (shift right by 2 per RGB565 channel, 3 ops). */
            for (int px = 0; px < w; px++)
                row[px] = (uint16_t)((row[px] & 0xE79Cu) >> 2);
        } else {
            /* 50% brightness. */
            for (int px = 0; px < w; px++)
                row[px] = (uint16_t)((row[px] & 0xF7DEu) >> 1);
        }
    }
}

void ui_border(uint16_t *fb, int x, int y, int w, int h, uint16_t color)
{
    if (w <= 0 || h <= 0)
        return;
    ui_fill_rect(fb, x, y, w, 1, color);
    ui_fill_rect(fb, x, y + h - 1, w, 1, color);
    ui_fill_rect(fb, x, y, 1, h, color);
    ui_fill_rect(fb, x + w - 1, y, 1, h, color);
}

void ui_panel(uint16_t *fb, int x, int y, int w, int h, uint16_t bg, uint16_t border)
{
    ui_fill_rect(fb, x, y, w, h, bg);
    ui_border(fb, x, y, w, h, border);
}

static int utf8_to_u16(const char *s, uint16_t *out, int max_out)
{
    int n = 0;
    if (!s)
        return 0;
    const uint8_t *p = (const uint8_t *)s;
    while (*p && n < max_out) {
        uint8_t c = *p++;
        if (c < 0x80) {
            out[n++] = c;
        } else if ((c & 0xE0) == 0xC0 && p[0]) {
            uint16_t cp = (uint16_t)(((c & 0x1F) << 6) | (*p++ & 0x3F));
            out[n++] = cp <= 255 ? cp : '?';
        } else if ((c & 0xF0) == 0xE0 && p[0] && p[1]) {
            p += 2;
            out[n++] = '?';
        } else {
            out[n++] = '?';
        }
    }
    return n;
}

int ui_font_h(int size)
{
    return font_height(size);
}

int ui_text_width(int size, int style, const char *s)
{
    uint16_t buf[128];
    int n = utf8_to_u16(s, buf, 128);
    return font_chars_width(size, style, buf, n);
}

void ui_text(uint16_t *fb, int x, int y, int size, int style, uint16_t color, const char *s)
{
    uint16_t buf[128];
    int n = utf8_to_u16(s, buf, 128);
    if (n <= 0)
        return;
    Surface surf = {fb, NULL, UI_W, UI_H};
    Clip    clip = {0, 0, UI_W, UI_H};
    font_draw(&surf, &clip, size, style, buf, n, x, y, color);
}

void ui_text_right(uint16_t *fb, int x_right, int y, int size, int style, uint16_t color, const char *s)
{
    int w = ui_text_width(size, style, s);
    ui_text(fb, x_right - w, y, size, style, color, s);
}

void ui_text_center(uint16_t *fb, int x, int y, int w, int size, int style, uint16_t color, const char *s)
{
    int tw = ui_text_width(size, style, s);
    ui_text(fb, x + (w - tw) / 2, y, size, style, color, s);
}

void ui_text_ellipsis(uint16_t *fb, int x, int y, int max_w, int size, int style, uint16_t color, const char *s)
{
    uint16_t buf[128];
    int n = utf8_to_u16(s, buf, 128);
    if (n <= 0 || max_w <= 0)
        return;
    if (font_chars_width(size, style, buf, n) > max_w) {
        uint16_t dots[3] = {'.', '.', '.'};
        int dw = font_chars_width(size, style, dots, 3);
        int w = 0, fit = 0;
        for (int i = 0; i < n; i++) {
            int cw = font_char_width(size, style, buf[i]);
            if (w + cw + dw > max_w)
                break;
            w += cw;
            fit++;
        }
        if (fit > 124) fit = 124;
        buf[fit++] = '.';
        buf[fit++] = '.';
        buf[fit++] = '.';
        n = fit;
    }
    Surface surf = {fb, NULL, UI_W, UI_H};
    Clip    clip = {x < 0 ? 0 : x, 0, x + max_w > UI_W ? UI_W : x + max_w, UI_H};
    font_draw(&surf, &clip, size, style, buf, n, x, y, color);
}

void ui_blit_icon(uint16_t *fb, int dx, int dy, const uint16_t *px, const uint8_t *alpha, int w, int h)
{
    if (!px || w <= 0 || h <= 0)
        return;
    for (int y = 0; y < h; y++) {
        int py = dy + y;
        if (py < 0 || py >= UI_H)
            continue;
        uint16_t *dst = fb + (size_t)py * UI_W;
        const uint16_t *sp = px + (size_t)y * (size_t)w;
        const uint8_t  *ap = alpha ? alpha + (size_t)y * (size_t)w : NULL;
        for (int x = 0; x < w; x++) {
            int pxx = dx + x;
            if (pxx < 0 || pxx >= UI_W)
                continue;
            if (!ap) {
                dst[pxx] = sp[x];
            } else {
                uint8_t a = ap[x];
                if (a == 255)
                    dst[pxx] = sp[x];
                else if (a)
                    dst[pxx] = gfx_blend(dst[pxx], sp[x], a);
            }
        }
    }
}

void ui_draw_toast(uint16_t *fb, const char *msg)
{
    if (!msg || !msg[0])
        return;
    int tw = ui_text_width(0, 1, msg);
    int bw = tw + 18;
    if (bw > UI_W - 16) bw = UI_W - 16;
    int bh = ui_font_h(0) + 8;
    int bx = (UI_W - bw) / 2;
    int by = UI_H - bh - 8;
    ui_darken_rect(fb, bx + 2, by + 2, bw, bh, true);
    ui_panel(fb, bx, by, bw, bh, UI_COL_PANEL, UI_COL_SEL_BDR);
    ui_text_ellipsis(fb, bx + 9, by + 4, bw - 18, 0, 1, UI_COL_ACCENT, msg);
}
