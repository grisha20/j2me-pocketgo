/*
 * present.c - PocketGo v1 / Host RGB565 presenter (320x240).
 *
 * Adapted from our hardware-verified jar2pocketgo midp_present.c:
 *  - Cache-friendly 8x8 tiled 90-deg CCW rotation with __builtin_prefetch
 *  - Zero-division LUT scaling + contrast-preserving 2x2 downscale
 *  - Flicker-free HUD compositing into cached RAM before a single linear
 *    memcpy to /dev/fb0 (no second pass over uncached DMA framebuffer).
 */
#include "present.h"
#include "../../midp/gfx.h"

#include <stdio.h>
#include <string.h>

static uint16_t    g_hw_fb[PRESENT_HW_W * PRESENT_HW_H];
static int         g_virt_w = 240;
static int         g_virt_h = 320;
static PresentMode g_mode = PRESENT_FIT;
static bool        g_debug_hud = false;

static uint16_t g_lut_x[PRESENT_HW_W];
static uint16_t g_lut_x1[PRESENT_HW_W];
static uint16_t g_lut_y[PRESENT_HW_H];
static uint16_t g_lut_y1[PRESENT_HW_H];
static int      g_dst_x0, g_dst_y0, g_dst_w = PRESENT_HW_W, g_dst_h = PRESENT_HW_H;
static bool     g_lut_dirty = true;
static int      g_border_clear_frames = 2;
static bool     g_prev_hud = false;
static PresentOverlayFn g_overlay_fn = NULL;
static void            *g_overlay_ctx = NULL;
static bool             g_overlay_active = false;
static bool             g_prev_overlay = false;

static inline uint32_t pack_pair16(uint16_t a, uint16_t b)
{
    return (uint32_t)a | ((uint32_t)b << 16);
}

static inline void store_tile8x8(uint16_t *dst_fb, int by, int bx, const uint16_t tile[8][8])
{
    uint32_t *drow = (uint32_t *)(dst_fb + (size_t)by * PRESENT_HW_W + (size_t)bx);
    for (int c = 0; c < 8; c++) {
        const uint16_t *tr = tile[c];
        drow[0] = pack_pair16(tr[0], tr[1]);
        drow[1] = pack_pair16(tr[2], tr[3]);
        drow[2] = pack_pair16(tr[4], tr[5]);
        drow[3] = pack_pair16(tr[6], tr[7]);
        drow += (PRESENT_HW_W >> 1);
    }
}

/* 8x8 tiled 90-deg CCW rotation for 240x320 -> 320x240:
 * game bottom at D-Pad (x=0), top at ABXY (x=319). */
static void blit_rot90_240x320_tiled(uint16_t *dst_fb, const uint16_t *src)
{
    uint16_t tile[8][8];
    for (int by = 0; by < 240; by += 8) {
        for (int bx = 0; bx < 320; bx += 8) {
            const uint16_t *sp = src + (size_t)(312 - bx) * 240u + (size_t)by;
            for (int r = 0; r < 8; r++) {
#if defined(__GNUC__) || defined(__clang__)
                __builtin_prefetch(sp + 480, 0, 0);
#endif
                for (int c = 0; c < 8; c++)
                    tile[c][7 - r] = sp[c];
                sp += 240;
            }
            store_tile8x8(dst_fb, by, bx, tile);
        }
    }
}

static inline uint16_t avg_rgb565(uint16_t a, uint16_t b)
{
    return (uint16_t)((a & b) + (((a ^ b) & 0xF7DEu) >> 1));
}

static inline uint32_t luma_rgb565(uint16_t p)
{
    return (((uint32_t)p >> 10) & 0x3Eu) +
           (((uint32_t)p >> 5) & 0x3Fu) +
           (((uint32_t)p & 0x1Fu) << 1);
}

static inline uint16_t downscale_pair_565(uint16_t a, uint16_t b)
{
    if (a == b) return a;
    uint16_t mid = avg_rgb565(a, b);
    uint16_t hi = (luma_rgb565(a) >= luma_rgb565(b)) ? a : b;
    return avg_rgb565(mid, hi);
}

