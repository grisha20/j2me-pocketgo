/*
 * mixer.h - portable integer-only 16-channel software mixer for synth.c.
 *
 * Shared between PocketGo v1 (SDL 1.2 audio callback, 22050 Hz mono) and
 * the desktop host build (WAV recording, 32768 Hz stereo/mono).
 */
#ifndef NJ_MIXER_H
#define NJ_MIXER_H

#include <stdint.h>
#include <stdbool.h>

#include "synth.h"

void mixer_init(uint32_t sample_rate);
void mixer_shutdown(void);
bool mixer_is_ready(void);

/* Master volume 0..100 (default 100) and instant pause (silence without ticking). */
void mixer_set_volume(int percent);
int  mixer_get_volume(void);
void mixer_set_paused(bool paused);
bool mixer_is_paused(void);

/* Forwarded to synth.c (caller must hold platform audio lock if threaded). */
void mixer_song(int slot, const NjaEvent *ev, uint32_t n, uint32_t start_ms, int volume);
void mixer_pcm(int slot, const int16_t *pcm, uint32_t samples, uint32_t rate,
               uint32_t start, int volume);
void mixer_stop(int slot);
void mixer_slot_volume(int slot, int volume);

/* Render `frames` samples, advancing synth_tick(4) in sync with output. */
void mixer_render_mono(int16_t *out, uint32_t frames);
void mixer_render_stereo(int16_t *out_interleaved, uint32_t frames);

#endif /* NJ_MIXER_H */
