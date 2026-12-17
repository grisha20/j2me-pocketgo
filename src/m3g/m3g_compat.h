/*
 * m3g_compat.h - thin compatibility layer bridging our proven fixed-point M3G
 * C++ engine (from jar2pocketgo) to j2me-pocketgo's native RGB565 runtime.
 */
#ifndef NJ_M3G_COMPAT_H
#define NJ_M3G_COMPAT_H

#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum MidpAlphaMode {
    MIDP_ALPHA_OPAQUE       = 0,
    MIDP_ALPHA_BITMASK_1BIT = 1,
    MIDP_ALPHA_8BIT         = 2
} MidpAlphaMode;

typedef struct MidpTexMip {
    uint16_t *rgb565[3];
    uint8_t  *alpha[3];
    int32_t   w[3];
    int32_t   h[3];
    uint8_t   max_level;
    uint8_t   has_colorkey;
} MidpTexMip;

typedef struct MidpImage {
    int32_t     width;
    int32_t     height;
    uint16_t   *rgb565;
    uint8_t    *alpha;
    MidpTexMip *tex_mip;
    uint8_t     alpha_mode;
    uint8_t     is_mutable;
    uint8_t     in_use;
    uint8_t     gc_mark;
} MidpImage;

static inline uint16_t midp_rgb888_to_565(uint8_t r, uint8_t g, uint8_t b) {
    return (uint16_t)(((uint16_t)(r & 0xF8u) << 8) |
                      ((uint16_t)(g & 0xFCu) << 3) |
                      ((uint16_t)(b >> 3)));
}

static inline uint16_t midp_argb_to_565(uint32_t argb) {
    return midp_rgb888_to_565(
        (uint8_t)((argb >> 16) & 0xFFu),
        (uint8_t)((argb >> 8) & 0xFFu),
        (uint8_t)(argb & 0xFFu)
    );
}

static inline uint16_t midp_blend_rgb565_a8(uint16_t fg, uint16_t bg, uint8_t a) {
    uint32_t a5 = ((uint32_t)a + 4u) >> 3;
    if (a5 == 0u) return bg;
    if (a5 >= 32u) return fg;
    uint32_t inv5 = 32u - a5;
    uint32_t f_grb = ((uint32_t)fg | ((uint32_t)fg << 16)) & 0x07E0F81Fu;
    uint32_t b_grb = ((uint32_t)bg | ((uint32_t)bg << 16)) & 0x07E0F81Fu;
    uint32_t res = ((f_grb * a5 + b_grb * inv5) >> 5) & 0x07E0F81Fu;
    return (uint16_t)(res | (res >> 16));
}

static inline void midp_fill_span_565(uint16_t *dst, int32_t count, uint16_t color) {
    if (count <= 0) return;
    if (((uintptr_t)dst & 2u) && count > 0) {
        *dst++ = color;
        count--;
    }
    uint32_t c32 = (uint32_t)color | ((uint32_t)color << 16);
    uint32_t *d32 = (uint32_t *)dst;
    int32_t pairs = count >> 1;
    while (pairs >= 4) {
        d32[0] = c32; d32[1] = c32; d32[2] = c32; d32[3] = c32;
        d32 += 4;
        pairs -= 4;
    }
    while (pairs--) *d32++ = c32;
    if (count & 1) *(uint16_t *)d32 = color;
}

const MidpImage *midp_image_get(int32_t handle);
MidpImage       *midp_image_slot_mut(int32_t handle);
uint32_t         midp_plat_ticks_ms(void);
bool             midp_profile_enabled(void);
void             midp_profile_add_3d(uint32_t ms, uint32_t calls, uint32_t tris);
void             midp_3d_shutdown(void);

#ifdef __cplusplus
}
#endif

#endif /* NJ_M3G_COMPAT_H */
