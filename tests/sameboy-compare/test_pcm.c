/*
 * Unit tests for the PCM written for listening by tools/sameboy-compare
 * (tools/sameboy-compare/pcm.c; docs/research/phase-8.md, D21). Synthetic
 * streams, no SameBoy and no core: the WAV header and samples byte by
 * byte, the lag found for a stream shifted either way, and the peak and
 * RMS of a frame's difference.
 */
#include "gbt.h"
#include "pcm.h"

#include <math.h>
#include <string.h>

/* A pseudo-random stream after `silence` silent stereo samples. */
static void fill(gbsc_pcm *p, size_t silence, size_t count, uint32_t seed)
{
    size_t i;

    for (i = 0; i < silence; i++)
        gbsc_pcm_push(p, 0, 0);
    for (i = 0; i < count; i++) {
        seed = seed * 1103515245u + 12345u;
        gbsc_pcm_push(p, (int16_t)((seed >> 16) & 0x3FFFu),
                      (int16_t)(-(int16_t)((seed >> 8) & 0x1FFFu)));
    }
}

static void test_wav_bytes(gbt_ctx *t)
{
    static const uint8_t header[44] = {
        'R', 'I', 'F',  'F',  44,  0,   0,    0,    'W',  'A', 'V',
        'E', 'f', 'm',  't',  ' ', 16,  0,    0,    0,    1,   0,
        2,   0,   0x80, 0xBB, 0,   0,   0x00, 0xEE, 0x02, 0,   4,
        0,   16,  0,    'd',  'a', 't', 'a',  8,    0,    0,   0};
    static const uint8_t data[8] = {0x34, 0x12, 0xFF, 0xFF,
                                    0x00, 0x80, 0xFF, 0x7F};
    uint8_t bytes[64];
    gbsc_pcm p;
    FILE *f;
    size_t n = 0;

    gbsc_pcm_init(&p);
    gbsc_pcm_push(&p, 0x1234, -1);
    gbsc_pcm_push(&p, -32768, 32767);
    /* A file in the working directory: tmpfile() fails on Windows
     * without rights to the drive's root. */
    f = fopen("test_pcm.wav", "wb");
    if (!GBT_CHECK(t, f != NULL)) {
        gbsc_pcm_free(&p);
        return;
    }
    GBT_CHECK(t, gbsc_pcm_write_wav(&p, 48000u, f) == 0);
    GBT_CHECK(t, fclose(f) == 0);
    f = fopen("test_pcm.wav", "rb");
    if (GBT_CHECK(t, f != NULL)) {
        n = fread(bytes, 1u, sizeof bytes, f);
        GBT_CHECK(t, fclose(f) == 0);
    }
    GBT_CHECK(t, remove("test_pcm.wav") == 0);
    GBT_CHECK(t, n == 52u);
    GBT_CHECK(t, memcmp(bytes, header, sizeof header) == 0);
    GBT_CHECK(t, memcmp(bytes + 44, data, sizeof data) == 0);
    gbsc_pcm_free(&p);
}

static void test_lag_either_way(gbt_ctx *t)
{
    static const long lags[] = {32, -7, 0, 1};
    size_t i;

    for (i = 0; i < GBT_COUNT(lags); i++) {
        gbsc_pcm a, b;

        gbsc_pcm_init(&a);
        gbsc_pcm_init(&b);
        fill(&a, 100u, 4000u, 7u);
        fill(&b, (size_t)(100L + lags[i]), 4000u, 7u);
        GBT_CHECK(t, gbsc_pcm_lag(&a, &b, 64, 2000u) == lags[i]);
        gbsc_pcm_free(&a);
        gbsc_pcm_free(&b);
    }
}

/* A pop at the same place in both, a long silence, then the sound, b's
 * late by 32: the lag is the sound's, not the pop's (review of PR #115,
 * B1: SameBoy's power-on pop came first and gave 33 instead of 32). */
static void test_lag_follows_the_sound_not_a_pop(gbt_ctx *t)
{
    gbsc_pcm a, b;
    unsigned i;

    gbsc_pcm_init(&a);
    gbsc_pcm_init(&b);
    for (i = 0; i < 4u; i++) {
        gbsc_pcm_push(&a, 3000, 3000);
        gbsc_pcm_push(&b, 3000, 3000);
    }
    fill(&a, 3000u, 4000u, 11u);
    fill(&b, 3032u, 4000u, 11u);
    GBT_CHECK(t, gbsc_pcm_lag(&a, &b, 64, 2000u) == 32);
    gbsc_pcm_free(&a);
    gbsc_pcm_free(&b);
}

static void test_silent_stream_has_no_lag(gbt_ctx *t)
{
    gbsc_pcm a, b;

    gbsc_pcm_init(&a);
    gbsc_pcm_init(&b);
    fill(&a, 500u, 0u, 1u);
    fill(&b, 3u, 500u, 1u);
    GBT_CHECK(t, gbsc_pcm_lag(&a, &b, 64, 100u) == 0);
    gbsc_pcm_free(&a);
    gbsc_pcm_free(&b);
}

/* Two frames of 4 samples; b equals a shifted by 2 but for one sample of
 * the second frame, off by 300 on the left and 400 on the right. */
static void test_frame_diff(gbt_ctx *t)
{
    gbsc_pcm a, b;
    uint32_t peak;
    double rms;
    size_t i;

    gbsc_pcm_init(&a);
    gbsc_pcm_init(&b);
    gbsc_pcm_push(&b, 9, 9);
    gbsc_pcm_push(&b, 9, 9);
    for (i = 0; i < 8u; i++) {
        gbsc_pcm_push(&a, (int16_t)(i * 100u), (int16_t)i);
        if (i == 6u)
            gbsc_pcm_push(&b, (int16_t)(i * 100u + 300u), (int16_t)(i + 400u));
        else
            gbsc_pcm_push(&b, (int16_t)(i * 100u), (int16_t)i);
        if (i == 3u || i == 7u)
            gbsc_pcm_end_frame(&a);
    }
    GBT_CHECK(t, a.frames == 2u);
    GBT_CHECK(t, gbsc_pcm_frame_diff(&a, &b, 2, 0u, &peak, &rms) == 4u);
    GBT_CHECK(t, peak == 0u && rms == 0.0);
    GBT_CHECK(t, gbsc_pcm_frame_diff(&a, &b, 2, 1u, &peak, &rms) == 4u);
    GBT_CHECK(t, peak == 400u);
    GBT_CHECK(t,
              fabs(rms - sqrt((300.0 * 300.0 + 400.0 * 400.0) / 8.0)) < 1e-9);
    /* Shifted past b's end: the samples b lacks are left out. */
    GBT_CHECK(t, gbsc_pcm_frame_diff(&a, &b, 5, 1u, &peak, &rms) == 1u);
    gbsc_pcm_free(&a);
    gbsc_pcm_free(&b);
}

int main(void)
{
    static const gbt_case cases[] = {
        {"WAV bytes", test_wav_bytes},
        {"lag either way", test_lag_either_way},
        {"lag follows the sound, not a pop",
         test_lag_follows_the_sound_not_a_pop},
        {"silent stream has no lag", test_silent_stream_has_no_lag},
        {"frame difference", test_frame_diff},
    };
    return gbt_run(cases, GBT_COUNT(cases));
}
