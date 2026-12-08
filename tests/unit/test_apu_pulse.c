/*
 * The pulse channels and their envelope (docs/research/phase-8.md, M3, M6,
 * D22 fourth step), and the mix reported through gb_callbacks.audio (D13),
 * through the public API.
 *
 * Each case runs LD A,n / LDH (r),A pairs from $0100 with no boot ROM, so
 * the APU starts as the boot ROM leaves it (D15), then loops on JR -2 and
 * records every report of the audio callback. CH2 is used: the boot ROM
 * leaves it off, with its duty position at 0, and it has no sweep. The
 * clocks are those SameBoy gives the same changes (tools/sameboy-compare,
 * sameboy_audio_apu-pulse, which compares the same mechanisms at every
 * M-cycle).
 */
#include "gb/gb.h"

#include <stdlib.h>
#include <string.h>

#include "gbt.h"

#define ROM_SIZE   0x8000u
#define MAX_EVENTS 32768u
#define NR21       0x16u
#define NR22       0x17u
#define NR23       0x18u
#define NR24       0x19u
#define NR50       0x24u
#define NR51       0x25u
#define NR52       0x26u

typedef struct event {
    uint64_t clock;
    gb_audio_what what;
    uint8_t value;
} event;

typedef struct bench {
    void *memory;
    gb_core_t *gb;
    uint8_t rom[ROM_SIZE];
    event events[MAX_EVENTS];
    size_t count;
    int out_of_order;
} bench;

typedef struct write {
    uint8_t reg; /* low byte of $FF10-$FF3F */
    uint8_t value;
} write;

static void on_audio(void *user, uint64_t clock, gb_audio_what what,
                     uint8_t value)
{
    bench *b = user;

    if (b->count > 0 && clock < b->events[b->count - 1].clock)
        b->out_of_order = 1;
    if (b->count < MAX_EVENTS) {
        b->events[b->count].clock = clock;
        b->events[b->count].what = what;
        b->events[b->count].value = value;
        b->count++;
    }
}

static bench *bench_new(void)
{
    bench *b = calloc(1, sizeof *b);
    gb_callbacks cb;

    if (b == NULL)
        abort();
    b->memory = malloc(gb_core_size());
    if (b->memory == NULL
        || gb_init(b->memory, gb_core_size(), GB_MODEL_DMG_B, &b->gb) != GB_OK
        || gb_load_rom(b->gb, b->rom, sizeof b->rom) != GB_OK)
        abort();
    memset(&cb, 0, sizeof cb);
    cb.user = b;
    cb.audio = on_audio;
    gb_set_callbacks(b->gb, &cb);
    return b;
}

static void bench_free(bench *b)
{
    free(b->memory);
    free(b);
}

/* Runs the writes from $0100 after a reset, then JR -2 until `clocks`
 * have run. Each write takes 5 M-cycles, its store in the last. */
static void run(bench *b, const write *w, size_t n, uint64_t clocks)
{
    size_t i, pc = 0x0100u;

    memset(b->rom, 0, sizeof b->rom);
    for (i = 0; i < n; i++) {
        b->rom[pc++] = 0x3Eu; /* LD A,n */
        b->rom[pc++] = w[i].value;
        b->rom[pc++] = 0xE0u; /* LDH (n),A */
        b->rom[pc++] = w[i].reg;
    }
    b->rom[pc++] = 0x18u; /* JR -2 */
    b->rom[pc] = 0xFEu;
    b->count = 0;
    b->out_of_order = 0;
    gb_reset(b->gb);
    while (gb_clock_count(b->gb) < clocks)
        gb_step(b->gb);
}

/* The clock of the first report of what with value, after index from;
 * UINT64_MAX if none. */
static uint64_t first(const bench *b, size_t from, gb_audio_what what,
                      uint8_t value)
{
    size_t i;

    for (i = from; i < b->count; i++)
        if (b->events[i].what == what && b->events[i].value == value)
            return b->events[i].clock;
    return UINT64_MAX;
}

/* gb_reset() without a boot ROM reports, at clock 0, what the post-boot
 * state holds: NR50 $77, NR51 $F3 and CH1's DAC on, CH1 at level 0 (its
 * envelope ran down to 0; D15, SameBoy's dump at $0100). gb.h: every value
 * starts at 0 and only changes are reported. */
