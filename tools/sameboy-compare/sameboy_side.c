/*
 * sameboy_side.c - SameBoy as one side of tools/sameboy-compare. See
 * sameboy_side.h.
 *
 * Builds as GNU C with GB_INTERNAL, like SameBoy's own Core (AGENTS.md,
 * rule 9: tools only). Everything is read through SameBoy's public API,
 * except the PPU's state in on_read() and two fields of the post-boot dump
 * that have no accessor: the internal DIV counter and IME. If a new pinned
 * commit renames them, the build fails, never a silent wrong value.
 *
 * CY (docs/research/phase-1.md, "D5 refined for gate criteria 4 and 5"):
 * GB_run() runs exactly one GB_cpu_run() and returns the time it took in
 * 8 MHz units, 2 per T-cycle at single speed (Core/timing.c,
 * GB_advance_cycles). Inside the call that fetches an opcode nothing
 * advances before the fetch, whose 4 T-cycles cycle_read() leaves pending,
 * and the execution callback runs right after it (Core/sm83_cpu.c). So at
 * the callback CY = (sum of earlier GB_run results) / 2 + 4, or plus what
 * those 4 T-cycles will count for in a CGB's double speed or during its
 * speed switch (fetch_ticks()). One thing does advance before a fetch:
 * the halted M-cycle that ends a speed switch's pause, in the same call
 * (GB_cpu_run(), sm83_cpu.c:1632-1634, 1703), so what a call that began
 * halted has already counted is added (cycles_since_run; a call that
 * began running has counted there only a VRAM DMA, which follows its
 * fetch). The one assumption that
 * can be observed, one callback per GB_run() at most, is checked on
 * every call.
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
    uint32_t shown[160 * 144];  /* a CGB's last picture, for a repeat */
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
    int icd;         /* an SGB model: the picture is the ICD's */
    unsigned icd_x, icd_y;
    const uint8_t *lent_boot; /* borrowed_border(): the SGB's boot ROM */
    size_t lent_boot_size;
    uint8_t icd_pixels[160 * 144];
    int began_halted; /* the CPU was halted as this GB_run() began */
    int vblank_seen;  /* the vblank callback ran in this GB_run(): 1, or
                       * 2 with LCDC.7 set */
    gbsc_vblanks vblanks;
    int frames_mode; /* frame() called: no trace entries */
    rt_script script;
    int capture_apu;       /* capture_apu(): dump the APU at handoff */
    gbsc_audio_log *audio; /* set_audio(): where the changes go */
    uint64_t samples;      /* samples rendered since set_audio() */
    uint64_t lost;         /* clocks the sample count skipped (on_sample) */
    uint32_t held;         /* clocks the STOP being run will skip */
    int stopped;           /* the last sample was rendered in STOP */
    uint64_t ahead;        /* clocks the sample count ran ahead (on_sample) */
    int fast;              /* the last sample was in or going to double speed */
    void (*pcm)(void *user, int16_t left, int16_t right); /* set_pcm() */
    void *pcm_user;
    gbsc_sameboy *peer; /* link(): the console at the cable's other end */
    bool bit_to_send;   /* link(): the bit this console put on the line */
};

static uint32_t rgb_encode(GB_gameboy_t *gb, uint8_t r, uint8_t g, uint8_t b)
{
    (void)gb;
    return (uint32_t)r << 16 | (uint32_t)g << 8 | b;
}

/* Frame comparison: each shade's red channel is the shade itself (the
 * palette lists the darkest first), so rgb_encode's red byte is the shade;
 * the fifth entry, the LCD-off colour, is 4, gb-c's GB_PIXEL_LCD_OFF
 * (docs/research/phase-9.md, D29). */
static const GB_palette_t shade_palette = {
    {{3, 3, 3}, {2, 2, 2}, {1, 1, 1}, {0, 0, 0}, {4, 4, 4}}};

/* LY read as it changes: a CGB answers with the AND of the old line and the
 * new one, which SameBoy does not model and gb-c does (docs/research/
 * phase-15.md, "Step 21: LY read as it changes"). SameBoy's reads get the
 * same rule here, so that one known difference does not end a comparison.
 * The dot is the one before the write of LY on a visible line, state 6 of
 * its display.c, and the one after it on lines 144 to 153, the first of
 * states 12 and 14. The CGB-C and older in single speed have a second one
 * before it, the last of states 35, 26 and 19, and read 153 for the first
 * dot of state 15. A state of n dots starts with display_cycles at
 * 1 - 2 * n and ends at 0. */
static uint8_t on_read(GB_gameboy_t *gb, uint16_t addr, uint8_t data)
{
    unsigned line = gb->current_line;
    uint8_t state = gb->display_state;
    int cycles = gb->display_cycles;
    bool early = gb->model <= GB_MODEL_CGB_C;
    bool changing = state == 6 || (state == 12 && cycles <= -2)
                    || (state == 14 && cycles <= (early ? -6 : -2));

    if (addr != 0xFF00u + GB_IO_LY || !(gb->io_registers[GB_IO_LCDC] & 0x80)
        || line == 0u)
        return data;
    if (early && !gb->cgb_double_speed) {
        if (state == 15 && cycles <= -2)
            return 153u;
        if ((state == 35 || state == 26 || state == 19) && cycles >= -1)
            changing = true;
    }
    return changing ? (uint8_t)(line & (line - 1u)) : data;
}

