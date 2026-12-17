/*
 * pal_miyoo.c - PocketGo v1 (Allwinner F1C100s / MiyooCFW uClibc) PAL.
 *
 *  - miyoo_reset_vt() before SDL_Init()
 *  - SDL 1.2 (320x240 16bpp SWSURFACE) for VT, input and audio
 *  - Direct mmap(/dev/fb0) push (disabled via J2ME_NO_DIRECT_FB=1 fallback)
 *  - Zero FBIOPAN_DISPLAY ioctl (st7789sfb returns EINVAL)
 *  - Flicker-free Pause Menu, Button Remapper, Virtual Numpad & Toasts
 *    composited in cached g_hw_fb before one linear memcpy to /dev/fb0
 *  - Frozen pal_time_ms() and silenced mixer during Pause Menu
 */
#define _POSIX_C_SOURCE 200809L

#include "miyoo.h"
#include "../../audio/mixer.h"
#include "../../midp/midp.h"
#include "../../vm/vm.h"

#include <SDL/SDL.h>
#include <fcntl.h>
#include <linux/fb.h>
#include <linux/kd.h>
#include <linux/vt.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

/* PocketGo v1 SDL 1.2 keymap */
#define MIYOO_KEY_A      SDLK_LALT
#define MIYOO_KEY_B      SDLK_LCTRL
#define MIYOO_KEY_X      SDLK_LSHIFT
#define MIYOO_KEY_Y      SDLK_SPACE
#define MIYOO_KEY_L1     SDLK_TAB
#define MIYOO_KEY_R1     SDLK_BACKSPACE
#define MIYOO_KEY_L2     SDLK_PAGEUP
#define MIYOO_KEY_R2     SDLK_PAGEDOWN
#define MIYOO_KEY_START  SDLK_RETURN
#define MIYOO_KEY_SELECT SDLK_ESCAPE
#define MIYOO_KEY_RESET  SDLK_RCTRL
#define MIYOO_KEY_UP     SDLK_UP
#define MIYOO_KEY_DOWN   SDLK_DOWN
#define MIYOO_KEY_LEFT   SDLK_LEFT
#define MIYOO_KEY_RIGHT  SDLK_RIGHT

#define MIYOO_AUDIO_RATE    22050u
#define MIYOO_AUDIO_SAMPLES 512

MiyooConfig g_miyoo;

static SDL_Surface *g_screen;
static int          g_fb_fd = -1;
static uint8_t     *g_fb_map;
static size_t       g_fb_len;
static uint16_t    *g_fb_pixels;
static bool         g_audio_open;

/* Time base (pauses cleanly while Pause Menu / Remap is open). */
static int64_t      g_t0 = -1;
static int64_t      g_pause_accum_ms;
static PresentStats g_stats;
static uint32_t     g_stat_frames;
static uint32_t     g_stat_present_us_sum;
static int64_t      g_stat_window_ms;
static bool         g_has_frame;

/* Last presented virtual frame (re-rendered live behind Pause Menu on scale change). */
static const uint16_t *g_last_src;
static int             g_last_w;
static int             g_last_h;

/* Pending synthetic events (e.g. key-up flush when entering pause). */
static NjEvent g_pending[24];
static int     g_pending_r, g_pending_w;

/* Smooth hold-repeat for launcher / menus. */
static PgButton g_rep_btn = PG_BTN_COUNT;
static int64_t  g_rep_next_ms;

static void enqueue_event(int type, int a, int b)
{
    int next = (g_pending_w + 1) % 24;
    if (next == g_pending_r)
        return;
    g_pending[g_pending_w].type = type;
    g_pending[g_pending_w].a = a;
    g_pending[g_pending_w].b = b;
    g_pending_w = next;
}

static bool dequeue_event(NjEvent *ev)
{
    if (g_pending_r == g_pending_w)
        return false;
    *ev = g_pending[g_pending_r];
    g_pending_r = (g_pending_r + 1) % 24;
    return true;
}

static int64_t now_us(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (int64_t)ts.tv_sec * 1000000LL + ts.tv_nsec / 1000LL;
}

int64_t miyoo_real_time_ms(void)
{
    return (int64_t)SDL_GetTicks();
}