static void test_reset_reports(gbt_ctx *t)
{
    bench *b = bench_new();

    run(b, NULL, 0, 0);
    GBT_CHECK(t, b->count == 3u);
    GBT_CHECK(t, b->events[0].clock == 0u);
    GBT_CHECK(t, first(b, 0, GB_AUDIO_NR50, 0x77u) == 0u);
    GBT_CHECK(t, first(b, 0, GB_AUDIO_NR51, 0xF3u) == 0u);
    GBT_CHECK(t, first(b, 0, GB_AUDIO_DACS, 0x01u) == 0u);
    bench_free(b);
}

/* gb.h: gb_reset() and a successful gb_load_rom() start every value at
 * 0 again and report what is not 0, though the frontend saw the same
 * values before: after a run that wrote NR50 $00 and NR51 $00, a reset
 * reports the post-boot $77 and $F3, and loading a ROM after a reset
 * reports them once more. */
static void test_reset_and_load_report_again(gbt_ctx *t)
{
    bench *b = bench_new();
    static const write w[] = {{NR50, 0x00u}, {NR51, 0x00u}};

    run(b, w, 2, 200u);
    GBT_CHECK(t, first(b, 0, GB_AUDIO_NR50, 0x00u) != UINT64_MAX);
    run(b, NULL, 0, 0);
    GBT_CHECK(t, first(b, 0, GB_AUDIO_NR50, 0x77u) == 0u);
    GBT_CHECK(t, first(b, 0, GB_AUDIO_NR51, 0xF3u) == 0u);
    b->count = 0;
    GBT_CHECK(t, gb_load_rom(b->gb, b->rom, sizeof b->rom) == GB_OK);
    GBT_CHECK(t, first(b, 0, GB_AUDIO_NR50, 0x77u) != UINT64_MAX);
    GBT_CHECK(t, first(b, 0, GB_AUDIO_NR51, 0xF3u) != UINT64_MAX);
    GBT_CHECK(t, first(b, 0, GB_AUDIO_DACS, 0x01u) != UINT64_MAX);
    bench_free(b);
}

/* A trigger from off loads the duty countdown with (period ^ $7FF) * 2
 * + 6 - lf_div (lf_div is 1 after the boot ROM), and the channel feeds
 * nothing new before its first step (SameBoy GB_apu_write(), NRx4: delay 6 -
 * lf_div; Pan Docs, "Obscure Behavior": the first step comes late). Period $7FF
 * steps every 2 APU cycles (4 clocks). With duty 75% (Pan Docs, "Sound Channel
 * 1": 0,1,1,1,1,1,1,0) from position 0, step 1 is high: level 15 comes
 * 5 APU cycles (10 clocks) after the trigger's write; position 7 is low,
 * six steps (24 clocks) on. The marker, NR50 $76, is reported at its own
 * write, 5 M-cycles (20 clocks) before the trigger's. */
static void test_trigger_first_step(gbt_ctx *t)
{
    bench *b = bench_new();
    static const write w[] = {{NR21, 0xC0u},
                              {NR22, 0xF0u},
                              {NR23, 0xFFu},
                              {NR50, 0x76u},
                              {NR24, 0x87u}};
    uint64_t marker, trigger;

    run(b, w, 5, 400u);
    marker = first(b, 0, GB_AUDIO_NR50, 0x76u);
    trigger = marker + 20u;
    GBT_CHECK(t, first(b, 0, GB_AUDIO_CH2, 15u) == trigger + 2u * 5u);
    GBT_CHECK(t, first(b, 0, GB_AUDIO_CH2, 0u) == trigger + 2u * 5u + 24u);
    bench_free(b);
}

/* Retriggered while it plays, the first step comes 2 APU cycles sooner
 * than from off (SameBoy: "if already active, sound starts 2 (2MHz) ticks
 * earlier", delay 4 - lf_div): level 15 comes 3 APU cycles (6 clocks)
 * after the second trigger's write, against 5 from off. */
static void test_retrigger_is_sooner(gbt_ctx *t)
{
    bench *b = bench_new();
    static const write w[] = {{NR21, 0x00u}, {NR22, 0xF0u}, {NR23, 0x00u},
                              {NR24, 0x87u}, {NR21, 0xC0u}, {NR23, 0xFFu},
                              {NR50, 0x76u}, {NR24, 0x87u}};
    uint64_t trigger;

    /* Duty 12.5% and period $700 keep the channel low across the first
     * trigger: its first step is 517 APU cycles away. */
    run(b, w, 8, 600u);
    trigger = first(b, 0, GB_AUDIO_NR50, 0x76u) + 20u;
    GBT_CHECK(t, first(b, 0, GB_AUDIO_CH2, 15u) == trigger + 2u * 3u);
    bench_free(b);
}