static void on_vblank(GB_gameboy_t *gb, GB_vblank_type_t type)
{
    gbsc_sameboy *s = GB_get_user_data(gb);

    if (!s->icd)
        s->frames++;
    /* A repeated frame shows the last picture again: SameBoy's frontends
     * keep it on screen (SDL/main.c:759). */
    if (GB_is_cgb(gb) && type == GB_VBLANK_TYPE_REPEAT)
        memcpy(s->pixels, s->shown, sizeof s->shown);
    else if (GB_is_cgb(gb))
        memcpy(s->shown, s->pixels, sizeof s->shown);
    s->vblank_seen =
        1 + ((gb->io_registers[GB_IO_LCDC] & GB_LCDC_ENABLE) != 0u);
}

/* The _NO_SFC models draw nothing: their picture is what the ICD
 * interface hands over, kept as gb-c's side keeps its own, with the
 * host's frame for the vblank callback's (gbc_side.c). */
static void on_icd_pixel(GB_gameboy_t *gb, uint8_t pixel)
{
    gbsc_sameboy *s = GB_get_user_data(gb);

    if (s->icd_x < 160u && s->icd_y < 144u)
        s->icd_pixels[s->icd_y * 160u + s->icd_x] = pixel;
    s->icd_x++;
}

static void on_icd_hreset(GB_gameboy_t *gb)
{
    gbsc_sameboy *s = GB_get_user_data(gb);

    s->icd_x = 0u;
    if (++s->icd_y == 144u)
        s->frames++;
}