void miyoo_delay_ms(uint32_t ms)
{
    SDL_Delay(ms);
}

static void miyoo_reset_vt(void)
{
    int tty = open("/dev/tty0", O_RDWR);
    if (tty < 0) tty = open("/dev/tty", O_RDWR);
    if (tty >= 0) {
        (void)ioctl(tty, VT_UNLOCKSWITCH, 1);
        (void)ioctl(tty, KDSETMODE, KD_TEXT);
        (void)ioctl(tty, KDSKBMODE, K_XLATE);
        close(tty);
    }
}

static void fb_direct_shutdown(void)
{
    if (g_fb_map) {
        munmap(g_fb_map, g_fb_len);
        g_fb_map = NULL;
        g_fb_len = 0;
        g_fb_pixels = NULL;
    }
    if (g_fb_fd >= 0) {
        close(g_fb_fd);
        g_fb_fd = -1;
    }
}

static bool fb_direct_init(void)
{
    const char *no_fb = getenv("J2ME_NO_DIRECT_FB");
    if (no_fb && no_fb[0] == '1') {
        fprintf(stderr, "[j2me:FB] direct /dev/fb0 disabled by J2ME_NO_DIRECT_FB=1\n");
        return false;
    }
    int fd = open("/dev/fb0", O_RDWR);
    if (fd < 0) return false;

    struct fb_fix_screeninfo finfo;
    struct fb_var_screeninfo vinfo;
    memset(&finfo, 0, sizeof finfo);
    memset(&vinfo, 0, sizeof vinfo);
    if (ioctl(fd, FBIOGET_FSCREENINFO, &finfo) != 0 ||
        ioctl(fd, FBIOGET_VSCREENINFO, &vinfo) != 0) {
        close(fd);
        return false;
    }
    if (vinfo.xres != PRESENT_HW_W || vinfo.yres != PRESENT_HW_H ||
        vinfo.bits_per_pixel != 16 || finfo.line_length != PRESENT_HW_W * 2u) {
        fprintf(stderr, "[j2me:FB] unexpected /dev/fb0 %ux%u@%u stride=%u, using SDL\n",
                vinfo.xres, vinfo.yres, vinfo.bits_per_pixel, finfo.line_length);
        close(fd);
        return false;
    }
    size_t map_len = (size_t)finfo.smem_len;
    size_t yoff_bytes = (size_t)vinfo.yoffset * (size_t)finfo.line_length;
    size_t frame_bytes = (size_t)PRESENT_HW_W * PRESENT_HW_H * 2u;
    if (map_len < yoff_bytes + frame_bytes) {
        close(fd);
        return false;
    }
    uint8_t *map = mmap(NULL, map_len, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    if (map == MAP_FAILED) {
        close(fd);
        return false;
    }
    g_fb_fd = fd;
    g_fb_map = map;
    g_fb_len = map_len;
    g_fb_pixels = (uint16_t *)(map + yoff_bytes);
    fprintf(stderr, "[j2me:FB] direct /dev/fb0 active (%ux%u@16bpp yoff=%u)\n",
            vinfo.xres, vinfo.yres, vinfo.yoffset);
    return true;
}

static void sdl_audio_cb(void *userdata, Uint8 *stream, int len)
{
    (void)userdata;
    if (len <= 0) return;
    mixer_render_mono((int16_t *)stream, (uint32_t)len / 2u);
}

bool miyoo_platform_init(void)
{
    miyoo_reset_vt();
    Uint32 flags = SDL_INIT_VIDEO | SDL_INIT_NOPARACHUTE | (g_miyoo.no_audio ? 0u : SDL_INIT_AUDIO);
    if (SDL_Init(flags) < 0) {
        fprintf(stderr, "[j2me:ERR] SDL_Init failed: %s\n", SDL_GetError());
        return false;
    }
    SDL_ShowCursor(SDL_DISABLE);
    g_screen = SDL_SetVideoMode(PRESENT_HW_W, PRESENT_HW_H, 16, SDL_SWSURFACE);
    if (!g_screen) {
        fprintf(stderr, "[j2me:ERR] SDL_SetVideoMode failed: %s\n", SDL_GetError());
        SDL_Quit();
        return false;
    }

    (void)fb_direct_init();
    present_init(PRESENT_HW_W, PRESENT_HW_H, PRESENT_FIT);

    if (!g_miyoo.no_audio) {
        mixer_init(MIYOO_AUDIO_RATE);
        SDL_AudioSpec want;
        memset(&want, 0, sizeof want);
        want.freq = (int)MIYOO_AUDIO_RATE;
        want.format = AUDIO_S16SYS;
        want.channels = 1;
        want.samples = MIYOO_AUDIO_SAMPLES;
        want.callback = sdl_audio_cb;
        if (SDL_OpenAudio(&want, NULL) == 0) {
            g_audio_open = true;
            SDL_PauseAudio(0);
        } else {
            fprintf(stderr, "[j2me:AUD] SDL_OpenAudio failed: %s\n", SDL_GetError());
        }
    }
    return true;
}

void miyoo_platform_shutdown(void)
{
    if (g_audio_open) {
        g_audio_open = false;
        mixer_set_paused(true);
        SDL_PauseAudio(1);
        SDL_CloseAudio();
    }
    mixer_shutdown();
    fb_direct_shutdown();
    SDL_Quit();
    miyoo_reset_vt();
    g_screen = NULL;
}

void miyoo_begin_game(int w, int h, PresentMode scale, bool debug_hud, int volume)
{
    g_miyoo.screen_w = w;
    g_miyoo.screen_h = h;
    g_miyoo.scale_mode = scale;
    g_miyoo.debug_hud = debug_hud;
    g_miyoo.exit_reason = MIYOO_EXIT_DONE;

    g_t0 = (int64_t)SDL_GetTicks();
    g_pause_accum_ms = 0;
    g_stat_frames = 0;
    g_stat_present_us_sum = 0;
    g_stat_window_ms = 0;
    memset(&g_stats, 0, sizeof g_stats);
    g_has_frame = false;
    g_last_src = NULL;
    g_last_w = g_last_h = 0;
    g_pending_r = g_pending_w = 0;
    g_rep_btn = PG_BTN_COUNT;

    present_init(w, h, scale);
    present_set_debug_hud(debug_hud);
    present_set_overlay(NULL, NULL, false);

    if (g_audio_open) {
        mixer_set_volume(volume);
        mixer_set_paused(false);
    }

    /* Flush stale SDL key events from launcher before entering game. */
    SDL_Event se;
    while (SDL_PollEvent(&se)) {}
}

void miyoo_end_game(void)
{
    if (g_audio_open) {
        mixer_set_paused(true);
        SDL_LockAudio();
        for (int i = 0; i < 16; i++)
            mixer_stop(i);
        SDL_UnlockAudio();
    }
    present_set_overlay(NULL, NULL, false);
    g_last_src = NULL;
}

void miyoo_push_hw_fb(void)
{
    const uint16_t *hw = present_hw_buffer();
    if (g_fb_pixels != NULL) {
        memcpy(g_fb_pixels, hw, (size_t)PRESENT_HW_W * PRESENT_HW_H * 2u);
    } else if (g_screen != NULL) {
        if (SDL_MUSTLOCK(g_screen) && SDL_LockSurface(g_screen) < 0)
            return;
        if ((int)g_screen->pitch == PRESENT_HW_W * 2) {
            memcpy(g_screen->pixels, hw, (size_t)PRESENT_HW_W * PRESENT_HW_H * 2u);
        } else {
            uint8_t *dst = (uint8_t *)g_screen->pixels;
            for (int y = 0; y < PRESENT_HW_H; y++)
                memcpy(dst + (size_t)y * (size_t)g_screen->pitch,
                       hw + (size_t)y * PRESENT_HW_W, PRESENT_HW_W * 2u);
        }
        if (SDL_MUSTLOCK(g_screen))
            SDL_UnlockSurface(g_screen);
        SDL_Flip(g_screen);
    }
}

static bool map_sdl_sym(SDLKey sym, PgButton *out)
{
    switch (sym) {
    case MIYOO_KEY_UP:     *out = PG_BTN_UP;     return true;
    case MIYOO_KEY_DOWN:   *out = PG_BTN_DOWN;   return true;
    case MIYOO_KEY_LEFT:   *out = PG_BTN_LEFT;   return true;
    case MIYOO_KEY_RIGHT:  *out = PG_BTN_RIGHT;  return true;
    case MIYOO_KEY_A:      *out = PG_BTN_A;      return true;
    case MIYOO_KEY_B:      *out = PG_BTN_B;      return true;
    case MIYOO_KEY_X:      *out = PG_BTN_X;      return true;
    case MIYOO_KEY_Y:      *out = PG_BTN_Y;      return true;
    case MIYOO_KEY_L1:     *out = PG_BTN_L1;     return true;
    case MIYOO_KEY_R1:     *out = PG_BTN_R1;     return true;
    case MIYOO_KEY_L2:     *out = PG_BTN_L2;     return true;
    case MIYOO_KEY_R2:     *out = PG_BTN_R2;     return true;
    case MIYOO_KEY_START:  *out = PG_BTN_START;  return true;
    case MIYOO_KEY_SELECT: *out = PG_BTN_SELECT; return true;
    case MIYOO_KEY_RESET:  *out = PG_BTN_MENU;   return true;
    default: return false;
    }
}

static bool is_repeatable_btn(PgButton b)
{
    return b == PG_BTN_UP || b == PG_BTN_DOWN || b == PG_BTN_LEFT ||
           b == PG_BTN_RIGHT || b == PG_BTN_L1 || b == PG_BTN_R1;
}

bool miyoo_poll_ui_button(PgButton *out_btn, bool *out_pressed, bool *out_quit)
{
    *out_quit = false;
    SDL_Event se;
    while (SDL_PollEvent(&se)) {
        if (se.type == SDL_QUIT) {
            *out_quit = true;
            return false;
        }
        if (se.type == SDL_KEYDOWN || se.type == SDL_KEYUP) {
            PgButton btn;
            if (map_sdl_sym(se.key.keysym.sym, &btn)) {
                bool pressed = (se.type == SDL_KEYDOWN);
                if (pressed && is_repeatable_btn(btn)) {
                    g_rep_btn = btn;
                    g_rep_next_ms = miyoo_real_time_ms() + 300;
                } else if (!pressed && btn == g_rep_btn) {
                    g_rep_btn = PG_BTN_COUNT;
                }
                *out_btn = btn;
                *out_pressed = pressed;
                return true;
            }
        }
    }
    if (g_rep_btn != PG_BTN_COUNT && miyoo_real_time_ms() >= g_rep_next_ms) {
        g_rep_next_ms = miyoo_real_time_ms() + 85;
        *out_btn = g_rep_btn;
        *out_pressed = true;
        return true;
    }
    return false;
}

static void render_pause_frame(void)
{
    if (g_last_src && g_last_w > 0 && g_last_h > 0) {
        present_set_overlay(overlay_draw, &g_miyoo.overlay, true);
        present_frame(g_last_src, g_last_w, g_last_h, g_fb_pixels, &g_stats);
        if (g_fb_pixels == NULL)
            miyoo_push_hw_fb();
    } else {
        uint16_t *hw = present_hw_buffer();
        memset(hw, 0, (size_t)PRESENT_HW_W * PRESENT_HW_H * 2u);
        overlay_draw(hw, &g_miyoo.overlay);
        miyoo_push_hw_fb();
    }
}

static void run_pause_loop(void)
{
    /* Release any held game keys so nothing sticks when resuming. */
    int released[16];
    int n_rel = input_map_release_all(released, 16);
    for (int i = 0; i < n_rel; i++)
        enqueue_event(EV_KEY_UP, released[i], 0);

    int64_t pause_start = miyoo_real_time_ms();
    if (g_audio_open)
        mixer_set_paused(true);
    g_rep_btn = PG_BTN_COUNT;

    render_pause_frame();

    while (overlay_is_paused(&g_miyoo.overlay) && !vm.exit_requested) {
        bool dirty = false;
        PgButton btn;
        bool pressed = false, quit = false;
        while (miyoo_poll_ui_button(&btn, &pressed, &quit)) {
            if (quit) {
                g_miyoo.exit_reason = MIYOO_EXIT_QUIT;
                vm.exit_requested = true;
                break;
            }
            bool consumed = false;
            int kc = 0;
            OverlayAction act = overlay_handle_button(&g_miyoo.overlay, btn, pressed,
                                                      miyoo_real_time_ms(), &consumed, &kc);
            dirty = true;
            if (act == OVL_ACT_RESTART) {
                g_miyoo.exit_reason = MIYOO_EXIT_RESTART;
                vm.exit_requested = true;
                break;
            } else if (act == OVL_ACT_LAUNCHER) {
                g_miyoo.exit_reason = MIYOO_EXIT_LAUNCHER;
                vm.exit_requested = true;
                break;
            } else if (act == OVL_ACT_QUIT) {
                g_miyoo.exit_reason = MIYOO_EXIT_QUIT;
                vm.exit_requested = true;
                break;
            }
        }
        int tkc = 0;
        (void)overlay_tick(&g_miyoo.overlay, miyoo_real_time_ms(), &tkc);
        if (dirty || g_miyoo.overlay.toast[0])
            render_pause_frame();
        SDL_Delay(16);
    }

    g_pause_accum_ms += miyoo_real_time_ms() - pause_start;
    g_rep_btn = PG_BTN_COUNT;

    if (g_audio_open && !vm.exit_requested)
        mixer_set_paused(false);
    /* Repaint game screen cleanly after closing pause menu. */
    if (!vm.exit_requested && g_last_src && g_last_w > 0 && g_last_h > 0) {
        int64_t rnow = miyoo_real_time_ms();
        present_set_overlay(overlay_draw, &g_miyoo.overlay,
                            overlay_needs_draw(&g_miyoo.overlay, rnow));
        present_frame(g_last_src, g_last_w, g_last_h, g_fb_pixels, &g_stats);
        if (g_fb_pixels == NULL)
            miyoo_push_hw_fb();
    }
}

void miyoo_poll_hook(void)
{
    midp_poll();
    if (g_miyoo.run_ms >= 0 && pal_time_ms() >= g_miyoo.run_ms)
        vm.exit_requested = true;
}

bool miyoo_save_screenshot(const char *path)
{
    if (!g_has_frame || !path)
        return false;
    if (g_last_src && g_last_w > 0 && g_last_h > 0)
        present_frame(g_last_src, g_last_w, g_last_h, NULL, &g_stats);
    return present_write_ppm(path, present_hw_buffer(), PRESENT_HW_W, PRESENT_HW_H);
}

/* ---- pal.h implementation ---- */

int64_t pal_time_ms(void)
{
    int64_t ms = (int64_t)SDL_GetTicks();
    if (g_t0 < 0)
        g_t0 = ms;
    return ms - g_t0 - g_pause_accum_ms;
}

int64_t pal_epoch_ms(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_REALTIME, &ts);
    return (int64_t)ts.tv_sec * 1000 + ts.tv_nsec / 1000000;
}