/* The duty waveforms (Pan Docs, "Sound Channel 1", NR11): with period
 * $700 a step is 512 APU cycles, 1,024 clocks; 12.5% is high one step in
 * eight, 50% four, 75% six. */
static void test_duty_waveforms(gbt_ctx *t)
{
    static const struct {
        uint8_t nr21;
        uint64_t high, low;
    } duty[] = {
        {0x00u, 1024u, 7168u}, {0x80u, 4096u, 4096u}, {0xC0u, 6144u, 2048u}};
    bench *b = bench_new();
    size_t d;

    for (d = 0; d < sizeof duty / sizeof duty[0]; d++) {
        const write w[] = {
            {NR21, duty[d].nr21}, {NR22, 0xF0u}, {NR23, 0x00u}, {NR24, 0x87u}};
        uint64_t rise[2] = {0u, 0u}, fall = 0u;
        size_t i, rises = 0;

        run(b, w, 4, 40000u);
        for (i = 0; i < b->count && rises < 2u; i++) {
            if (b->events[i].what != GB_AUDIO_CH2)
                continue;
            if (b->events[i].value == 15u)
                rise[rises++] = b->events[i].clock;
            else if (rises == 1u)
                fall = b->events[i].clock;
        }
        GBT_CHECK(t, rises == 2u);
        GBT_CHECK(t, fall - rise[0] == duty[d].high);
        GBT_CHECK(t, rise[1] - fall == duty[d].low);
    }
    bench_free(b);
}

/* Collects the distinct non-zero levels of CH2, in order. */
static size_t levels(const bench *b, uint8_t *out, size_t max)
{
    size_t i, n = 0;

    for (i = 0; i < b->count && n < max; i++)
        if (b->events[i].what == GB_AUDIO_CH2 && b->events[i].value != 0u
            && (n == 0 || out[n - 1] != b->events[i].value))
            out[n++] = b->events[i].value;
    return n;
}

/* The envelope (Pan Docs, "Sound Channel 1", NR12): pace 1 steps the
 * volume once per 64 Hz tick, 65,536 clocks (period $7FF: a high step
 * every 32 clocks, so each level shows within 32 clocks of its tick); down from
 * 15 it reaches 12 after three ticks. Up from 15 it stays there (SameBoy
 * set_envelope_clock(): the volume at its end locks the envelope). */
static void test_envelope(gbt_ctx *t)
{
    bench *b = bench_new();
    static const write down[] = {
        {NR21, 0xC0u}, {NR22, 0xF1u}, {NR23, 0xFFu}, {NR24, 0x87u}};
    static const write up[] = {
        {NR21, 0xC0u}, {NR22, 0xF9u}, {NR23, 0xFFu}, {NR24, 0x87u}};
    uint8_t seen[8] = {0u, 0u, 0u, 0u, 0u, 0u, 0u, 0u};
    size_t n;

    run(b, down, 4, 3u * 65536u + 40000u);
    n = levels(b, seen, sizeof seen);
    GBT_CHECK(t, n == 4u);
    GBT_CHECK(t, seen[0] == 15u && seen[1] == 14u && seen[2] == 13u
                     && seen[3] == 12u);
    GBT_CHECK(t, first(b, 0, GB_AUDIO_CH2, 13u) - first(b, 0, GB_AUDIO_CH2, 14u)
                     == 65536u);
    run(b, up, 4, 3u * 65536u);
    n = levels(b, seen, sizeof seen);
    GBT_CHECK(t, n == 1u && seen[0] == 15u);
    bench_free(b);
}

/* A DMG NRx2 write while the channel plays ("zombie mode", Pan Docs,
 * "Obscure Behavior"; SameBoy nrx2_glitch(), through $FF first): from $80
 * (volume 8, down, pace 0) to $87, the old pace 0 adds 1 and the direction
 * stays: volume 9, held until pace 7's first tick. */
static void test_zombie_write(gbt_ctx *t)
{
    bench *b = bench_new();
    static const write w[] = {{NR21, 0xC0u},
                              {NR22, 0x80u},
                              {NR23, 0xFFu},
                              {NR24, 0x87u},
                              {NR22, 0x87u}};
    uint8_t seen[4] = {0u, 0u, 0u, 0u};

    run(b, w, 5, 2000u);
    GBT_CHECK(t, levels(b, seen, sizeof seen) == 2u);
    GBT_CHECK(t, seen[0] == 8u && seen[1] == 9u);
    bench_free(b);
}

