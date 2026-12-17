/*
 * gfx.h - software rasterizer behind javax.microedition.lcdui.Graphics.
 *
 * Pixels are native 16-bit RGB565 (R:5 [15:11], G:6 [10:5], B:5 [4:0]) so
 * framebuffers blit directly to PocketGo v1 /dev/fb0 and match our native
 * M3G renderer without pixel format conversion. Source images may carry a
 * separate 8-bit alpha plane; drawing targets (screen and mutable images)
 * are always opaque.
 */
#ifndef NJ_GFX_H
#define NJ_GFX_H

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

typedef struct Surface {
    uint16_t      *px;
    const uint8_t *alpha;    /* NULL when fully opaque */
    int            w, h;
} Surface;

/* Clip rectangle in absolute surface coordinates, x2/y2 exclusive. */
typedef struct Clip {
    int x1, y1, x2, y2;
} Clip;

static inline uint16_t gfx_pack(uint32_t rgb)
{
    return (uint16_t)(((rgb >> 8) & 0xF800u) |
                      ((rgb >> 5) & 0x07E0u) |
                      ((rgb >> 3) & 0x001Fu));
}

static inline uint32_t gfx_unpack(uint16_t p)
{
    uint32_t r = (p >> 11) & 31u;
    uint32_t g = (p >> 5) & 63u;
    uint32_t b = p & 31u;
    r = (r << 3) | (r >> 2);
    g = (g << 2) | (g >> 4);
    b = (b << 3) | (b >> 2);
    return (r << 16) | (g << 8) | b;
}

static inline uint16_t gfx_blend(uint16_t dst, uint16_t src, unsigned a)
{
    if (a >= 255u) return src;
    if (a == 0u) return dst;
    /* Spread RGB565 into 0x07E0F81F (G in high half, R and B in low half):
     * 5-bit weight (0..32) gives 1 multiply per pixel with zero divisions. */
    unsigned w = (a + 4u) >> 3;
    if (w == 0u) return dst;
    if (w >= 32u) return src;
    uint32_t s = ((uint32_t)src | ((uint32_t)src << 16)) & 0x07E0F81Fu;
    uint32_t d = ((uint32_t)dst | ((uint32_t)dst << 16)) & 0x07E0F81Fu;
    uint32_t out = ((s * w + d * (32u - w)) >> 5) & 0x07E0F81Fu;
    return (uint16_t)(out | (out >> 16));
}

/* Sprite / drawRegion transforms (javax.microedition.lcdui.game.Sprite). */
enum {
    TRANS_NONE = 0, TRANS_MIRROR_ROT180 = 1, TRANS_MIRROR = 2, TRANS_ROT180 = 3,
    TRANS_MIRROR_ROT270 = 4, TRANS_ROT90 = 5, TRANS_ROT270 = 6, TRANS_MIRROR_ROT90 = 7
};

void gfx_fill_rect(Surface *s, const Clip *c, int x, int y, int w, int h, uint16_t color);
void gfx_line(Surface *s, const Clip *c, int x1, int y1, int x2, int y2, uint16_t color, bool dotted);
void gfx_rect(Surface *s, const Clip *c, int x, int y, int w, int h, uint16_t color, bool dotted);
void gfx_fill_triangle(Surface *s, const Clip *c, int x1, int y1, int x2, int y2,
                       int x3, int y3, uint16_t color);
void gfx_arc(Surface *s, const Clip *c, int x, int y, int w, int h, int start, int arc,
             uint16_t color, bool fill);
void gfx_round_rect(Surface *s, const Clip *c, int x, int y, int w, int h, int aw, int ah,
                    uint16_t color, bool fill);

/* Copies a region of src to dst at (dx, dy) applying transform and src
 * alpha. src may be dst (copyArea), in which case overlap is handled. */
void gfx_blit(Surface *dst, const Clip *c, const Surface *src, int sx, int sy, int w, int h,
              int transform, int dx, int dy);

/* Draws ARGB pixels (MIDP drawRGB). */
void gfx_draw_rgb(Surface *dst, const Clip *c, const int32_t *rgb, int offset, int scan,
                  int x, int y, int w, int h, bool alpha);

/* Text (font.c). size: 0 small, 1 medium, 2 large; style bits as in
 * javax.microedition.lcdui.Font. */
int  font_height(int size);
int  font_baseline(int size);
int  font_char_width(int size, int style, int ch);
int  font_chars_width(int size, int style, const uint16_t *s, int n);
void font_draw(Surface *s, const Clip *c, int size, int style, const uint16_t *text, int n,
               int x, int y, uint16_t color);

#endif