void pal_console_write(const char *s, int len)
{
    if (g_miyoo.verbose) {
        fwrite(s, 1, (size_t)len, stderr);
        fflush(stderr);
    }
}

bool pal_poll_event(NjEvent *ev)
{
    if (dequeue_event(ev))
        return true;

    if (g_miyoo.run_ms >= 0 && pal_time_ms() >= g_miyoo.run_ms) {
        g_miyoo.exit_reason = MIYOO_EXIT_DONE;
        vm.exit_requested = true;
        ev->type = EV_QUIT;
        ev->a = ev->b = 0;
        return true;
    }

    int64_t rnow = miyoo_real_time_ms();
    int tkc = 0;
    OverlayAction tact = overlay_tick(&g_miyoo.overlay, rnow, &tkc);
    if (tact == OVL_ACT_KEY_UP && tkc != 0) {
        ev->type = EV_KEY_UP;
        ev->a = tkc;
        ev->b = 0;
        return true;
    }

    SDL_Event se;
    while (SDL_PollEvent(&se)) {
        if (se.type == SDL_QUIT) {
            ev->type = EV_QUIT;
            ev->a = ev->b = 0;
            g_miyoo.exit_reason = MIYOO_EXIT_QUIT;
            vm.exit_requested = true;
            return true;
        }
        if (se.type == SDL_KEYDOWN || se.type == SDL_KEYUP) {
            bool pressed = (se.type == SDL_KEYDOWN);
            PgButton btn;
            if (!map_sdl_sym(se.key.keysym.sym, &btn))
                continue;

            bool consumed = false;
            int ovl_kc = 0;
            OverlayAction act = overlay_handle_button(&g_miyoo.overlay, btn, pressed,
                                                      rnow, &consumed, &ovl_kc);
            if (overlay_is_paused(&g_miyoo.overlay)) {
                run_pause_loop();
                if (vm.exit_requested) {
                    ev->type = EV_QUIT;
                    ev->a = ev->b = 0;
                    return true;
                }
                if (dequeue_event(ev))
                    return true;
                continue;
            }
            if (act == OVL_ACT_RESTART) {
                g_miyoo.exit_reason = MIYOO_EXIT_RESTART;
                vm.exit_requested = true;
                ev->type = EV_QUIT;
                ev->a = ev->b = 0;
                return true;
            }
            if (act == OVL_ACT_LAUNCHER || act == OVL_ACT_QUIT) {
                g_miyoo.exit_reason = (act == OVL_ACT_LAUNCHER) ? MIYOO_EXIT_LAUNCHER : MIYOO_EXIT_QUIT;
                vm.exit_requested = true;
                ev->type = EV_QUIT;
                ev->a = ev->b = 0;
                return true;
            }
            if (act == OVL_ACT_KEY_DOWN || act == OVL_ACT_KEY_UP) {
                /* Repaint immediately so virtual numpad highlight feels snappy. */
                if (g_last_src && g_last_w > 0 && g_last_h > 0) {
                    present_set_overlay(overlay_draw, &g_miyoo.overlay,
                                        overlay_needs_draw(&g_miyoo.overlay, rnow));
                    present_frame(g_last_src, g_last_w, g_last_h, g_fb_pixels, &g_stats);
                    if (g_fb_pixels == NULL) miyoo_push_hw_fb();
                }
                ev->type = (act == OVL_ACT_KEY_DOWN) ? EV_KEY_DOWN : EV_KEY_UP;
                ev->a = ovl_kc;
                ev->b = 0;
                return true;
            }
            if (consumed) {
                /* Repaint immediately on numpad cursor move / toast change. */
                if (g_last_src && g_last_w > 0 && g_last_h > 0) {
                    present_set_overlay(overlay_draw, &g_miyoo.overlay,
                                        overlay_needs_draw(&g_miyoo.overlay, rnow));
                    present_frame(g_last_src, g_last_w, g_last_h, g_fb_pixels, &g_stats);
                    if (g_fb_pixels == NULL) miyoo_push_hw_fb();
                }
                continue;
            }

            bool quit = false;
            bool rot90 = (present_get_mode() == PRESENT_ROT90);
            int  kc = input_map_translate(btn, pressed, rot90, &quit);
            if (quit) {
                g_miyoo.exit_reason = g_miyoo.has_launcher ? MIYOO_EXIT_LAUNCHER : MIYOO_EXIT_QUIT;
                ev->type = EV_QUIT;
                ev->a = ev->b = 0;
                vm.exit_requested = true;
                return true;
            }
            if (kc != 0 && kc != NJ_KEY_NUMPAD) {
                ev->type = pressed ? EV_KEY_DOWN : EV_KEY_UP;
                ev->a = kc;
                ev->b = 0;
                return true;
            }
        }
    }
    return false;
}

