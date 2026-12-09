/*
 * pcm.c - the PCM written for listening. See pcm.h.
 */
#include "pcm.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

void gbsc_pcm_init(gbsc_pcm *p)
{
    memset(p, 0, sizeof *p);
}

void gbsc_pcm_free(gbsc_pcm *p)
{
    free(p->samples);
    free(p->frame_ends);
    gbsc_pcm_init(p);
}

void gbsc_pcm_push(gbsc_pcm *p, int16_t left, int16_t right)
{
    if (p->out_of_memory)
        return;
    if (p->count + 2u > p->capacity) {
        size_t capacity = p->capacity == 0u ? 65536u : p->capacity * 2u;
        int16_t *grown = realloc(p->samples, capacity * sizeof *grown);

        if (grown == NULL) {
            p->out_of_memory = 1;
            return;
        }
        p->samples = grown;
        p->capacity = capacity;
    }
    p->samples[p->count++] = left;
    p->samples[p->count++] = right;
}

void gbsc_pcm_end_frame(gbsc_pcm *p)
{
    if (p->out_of_memory)
        return;
    if (p->frames == p->frame_capacity) {
        size_t capacity =
            p->frame_capacity == 0u ? 1024u : p->frame_capacity * 2u;
        size_t *grown = realloc(p->frame_ends, capacity * sizeof *grown);

        if (grown == NULL) {
            p->out_of_memory = 1;
            return;
        }
        p->frame_ends = grown;
        p->frame_capacity = capacity;
    }
    p->frame_ends[p->frames++] = p->count / 2u;
}

static int put_le(FILE *out, uint32_t value, unsigned bytes)
{
    unsigned i;

    for (i = 0; i < bytes; i++)
        if (fputc((int)((value >> (8u * i)) & 0xFFu), out) == EOF)
            return -1;
    return 0;
}

int gbsc_pcm_write_wav(const gbsc_pcm *p, uint32_t rate, FILE *out)
{
    uint32_t data = (uint32_t)(p->count * 2u);
    size_t i;
    int rc = 0;

    /* RIFF WAVE, "fmt " PCM 2 channels 16 bits, then "data". */
    rc |= fputs("RIFF", out) == EOF ? -1 : 0;
    rc |= put_le(out, 36u + data, 4u);
    rc |= fputs("WAVEfmt ", out) == EOF ? -1 : 0;
    rc |= put_le(out, 16u, 4u);
    rc |= put_le(out, 1u, 2u);        /* PCM */
    rc |= put_le(out, 2u, 2u);        /* channels */
    rc |= put_le(out, rate, 4u);      /* samples per second */
    rc |= put_le(out, rate * 4u, 4u); /* bytes per second */
    rc |= put_le(out, 4u, 2u);        /* bytes per stereo sample */
    rc |= put_le(out, 16u, 2u);       /* bits per sample */
    rc |= fputs("data", out) == EOF ? -1 : 0;
    rc |= put_le(out, data, 4u);
    for (i = 0; rc == 0 && i < p->count; i++)
        rc = put_le(out, (uint32_t)(uint16_t)p->samples[i], 2u);
    return rc;
}

/* The start of the window of a, stepping by a quarter window, that holds
 * the most energy: where the music is, not a power-on pop before a
 * silence (independent review of PR #115, B1). */
static size_t loudest_window(const gbsc_pcm *a, size_t window)
{
    size_t n = a->count / 2u, step = window / 4u, start, best = 0;
    double best_sum = -1.0;

    if (step == 0u)
        step = 1u;
    for (start = 0; start < n; start += step) {
        double sum = 0.0;
        size_t i;

        for (i = start; i < start + window && i < n; i++) {
            double l = a->samples[2u * i], r = a->samples[2u * i + 1u];

            sum += l * l + r * r;
        }
        if (sum > best_sum) {
            best_sum = sum;
            best = start;
        }
        if (start + window >= n)
            break;
    }
    return best_sum > 0.0 ? best : n;
}

long gbsc_pcm_lag(const gbsc_pcm *a, const gbsc_pcm *b, long max_lag,
                  size_t window)
{
    size_t start = loudest_window(a, window), n = a->count / 2u;
    long lag, best = 0;
    double best_sum = -1.0;

    if (start >= n)
        return 0;
    for (lag = -max_lag; lag <= max_lag; lag++) {
        double sum = 0.0;
        size_t i, used = 0;

        for (i = start; i < start + window && i < n; i++) {
            long j = (long)i + lag;
            unsigned c;

            if (j < 0 || (size_t)j >= b->count / 2u)
                continue;
            for (c = 0; c < 2u; c++) {
                double d = (double)a->samples[2u * i + c]
                           - (double)b->samples[2u * (size_t)j + c];

                sum += d * d;
            }
            used++;
        }
        if (used == 0u)
            continue;
        sum /= (double)used;
        if (best_sum < 0.0 || sum < best_sum) {
            best_sum = sum;
            best = lag;
        }
    }
    return best;
}

size_t gbsc_pcm_frame_diff(const gbsc_pcm *a, const gbsc_pcm *b, long lag,
                           size_t f, uint32_t *peak, double *rms)
{
    size_t from = f == 0u ? 0u : a->frame_ends[f - 1u];
    size_t to = a->frame_ends[f], i, used = 0;
    double sum = 0.0;

    *peak = 0;
    for (i = from; i < to; i++) {
        long j = (long)i + lag;
        unsigned c;

        if (j < 0 || (size_t)j >= b->count / 2u || i >= a->count / 2u)
            continue;
        for (c = 0; c < 2u; c++) {
            long d = (long)a->samples[2u * i + c]
                     - (long)b->samples[2u * (size_t)j + c];
            uint32_t m = (uint32_t)(d < 0 ? -d : d);

            if (m > *peak)
                *peak = m;
            sum += (double)d * (double)d;
        }
        used++;
    }
    *rms = used == 0u ? 0.0 : sqrt(sum / (2.0 * (double)used));
    return used;
}
