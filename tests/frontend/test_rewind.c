/*
 * Unit tests of the rewind buffer (src/frontends/sdl3/loop/rewind.h;
 * docs/research/phase-9.md, D18, D31): frames come back newest first and
 * byte for byte, each stored as a difference from its key frame in
 * SameBoy's run-length layout (Core/rewind.c, state_compress()), a key
 * every GBF_REWIND_PER_KEY differences, and the oldest whole sequence goes
 * when the memory or the frame count runs out.
 */
#include "gbt.h"
#include "loop/rewind.h"

#include <stdlib.h>
#include <string.h>

/* A state that drifts slowly from frame to frame, as a Game Boy's does:
 * a few bytes change per frame. */
static void make_state(uint8_t *s, size_t n, unsigned frame)
{
    size_t i;

    memset(s, 0x5A, n);
    for (i = 0; i < 8u; i++)
        s[(frame * 31u + i * 7u) % n] = (uint8_t)(frame + i);
    s[0] = (uint8_t)frame;
    s[n - 1u] = (uint8_t)(frame >> 8);
}

typedef struct fixture {
    gbf_rewind rw;
    void *memory;
} fixture;

static int fixture_new(fixture *f, size_t memory_size, size_t state_size,
                       size_t max_frames)
{
    f->memory = malloc(memory_size);
    if (f->memory == NULL)
        return 0;
    return gbf_rewind_init(&f->rw, f->memory, memory_size, state_size,
                           max_frames)
           == 0;
}

static void test_frames_come_back_newest_first(gbt_ctx *t)
{
    enum { N = 1000, FRAMES = 600 };
    fixture f;
    uint8_t want[N], got[N];
    unsigned i;

    if (!GBT_CHECK(t, fixture_new(&f, 1u << 20, N, 1000)))
        return;
    for (i = 0; i < FRAMES; i++) {
        make_state(want, N, i);
        gbf_rewind_push(&f.rw, want);
    }
    GBT_CHECK(t, gbf_rewind_count(&f.rw) == FRAMES);
    for (i = FRAMES; i-- > 0;) {
        make_state(want, N, i);
        if (!GBT_CHECK(t, gbf_rewind_pop(&f.rw, got)))
            break;
        GBT_CHECK(t, memcmp(want, got, N) == 0);
    }
    GBT_CHECK(t, gbf_rewind_count(&f.rw) == 0u);
    GBT_CHECK(t, gbf_rewind_pop(&f.rw, got) == 0);
    free(f.memory);
}

/* A key, then GBF_REWIND_PER_KEY differences against it, then a key. */
static void test_a_key_every_255_differences(gbt_ctx *t)
{
    enum { N = 512 };
    fixture f;
    uint8_t s[N];
    unsigned i;

    if (!GBT_CHECK(t, fixture_new(&f, 1u << 20, N, 1000)))
        return;
    for (i = 0; i < 2u * (GBF_REWIND_PER_KEY + 1u) + 1u; i++) {
        make_state(s, N, i);
        gbf_rewind_push(&f.rw, s);
    }
    GBT_CHECK(t, f.rw.records[0].seq == 0u);
    GBT_CHECK(t, f.rw.records[0].length == N);
    GBT_CHECK(t, f.rw.records[1].seq == 1u);
    GBT_CHECK(t, f.rw.records[1].length < N);
    GBT_CHECK(t, f.rw.records[GBF_REWIND_PER_KEY].seq == GBF_REWIND_PER_KEY);
    GBT_CHECK(t, f.rw.records[GBF_REWIND_PER_KEY + 1u].seq == 0u);
    GBT_CHECK(t, f.rw.records[2u * (GBF_REWIND_PER_KEY + 1u)].seq == 0u);
    free(f.memory);
}

/* The difference against the key: an equal run, a differing run with its
 * bytes, each count 16 bits low byte first, and so on to the end. */
static void test_the_difference_layout(gbt_ctx *t)
{
    enum { N = 16 };
    fixture f;
    uint8_t key[N], next[N];
    const uint8_t *d;
    static const uint8_t want[] = {5, 0, 1, 0, 0xEE, 10, 0, 0, 0};

    if (!GBT_CHECK(t, fixture_new(&f, 4096, N, 8)))
        return;
    memset(key, 0x11, N);
    memcpy(next, key, N);
    next[5] = 0xEE;
    gbf_rewind_push(&f.rw, key);
    gbf_rewind_push(&f.rw, next);
    GBT_CHECK(t, f.rw.records[1].seq == 1u);
    GBT_CHECK(t, f.rw.records[1].length == sizeof want);
    d = f.rw.data + f.rw.records[1].offset;
    GBT_CHECK(t, memcmp(d, want, sizeof want) == 0);
    free(f.memory);
}