void pal_wait(int64_t until_ms)
{
    int64_t now = pal_time_ms();
    int64_t limit = now + 16;
    if (until_ms >= 0 && until_ms < limit)
        limit = until_ms;
    if (limit > now)
        SDL_Delay((Uint32)(limit - now));
}

void pal_screen_size(int *w, int *h)
{
    *w = g_miyoo.screen_w;
    *h = g_miyoo.screen_h;
}

static unsigned read_rss_kb(void)
{
    FILE *fp = fopen("/proc/self/statm", "r");
    if (!fp) return 0;
    unsigned long size_pg = 0, rss_pg = 0;
    int ok = fscanf(fp, "%lu %lu", &size_pg, &rss_pg);
    fclose(fp);
    return ok == 2 ? (unsigned)(rss_pg * 4ul) : 0u;
}

static void update_stats(uint32_t present_us)
{
    g_stat_frames++;
    g_stat_present_us_sum += present_us;
    int64_t now = pal_time_ms();
    int64_t elapsed = now - g_stat_window_ms;
    if (elapsed >= 2000) {
        g_stats.fps_x10 = (uint32_t)((g_stat_frames * 10000ULL) / (uint64_t)elapsed);
        g_stats.present_us = g_stat_frames ? (g_stat_present_us_sum / g_stat_frames) : 0u;
        g_stats.heap_total_kb = (uint32_t)(heap_total_bytes() >> 10);
        g_stats.heap_used_kb = (uint32_t)((heap_total_bytes() - heap_free_bytes()) >> 10);
        g_stats.threads = vm.n_threads;
        unsigned rss_kb = read_rss_kb();
        fprintf(stderr, "[PROF] fps=%u.%u frames=%u elapsed=%lldms present=%u.%ums heap=%u/%uK rss=%uK T=%d\n",
                g_stats.fps_x10 / 10u, g_stats.fps_x10 % 10u, g_stat_frames,
                (long long)elapsed,
                g_stats.present_us / 1000u, (g_stats.present_us % 1000u) / 100u,
                g_stats.heap_used_kb, g_stats.heap_total_kb, rss_kb, g_stats.threads);
        fflush(stderr);
        g_stat_frames = 0;
        g_stat_present_us_sum = 0;
        g_stat_window_ms = now;
    }
}