/* Turning the APU off feeds every DAC 0 and clears NR50, NR51 and the
 * DACs (SameBoy GB_apu_write(), NR52 case): all reported at the write. */
static void test_power_off_reports(gbt_ctx *t)
{
    bench *b = bench_new();
    static const write w[] = {{NR21, 0xC0u},
                              {NR22, 0xF0u},
                              {NR23, 0xFFu},
                              {NR24, 0x87u},
                              {NR52, 0x00u}};
    uint64_t off;

    run(b, w, 5, 1000u);
    off = first(b, 0, GB_AUDIO_NR50, 0x00u);
    GBT_CHECK(t, off != UINT64_MAX);
    GBT_CHECK(t, first(b, 0, GB_AUDIO_NR51, 0x00u) == off);
    GBT_CHECK(t, first(b, 0, GB_AUDIO_DACS, 0x00u) == off);
    GBT_CHECK(t, b->events[b->count - 1].clock == off);
    GBT_CHECK(t, first(b, 3, GB_AUDIO_CH2, 0u) <= off);
    bench_free(b);
}

/* A DAC turned off holds its last level (SameBoy update_sample(): with
 * the DAC off it feeds samples[] again), and turning the APU off then
 * clears samples[] with the rest of the state (GB_apu_write(), NR52
 * case, memset), so the level falls to 0 at the write even though the
 * DAC was already off. The NR22 $00 write lands on a high duty step. */
static void test_power_off_after_dac_off(gbt_ctx *t)
{
    bench *b = bench_new();
    static const write w[] = {{NR21, 0xC0u}, {NR22, 0xF0u}, {NR23, 0xFFu},
                              {NR24, 0x87u}, {NR22, 0x00u}, {NR52, 0x00u}};
    uint64_t dac_off, off;
    size_t i;
    uint8_t held = 0u;

    run(b, w, 6, 1000u);
    for (i = 0; i < b->count; i++) /* the first CH2 DAC on */
        if (b->events[i].what == GB_AUDIO_DACS && b->events[i].value == 3u)
            break;
    dac_off = first(b, i, GB_AUDIO_DACS, 0x01u);
    off = first(b, 0, GB_AUDIO_NR50, 0x00u);
    for (i = 0; i < b->count; i++)
        if (b->events[i].what == GB_AUDIO_CH2 && b->events[i].clock <= dac_off)
            held = b->events[i].value;
    GBT_CHECK(t, held == 15u);
    GBT_CHECK(t, dac_off != UINT64_MAX && off > dac_off);
    for (i = b->count; i-- > 0u;)
        if (b->events[i].what == GB_AUDIO_CH2)
            break;
    GBT_CHECK(t, b->events[i].value == 0u && b->events[i].clock == off);
    bench_free(b);
}

/* Both pulse channels playing at different periods: the callback is
 * called in clock order (gb.h), though one run of the APU steps both. */
static void test_reports_in_clock_order(gbt_ctx *t)
{
    bench *b = bench_new();
    static const write w[] = {{0x11u, 0x80u}, {0x12u, 0xF0u}, {0x13u, 0xF0u},
                              {0x14u, 0x87u}, {NR21, 0x80u},  {NR22, 0xF0u},
                              {NR23, 0xE7u},  {NR24, 0x87u}};

    run(b, w, 8, 70224u);
    GBT_CHECK(t, b->count > 100u);
    GBT_CHECK(t, !b->out_of_order);
    bench_free(b);
}

int main(void)
{
    static const gbt_case cases[] = {
        {"gb_reset() reports the post-boot mix", test_reset_reports},
        {"gb_reset() and gb_load_rom() report the mix again",
         test_reset_and_load_report_again},
        {"a trigger's first duty step", test_trigger_first_step},
        {"power-off after a DAC off reports 0", test_power_off_after_dac_off},
        {"a retrigger's first step is 2 APU cycles sooner",
         test_retrigger_is_sooner},
        {"the duty waveforms", test_duty_waveforms},
        {"the envelope steps and locks", test_envelope},
        {"a DMG NRx2 write while playing", test_zombie_write},
        {"power-off reports a silent mix", test_power_off_reports},
        {"reports come in clock order", test_reports_in_clock_order},
    };

    return gbt_run(cases, GBT_COUNT(cases));
}
