/*
 * mixer.c - integer-only 16-channel software mixer driving synth.c.
 *
 * Zero float/double arithmetic and zero divisions in the per-sample loop
 * (uses 32.32 fixed-point phase and >> 7 volume scaling for ARM926EJ-S).
 */
#include "mixer.h"

#include <string.h>

#define TICK_MS 4u

enum { CH_OFF, CH_WAVE, CH_NOISE, CH_PCM };

typedef struct {
    int            kind;
    const int8_t  *wave;
    const int16_t *pcm;
    uint32_t       len;
    uint32_t       mask;      /* len - 1 when power of two, else 0 */
    uint64_t       pos;       /* 32.32 fixed-point sample position */
    uint64_t       step;
    int            vol;       /* 0..127 */
    int            pan;       /* 0..127 */
    uint16_t       lfsr;
    int            noise_out;
} MixChannel;

static MixChannel channels[SYNTH_CHANNELS];
static bool          g_ready;
static volatile bool g_paused;
static uint32_t      g_rate = 22050u;
static uint32_t      g_samples_per_tick = 88u;
static uint32_t      g_tick_accum;
static int           g_master_vol = 100;
static volatile int  g_master_scale = 128; /* 0..128 */

static uint64_t step_for(uint32_t rate)
{
    if (g_rate == 0u)
        return 0u;
    return ((uint64_t)rate << 32) / g_rate;
}

static void hw_wave(int ch, const int8_t *data, int len, uint32_t rate, int vol, int pan)
{
    MixChannel *c = &channels[ch];
    c->kind = CH_WAVE;
    c->wave = data;
    c->len = (uint32_t)len;
    c->mask = (len > 0 && (len & (len - 1)) == 0) ? (uint32_t)(len - 1) : 0u;
    c->pos = 0;
    c->step = step_for(rate);
    c->vol = vol;
    c->pan = pan;
}

static void hw_noise(int ch, uint32_t rate, int vol, int pan)
{
    MixChannel *c = &channels[ch];
    c->kind = CH_NOISE;
    c->pos = 0;
    c->step = step_for(rate);
    c->vol = vol;
    c->pan = pan;
    c->lfsr = 0x7FFFu;
    c->noise_out = 0;
}

static void hw_pcm16(int ch, const int16_t *data, uint32_t samples, uint32_t rate, int vol, int pan)
{
    MixChannel *c = &channels[ch];
    c->kind = CH_PCM;
    c->pcm = data;
    c->len = samples;
    c->mask = 0u;
    c->pos = 0;
    c->step = step_for(rate);
    c->vol = vol;
    c->pan = pan;
}

static void hw_volume(int ch, int vol, int pan)
{
    channels[ch].vol = vol;
    channels[ch].pan = pan;
}

static void hw_rate(int ch, uint32_t rate)
{
    channels[ch].step = step_for(rate);
}

static void hw_stop(int ch)
{
    channels[ch].kind = CH_OFF;
}

static bool hw_active(int ch)
{
    return channels[ch].kind != CH_OFF;
}

static const SynthHw mixer_hw = {
    hw_wave, hw_noise, hw_pcm16, hw_volume, hw_rate, hw_stop, hw_active
};

void mixer_init(uint32_t sample_rate)
{
    memset(channels, 0, sizeof channels);
    g_rate = sample_rate > 0u ? sample_rate : 22050u;
    g_samples_per_tick = (g_rate * TICK_MS) / 1000u;
    if (g_samples_per_tick == 0u)
        g_samples_per_tick = 1u;
    g_tick_accum = 0u;
    synth_init(&mixer_hw);
    g_ready = true;
}

void mixer_shutdown(void)
{
    memset(channels, 0, sizeof channels);
    g_ready = false;
}

bool mixer_is_ready(void)
{
    return g_ready;
}

void mixer_set_volume(int percent)
{
    if (percent < 0) percent = 0;
    if (percent > 100) percent = 100;
    g_master_vol = percent;
    g_master_scale = (percent * 128 + 50) / 100;
}

int mixer_get_volume(void)
{
    return g_master_vol;
}

void mixer_set_paused(bool paused)
{
    g_paused = paused;
}

bool mixer_is_paused(void)
{
    return g_paused;
}

void mixer_song(int slot, const NjaEvent *ev, uint32_t n, uint32_t start_ms, int volume)
{
    if (!g_ready)
        mixer_init(g_rate);
    synth_song(slot, ev, n, start_ms, volume);
}

void mixer_pcm(int slot, const int16_t *pcm, uint32_t samples, uint32_t rate,
               uint32_t start, int volume)
{
    if (!g_ready)
        mixer_init(g_rate);
    synth_pcm(slot, pcm, samples, rate, start, volume);
}

void mixer_stop(int slot)
{
    if (!g_ready)
        return;
    synth_stop(slot);
}

void mixer_slot_volume(int slot, int volume)
{
    if (!g_ready)
        return;
    synth_volume(slot, volume);
}

