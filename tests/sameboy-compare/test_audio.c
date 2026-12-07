/*
 * Unit tests for the audio stream comparison of tools/sameboy-compare
 * (tools/sameboy-compare/audio.c; docs/research/phase-8.md, D21): on
 * synthetic streams, a change altered at entry N is reported at N, with
 * the writes before it, and identical streams report nothing, as the
 * trace comparator's tests do (test_compare.c).
 */
#include "audio.h"
#include "gbt.h"

#include <stdint.h>
#include <string.h>

/* A synthetic stream: CH1 to CH4 stepping through levels, NR50, NR51
 * and the DAC mask changing now and then, 2 clocks apart. */
static void feed(gbsc_audio_log *log, unsigned n, unsigned alter)
{
    unsigned i;

    for (i = 0; i < n; i++) {
        uint64_t clock = 100u + 2u * i;
        unsigned what = i % 7u;
        uint8_t value = (uint8_t)(1u + (i / 7u) % 15u);
        if (i == alter)
            value ^= 0x40u;
        gbsc_audio_log_push(log, clock, what, value);
    }
}

static void test_identical_streams(gbt_ctx *t)
{
    gbsc_audio_log a, b;
    gbsc_audio_event x = {0, 0, 0}, y = {0, 0, 0};
    uint64_t index = 0;

    gbsc_audio_log_init(&a);
    gbsc_audio_log_init(&b);
    feed(&a, 1000u, 1000u);
    feed(&b, 1000u, 1000u);
    GBT_CHECK(t, a.count == 1000u);
    GBT_CHECK(t, gbsc_audio_compare(&a, &b, UINT64_MAX, &index, &x, &y)
                     == GBSC_AUDIO_SAME);
    GBT_CHECK(t, a.count == 0u && b.count == 0u);
    GBT_CHECK(t, a.total == 1000u && b.total == 1000u);
    GBT_CHECK(t, a.hash == b.hash);
    gbsc_audio_log_free(&a);
    gbsc_audio_log_free(&b);
}

/* A change altered at entry N is reported at N, with both sides' changes,
 * across compare calls that each cover part of the run. */
static void test_altered_entry(gbt_ctx *t)
{
    static const unsigned at[] = {0u, 1u, 6u, 7u, 500u, 999u};
    unsigned k;

    for (k = 0; k < sizeof at / sizeof at[0]; k++) {
        gbsc_audio_log a, b;
        gbsc_audio_event x = {0, 0, 0}, y = {0, 0, 0};
        uint64_t index = 0, end;
        gbsc_audio_status st = GBSC_AUDIO_SAME;

        gbsc_audio_log_init(&a);
        gbsc_audio_log_init(&b);
        feed(&a, 1000u, 1000u);
        feed(&b, 1000u, at[k]);
        /* In ten slices, as the tool compares frame by frame. */
        for (end = 300u; end <= 2300u && st == GBSC_AUDIO_SAME; end += 200u)
            st = gbsc_audio_compare(&a, &b, end, &index, &x, &y);
        GBT_CHECK(t, st == GBSC_AUDIO_DIFFERS);
        GBT_CHECK(t, index == at[k]);
        GBT_CHECK(t, x.clock == 100u + 2u * at[k]);
        GBT_CHECK(t, x.clock == y.clock && x.what == y.what);
        GBT_CHECK(t, (x.value ^ y.value) == 0x40u);
        gbsc_audio_log_free(&a);
        gbsc_audio_log_free(&b);
    }
}

