/*
 * rewind.c - frames stored as differences from their key frame
 * (rewind.h; SameBoy Core/rewind.c, state_compress() and
 * state_decompress(), rewritten in portable C: counts written byte by
 * byte, memory from the caller; docs/research/phase-9.md, D18, D31).
 */
#include "rewind.h"

#include <string.h>

#define RUN_MAX 0xFFFFu

size_t gbf_rewind_overhead(size_t state_size, size_t max_frames)
{
    return max_frames * sizeof(gbf_rewind_record) + state_size;
}

int gbf_rewind_init(gbf_rewind *rw, void *memory, size_t memory_size,
                    size_t state_size, size_t max_frames)
{
    size_t overhead;

    if (state_size == 0u || max_frames == 0u
        || max_frames > (size_t)-1 / sizeof(gbf_rewind_record) / 2u)
        return -1;
    overhead = gbf_rewind_overhead(state_size, max_frames);
    if (overhead < state_size || memory_size < overhead
        || memory_size - overhead < state_size)
        return -1;
    /* The records first: memory is aligned for any object type. */
    rw->records = memory;
    rw->scratch = (uint8_t *)memory + max_frames * sizeof(gbf_rewind_record);
    rw->data = rw->scratch + state_size;
    rw->data_size = memory_size - overhead;
    rw->state_size = state_size;
    rw->max_frames = max_frames;
    gbf_rewind_clear(rw);
    return 0;
}

void gbf_rewind_clear(gbf_rewind *rw)
{
    rw->first = 0;
    rw->count = 0;
}

size_t gbf_rewind_count(const gbf_rewind *rw)
{
    return rw->count;
}

static gbf_rewind_record *record(gbf_rewind *rw, size_t i)
{
    return &rw->records[(rw->first + i) % rw->max_frames];
}

static gbf_rewind_record *newest(gbf_rewind *rw)
{
    return record(rw, rw->count - 1u);
}

/* The key frame the newest frame belongs to. */
static const gbf_rewind_record *newest_key(gbf_rewind *rw)
{
    return record(rw, rw->count - 1u - newest(rw)->seq);
}

/* Drops the oldest sequence: its key and the differences after it. */
static void drop_oldest_sequence(gbf_rewind *rw)
{
    do {
        rw->first = (rw->first + 1u) % rw->max_frames;
        rw->count--;
    } while (rw->count > 0u && record(rw, 0)->seq != 0u);
}

/* The number of frames in the newest sequence. */
static size_t newest_sequence_length(gbf_rewind *rw)
{
    return (size_t)newest(rw)->seq + 1u;
}

static void put16(uint8_t *out, size_t v)
{
    out[0] = (uint8_t)(v & 0xFFu);
    out[1] = (uint8_t)((v >> 8) & 0xFFu);
}

static size_t get16(const uint8_t *in)
{
    return (size_t)in[0] | ((size_t)in[1] << 8);
}

/* Writes state as a difference from key into out, of at most cap bytes.
 * Returns its length, or 0 when it does not fit. */
static size_t encode(const uint8_t *key, const uint8_t *state, size_t n,
                     uint8_t *out, size_t cap)
{
    size_t pos = 0, o = 0;

    while (pos < n) {
        size_t run = 0;

        while (pos + run < n && run < RUN_MAX
               && key[pos + run] == state[pos + run])
            run++;
        if (cap - o < 2u)
            return 0;
        put16(out + o, run);
        o += 2u;
        pos += run;
        run = 0;
        while (pos + run < n && run < RUN_MAX
               && key[pos + run] != state[pos + run])
            run++;
        if (cap - o < 2u + run)
            return 0;
        put16(out + o, run);
        memcpy(out + o + 2u, state + pos, run);
        o += 2u + run;
        pos += run;
    }
    return o;
}

/* Rebuilds into state a difference of length bytes from key. A
 * difference this file wrote always fits; the bounds are checked anyway. */
static void decode(const uint8_t *key, const uint8_t *diff, size_t length,
                   uint8_t *state, size_t n)
{
    size_t pos = 0, i = 0;

    memcpy(state, key, n);
    while (pos < n && length - i >= 2u) {
        size_t run = get16(diff + i);
        i += 2u;
        pos += run < n - pos ? run : n - pos;
        if (length - i < 2u)
            break;
        run = get16(diff + i);
        i += 2u;
        if (run > n - pos || run > length - i)
            break;
        memcpy(state + pos, diff + i, run);
        i += run;
        pos += run;
    }
}

/* Where a record of length bytes goes, dropping the oldest sequences as
 * needed. Returns its offset, or (size_t)-1 when even the newest
 * sequence had to go (the caller then stores a key frame in an empty
 * buffer). */
static size_t make_room(gbf_rewind *rw, size_t length, int keep_newest)
{
    for (;;) {
        size_t tail, head;
        const gbf_rewind_record *last;

        if (rw->count == 0u)
            return 0;
        if (rw->count < rw->max_frames) {
            last = newest(rw);
            tail = record(rw, 0)->offset;
            head = last->offset + last->length;
            if (last->offset >= tail) { /* not wrapped */
                if (rw->data_size - head >= length)
                    return head;
                if (tail >= length)
                    return 0;
            } else if (tail - head >= length) {
                return head;
            }
        }
        if (keep_newest && newest_sequence_length(rw) == rw->count)
            return (size_t)-1;
        drop_oldest_sequence(rw);
    }
}

void gbf_rewind_push(gbf_rewind *rw, const uint8_t *state)
{
    size_t length = rw->state_size, offset;
    uint32_t seq = 0;
    const uint8_t *bytes = state;
    gbf_rewind_record *r;

    if (rw->count > 0u && newest(rw)->seq < GBF_REWIND_PER_KEY) {
        const gbf_rewind_record *key = newest_key(rw);
        size_t diff = encode(rw->data + key->offset, state, rw->state_size,
                             rw->scratch, rw->state_size - 1u);
        if (diff > 0u) {
            length = diff;
            seq = newest(rw)->seq + 1u;
            bytes = rw->scratch;
        }
    }
    offset = make_room(rw, length, seq != 0u);
    if (offset == (size_t)-1) { /* the key went: start again with one */
        gbf_rewind_clear(rw);
        length = rw->state_size;
        seq = 0;
        bytes = state;
        offset = 0;
    }
    memmove(rw->data + offset, bytes, length);
    r = &rw->records[(rw->first + rw->count) % rw->max_frames];
    r->offset = offset;
    r->length = length;
    r->seq = seq;
    rw->count++;
}

int gbf_rewind_pop(gbf_rewind *rw, uint8_t *state)
{
    const gbf_rewind_record *r;

    if (rw->count == 0u)
        return 0;
    r = newest(rw);
    if (r->seq == 0u) {
        memcpy(state, rw->data + r->offset, rw->state_size);
    } else {
        const gbf_rewind_record *key = newest_key(rw);
        decode(rw->data + key->offset, rw->data + r->offset, r->length, state,
               rw->state_size);
    }
    rw->count--;
    return 1;
}