static inline int32_t channel_sample(MixChannel *c)
{
    int32_t s = 0;
    uint32_t idx = (uint32_t)(c->pos >> 32);
    switch (c->kind) {
    case CH_WAVE:
        if (c->mask)
            s = (int32_t)c->wave[idx & c->mask] << 8;
        else if (c->len > 0u)
            s = (int32_t)c->wave[idx % c->len] << 8;
        break;
    case CH_PCM:
        if (idx >= c->len) {
            c->kind = CH_OFF;
            return 0;
        }
        s = c->pcm[idx];
        break;
    case CH_NOISE: {
        uint32_t after = (uint32_t)((c->pos + c->step) >> 32);
        uint32_t ticks = after - idx;
        if (ticks > 8u) ticks = 8u;
        for (uint32_t k = 0; k < ticks; k++) {
            int bit = c->lfsr & 1u;
            c->lfsr >>= 1;
            if (bit)
                c->lfsr ^= 0x6000u;
            c->noise_out = bit ? -0x7FFF : 0x7FFF;
        }
        s = c->noise_out;
        break;
    }
    default:
        return 0;
    }
    c->pos += c->step;
    return s;
}

static inline int16_t clamp16(int32_t v)
{
    if (v > 32767) return 32767;
    if (v < -32768) return -32768;
    return (int16_t)v;
}

static void render_block_mono(int16_t *out, uint32_t n)
{
    int master = g_master_scale;
    if (master == 0) {
        memset(out, 0, (size_t)n * sizeof(int16_t));
        /* Still advance channels so PCM/song state stays accurate. */
        for (uint32_t f = 0; f < n; f++) {
            for (int i = 0; i < SYNTH_CHANNELS; i++) {
                if (channels[i].kind != CH_OFF)
                    (void)channel_sample(&channels[i]);
            }
        }
        return;
    }

    int active_idx[SYNTH_CHANNELS];
    int n_active = 0;
    for (int i = 0; i < SYNTH_CHANNELS; i++) {
        if (channels[i].kind != CH_OFF)
            active_idx[n_active++] = i;
    }
    if (n_active == 0) {
        memset(out, 0, (size_t)n * sizeof(int16_t));
        return;
    }

    for (uint32_t f = 0; f < n; f++) {
        int32_t acc = 0;
        for (int a = 0; a < n_active; a++) {
            MixChannel *c = &channels[active_idx[a]];
            if (c->kind == CH_OFF)
                continue;
            int32_t s = channel_sample(c);
            acc += (s * c->vol) >> 7;
        }
        /* Headroom /4 matching DS mixer, then master volume (>> 7). */
        acc = ((acc >> 2) * master) >> 7;
        out[f] = clamp16(acc);
    }
}

static void render_block_stereo(int16_t *out, uint32_t n)
{
    int master = g_master_scale;
    int active_idx[SYNTH_CHANNELS];
    int n_active = 0;
    for (int i = 0; i < SYNTH_CHANNELS; i++) {
        if (channels[i].kind != CH_OFF)
            active_idx[n_active++] = i;
    }
    if (n_active == 0) {
        memset(out, 0, (size_t)n * 2u * sizeof(int16_t));
        return;
    }

    for (uint32_t f = 0; f < n; f++) {
        int32_t l = 0, r = 0;
        for (int a = 0; a < n_active; a++) {
            MixChannel *c = &channels[active_idx[a]];
            if (c->kind == CH_OFF)
                continue;
            int32_t s = (channel_sample(c) * c->vol) >> 7;
            l += (s * (128 - c->pan)) >> 7;
            r += (s * c->pan) >> 7;
        }
        l = ((l >> 2) * master) >> 7;
        r = ((r >> 2) * master) >> 7;
        out[f * 2u] = clamp16(l);
        out[f * 2u + 1u] = clamp16(r);
    }
}

void mixer_render_mono(int16_t *out, uint32_t frames)
{
    if (!g_ready || g_paused) {
        memset(out, 0, (size_t)frames * sizeof(int16_t));
        return;
    }
    uint32_t done = 0;
    while (done < frames) {
        if (g_tick_accum == 0u) {
            synth_tick(TICK_MS);
            g_tick_accum = g_samples_per_tick;
        }
        uint32_t chunk = frames - done;
        if (chunk > g_tick_accum)
            chunk = g_tick_accum;
        render_block_mono(out + done, chunk);
        done += chunk;
        g_tick_accum -= chunk;
    }
}

void mixer_render_stereo(int16_t *out_interleaved, uint32_t frames)
{
    if (!g_ready || g_paused) {
        memset(out_interleaved, 0, (size_t)frames * 2u * sizeof(int16_t));
        return;
    }
    uint32_t done = 0;
    while (done < frames) {
        if (g_tick_accum == 0u) {
            synth_tick(TICK_MS);
            g_tick_accum = g_samples_per_tick;
        }
        uint32_t chunk = frames - done;
        if (chunk > g_tick_accum)
            chunk = g_tick_accum;
        render_block_stereo(out_interleaved + done * 2u, chunk);
        done += chunk;
        g_tick_accum -= chunk;
    }
}
