/*
 * sameboy_side.c - SameBoy as one side of tools/sameboy-compare. See
 * sameboy_side.h.
 *
 * Builds as GNU C with GB_INTERNAL, like SameBoy's own Core (AGENTS.md,
 * rule 9: tools only). Everything is read through SameBoy's public API,
 * except two fields of the post-boot dump that have no accessor: the
 * internal DIV counter and IME. If a new pinned commit renames them, the
 * build fails, never a silent wrong value.
 *
 * CY (docs/research/phase-1.md, "D5 refined for gate criteria 4 and 5"):
 * GB_run() runs exactly one GB_cpu_run() and returns the time it took in
 * 8 MHz units, 2 per T-cycle at single speed (Core/timing.c,
 * GB_advance_cycles). Inside the call that fetches an opcode nothing
 * advances before the fetch, whose 4 T-cycles cycle_read() leaves pending,
 * and the execution callback runs right after it (Core/sm83_cpu.c). So at
 * the callback CY = (sum of earlier GB_run results) / 2 + 4. The one
 * assumption that can be observed, one callback per GB_run() at most, is
 * checked on every call.
 *
 * RTC (docs/research/phase-7.md, D3): SameBoy's MBC3 clock counts emulated
 * clocks (GB_RTC_MODE_ACCURATE, rtc_run(), Core/timing.c), never the host
 * clock, as gb-c's does.
 *
 * Joypad (docs/research/phase-6.md, D3): SameBoy's switch bounce and its
 * mask of opposing directions are turned off, as gb-c's core has neither;
 * bounce belongs to the switch, the mask to a frontend.
 */
#include "sameboy_side.h"

#include <Core/gb.h>

#include "power_on.h"
#include "script.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* gb-c's include/gb/gb.h is not included here: its GB_ names would clash
 * with SameBoy's. */
#define CLOCK_HZ 4194304u /* master clock (Pan Docs, "Timing") */

/* Default budget between entries. The first entry waits for the whole DMG
 * boot ROM, about 5.6 s of emulated time with its logo scroll and sound;
 * 10 s leaves room without hiding a lock-up for long. */
#define DEFAULT_BUDGET ((uint64_t)CLOCK_HZ * 10u)

const char gbsc_sameboy_commit[] = GBSC_SAMEBOY_COMMIT;

struct gbsc_sameboy {
    GB_gameboy_t gb;
    uint32_t pixels[256 * 224]; /* SameBoy writes pixels unconditionally */
    uint64_t ticks;             /* sum of GB_run results, 8 MHz units */
    uint64_t budget;
    uint64_t index;     /* entries recorded so far */
    uint64_t origin;    /* T-cycles at the handoff fetch's start */
    unsigned callbacks; /* execution callbacks in this GB_run */
    int handed_off;
    int from_power_on; /* record the boot ROM's entries too */
    int have_entry;
    gbsc_entry entry;
    gbsc_post_boot post_boot;
    gbsc_sameboy_hook hook;
    void *hook_user;
    uint64_t frames; /* vblank callbacks so far */
    int frames_mode; /* frame() called: no trace entries */
    rt_script script;
    gbsc_audio_log *audio; /* set_audio(): where the changes go */
    uint64_t samples;      /* samples rendered since set_audio() */
};

static uint32_t rgb_encode(GB_gameboy_t *gb, uint8_t r, uint8_t g, uint8_t b)
{
    (void)gb;
    return (uint32_t)r << 16 | (uint32_t)g << 8 | b;
}

/* Frame comparison: each shade's red channel is the shade itself (the
 * palette lists the darkest first; the fifth entry is the blank LCD,
 * white), so rgb_encode's red byte is the shade. */
static const GB_palette_t shade_palette = {
    {{3, 3, 3}, {2, 2, 2}, {1, 1, 1}, {0, 0, 0}, {0, 0, 0}}};

static void on_vblank(GB_gameboy_t *gb, GB_vblank_type_t type)
{
    gbsc_sameboy *s = GB_get_user_data(gb);

    (void)type;
    s->frames++;
}

static void log_nothing(GB_gameboy_t *gb, const char *string,
                        GB_log_attributes_t attributes)
{
    (void)gb;
    (void)string;
    (void)attributes;
}

static void capture(GB_gameboy_t *gb, uint16_t pc, gbsc_entry *e, uint64_t cy)
{
    const GB_registers_t *r = GB_get_registers(gb);
    unsigned i;

    e->a = r->a;
    e->f = r->f;
    e->b = r->b;
    e->c = r->c;
    e->d = r->d;
    e->e = r->e;
    e->h = r->h;
    e->l = r->l;
    e->sp = r->sp;
    /* r->pc already points past the opcode; the entry holds its address. */
    e->pc = pc;
    for (i = 0; i < 4u; i++)
        e->pcmem[i] = GB_safe_read_memory(gb, (uint16_t)(pc + i));
    e->cy = cy;
}