static void rebuild_luts(void)
{
    g_lut_dirty = false;
    g_border_clear_frames = 2;
    int src_w = (g_mode == PRESENT_ROT90) ? g_virt_h : g_virt_w;
    int src_h = (g_mode == PRESENT_ROT90) ? g_virt_w : g_virt_h;
    if (src_w <= 0) src_w = 1;
    if (src_h <= 0) src_h = 1;

    if (g_mode == PRESENT_CENTER) {
        g_dst_w = (src_w < PRESENT_HW_W) ? src_w : PRESENT_HW_W;
        g_dst_h = (src_h < PRESENT_HW_H) ? src_h : PRESENT_HW_H;
        g_dst_x0 = (PRESENT_HW_W - g_dst_w) >> 1;
        g_dst_y0 = (PRESENT_HW_H - g_dst_h) >> 1;
        int sx_off = (src_w > PRESENT_HW_W) ? ((src_w - PRESENT_HW_W) >> 1) : 0;
        int sy_off = (src_h > PRESENT_HW_H) ? ((src_h - PRESENT_HW_H) >> 1) : 0;
        for (int x = 0; x < g_dst_w; x++)
            g_lut_x[x] = g_lut_x1[x] = (uint16_t)(sx_off + x);
        for (int y = 0; y < g_dst_h; y++)
            g_lut_y[y] = g_lut_y1[y] = (uint16_t)(sy_off + y);
        return;
    }

    if (g_mode == PRESENT_FIT || g_mode == PRESENT_ROT90) {
        if (src_w * PRESENT_HW_H <= PRESENT_HW_W * src_h) {
            g_dst_h = PRESENT_HW_H;
            g_dst_w = (src_w * PRESENT_HW_H) / src_h;
        } else {
            g_dst_w = PRESENT_HW_W;
            g_dst_h = (src_h * PRESENT_HW_W) / src_w;
        }
        if (g_dst_w < 1) g_dst_w = 1;
        if (g_dst_h < 1) g_dst_h = 1;
        g_dst_x0 = (PRESENT_HW_W - g_dst_w) >> 1;
        g_dst_y0 = (PRESENT_HW_H - g_dst_h) >> 1;
    } else {
        g_dst_x0 = 0;
        g_dst_y0 = 0;
        g_dst_w = PRESENT_HW_W;
        g_dst_h = PRESENT_HW_H;
    }

    for (int x = 0; x < g_dst_w; x++) {
        int s0 = (x * src_w) / g_dst_w;
        int s1 = (((x + 1) * src_w) / g_dst_w) - 1;
        if (s1 < s0) s1 = s0;
        if (s1 >= src_w) s1 = src_w - 1;
        g_lut_x[x] = (uint16_t)s0;
        g_lut_x1[x] = (uint16_t)s1;
    }
    for (int y = 0; y < g_dst_h; y++) {
        int s0 = (y * src_h) / g_dst_h;
        int s1 = (((y + 1) * src_h) / g_dst_h) - 1;
        if (s1 < s0) s1 = s0;
        if (s1 >= src_h) s1 = src_h - 1;
        g_lut_y[y] = (uint16_t)s0;
        g_lut_y1[y] = (uint16_t)s1;
    }
}

void present_init(int virt_w, int virt_h, PresentMode mode)
{
    g_virt_w = virt_w > 0 ? virt_w : 240;
    g_virt_h = virt_h > 0 ? virt_h : 320;
    g_mode = mode;
    g_lut_dirty = true;
    g_border_clear_frames = 2;
    g_prev_hud = false;
    memset(g_hw_fb, 0, sizeof g_hw_fb);
}

void present_set_mode(PresentMode mode)
{
    if (g_mode != mode) {
        g_mode = mode;
        g_lut_dirty = true;
    }
}

PresentMode present_get_mode(void) { return g_mode; }
const char *present_mode_name(PresentMode mode)
{
    switch (mode) {
    case PRESENT_FIT:     return "FIT";
    case PRESENT_STRETCH: return "FULL";
    case PRESENT_CENTER:  return "1:1";
    case PRESENT_ROT90:   return "ROT90 CCW";
    default:              return "FIT";
    }
}
void        present_set_debug_hud(bool enabled) { g_debug_hud = enabled; }
bool        present_get_debug_hud(void) { return g_debug_hud; }
void        present_set_overlay(PresentOverlayFn fn, void *ctx, bool active)
{
    if (g_overlay_active && !active)
        g_border_clear_frames = 2;
    g_overlay_fn = fn;
    g_overlay_ctx = ctx;
    g_overlay_active = active && fn != NULL;
}
uint16_t   *present_hw_buffer(void) { return g_hw_fb; }