static void on_icd_vreset(GB_gameboy_t *gb)
{
    gbsc_sameboy *s = GB_get_user_data(gb);

    s->icd_x = 0u;
    s->icd_y = 0u;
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

/* --- APU dump (docs/research/phase-8.md, D15) ------------------------------
 * Every field of GB_apu_t (Core/apu.h) and the one emulation field SameBoy
 * keeps in GB_apu_output_t, by name: a pinned commit that renames or drops
 * one fails to build here. */
typedef struct dump_buf {
    char *text;
    size_t size, len;
} dump_buf;

static void dump_field(dump_buf *d, const char *name, unsigned value)
{
    int n;

    if (d->len >= d->size)
        return;
    n = snprintf(d->text + d->len, d->size - d->len, "APU %s %X\n", name,
                 value);
    if (n > 0)
        d->len += (size_t)n;
}

static void dump_envelope(dump_buf *d, const char *prefix,
                          const GB_envelope_clock_t *e)
{
    char name[64];

    snprintf(name, sizeof name, "%s.envelope_clock.locked", prefix);
    dump_field(d, name, e->locked);
    snprintf(name, sizeof name, "%s.envelope_clock.clock", prefix);
    dump_field(d, name, e->clock);
    snprintf(name, sizeof name, "%s.envelope_clock.should_lock", prefix);
    dump_field(d, name, e->should_lock);
}

#define FIELD(name, expr) dump_field(&d, name, (unsigned)(expr))

static void capture_apu_state(GB_gameboy_t *gb, char *text, size_t size)
{
    const GB_apu_t *a = &gb->apu;
    dump_buf d = {text, size, 0};
    char name[64];
    unsigned i;

    text[0] = '\0';
    FIELD("global_enable", a->global_enable);
    FIELD("apu_cycles", a->apu_cycles);
    for (i = 0; i < 4u; i++) {
        snprintf(name, sizeof name, "samples[%u]", i);
        FIELD(name, a->samples[i]);
    }
    for (i = 0; i < 4u; i++) {
        snprintf(name, sizeof name, "is_active[%u]", i);
        FIELD(name, a->is_active[i]);
    }
    FIELD("div_divider", a->div_divider);
    FIELD("lf_div", a->lf_div);
    FIELD("square_sweep_countdown", a->square_sweep_countdown);
    FIELD("square_sweep_calculate_countdown",
          a->square_sweep_calculate_countdown);
    FIELD("square_sweep_calculate_countdown_reload_timer",
          a->square_sweep_calculate_countdown_reload_timer);
    FIELD("sweep_length_addend", a->sweep_length_addend);
    FIELD("shadow_sweep_sample_length", a->shadow_sweep_sample_length);
    FIELD("unshifted_sweep", a->unshifted_sweep);
    FIELD("square_sweep_instant_calculation_done",
          a->square_sweep_instant_calculation_done);
    FIELD("channel_1_restart_hold", a->channel_1_restart_hold);
    FIELD("channel1_completed_addend", a->channel1_completed_addend);
    for (i = 0; i < 2u; i++) {
        char p[32];
#define SQ(field)                                                              \
    do {                                                                       \
        snprintf(name, sizeof name, "%s.%s", p, #field);                       \
        FIELD(name, a->square_channels[i].field);                              \
    } while (0)
        snprintf(p, sizeof p, "square_channels[%u]", i);
        SQ(pulse_length);
        SQ(current_volume);
        SQ(volume_countdown);
        SQ(current_sample_index);
        SQ(sample_surpressed);
        SQ(sample_countdown);
        SQ(sample_length);
        SQ(length_enabled);
        dump_envelope(&d, p, &a->square_channels[i].envelope_clock);
        SQ(delay);
        SQ(did_tick);
        SQ(just_reloaded);
#undef SQ
    }
#define WAVE(field) FIELD("wave_channel." #field, a->wave_channel.field)
    WAVE(enable);
    WAVE(pulse_length);
    WAVE(shift);
    WAVE(sample_length);
    WAVE(length_enabled);
    WAVE(sample_countdown);
    WAVE(current_sample_index);
    WAVE(current_sample_byte);
    WAVE(wave_form_just_read);
    WAVE(pulsed);
    WAVE(bugged_read_countdown);
#undef WAVE
#define NOISE(field) FIELD("noise_channel." #field, a->noise_channel.field)
    NOISE(pulse_length);
    NOISE(current_volume);
    NOISE(volume_countdown);
    NOISE(lfsr);
    NOISE(narrow);
    NOISE(counter_countdown);
    NOISE(counter);
    NOISE(length_enabled);
    NOISE(alignment);
    NOISE(current_lfsr_sample);
    NOISE(did_step_counter);
    NOISE(countdown_reloaded);
    NOISE(dmg_delayed_start);
#undef NOISE
    dump_envelope(&d, "noise_channel", &a->noise_channel.envelope_clock);
    FIELD("skip_div_event", a->skip_div_event);
    FIELD("pcm_mask[0]", a->pcm_mask[0]);
    FIELD("pcm_mask[1]", a->pcm_mask[1]);
    FIELD("apu_cycles_in_2mhz", a->apu_cycles_in_2mhz);
    FIELD("pending_envelope_tick", a->pending_envelope_tick);
    FIELD("noise_counter_active", a->noise_counter_active);
    FIELD("noise_background_counter_active",
          a->noise_background_counter_active);
    FIELD("lfsr_stepped_in_narrow", a->lfsr_stepped_in_narrow);
    FIELD("lfsr_bit_7_before_step", a->lfsr_bit_7_before_step);
    FIELD("noise_started_with_dac_disabled",
          a->noise_started_with_dac_disabled);
    FIELD("noise_feedback_latch", a->noise_feedback_latch);
    FIELD("square_clock_active[0]", a->square_clock_active[0]);
    FIELD("square_clock_active[1]", a->square_clock_active[1]);
    FIELD("square_duty_output[0]", a->square_duty_output[0]);
    FIELD("square_duty_output[1]", a->square_duty_output[1]);
    FIELD("square_sweep_disable_stepping",
          gb->apu_output.square_sweep_disable_stepping);
    /* The wave RAM, $FF30-$FF3F, as SameBoy holds it (io_registers). */
    for (i = 0; i < 16u; i++) {
        snprintf(name, sizeof name, "wave_ram[%u]", i);
        FIELD(name, gb->io_registers[GB_IO_WAV_START + i]);
    }
}

#undef FIELD

/* --- Audio recording ---------------------------------------------------- */

/* A channel as gb-c reports it. */
static uint8_t channel_value(const GB_gameboy_t *gb, unsigned ch)
{
    unsigned bias = 0;

    /* agb_bias_for_channel(), static in Core/apu.c:176-192: what gb-c
     * reports above an AGB's level (gb.h, gb_audio_what). */
    if (gb->model > GB_MODEL_CGB_E && gb->apu.is_active[ch]) {
        if (ch == GB_NOISE)
            bias = gb->apu.noise_channel.current_volume;
        else if (ch != GB_WAVE)
            bias = gb->apu.square_channels[ch].current_volume;
    }
    if (gb->model <= GB_MODEL_CGB_E)
        return gb->apu.samples[ch];
    /* An envelope step past either end leaves SameBoy's volume at 16 or 255
     * (Core/apu.c:599-609); gb-c reports the 4 bits of it, so this does not
     * see what SameBoy's mix makes of the rest (docs/research/phase-16.md,
     * "Step 5 as built"). */
    return (uint8_t)((bias & 0xFu) << 4 | (gb->apu.samples[ch] & 0xFu));
}

/* Each sample is labelled with its clock, 2 T-cycles a sample from
 * set_audio() (GB_set_sample_rate_by_clocks(4) counts 8 MiHz ticks), plus
 * the clocks the count skipped. SameBoy counts samples in timers_run(),
 * one 4-clock step per turn of its DIV state machine, and in STOP one
 * step per call (Core/timing.c:297-317). Entering STOP with IME clear
 * sets that machine 4 clocks behind, the CPU-side DIV reset held
 * (enter_stop_mode(), div_cycles = -4, Core/sm83_cpu.c:357-362), and the
 * machine pays them back after the wake-up: the DIV counter and the APU
 * stand still for them, and so does the sample count, though time goes
 * on. gb-c holds DIV and the APU the same 4 clocks (src/core/timer.c,
 * held) and reports at the real clock, so without this the changes after
 * such a STOP came 4 clocks later on gb-c's side (docs/research/
 * phase-8.md, step 10, open question 5). The debt is read from
 * div_cycles in STOP, where timers_run() leaves it untouched (a DIV
 * write, which STOP's entry is, zeroes it, Core/memory.c:1583-1589).
 *
 * A speed switch that pauses does the opposite: for 5 T-cycles of single
 * speed SameBoy runs its timers, and with them the sample count, and
 * gives the rest of the machine no time (speed_switch_freeze,
 * Core/timing.c:509-516), so the count runs 5 clocks ahead of the clock
 * GB_run() returns. On the way to double speed the speed changes 6
 * T-cycles after the STOP, 2 into a step of the DIV machine, and that
 * step, 3 clocks long, counts the one sample of a double speed step, 2
 * clocks: 4 clocks ahead in all. gb-c stamps a change with its clock,
 * which the freeze does not move either (src/core/cgb.c), so the clocks
 * ahead are taken off here. Seen at the first sample after the switch:
 * a change in the STOP's own few T-cycles could be a sample off. */
static void on_sample(GB_gameboy_t *gb, GB_sample_t *sample)
{
    gbsc_sameboy *s = GB_get_user_data(gb);
    uint64_t clock;
    uint8_t dacs = 0;
    unsigned i;
    int fast;

    (void)sample;
    if (gb->stopped) {
        if (!s->stopped)
            s->held = gb->div_cycles < 0 ? (uint32_t)-gb->div_cycles : 0u;
        s->stopped = 1;
    } else if (s->stopped) {
        s->lost += s->held;
        s->stopped = 0;
    }
    fast = gb->cgb_double_speed || gb->speed_switch_countdown != 0;
    if (fast != s->fast) {
        if (gb->speed_switch_halt_countdown != 0)
            s->ahead += fast ? 4u : 5u;
        s->fast = fast;
    }
    clock = 2u * s->samples + s->lost - s->ahead;
    s->samples++;
    if (s->audio == NULL)
        return;
    for (i = 0; i < 4u; i++) {
        gbsc_audio_log_push(s->audio, clock, i, channel_value(gb, i));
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
    s->lost = 0;
    s->held = 0;
    s->stopped = 0;
    s->ahead = 0;
    s->fast = 0;
    GB_set_sample_rate_by_clocks(&s->gb, 4);
    GB_set_highpass_filter_mode(&s->gb, GB_HIGHPASS_OFF);
    GB_apu_set_sample_callback(&s->gb, on_sample);
    GB_set_write_memory_callback(&s->gb, on_write);
}

static void on_pcm(GB_gameboy_t *gb, GB_sample_t *sample)
{
    gbsc_sameboy *s = GB_get_user_data(gb);

    s->pcm(s->pcm_user, sample->left, sample->right);
}

void gbsc_sameboy_set_pcm(gbsc_sameboy *s, unsigned rate,
                          void (*sample)(void *user, int16_t left,
                                         int16_t right),
                          void *user)
{
    s->pcm = sample;
    s->pcm_user = user;
    GB_set_sample_rate(&s->gb, rate);
    GB_set_highpass_filter_mode(&s->gb, GB_HIGHPASS_ACCURATE);
    GB_set_interference_volume(&s->gb, 0);
    GB_apu_set_sample_callback(&s->gb, on_pcm);
}

uint64_t gbsc_sameboy_clock(const gbsc_sameboy *s)
{
    return s->ticks / 2u;
}

void gbsc_sameboy_capture_apu(gbsc_sameboy *s)
{
    s->capture_apu = 1;
}

/* The 8 MiHz ticks GB_advance_cycles() will count for the fetch's 4
 * pending T-cycles (Core/timing.c:472-520): 2 each, 1 in double speed,
 * none while a speed switch holds the count, and the speed changing
 * when its countdown runs out. */
static unsigned fetch_ticks(const GB_gameboy_t *gb)
{
    unsigned freeze = gb->speed_switch_freeze;
    unsigned in = gb->speed_switch_countdown;
    unsigned fast = gb->cgb_double_speed ? 1u : 0u;
    unsigned ticks = 0u, t;

    for (t = 0; t < 4u; t++) {
        if (freeze > 0u)
            freeze--;
        else
            ticks += 2u >> fast;
        if (in == 1u)
            fast ^= 1u;
        in -= in > 0u ? 1u : 0u;
    }
    return ticks;
}

static void on_execution(GB_gameboy_t *gb, uint16_t address, uint8_t opcode)
{
    gbsc_sameboy *s = GB_get_user_data(gb);
    /* clocks since power-on */
    uint64_t now = (s->ticks + (s->began_halted ? gb->cycles_since_run : 0u)
                    + fetch_ticks(gb))
                   / 2u;
    unsigned i;

    s->callbacks++;
    rt_script_fetched(&s->script, opcode);

    /* The boot ROM is 256 bytes, so the first fetch at $0100 is the
     * handoff to the cartridge. From power-on, CY counts from power-on
     * (origin 0) and every boot ROM entry is recorded too. */
    if (!s->handed_off && address == 0x0100u) {
        s->handed_off = 1;
        if (!s->from_power_on)
            s->origin = now - 4u; /* a boot ROM hands over in single speed */

        /* Post-boot state, at the same point as every entry. */
        capture(gb, address, &s->post_boot.cpu, now);
        s->post_boot.ime = gb->ime ? 1u : 0u;
        s->post_boot.div_counter = gb->div_counter;
        for (i = 0; i < 0x80u; i++)
            s->post_boot.io[i] =
                GB_safe_read_memory(gb, (uint16_t)(0xFF00u + i));
        s->post_boot.ie = GB_safe_read_memory(gb, 0xFFFFu);
        s->post_boot.cgb = GB_is_cgb(gb) ? 1u : 0u;
        memcpy(s->post_boot.bg_palettes, gb->background_palettes_data, 64u);
        memcpy(s->post_boot.obj_palettes, gb->object_palettes_data, 64u);
        s->post_boot.hdma_src = gb->hdma_current_src;
        s->post_boot.hdma_dest = gb->hdma_current_dest;
        s->post_boot.hdma_steps = gb->hdma_steps_left;
        if (s->capture_apu) {
            GB_apu_run(gb, true);
            capture_apu_state(gb, s->post_boot.apu, sizeof s->post_boot.apu);
        }
    }
    if (!s->handed_off && !s->from_power_on)
        return;

    if (s->hook != NULL)
        s->hook(s->hook_user, s->index, gb);
    capture(gb, address, &s->entry, now - s->origin);
    s->have_entry = 1;
}

/* SameBoy's accurate HuC3 clock (rtc_run(), GB_rtc_set_time(),
 * Core/timing.c) asks for last_rtc_second + 1 every emulated second and
 * counts a minute whenever that crosses a multiple of 60. last_rtc_second
 * only ever moves by 60, so the clock never counts (phase-10.md, M6),
 * unless the host second it was taken from (time() in GB_reset(),
 * gb.c:1723, or a loaded footer) is 59 modulo 60: then it counts a minute
 * every emulated second, and about one run in sixty saw minutes gb-c does
 * not count (CI run 48700548593, huc3_ram_ro: SameBoy $0B, gb-c $00 after
 * 700 frames). Starting it at the minute keeps the count at none whatever
 * the host clock says. A HuC3 footer's time is the time of its last
 * minute, so the value saved stays one SameBoy could write (gb.c:868).
 *
 * host_second, when 0-59, first moves last_rtc_second to that second of
 * its minute, so a test can take the host second 59 on every run
 * (--host-second; tests/sameboy-compare/CMakeLists.txt). Only the
 * power-on case is pinned by a test: no gate ROM reads the clock after the
 * reload within its instruction budget, so the rounding after a load is
 * kept for the same reason but no test turns red without it. */
static int host_second = -1;

void gbsc_sameboy_set_host_second(int second)
{
    host_second = second;
}

static void huc3_clock_at_minute(GB_gameboy_t *gb)
{
    if (gb->cartridge_type->mbc_type != GB_HUC3)
        return;
    if (host_second >= 0)
        gb->last_rtc_second +=
            (uint64_t)host_second - gb->last_rtc_second % 60u;
    gb->last_rtc_second -= gb->last_rtc_second % 60u;
}

/* SameBoy's model for a bench model it emulates, GB_MODEL_DMG_B for the
 * rest (gbsc_sameboy_has_model() tells them apart). The SGB's are its
 * _NO_SFC models, the Game Boy side alone, which is what gb-c's core is
 * (docs/research/phase-13.md, D7, D12, D18). Its HLE models hold the CPU
 * for 106 frames before the boot ROM's first instruction (GB_run(),
 * Core/gb.c:1197): 7,443,744 clocks that a trace from $0000 would count
 * and gb-c's core, never held, would not, and they hand over JOYP as $FF
 * where the _NO_SFC ones leave $3F (measured on ea667ad7, 2026-12-12).
 * The HLE models come back with the comparison of the composed picture,
 * when gb-c has its library. */
static GB_model_t sameboy_model(rt_model model)
{
    switch (model) {
    case RT_MODEL_MGB:
        return GB_MODEL_MGB;
    case RT_MODEL_SGB:
        return GB_MODEL_SGB_NTSC_NO_SFC;
    case RT_MODEL_SGB_PAL:
        return GB_MODEL_SGB_PAL_NO_SFC;
    case RT_MODEL_SGB2:
        return GB_MODEL_SGB2_NO_SFC;
    case RT_MODEL_CGB_0:
        return GB_MODEL_CGB_0;
    case RT_MODEL_CGB_A:
        return GB_MODEL_CGB_A;
    case RT_MODEL_CGB_B:
        return GB_MODEL_CGB_B;
    case RT_MODEL_CGB_C:
        return GB_MODEL_CGB_C;
    case RT_MODEL_CGB_D:
        return GB_MODEL_CGB_D;
    case RT_MODEL_CGB_E:
        return GB_MODEL_CGB_E;
    case RT_MODEL_AGB_A:
        return GB_MODEL_AGB_A;
    case RT_MODEL_NONE:
    case RT_MODEL_DMG_0:
    case RT_MODEL_DMG_B:
    case RT_MODEL_DMG_C:
        break;
    }
    return GB_MODEL_DMG_B;
}

int gbsc_sameboy_has_model(rt_model model)
{
    return model == RT_MODEL_DMG_B || sameboy_model(model) != GB_MODEL_DMG_B;
}

gbsc_sameboy *gbsc_sameboy_new(const uint8_t *boot_rom, size_t boot_size,
                               const uint8_t *rom, size_t rom_size)
{
    return gbsc_sameboy_new_model(RT_MODEL_DMG_B, boot_rom, boot_size, rom,
                                  rom_size);
}

/* SameBoy's HLE model of an SGB, the Game Boy with its Super NES side
 * (Core/sgb.c), for the comparison of the composed picture. */
static GB_model_t sameboy_hle_model(rt_model model)
{
    return model == RT_MODEL_SGB       ? GB_MODEL_SGB_NTSC
           : model == RT_MODEL_SGB_PAL ? GB_MODEL_SGB_PAL
                                       : GB_MODEL_SGB2;
}

static gbsc_sameboy *new_side(rt_model model, int hle, const uint8_t *boot_rom,
                              size_t boot_size, const uint8_t *rom,
                              size_t rom_size);

gbsc_sameboy *gbsc_sameboy_new_model(rt_model model, const uint8_t *boot_rom,
                                     size_t boot_size, const uint8_t *rom,
                                     size_t rom_size)
{
    return new_side(model, 0, boot_rom, boot_size, rom, rom_size);
}

_Static_assert(sizeof((GB_sgb_border_t *)0)->tiles
                       + sizeof((GB_sgb_border_t *)0)->raw_data
                   == GBSC_BORDER_SIZE,
               "a border handed over is SameBoy's tiles and raw data");

gbsc_sameboy *gbsc_sameboy_new_sgb(rt_model model, const uint8_t *boot_rom,
                                   size_t boot_size, const uint8_t *rom,
                                   size_t rom_size, const uint8_t *border)
{
    gbsc_sameboy *s;
    GB_sgb_border_t *b;

    if (model != RT_MODEL_SGB && model != RT_MODEL_SGB_PAL
        && model != RT_MODEL_SGB2)
        return NULL;
    s = new_side(model, 1, boot_rom, boot_size, rom, rom_size);
    if (s == NULL)
        return NULL;
    /* gb-c's library has none of SameBoy's artwork, and its default
     * border is another drawing (phase-13.md, D20, D37), so SameBoy is
     * handed gb-c's in place of its own (GB_sgb_load_default_data(),
     * Core/sgb.c:788-815): the comparison then sees the border a player
     * sees, and its fade when the game sends one. The two keep a border
     * in the same layout: the tiles' bit planes, then the map and the
     * palettes, which SameBoy holds low byte first on any host and reads
     * through LE16() (Core/sgb.h:8-21, Core/sgb.c:754). */
    b = &s->gb.sgb->border;
    memcpy(b->tiles, border, sizeof b->tiles);
    memcpy(b->raw_data, border + sizeof b->tiles, sizeof b->raw_data);
    GB_set_color_correction_mode(&s->gb, GB_COLOR_CORRECTION_DISABLED);
    return s;
}

static gbsc_sameboy *new_side(rt_model model, int hle, const uint8_t *boot_rom,
                              size_t boot_size, const uint8_t *rom,
                              size_t rom_size)
{
    gbsc_sameboy *s;

    if (!gbsc_sameboy_has_model(model))
        return NULL;
    s = calloc(1, sizeof *s);
    if (s == NULL)
        return NULL;
    /* Power-on RAM, HRAM, OAM and wave RAM come from GB_random(), seeded
     * from the clock. gb-c draws its power-on RAM from the same generator
     * and a fixed seed (docs/research/phase-4.md, D6), so SameBoy's is
     * enabled and seeded with that value right before the GB_reset() that
     * powers it on; GB_init() resets it too, with the generator off. */
    GB_random_set_enabled(false);
    GB_init(&s->gb, hle ? sameboy_hle_model(model) : sameboy_model(model));
    GB_set_user_data(&s->gb, s);
    GB_set_log_callback(&s->gb, log_nothing);
    GB_set_rgb_encode_callback(&s->gb, rgb_encode);
    GB_set_pixels_output(&s->gb, s->pixels);
    GB_set_palette(&s->gb, &shade_palette);
    /* A CGB's picture is compared as the 15-bit colours of its palette
     * memory, before any curve (docs/research/phase-15.md, D10): with the
     * correction disabled SameBoy only widens each channel, which
     * colours() undoes. The light temperature stays at its default, 0,
     * at which no tint is applied (Core/display.c:466-469).
     * A DMG cartridge on a CGB shows the boot ROM's palettes, not
     * shade_palette, so its picture is colours too. */
    if (rt_model_is_cgb(model))
        GB_set_color_correction_mode(&s->gb, GB_COLOR_CORRECTION_DISABLED);
    if (rt_model_is_cgb(model)) /* LY as it changes */
        GB_set_read_memory_callback(&s->gb, on_read);
    GB_set_vblank_callback(&s->gb, on_vblank);
    s->icd = !hle
             && (model == RT_MODEL_SGB || model == RT_MODEL_SGB_PAL
                 || model == RT_MODEL_SGB2);
    if (s->icd) {
        GB_set_icd_pixel_callback(&s->gb, on_icd_pixel);
        GB_set_icd_hreset_callback(&s->gb, on_icd_hreset);
        GB_set_icd_vreset_callback(&s->gb, on_icd_vreset);
    }
    GB_set_emulate_joypad_bouncing(&s->gb, false);
    GB_set_allow_illegal_inputs(&s->gb, true);
    GB_set_rtc_mode(&s->gb, GB_RTC_MODE_ACCURATE);
    GB_load_boot_rom_from_buffer(&s->gb, boot_rom, boot_size);
    GB_load_rom_from_buffer(&s->gb, rom, rom_size);
    GB_random_set_enabled(true);
    GB_random_seed(GB_POWER_ON_SEED);
    GB_reset(&s->gb);
    huc3_clock_at_minute(&s->gb);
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

void gbsc_sameboy_hide_layers(gbsc_sameboy *s, int background, int objects)
{
    GB_set_background_rendering_disabled(&s->gb, background != 0);
    GB_set_object_rendering_disabled(&s->gb, objects != 0);
}

/* One GB_run(), its time in 8 MiHz ticks. */
static unsigned run(gbsc_sameboy *s)
{
    s->began_halted = s->gb.halted;
    return GB_run(&s->gb);
}

/* An instruction boundary: the next GB_run() fetches at r->pc. SameBoy's
 * clock is the sum of GB_run() results, in T-cycles; the script counts
 * from the boundary where PC reaches $0100. */
static void feed_script(gbsc_sameboy *s)
{
    unsigned key;

    if (s->script.count == 0u)
        return;
    if (rt_script_boundary(&s->script, GB_get_registers(&s->gb)->pc,
                           s->ticks / 2u)) {
        for (key = 0; key < 8u; key++)
            GB_set_key_state(&s->gb, (GB_key_t)key,
                             (s->script.pressed >> key) & 1u);
    }
    /* An SGB's lines are its host's: the bench's (common/script.h). */
    if (s->icd)
        GB_icd_set_joyp(
            &s->gb, rt_script_host_lines(s->script.pressed,
                                         GB_safe_read_memory(&s->gb, 0xFF00u)));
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
        s->ticks += run(s);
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

static void read_shades(const gbsc_sameboy *s, uint8_t *shades)
{
    unsigned x, y;

    for (y = 0; y < 144u; y++)
        for (x = 0; x < 160u; x++)
            shades[y * 160u + x] =
                s->icd ? s->icd_pixels[y * 160u + x]
                       : (uint8_t)((s->pixels[y * 160u + x] >> 16) & 7u);
}

int gbsc_sameboy_frame(gbsc_sameboy *s, uint8_t *shades)
{
    uint64_t start = s->ticks, frames = s->frames;

    if (!s->frames_mode) {
        GB_set_execution_callback(&s->gb, NULL);
        s->frames_mode = 1;
    }
    while (s->frames == frames) {
        if ((s->ticks - start) / 2u > s->budget)
            return -1;
        feed_script(s);
        s->vblank_seen = 0;
        s->ticks += run(s);
        if (s->vblank_seen && s->icd)
            gbsc_vblanks_add(&s->vblanks, s->ticks / 2u, s->vblank_seen == 2);
    }
    read_shades(s, shades);
    return 0;
}

/* --- Two consoles and a cable (docs/research/phase-14.md, M10, D10) --------
 * The cable is the one of SameBoy's own frontend for two consoles
 * (libretro/libretro.c:336-359): the console on its internal clock tells
 * which bit it puts on the line when a bit starts, and at the clock's
 * edge it reads the other console's bit and hands it a pulse with its
 * own. */
static void on_serial_start(GB_gameboy_t *gb, bool bit)
{
    gbsc_sameboy *s = GB_get_user_data(gb);

    s->bit_to_send = bit;
}

static bool on_serial_end(GB_gameboy_t *gb)
{
    gbsc_sameboy *s = GB_get_user_data(gb);
    bool bit = GB_serial_get_data_bit(&s->peer->gb);

    GB_serial_set_data_bit(&s->peer->gb, s->bit_to_send);
    return bit;
}

void gbsc_sameboy_link(gbsc_sameboy *a, gbsc_sameboy *b)
{
    gbsc_sameboy *pair[2];
    unsigned i;

    pair[0] = a;
    pair[1] = b;
    for (i = 0; i < 2u; i++) {
        pair[i]->peer = pair[1u - i];
        pair[i]->bit_to_send = true; /* libretro.c:336 */
        GB_set_serial_transfer_bit_start_callback(&pair[i]->gb,
                                                  on_serial_start);
        GB_set_serial_transfer_bit_end_callback(&pair[i]->gb, on_serial_end);
    }
}

int gbsc_sameboy_pair_step(gbsc_sameboy *a, gbsc_sameboy *b, unsigned *console,
                           gbsc_entry *out)
{
    /* libretro.c:1484-1492: "if (delta >= 0) delta -= GB_run(&gameboy[0]);
     * else delta += GB_run(&gameboy[1]);", delta being how far the second
     * console is ahead. */
    gbsc_sameboy *s = a->ticks <= b->ticks ? a : b;
    uint64_t frames = s->frames;
    int events = 0;

    *console = s == a ? 0u : 1u;
    s->have_entry = 0;
    s->callbacks = 0;
    feed_script(s);
    s->ticks += run(s);
    if (s->callbacks > 1u) {
        fprintf(stderr, "sameboy-compare: SameBoy called its execution "
                        "callback more than once in one GB_run()\n");
        return -1;
    }
    if (s->have_entry) {
        *out = s->entry;
        s->index++;
        events |= GBSC_PAIR_ENTRY;
    }
    if (s->frames != frames)
        events |= GBSC_PAIR_FRAME;
    return events;
}

void gbsc_sameboy_shades(const gbsc_sameboy *s, uint8_t *shades)
{
    read_shades(s, shades);
}

int gbsc_sameboy_colours(const gbsc_sameboy *s, uint16_t *colours)
{
    size_t i;

    for (i = 0; i < GBSC_FRAME_PIXELS; i++)
        if (!gbsc_colour_from_rgb(s->pixels[i], &colours[i]))
            return -1;
    return 0;
}

/* With no colour correction SameBoy scales each 5-bit channel to 8 bits
 * (GB_convert_rgb15, Core/display.c:361-365): its top 5 bits are the
 * channel. */
static void picture_colours(const gbsc_sameboy *s, uint16_t *colours)
{
    size_t i;

    for (i = 0; i < 256u * 224u; i++) {
        uint32_t c = s->pixels[i];

        colours[i] = (uint16_t)(((c >> 19) & 0x1Fu) | ((c >> 11) & 0x1Fu) << 5
                                | ((c >> 3) & 0x1Fu) << 10);
    }
}

/* SameBoy asks its frontend for the SGB's boot ROM when it borrows; the
 * DMG-B's own is left empty, since the border is looked for at the first
 * vblank callback whatever the CPU ran. */
static void lend_sgb_boot_rom(GB_gameboy_t *gb, GB_boot_rom_t type)
{
    gbsc_sameboy *s = GB_get_user_data(gb);

    if (type == GB_BOOT_ROM_SGB)
        GB_load_boot_rom_from_buffer(gb, s->lent_boot, s->lent_boot_size);
}

int gbsc_sameboy_correction(gbsc_colour_of of, unsigned mode, uint32_t *out)
{
    static const GB_model_t models[] = {GB_MODEL_CGB_E, GB_MODEL_AGB_A,
                                        GB_MODEL_SGB, GB_MODEL_DMG_B};
    GB_gameboy_t *gb = calloc(1, sizeof *gb);
    uint32_t i;

    if (gb == NULL)
        return -1;
    GB_init(gb, models[of]);
    GB_set_rgb_encode_callback(gb, rgb_encode);
    GB_set_color_correction_mode(gb, (GB_color_correction_mode_t)mode);
    gb->has_sgb_border = of == GBSC_COLOUR_BORDER;
    for (i = 0; i < 0x8000u; i++)
        out[i] = GB_convert_rgb15(gb, (uint16_t)i, of == GBSC_COLOUR_BORDER);
    GB_free(gb);
    free(gb);
    return 0;
}

int gbsc_sameboy_borrowed_border(rt_model model, const uint8_t *sgb_boot_rom,
                                 size_t boot_size, const uint8_t *rom,
                                 size_t rom_size, uint16_t *colours)
{
    gbsc_sameboy *s = calloc(1, sizeof *s);
    unsigned runs;
    int has;

    if (s == NULL)
        return -1;
    GB_random_set_enabled(false);
    GB_init(&s->gb, sameboy_model(model));
    GB_set_user_data(&s->gb, s);
    GB_set_log_callback(&s->gb, log_nothing);
    GB_set_rgb_encode_callback(&s->gb, rgb_encode);
    GB_set_border_mode(&s->gb, GB_BORDER_ALWAYS);
    GB_set_pixels_output(&s->gb, s->pixels);
    GB_set_color_correction_mode(&s->gb, GB_COLOR_CORRECTION_DISABLED);
    GB_set_vblank_callback(&s->gb, on_vblank);
    s->lent_boot = sgb_boot_rom;
    s->lent_boot_size = boot_size;
    GB_set_boot_rom_load_callback(&s->gb, lend_sgb_boot_rom);
    GB_load_rom_from_buffer(&s->gb, rom, rom_size);
    for (runs = 0; s->frames == 0 && runs < 1000000u; runs++)
        (void)GB_run(&s->gb);
    has = s->frames != 0 ? s->gb.has_sgb_border : -1;
    picture_colours(s, colours);
    GB_free(&s->gb);
    free(s);
    return has;
}

int gbsc_sameboy_picture(gbsc_sameboy *s, uint16_t *colours)
{
    uint64_t start = s->ticks, frames = s->frames;

    if (!s->frames_mode) {
        GB_set_execution_callback(&s->gb, NULL);
        s->frames_mode = 1;
    }
    while (s->frames == frames) {
        if ((s->ticks - start) / 2u > s->budget)
            return -1;
        feed_script(s);
        s->ticks += run(s);
    }
    picture_colours(s, colours);
    return 0;
}

const gbsc_vblanks *gbsc_sameboy_vblanks(const gbsc_sameboy *s)
{
    return &s->vblanks;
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
    huc3_clock_at_minute(&s->gb);
}

uint8_t gbsc_sameboy_peek(gbsc_sameboy *s, uint16_t addr)
{
    return GB_safe_read_memory(&s->gb, addr);
}

uint8_t gbsc_sameboy_wram(const gbsc_sameboy *s, size_t index)
{
    return index < s->gb.ram_size ? s->gb.ram[index] : 0xFFu;
}

uint8_t gbsc_sameboy_palette(const gbsc_sameboy *s, size_t index)
{
    return index < 64u ? s->gb.background_palettes_data[index]
                       : s->gb.object_palettes_data[(index - 64u) & 63u];
}

const gbsc_post_boot *gbsc_sameboy_post_boot(const gbsc_sameboy *s)
{
    return s->handed_off ? &s->post_boot : NULL;
}