/* --- Audio recording ---------------------------------------------------- */

static void on_sample(GB_gameboy_t *gb, GB_sample_t *sample)
{
    gbsc_sameboy *s = GB_get_user_data(gb);
    uint64_t clock = 2u * s->samples;
    uint8_t dacs = 0;
    unsigned i;

    (void)sample;
    s->samples++;
    if (s->audio == NULL)
        return;
    for (i = 0; i < 4u; i++) {
        gbsc_audio_log_push(s->audio, clock, i, gb->apu.samples[i]);
        if (GB_apu_is_DAC_enabled(gb, (GB_channel_t)i))
            dacs |= (uint8_t)(1u << i);
    }
    gbsc_audio_log_push(s->audio, clock, 4u, gb->io_registers[GB_IO_NR50]);
    gbsc_audio_log_push(s->audio, clock, 5u, gb->io_registers[GB_IO_NR51]);
    gbsc_audio_log_push(s->audio, clock, 6u, dacs);
}

static bool on_write(GB_gameboy_t *gb, uint16_t addr, uint8_t data)
{
    gbsc_sameboy *s = GB_get_user_data(gb);

    if (s->audio != NULL && addr >= 0xFF10u && addr <= 0xFF3Fu)
        gbsc_audio_log_write(s->audio, s->ticks / 2u, addr, data);
    return true;
}

void gbsc_sameboy_set_audio(gbsc_sameboy *s, gbsc_audio_log *log)
{
    s->audio = log;
    s->samples = 0;
    GB_set_sample_rate_by_clocks(&s->gb, 4);
    GB_set_highpass_filter_mode(&s->gb, GB_HIGHPASS_OFF);
    GB_apu_set_sample_callback(&s->gb, on_sample);
    GB_set_write_memory_callback(&s->gb, on_write);
}

uint64_t gbsc_sameboy_clock(const gbsc_sameboy *s)
{
    return s->ticks / 2u;
}

static void on_execution(GB_gameboy_t *gb, uint16_t address, uint8_t opcode)
{
    gbsc_sameboy *s = GB_get_user_data(gb);
    uint64_t now = s->ticks / 2u + 4u; /* T-cycles since power-on */
    unsigned i;

    s->callbacks++;
    rt_script_fetched(&s->script, opcode);

    /* The boot ROM is 256 bytes, so the first fetch at $0100 is the
     * handoff to the cartridge. From power-on, CY counts from power-on
     * (origin 0) and every boot ROM entry is recorded too. */
    if (!s->handed_off && address == 0x0100u) {
        s->handed_off = 1;
        if (!s->from_power_on)
            s->origin = now - 4u;

        /* Post-boot state, at the same point as every entry. */
        capture(gb, address, &s->post_boot.cpu, now);
        s->post_boot.ime = gb->ime ? 1u : 0u;
        s->post_boot.div_counter = gb->div_counter;
        for (i = 0; i < 0x80u; i++)
            s->post_boot.io[i] =
                GB_safe_read_memory(gb, (uint16_t)(0xFF00u + i));
        s->post_boot.ie = GB_safe_read_memory(gb, 0xFFFFu);
    }
    if (!s->handed_off && !s->from_power_on)
        return;

    if (s->hook != NULL)
        s->hook(s->hook_user, s->index, gb);
    capture(gb, address, &s->entry, now - s->origin);
    s->have_entry = 1;
}

gbsc_sameboy *gbsc_sameboy_new(const uint8_t *boot_rom, size_t boot_size,
                               const uint8_t *rom, size_t rom_size)
{
    gbsc_sameboy *s = calloc(1, sizeof *s);

    if (s == NULL)
        return NULL;
    /* Power-on RAM, HRAM, OAM and wave RAM come from GB_random(), seeded
     * from the clock. gb-c draws its power-on RAM from the same generator
     * and a fixed seed (docs/research/phase-4.md, D6), so SameBoy's is
     * enabled and seeded with that value right before the GB_reset() that
     * powers it on; GB_init() resets it too, with the generator off. */
    GB_random_set_enabled(false);
    GB_init(&s->gb, GB_MODEL_DMG_B);
    GB_set_user_data(&s->gb, s);
    GB_set_log_callback(&s->gb, log_nothing);
    GB_set_rgb_encode_callback(&s->gb, rgb_encode);
    GB_set_pixels_output(&s->gb, s->pixels);
    GB_set_palette(&s->gb, &shade_palette);
    GB_set_vblank_callback(&s->gb, on_vblank);
    GB_set_emulate_joypad_bouncing(&s->gb, false);
    GB_set_allow_illegal_inputs(&s->gb, true);
    GB_set_rtc_mode(&s->gb, GB_RTC_MODE_ACCURATE);
    GB_load_boot_rom_from_buffer(&s->gb, boot_rom, boot_size);
    GB_load_rom_from_buffer(&s->gb, rom, rom_size);
    GB_random_set_enabled(true);
    GB_random_seed(GB_POWER_ON_SEED);
    GB_reset(&s->gb);
    GB_set_execution_callback(&s->gb, on_execution);
    s->budget = DEFAULT_BUDGET;
    rt_script_init(&s->script);
    return s;
}

