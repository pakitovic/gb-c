/*
 * pcm.h - the PCM tools/sameboy-compare writes for listening
 * (docs/research/phase-8.md, D21, decision 6).
 *
 * Both cores' output at a host rate, signed 16-bit stereo: gb-c's from the
 * output module (include/gb/gb_audio.h), SameBoy's from a second run with
 * its own resampler at that rate. SameBoy's band-limited synthesis delays
 * its output by half its kernel, which gb-c's resampling by area does not
 * (D27, D31): the streams are aligned before they are measured, by the lag
 * that makes them closest. Then, frame by frame, the peak and the RMS of
 * the difference are measured; they are never a gate (decision 6), since
 * two resamplers never give the same samples.
 *
 * Pure strict C17 with no SameBoy and no core, unit-tested
 * (tests/sameboy-compare/test_pcm.c). The WAV file is written byte by
 * byte, little-endian whatever the host (AGENTS.md, rule 4).
 */
#ifndef GBSC_PCM_H
#define GBSC_PCM_H

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

/* One stream: interleaved left, right samples, and where each frame of
 * the emulated LCD ended, in stereo samples. */
typedef struct gbsc_pcm {
    int16_t *samples;
    size_t count, capacity; /* in int16_t, two per stereo sample */
    size_t *frame_ends;     /* stereo samples at each frame's end */
    size_t frames, frame_capacity;
    int out_of_memory;
} gbsc_pcm;

void gbsc_pcm_init(gbsc_pcm *p);
void gbsc_pcm_free(gbsc_pcm *p);

/* Appends one stereo sample (sets out_of_memory when it cannot). */
void gbsc_pcm_push(gbsc_pcm *p, int16_t left, int16_t right);

/* Records that a frame ended after the samples pushed so far. */
void gbsc_pcm_end_frame(gbsc_pcm *p);

/* Writes the stream as a 16-bit stereo PCM WAV file at rate. Returns 0,
 * or -1 on a write error. */
int gbsc_pcm_write_wav(const gbsc_pcm *p, uint32_t rate, FILE *out);

/* The lag in stereo samples, within -max_lag to max_lag, for which b
 * shifted by it (b[i + lag] against a[i]) is closest to a, by the mean
 * squared difference over the window stereo samples of a that hold the
 * most energy (windows a quarter window apart), so a power-on pop before
 * a silence does not decide it. 0 when a is silent. */
long gbsc_pcm_lag(const gbsc_pcm *a, const gbsc_pcm *b, long max_lag,
                  size_t window);

/* The difference between a and b shifted by lag over a's frame f (both
 * channels): its peak (largest absolute value) and its RMS. A sample
 * missing on either side is left out. Returns the samples measured. */
size_t gbsc_pcm_frame_diff(const gbsc_pcm *a, const gbsc_pcm *b, long lag,
                           size_t f, uint32_t *peak, double *rms);

#endif /* GBSC_PCM_H */