/* A change at another clock, a missing change and an extra one. */
static void test_shifted_missing_extra(gbt_ctx *t)
{
    gbsc_audio_log a, b;
    gbsc_audio_event x = {0, 0, 0}, y = {0, 0, 0};
    uint64_t index = 0;

    gbsc_audio_log_init(&a);
    gbsc_audio_log_init(&b);
    gbsc_audio_log_push(&a, 10u, 0u, 5u);
    gbsc_audio_log_push(&a, 20u, 1u, 5u);
    gbsc_audio_log_push(&b, 10u, 0u, 5u);
    gbsc_audio_log_push(&b, 22u, 1u, 5u);
    GBT_CHECK(t, gbsc_audio_compare(&a, &b, 100u, &index, &x, &y)
                     == GBSC_AUDIO_DIFFERS);
    GBT_CHECK(t, index == 1u && x.clock == 20u && y.clock == 22u);
    gbsc_audio_log_free(&a);
    gbsc_audio_log_free(&b);

    /* b lacks the second change: reported with no event on b's side. */
    gbsc_audio_log_init(&a);
    gbsc_audio_log_init(&b);
    gbsc_audio_log_push(&a, 10u, 0u, 5u);
    gbsc_audio_log_push(&a, 20u, 1u, 5u);
    gbsc_audio_log_push(&b, 10u, 0u, 5u);
    GBT_CHECK(t, gbsc_audio_compare(&a, &b, 100u, &index, &x, &y)
                     == GBSC_AUDIO_DIFFERS);
    GBT_CHECK(t, index == 1u && x.clock == 20u && y.clock == UINT64_MAX);
    /* ... unless it lies past the clock both sides have reached. */
    gbsc_audio_log_free(&a);
    gbsc_audio_log_free(&b);
    gbsc_audio_log_init(&a);
    gbsc_audio_log_init(&b);
    gbsc_audio_log_push(&a, 10u, 0u, 5u);
    gbsc_audio_log_push(&a, 20u, 1u, 5u);
    gbsc_audio_log_push(&b, 10u, 0u, 5u);
    GBT_CHECK(t, gbsc_audio_compare(&a, &b, 20u, &index, &x, &y)
                     == GBSC_AUDIO_SAME);
    GBT_CHECK(t, a.count == 1u && b.count == 0u);
    gbsc_audio_log_free(&a);
    gbsc_audio_log_free(&b);
}

/* A value equal to the current one is no change; an unknown what is
 * dropped; every value starts at 0 (gb.h). */
static void test_no_change(gbt_ctx *t)
{
    gbsc_audio_log a;

    gbsc_audio_log_init(&a);
    gbsc_audio_log_push(&a, 4u, 2u, 0u);
    gbsc_audio_log_push(&a, 6u, 2u, 3u);
    gbsc_audio_log_push(&a, 8u, 2u, 3u);
    gbsc_audio_log_push(&a, 8u, GBSC_AUDIO_WHAT_COUNT, 3u);
    GBT_CHECK(t, a.count == 1u);
    GBT_CHECK(t, a.events[0].clock == 6u && a.events[0].value == 3u);
    gbsc_audio_log_free(&a);
}

/* Two empty streams, as when neither core has changed anything yet (the
 * first frames of a ROM with no boot ROM chime): the same, nothing
 * dropped from logs that hold nothing. */
static void test_empty_streams(gbt_ctx *t)
{
    gbsc_audio_log a, b;
    gbsc_audio_event x = {0, 0, 0}, y = {0, 0, 0};
    uint64_t index = 0;

    gbsc_audio_log_init(&a);
    gbsc_audio_log_init(&b);
    GBT_CHECK(t, gbsc_audio_compare(&a, &b, 70224u, &index, &x, &y)
                     == GBSC_AUDIO_SAME);
    GBT_CHECK(t, a.count == 0u && b.count == 0u);
    gbsc_audio_log_free(&a);
    gbsc_audio_log_free(&b);
}

/* The hash of one change, once compared equal with its twin. */
static uint64_t hash_of(uint64_t clock, unsigned what, uint8_t value)
{
    gbsc_audio_log a, b;
    gbsc_audio_event x, y;
    uint64_t index = 0, hash;

    gbsc_audio_log_init(&a);
    gbsc_audio_log_init(&b);
    gbsc_audio_log_push(&a, clock, what, value);
    gbsc_audio_log_push(&b, clock, what, value);
    (void)gbsc_audio_compare(&a, &b, UINT64_MAX, &index, &x, &y);
    hash = a.hash;
    gbsc_audio_log_free(&a);
    gbsc_audio_log_free(&b);
    return hash;
}

/* The hash depends on every field of every change. */
static void test_hash(gbt_ctx *t)
{
    uint64_t a = hash_of(10u, 0u, 5u), b = hash_of(12u, 0u, 5u),
             c = hash_of(10u, 1u, 5u), d = hash_of(10u, 0u, 6u);

    GBT_CHECK(t, a != b && a != c && a != d && b != c && b != d && c != d);
}

/* Changes at one clock count by their net value: neither the order they
 * came in (an NR52 power-off clears NR50, NR51 and the DACs at once, Blargg
 * dmg_sound 08 and 11) nor a change undone at that clock shows, since gb.h
 * fixes neither and SameBoy, sampled once per APU cycle, cannot see them
 * (sameboy_side.h). */