static void draw_debug_hud(uint16_t *fb, const PresentStats *st)
{
    if (!g_debug_hud || !st)
        return;
    char     line[96];
    uint16_t u16[96];
    int n = snprintf(line, sizeof line, "FPS:%u.%u P:%u.%ums H:%u/%uK T:%d",
                     st->fps_x10 / 10u, st->fps_x10 % 10u,
                     st->present_us / 1000u, (st->present_us % 1000u) / 100u,
                     st->heap_used_kb, st->heap_total_kb, st->threads);
    if (n < 0) return;
    if (n > 95) n = 95;
    for (int i = 0; i < n; i++)
        u16[i] = (uint8_t)line[i];

    int bar_h = font_height(0) + 2;
    if (bar_h > 14) bar_h = 14;
    for (int y = 0; y < bar_h; y++) {
        uint16_t *row = fb + (size_t)y * PRESENT_HW_W;
        for (int x = 0; x < PRESENT_HW_W; x++)
            row[x] = (uint16_t)((row[x] & 0xF7DEu) >> 1);
    }
    Surface s = {fb, NULL, PRESENT_HW_W, PRESENT_HW_H};
    Clip    c = {0, 0, PRESENT_HW_W, bar_h};
    font_draw(&s, &c, 0, 0, u16, n, 4, 1, 0xFFE0u);
}

const uint16_t *present_frame(const uint16_t *src, int w, int h,
                              uint16_t *direct_fb, const PresentStats *stats)
{
    if (!src || w <= 0 || h <= 0)
        return g_hw_fb;
    if (w != g_virt_w || h != g_virt_h) {
        g_virt_w = w;
        g_virt_h = h;
        g_lut_dirty = true;
    }
    if (g_lut_dirty)
        rebuild_luts();

    bool is_rot90_fast = (g_mode == PRESENT_ROT90 &&
                          g_virt_w == 240 && g_virt_h == 320 &&
                          g_dst_x0 == 0 && g_dst_y0 == 0 &&
                          g_dst_w == PRESENT_HW_W && g_dst_h == PRESENT_HW_H);
    bool is_1to1 = (g_mode != PRESENT_ROT90 &&
                    g_dst_x0 == 0 && g_dst_y0 == 0 &&
                    g_dst_w == PRESENT_HW_W && g_dst_h == PRESENT_HW_H &&
                    g_virt_w == PRESENT_HW_W && g_virt_h == PRESENT_HW_H);

    bool has_borders = (g_dst_x0 > 0 || g_dst_y0 > 0 ||
                        g_dst_w < PRESENT_HW_W || g_dst_h < PRESENT_HW_H);
    bool overlay_now = g_overlay_active && g_overlay_fn != NULL;
    if ((g_prev_hud && !g_debug_hud) || (g_prev_overlay && !overlay_now))
        g_border_clear_frames = 2;
    g_prev_hud = g_debug_hud;
    g_prev_overlay = overlay_now;

    /* Fast 1:1 path directly to /dev/fb0 when no overlay is active. */
    if (is_1to1 && direct_fb != NULL && !overlay_now) {
        if (g_debug_hud && stats) {
            int    bar_h = font_height(0) + 2;
            if (bar_h > 14) bar_h = 14;
            size_t hud_px = (size_t)PRESENT_HW_W * (size_t)bar_h;
            size_t rest_px = (size_t)PRESENT_HW_W * (size_t)(PRESENT_HW_H - bar_h);
            memcpy(g_hw_fb, src, hud_px * sizeof(uint16_t));
            draw_debug_hud(g_hw_fb, stats);
            memcpy(direct_fb, g_hw_fb, hud_px * sizeof(uint16_t));
            memcpy(direct_fb + hud_px, src + hud_px, rest_px * sizeof(uint16_t));
            return src;
        }
        memcpy(direct_fb, src, (size_t)PRESENT_HW_W * PRESENT_HW_H * sizeof(uint16_t));
        return src;
    }

    if (has_borders && (g_border_clear_frames > 0 || overlay_now)) {
        memset(g_hw_fb, 0, sizeof g_hw_fb);
        if (g_border_clear_frames > 0)
            g_border_clear_frames--;
    } else if (has_borders && g_debug_hud && g_dst_x0 > 0) {
        int bar_h = font_height(0) + 2;
        if (bar_h > 14) bar_h = 14;
        int right_x = g_dst_x0 + g_dst_w;
        for (int y = 0; y < bar_h; y++) {
            uint16_t *row = g_hw_fb + (size_t)y * PRESENT_HW_W;
            memset(row, 0, (size_t)g_dst_x0 * sizeof(uint16_t));
            if (right_x < PRESENT_HW_W)
                memset(row + right_x, 0, (size_t)(PRESENT_HW_W - right_x) * sizeof(uint16_t));
        }
    }

    if (g_mode == PRESENT_ROT90) {
        if (is_rot90_fast) {
            blit_rot90_240x320_tiled(g_hw_fb, src);
        } else {
            for (int y = 0; y < g_dst_h; y++) {
                int       vx = (int)g_lut_y[y];
                uint16_t *dst_row = g_hw_fb + (size_t)(g_dst_y0 + y) * PRESENT_HW_W + (size_t)g_dst_x0;
                for (int x = 0; x < g_dst_w; x++) {
                    int vy = g_virt_h - 1 - (int)g_lut_x[x];
                    dst_row[x] = src[(size_t)vy * (size_t)g_virt_w + (size_t)vx];
                }
            }
        }
    } else if (is_1to1) {
        memcpy(g_hw_fb, src, sizeof g_hw_fb);
    } else if (g_mode != PRESENT_CENTER && (g_dst_w < g_virt_w || g_dst_h < g_virt_h)) {
        for (int y = 0; y < g_dst_h; y++) {
            uint16_t        sy0 = g_lut_y[y], sy1 = g_lut_y1[y];
            const uint16_t *row0 = src + (size_t)sy0 * (size_t)g_virt_w;
            uint16_t       *dst_row = g_hw_fb + (size_t)(g_dst_y0 + y) * PRESENT_HW_W + (size_t)g_dst_x0;
            if (sy0 == sy1) {
                for (int x = 0; x < g_dst_w; x++) {
                    uint16_t sx0 = g_lut_x[x], sx1 = g_lut_x1[x];
                    uint16_t p0 = row0[sx0];
                    dst_row[x] = (sx0 == sx1) ? p0 : downscale_pair_565(p0, row0[sx1]);
                }
            } else {
                const uint16_t *row1 = src + (size_t)sy1 * (size_t)g_virt_w;
                for (int x = 0; x < g_dst_w; x++) {
                    uint16_t sx0 = g_lut_x[x], sx1 = g_lut_x1[x];
                    if (sx0 == sx1) {
                        dst_row[x] = downscale_pair_565(row0[sx0], row1[sx0]);
                    } else {
                        uint16_t top = downscale_pair_565(row0[sx0], row0[sx1]);
                        uint16_t bot = downscale_pair_565(row1[sx0], row1[sx1]);
                        dst_row[x] = downscale_pair_565(top, bot);
                    }
                }
            }
        }
    } else {
        for (int y = 0; y < g_dst_h; y++) {
            const uint16_t *src_row = src + (size_t)g_lut_y[y] * (size_t)g_virt_w;
            uint16_t       *dst_row = g_hw_fb + (size_t)(g_dst_y0 + y) * PRESENT_HW_W + (size_t)g_dst_x0;
            for (int x = 0; x < g_dst_w; x++)
                dst_row[x] = src_row[g_lut_x[x]];
        }
    }

    draw_debug_hud(g_hw_fb, stats);
    if (overlay_now)
        g_overlay_fn(g_hw_fb, g_overlay_ctx);

    if (direct_fb != NULL)
        memcpy(direct_fb, g_hw_fb, sizeof g_hw_fb);

    return g_hw_fb;
}