/* Runs longer than 16 bits split with an empty run of the other kind. */
static void test_long_runs_round_trip(gbt_ctx *t)
{
    enum { N = 200000 };
    fixture f;
    uint8_t *a = malloc(N), *b = malloc(N), *got = malloc(N);
    size_t i;

    if (!GBT_CHECK(t, a != NULL && b != NULL && got != NULL)
        || !GBT_CHECK(t, fixture_new(&f, 4u * N, N, 4))) {
        free(a);
        free(b);
        free(got);
        return;
    }
    memset(a, 0, N);
    memcpy(b, a, N);
    for (i = 70000; i < 140000; i++) /* a differing run over 65,535 */
        b[i] = (uint8_t)(i | 1u);
    b[N - 1u] = 9;
    gbf_rewind_push(&f.rw, a);
    gbf_rewind_push(&f.rw, b);
    GBT_CHECK(t, f.rw.records[1].seq == 1u);
    GBT_CHECK(t, gbf_rewind_pop(&f.rw, got) && memcmp(got, b, N) == 0);
    GBT_CHECK(t, gbf_rewind_pop(&f.rw, got) && memcmp(got, a, N) == 0);
    free(f.memory);
    free(a);
    free(b);
    free(got);
}

/* A frame that differs everywhere costs more as a difference than whole:
 * it is stored whole, as a new key. */
static void test_a_frame_unlike_its_key_starts_a_sequence(gbt_ctx *t)
{
    enum { N = 64 };
    fixture f;
    uint8_t a[N], b[N], got[N];

    if (!GBT_CHECK(t, fixture_new(&f, 4096, N, 8)))
        return;
    memset(a, 1, N);
    memset(b, 2, N);
    gbf_rewind_push(&f.rw, a);
    gbf_rewind_push(&f.rw, b);
    GBT_CHECK(t, f.rw.records[1].seq == 0u);
    GBT_CHECK(t, gbf_rewind_pop(&f.rw, got) && memcmp(got, b, N) == 0);
    GBT_CHECK(t, gbf_rewind_pop(&f.rw, got) && memcmp(got, a, N) == 0);
    free(f.memory);
}

/* The memory holds three keys: the oldest sequences go, whole, and the
 * frames left still come back right. */
static void test_the_oldest_sequence_goes_when_memory_runs_out(gbt_ctx *t)
{
    enum { N = 4000 };
    size_t memory = gbf_rewind_overhead(N, 2000) + 3u * N;
    fixture f;
    uint8_t want[N], got[N];
    unsigned i, last = 3000;

    if (!GBT_CHECK(t, fixture_new(&f, memory, N, 2000)))
        return;
    for (i = 0; i < last; i++) {
        make_state(want, N, i);
        gbf_rewind_push(&f.rw, want);
    }
    GBT_CHECK(t, gbf_rewind_count(&f.rw) > 0u);
    GBT_CHECK(t, gbf_rewind_count(&f.rw) < last);
    GBT_CHECK(t, f.rw.records[f.rw.first].seq == 0u);
    for (i = last; gbf_rewind_count(&f.rw) > 0u;) {
        i--;
        make_state(want, N, i);
        GBT_CHECK(t, gbf_rewind_pop(&f.rw, got));
        GBT_CHECK(t, memcmp(want, got, N) == 0);
    }
    free(f.memory);
}

/* The frame limit drops whole sequences too. */
static void test_the_frame_limit_drops_sequences(gbt_ctx *t)
{
    enum { N = 300 };
    fixture f;
    uint8_t want[N], got[N];
    unsigned i;

    if (!GBT_CHECK(t, fixture_new(&f, 1u << 20, N, 300)))
        return;
    for (i = 0; i < 1000u; i++) {
        make_state(want, N, i);
        gbf_rewind_push(&f.rw, want);
        if (!GBT_CHECK(t, gbf_rewind_count(&f.rw) <= 300u))
            break;
    }
    GBT_CHECK(t, f.rw.records[f.rw.first].seq == 0u);
    make_state(want, N, 999);
    GBT_CHECK(t, gbf_rewind_pop(&f.rw, got) && memcmp(want, got, N) == 0);
    free(f.memory);
}

static void test_init_refuses_too_little_memory(gbt_ctx *t)
{
    gbf_rewind rw;
    uint8_t memory[256];

    GBT_CHECK(t, gbf_rewind_init(&rw, memory, sizeof memory, 1000, 4) != 0);
    GBT_CHECK(t, gbf_rewind_init(&rw, memory, sizeof memory, 0, 4) != 0);
    GBT_CHECK(t, gbf_rewind_init(&rw, memory, sizeof memory, 16, 0) != 0);
}

int main(void)
{
    static const gbt_case cases[] = {
        {"frames come back newest first", test_frames_come_back_newest_first},
        {"a key every 255 differences", test_a_key_every_255_differences},
        {"the difference layout", test_the_difference_layout},
        {"long runs round trip", test_long_runs_round_trip},
        {"a frame unlike its key starts a sequence",
         test_a_frame_unlike_its_key_starts_a_sequence},
        {"the oldest sequence goes when memory runs out",
         test_the_oldest_sequence_goes_when_memory_runs_out},
        {"the frame limit drops sequences",
         test_the_frame_limit_drops_sequences},
        {"init refuses too little memory", test_init_refuses_too_little_memory},
    };
    return gbt_run(cases, GBT_COUNT(cases));
}
