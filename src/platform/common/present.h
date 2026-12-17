/*
 * present.h - shared RGB565 frame presenter (320x240 target), 8x8 tiled
 * ROT90 CCW rotation, contrast-preserving integer downscale, flicker-free
 * HUD compositing, and PPM screenshot export.
 */
#ifndef NJ_PRESENT_H
#define NJ_PRESENT_H

#include <stdint.h>
#include <stdbool.h>

#define PRESENT_HW_W 320
#define PRESENT_HW_H 240

typedef enum PresentMode {
    PRESENT_FIT = 0,
    PRESENT_STRETCH = 1,
    PRESENT_CENTER = 2,
    PRESENT_ROT90 = 3
} PresentMode;

typedef struct PresentStats {
    uint32_t fps_x10;
    uint32_t present_us;
    uint32_t heap_used_kb;
    uint32_t heap_total_kb;
    int      threads;
} PresentStats;

typedef void (*PresentOverlayFn)(uint16_t *hw_fb, void *ctx);

void        present_init(int virt_w, int virt_h, PresentMode mode);
void        present_set_mode(PresentMode mode);
PresentMode present_get_mode(void);
const char *present_mode_name(PresentMode mode);
void        present_set_debug_hud(bool enabled);
bool        present_get_debug_hud(void);

/* Register an overlay compositor (pause menu, virtual numpad, toast).
 * Drawn into cached g_hw_fb BEFORE the single memcpy to /dev/fb0 (zero flicker). */
void        present_set_overlay(PresentOverlayFn fn, void *ctx, bool active);

/* Render source RGB565 (w x h) into cached hw_fb[320*240], optionally
 * compositing debug HUD and active overlay, and push once to direct_fb.
 * Returns pointer to the final 320x240 RGB565 frame in RAM (hw_fb). */
const uint16_t *present_frame(const uint16_t *src, int w, int h,
                              uint16_t *direct_fb, const PresentStats *stats);

/* Returns the cached 320x240 RGB565 buffer for screenshots/UI overlays. */
uint16_t *present_hw_buffer(void);

/* Save any RGB565 buffer as binary P6 PPM. */
bool present_write_ppm(const char *path, const uint16_t *rgb565, int w, int h);

/* Parse scale mode string ("fit", "stretch", "center", "rot90"). */
PresentMode present_parse_mode(const char *s, PresentMode fallback);

#endif /* NJ_PRESENT_H */