bool present_write_ppm(const char *path, const uint16_t *rgb565, int w, int h)
{
    if (!path || !rgb565 || w <= 0 || h <= 0)
        return false;
    FILE *f = fopen(path, "wb");
    if (!f)
        return false;
    fprintf(f, "P6\n%d %d\n255\n", w, h);
    uint8_t row[PRESENT_HW_W * 3];
    for (int y = 0; y < h; y++) {
        int x = 0;
        while (x < w) {
            int chunk = w - x;
            if (chunk > PRESENT_HW_W) chunk = PRESENT_HW_W;
            for (int i = 0; i < chunk; i++) {
                uint16_t c = rgb565[(size_t)y * (size_t)w + (size_t)(x + i)];
                uint8_t  r = (uint8_t)((c >> 11) & 31u);
                uint8_t  g = (uint8_t)((c >> 5) & 63u);
                uint8_t  b = (uint8_t)(c & 31u);
                row[i * 3 + 0] = (uint8_t)((r << 3) | (r >> 2));
                row[i * 3 + 1] = (uint8_t)((g << 2) | (g >> 4));
                row[i * 3 + 2] = (uint8_t)((b << 3) | (b >> 2));
            }
            fwrite(row, 1, (size_t)chunk * 3u, f);
            x += chunk;
        }
    }
    fclose(f);
    return true;
}

PresentMode present_parse_mode(const char *s, PresentMode fallback)
{
    if (!s || !s[0]) return fallback;
    if (strcmp(s, "fit") == 0) return PRESENT_FIT;
    if (strcmp(s, "stretch") == 0 || strcmp(s, "full") == 0) return PRESENT_STRETCH;
    if (strcmp(s, "center") == 0 || strcmp(s, "1:1") == 0) return PRESENT_CENTER;
    if (strcmp(s, "rot90") == 0 || strcmp(s, "rotate90") == 0) return PRESENT_ROT90;
    return fallback;
}
