/*
 * pal_host.c - portable Windows/POSIX headless platform for automated tests
 * and desktop screenshot/WAV verification.
 */
#ifndef _WIN32
#define _POSIX_C_SOURCE 200809L
#endif

#include "host.h"
#include "../../audio/mixer.h"
#include "../../vm/vm.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#ifdef _WIN32
#include <direct.h>
#include <windows.h>
#else
#include <sys/stat.h>
#endif

#define HOST_MIX_RATE 32768u
#define HOST_TICK_MS  4

HostConfig host;

static uint16_t *g_frame;
static int       g_frame_w, g_frame_h;
static int       g_script_pos;
static int64_t   g_t0 = -1;

/* WAV capture state */
static FILE    *g_wav;
static uint32_t g_wav_frames;
static int64_t  g_audio_last_ms;
static bool     g_audio_started;

static int64_t now_raw(void)
{
#ifdef _WIN32
    static LARGE_INTEGER freq;
    LARGE_INTEGER        cnt;
    if (freq.QuadPart == 0)
        QueryPerformanceFrequency(&freq);
    QueryPerformanceCounter(&cnt);
    return (int64_t)((cnt.QuadPart * 1000LL) / freq.QuadPart);
#else
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (int64_t)ts.tv_sec * 1000 + ts.tv_nsec / 1000000;
#endif
}

int64_t pal_time_ms(void)
{
    if (g_t0 < 0)
        g_t0 = now_raw();
    return now_raw() - g_t0;
}

int64_t pal_epoch_ms(void)
{
#ifdef _WIN32
    FILETIME ft;
    GetSystemTimeAsFileTime(&ft);
    uint64_t t = ((uint64_t)ft.dwHighDateTime << 32) | ft.dwLowDateTime;
    return (int64_t)((t - 116444736000000000ULL) / 10000ULL);
#else
    struct timespec ts;
    clock_gettime(CLOCK_REALTIME, &ts);
    return (int64_t)ts.tv_sec * 1000 + ts.tv_nsec / 1000000;
#endif
}

void pal_console_write(const char *s, int len)
{
    fwrite(s, 1, (size_t)len, stdout);
    fflush(stdout);
}

bool pal_poll_event(NjEvent *ev)
{
    if (g_script_pos < host.n_script && host.script[g_script_pos].at_ms <= pal_time_ms()) {
        *ev = host.script[g_script_pos].ev;
        g_script_pos++;
        return true;
    }
    return false;
}

void pal_wait(int64_t until_ms)
{
    int64_t now = pal_time_ms();
    int64_t limit = now + 20;
    if (g_script_pos < host.n_script && host.script[g_script_pos].at_ms < limit)
        limit = host.script[g_script_pos].at_ms;
    if (until_ms >= 0 && until_ms < limit)
        limit = until_ms;
    if (limit <= now)
        return;
    host.idle_ms += limit - now;
#ifdef _WIN32
    Sleep((DWORD)(limit - now));
#else
    struct timespec ts;
    ts.tv_sec = (limit - now) / 1000;
    ts.tv_nsec = (long)((limit - now) % 1000) * 1000000L;
    nanosleep(&ts, NULL);
#endif
}

void pal_screen_size(int *w, int *h)
{
    *w = host.screen_w;
    *h = host.screen_h;
}

void pal_present(const uint16_t *px, int w, int h)
{
    if (w != g_frame_w || h != g_frame_h) {
        free(g_frame);
        g_frame = malloc(sizeof(uint16_t) * (size_t)w * (size_t)h);
        g_frame_w = w;
        g_frame_h = h;
    }
    if (g_frame)
        memcpy(g_frame, px, sizeof(uint16_t) * (size_t)w * (size_t)h);
    host.frames_presented++;
}

void pal_soft_labels(const char *left, const char *right)
{
    (void)left;
    (void)right;
}

const char *pal_data_dir(void)
{
#ifdef _WIN32
    _mkdir(host.data_dir);
#else
    mkdir(host.data_dir, 0755);
#endif
    return host.data_dir;
}

