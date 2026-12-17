/*
 * ui_draw.h - shared RGB565 UI primitives for launcher, pause menu, numpad,
 * and toast notifications (320x240 target, zero float, zero heap alloc).
 */
#ifndef NJ_UI_DRAW_H
#define NJ_UI_DRAW_H

#include <stdint.h>
#include <stdbool.h>

#define UI_W 320
#define UI_H 240

/* Clean high-contrast dark console palette (RGB565) for 2.4" IPS screen. */
#define UI_COL_BG        0x0842u /* deep slate #080810 */
#define UI_COL_PANEL     0x10A4u /* dark navy  #101420 */
#define UI_COL_HEADER    0x18E6u /* top bar    #181C30 */
#define UI_COL_FOOTER    0x1083u /* bottom bar #101018 */
#define UI_COL_SEL_BG    0x1B71u /* highlight  #186C88 */
#define UI_COL_SEL_BDR   0x3DFCu /* cyan edge  #38B8E0 */
#define UI_COL_BORDER    0x39E9u /* panel edge #383C48 */
#define UI_COL_TEXT      0xFFFFu /* crisp white */
#define UI_COL_MUTED     0x9CF3u /* soft gray */
#define UI_COL_ACCENT    0xFFE0u /* warm yellow */
#define UI_COL_GREEN     0x47E8u /* bright green */
#define UI_COL_ORANGE    0xFD20u /* favorite star / warn */
#define UI_COL_KEY_BG    0x2126u /* numpad key */
#define UI_COL_KEY_SEL   0x2C54u /* numpad focus */
#define UI_COL_KEY_DOWN  0x0691u /* numpad active press */

void ui_fill_rect(uint16_t *fb, int x, int y, int w, int h, uint16_t color);
void ui_darken_rect(uint16_t *fb, int x, int y, int w, int h, bool strong);
void ui_border(uint16_t *fb, int x, int y, int w, int h, uint16_t color);
void ui_panel(uint16_t *fb, int x, int y, int w, int h, uint16_t bg, uint16_t border);

/* Font sizes: 0 = small (10px), 1 = medium (12px). style: 0 = plain, 1 = bold. */
int  ui_text_width(int size, int style, const char *s);
int  ui_font_h(int size);
void ui_text(uint16_t *fb, int x, int y, int size, int style, uint16_t color, const char *s);
void ui_text_right(uint16_t *fb, int x_right, int y, int size, int style, uint16_t color, const char *s);
void ui_text_center(uint16_t *fb, int x, int y, int w, int size, int style, uint16_t color, const char *s);
void ui_text_ellipsis(uint16_t *fb, int x, int y, int max_w, int size, int style, uint16_t color, const char *s);

/* Blit an RGB565 icon with optional 8-bit alpha mask (NULL = opaque). */
void ui_blit_icon(uint16_t *fb, int dx, int dy, const uint16_t *px, const uint8_t *alpha, int w, int h);

/* Draw a sleek bottom toast banner (zero flicker when called in overlay pass). */
void ui_draw_toast(uint16_t *fb, const char *msg);

#endif /* NJ_UI_DRAW_H */