void pal_present(const uint16_t *px, int w, int h)
{
    int64_t t0 = now_us();
    g_has_frame = true;
    g_last_src = px;
    g_last_w = w;
    g_last_h = h;

    int64_t rnow = miyoo_real_time_ms();
    present_set_overlay(overlay_draw, &g_miyoo.overlay,
                        overlay_needs_draw(&g_miyoo.overlay, rnow));

    if (g_fb_pixels != NULL) {
        (void)present_frame(px, w, h, g_fb_pixels, &g_stats);
    } else {
        (void)present_frame(px, w, h, NULL, &g_stats);
        miyoo_push_hw_fb();
    }

    int64_t dt = now_us() - t0;
    update_stats(dt > 0 ? (uint32_t)dt : 0u);
}

void pal_soft_labels(const char *left, const char *right)
{
    (void)left;
    (void)right;
}

bool pal_audio_available(void) { return g_audio_open; }

void pal_audio_song(int slot, const NjaEvent *ev, uint32_t n, uint32_t start_ms, int volume)
{
    if (!g_audio_open) return;
    SDL_LockAudio();
    mixer_song(slot, ev, n, start_ms, volume);
    SDL_UnlockAudio();
}

void pal_audio_pcm(int slot, const int16_t *pcm, uint32_t samples, uint32_t rate,
                   uint32_t start, int volume)
{
    if (!g_audio_open) return;
    SDL_LockAudio();
    mixer_pcm(slot, pcm, samples, rate, start, volume);
    SDL_UnlockAudio();
}

void pal_audio_stop(int slot)
{
    if (!g_audio_open) return;
    SDL_LockAudio();
    mixer_stop(slot);
    SDL_UnlockAudio();
}

void pal_audio_volume(int slot, int volume)
{
    if (!g_audio_open) return;
    SDL_LockAudio();
    mixer_slot_volume(slot, volume);
    SDL_UnlockAudio();
}

const char *pal_data_dir(void)
{
    if (g_miyoo.data_dir)
        game_config_mkdirs(g_miyoo.data_dir);
    return g_miyoo.data_dir;
}

void pal_fatal(const char *msg)
{
    fprintf(stderr, "[j2me:FATAL] %s\n", msg ? msg : "(null)");
    fflush(stderr);
    miyoo_platform_shutdown();
    exit(1);
}