static void test_same_clock(gbt_ctx *t)
{
    gbsc_audio_log a, b;
    gbsc_audio_event x = {0, 0, 0}, y = {0, 0, 0};
    uint64_t index = 0;

    /* Another order at one clock. */
    gbsc_audio_log_init(&a);
    gbsc_audio_log_init(&b);
    gbsc_audio_log_push(&a, 10u, 5u, 0xF3u);
    gbsc_audio_log_push(&a, 10u, 4u, 0x77u);
    gbsc_audio_log_push(&a, 10u, 0u, 8u);
    gbsc_audio_log_push(&b, 10u, 0u, 8u);
    gbsc_audio_log_push(&b, 10u, 4u, 0x77u);
    gbsc_audio_log_push(&b, 10u, 5u, 0xF3u);
    GBT_CHECK(t, gbsc_audio_compare(&a, &b, UINT64_MAX, &index, &x, &y)
                     == GBSC_AUDIO_SAME);
    GBT_CHECK(t, a.total == 3u);
    gbsc_audio_log_free(&a);
    gbsc_audio_log_free(&b);

    /* Two values at one clock: the last counts. A change undone at its
     * clock is none, even after a change of another what. */
    gbsc_audio_log_init(&a);
    gbsc_audio_log_init(&b);
    gbsc_audio_log_push(&a, 10u, 0u, 5u);
    gbsc_audio_log_push(&a, 10u, 0u, 7u);
    gbsc_audio_log_push(&a, 12u, 1u, 3u);
    gbsc_audio_log_push(&a, 12u, 2u, 4u);
    gbsc_audio_log_push(&a, 12u, 1u, 0u);
    gbsc_audio_log_push(&b, 10u, 0u, 7u);
    gbsc_audio_log_push(&b, 12u, 2u, 4u);
    GBT_CHECK(t, gbsc_audio_compare(&a, &b, UINT64_MAX, &index, &x, &y)
                     == GBSC_AUDIO_SAME);
    GBT_CHECK(t, a.total == 2u);
    gbsc_audio_log_free(&a);
    gbsc_audio_log_free(&b);

    /* Undone at a later clock, it is two changes. */
    gbsc_audio_log_init(&a);
    gbsc_audio_log_init(&b);
    gbsc_audio_log_push(&a, 10u, 0u, 5u);
    gbsc_audio_log_push(&a, 12u, 0u, 0u);
    GBT_CHECK(t, gbsc_audio_compare(&a, &b, UINT64_MAX, &index, &x, &y)
                     == GBSC_AUDIO_DIFFERS);
    GBT_CHECK(t, index == 0u && x.clock == 10u && y.clock == UINT64_MAX);
    gbsc_audio_log_free(&a);
    gbsc_audio_log_free(&b);
}

static void collect(void *user, const char *line)
{
    char *out = user;

    strcat(out, line);
    strcat(out, "\n");
}

/* The writes before the differing change, oldest first, the last
 * GBSC_AUDIO_SHOWN of them, however many came after it in the frame
 * being compared. */
static void test_writes(gbt_ctx *t)
{
    static char out[4096];
    gbsc_audio_log a;
    unsigned i;

    gbsc_audio_log_init(&a);
    for (i = 0; i < 40u; i++)
        gbsc_audio_log_write(&a, 100u + i, (uint16_t)(0xFF10u + i), (uint8_t)i);
    out[0] = '\0';
    gbsc_audio_report_writes(&a, 118u, collect, out);
    GBT_CHECK(t, strstr(out, "$FF11") == NULL);
    GBT_CHECK(t, strstr(out, "  $FF12 <- $02 at 102\n") == out);
    GBT_CHECK(t, strstr(out, "$FF21 <- $11 at 117\n") != NULL);
    GBT_CHECK(t, strstr(out, "$FF22") == NULL);
    GBT_CHECK(t, strcmp(gbsc_audio_what_name(5u), "NR51") == 0);
    GBT_CHECK(t, strcmp(gbsc_audio_what_name(7u), "?") == 0);
    gbsc_audio_log_free(&a);
}

int main(void)
{
    static const gbt_case cases[] = {
        {"identical_streams", test_identical_streams},
        {"altered_entry", test_altered_entry},
        {"shifted_missing_extra", test_shifted_missing_extra},
        {"no_change", test_no_change},
        {"empty_streams", test_empty_streams},
        {"hash", test_hash},
        {"same_clock", test_same_clock},
        {"writes", test_writes},
    };
    return gbt_run(cases, GBT_COUNT(cases));
}