bool host_write_screenshot(const char *path, bool use_presenter)
{
    if (!g_frame || g_frame_w <= 0 || g_frame_h <= 0)
        return false;
    if (use_presenter) {
        PresentStats st;
        memset(&st, 0, sizeof st);
        st.heap_total_kb = (uint32_t)(heap_total_bytes() >> 10);
        st.heap_used_kb = (uint32_t)((heap_total_bytes() - heap_free_bytes()) >> 10);
        st.threads = vm.n_threads;
        present_init(g_frame_w, g_frame_h, host.scale_mode);
        present_set_debug_hud(host.debug_hud);
        const uint16_t *hw = present_frame(g_frame, g_frame_w, g_frame_h, NULL, &st);
        if (!path)
            return true;
        return present_write_ppm(path, hw, PRESENT_HW_W, PRESENT_HW_H);
    }
    return present_write_ppm(path, g_frame, g_frame_w, g_frame_h);
}

void pal_fatal(const char *msg)
{
    if (msg)
        fprintf(stderr, "FATAL: %s\n", msg);
    exit(1);
}

/* ---- Audio via shared integer mixer ---- */

static void wav_write_header(void)
{
    uint32_t data = g_wav_frames * 4u;
    uint8_t  h[44];
    memset(h, 0, sizeof h);
    memcpy(h, "RIFF", 4);
    uint32_t v = 36u + data;
    memcpy(h + 4, &v, 4);
    memcpy(h + 8, "WAVEfmt ", 8);
    v = 16u;
    memcpy(h + 16, &v, 4);
    uint16_t fmt[2] = {1, 2};
    memcpy(h + 20, fmt, 4);
    v = HOST_MIX_RATE;
    memcpy(h + 24, &v, 4);
    v = HOST_MIX_RATE * 4u;
    memcpy(h + 28, &v, 4);
    uint16_t align[2] = {4, 16};
    memcpy(h + 32, align, 4);
    memcpy(h + 36, "data", 4);
    memcpy(h + 40, &data, 4);
    fseek(g_wav, 0, SEEK_SET);
    fwrite(h, 1, sizeof h, g_wav);
}

static void ensure_audio(void)
{
    if (!g_audio_started) {
        mixer_init(HOST_MIX_RATE);
        g_audio_last_ms = pal_time_ms();
        g_audio_started = true;
    }
}

bool host_audio_open(const char *path)
{
    g_wav = fopen(path, "wb");
    if (!g_wav)
        return false;
    g_wav_frames = 0;
    wav_write_header();
    return true;
}

void host_audio_update(void)
{
    ensure_audio();
    int64_t now = pal_time_ms();
    int16_t buf[256 * 2];
    const uint32_t step = (HOST_MIX_RATE * HOST_TICK_MS) / 1000u;
    while (now - g_audio_last_ms >= HOST_TICK_MS) {
        mixer_render_stereo(buf, step);
        if (g_wav) {
            fwrite(buf, sizeof(int16_t) * 2u, step, g_wav);
            g_wav_frames += step;
        }
        g_audio_last_ms += HOST_TICK_MS;
    }
}

void host_audio_close(void)
{
    if (g_wav) {
        wav_write_header();
        fclose(g_wav);
        g_wav = NULL;
    }
}

bool pal_audio_available(void) { return true; }

void pal_audio_song(int slot, const NjaEvent *ev, uint32_t n, uint32_t start_ms, int volume)
{
    ensure_audio();
    mixer_song(slot, ev, n, start_ms, volume);
}

void pal_audio_pcm(int slot, const int16_t *pcm, uint32_t samples, uint32_t rate,
                   uint32_t start, int volume)
{
    ensure_audio();
    mixer_pcm(slot, pcm, samples, rate, start, volume);
}

void pal_audio_stop(int slot)
{
    ensure_audio();
    mixer_stop(slot);
}

void pal_audio_volume(int slot, int volume)
{
    ensure_audio();
    mixer_slot_volume(slot, volume);
}