void gbsc_sameboy_free(gbsc_sameboy *s)
{
    if (s == NULL)
        return;
    GB_free(&s->gb);
    free(s);
}

void gbsc_sameboy_set_hook(gbsc_sameboy *s, gbsc_sameboy_hook hook, void *user)
{
    s->hook = hook;
    s->hook_user = user;
}

void gbsc_sameboy_set_from_power_on(gbsc_sameboy *s)
{
    s->from_power_on = 1;
}

void gbsc_sameboy_set_budget(gbsc_sameboy *s, uint64_t budget)
{
    s->budget = budget;
}

void gbsc_sameboy_set_script(gbsc_sameboy *s, const rt_script *script)
{
    s->script = *script;
}

/* An instruction boundary: the next GB_run() fetches at r->pc. SameBoy's
 * clock is the sum of GB_run() results, in T-cycles; the script counts
 * from the boundary where PC reaches $0100. */
static void feed_script(gbsc_sameboy *s)
{
    unsigned key;

    if (s->script.count == 0u
        || !rt_script_boundary(&s->script, GB_get_registers(&s->gb)->pc,
                               s->ticks / 2u))
        return;
    for (key = 0; key < 8u; key++)
        GB_set_key_state(&s->gb, (GB_key_t)key,
                         (s->script.pressed >> key) & 1u);
}

int gbsc_sameboy_next(void *ctx, gbsc_entry *out)
{
    gbsc_sameboy *s = ctx;
    uint64_t start = s->ticks;

    s->have_entry = 0;
    while (!s->have_entry) {
        if ((s->ticks - start) / 2u > s->budget)
            return GBSC_NEXT_END;
        s->callbacks = 0;
        feed_script(s);
        s->ticks += GB_run(&s->gb);
        if (s->callbacks > 1u) {
            fprintf(stderr,
                    "sameboy-compare: SameBoy called its execution "
                    "callback %u times in one GB_run(); CY cannot "
                    "be derived from GB_run's results\n",
                    s->callbacks);
            return GBSC_NEXT_ERROR;
        }
    }
    *out = s->entry;
    s->index++;
    return GBSC_NEXT_ENTRY;
}

int gbsc_sameboy_frame(gbsc_sameboy *s, uint8_t *shades)
{
    uint64_t start = s->ticks, frames = s->frames;
    unsigned x, y;

    if (!s->frames_mode) {
        GB_set_execution_callback(&s->gb, NULL);
        s->frames_mode = 1;
    }
    while (s->frames == frames) {
        if ((s->ticks - start) / 2u > s->budget)
            return -1;
        feed_script(s);
        s->ticks += GB_run(&s->gb);
    }
    for (y = 0; y < 144u; y++)
        for (x = 0; x < 160u; x++)
            shades[y * 160u + x] =
                (uint8_t)((s->pixels[y * 160u + x] >> 16) & 3u);
    return 0;
}

size_t gbsc_sameboy_battery_size(gbsc_sameboy *s)
{
    int size = GB_save_battery_size(&s->gb);

    return size > 0 ? (size_t)size : 0u;
}

int gbsc_sameboy_save_battery(gbsc_sameboy *s, uint8_t *buffer, size_t size)
{
    return GB_save_battery_to_buffer(&s->gb, buffer, size) == 0 ? 0 : -1;
}

void gbsc_sameboy_load_battery(gbsc_sameboy *s, const uint8_t *buffer,
                               size_t size)
{
    GB_load_battery_from_buffer(&s->gb, buffer, size);
}

uint8_t gbsc_sameboy_peek(gbsc_sameboy *s, uint16_t addr)
{
    return GB_safe_read_memory(&s->gb, addr);
}

const gbsc_post_boot *gbsc_sameboy_post_boot(const gbsc_sameboy *s)
{
    return s->handed_off ? &s->post_boot : NULL;
}
