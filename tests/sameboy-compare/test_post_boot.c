/*
 * gb-c's post-boot state against the committed SameBoy dumps
 * (docs/research/phase-3.md, D6; docs/ROADMAP.md, phase 3 gate,
 * criterion 3).
 *
 * gb_reset() starts the core at the $0100 handoff without a boot ROM. Its
 * state there must equal SameBoy's after the official DMG boot ROM, for the
 * fields D6 lists: the CPU registers, IME, the system counter (DIV_COUNTER),
 * SB, SC, DIV, TIMA, TMA, TAC, IF and IE. Both are sampled at the same
 * point: the dump's IO and DIV_COUNTER are SameBoy's state when the opcode
 * at $0100 was read, before that fetch's 4 T-cycles, which is gb-c's state
 * right after gb_reset() (D4). PPU, APU, P1 and wave RAM are left to the
 * phases that build them (D5): the PPU registers came with phase 4 (D9),
 * and the APU's $FF10-$FF3F, wave RAM included, with phase 8
 * (docs/research/phase-8.md, D14, D15), together with the APU fields each
 * phase 8 step models (the dump's "APU" lines).
 *
 * Needs no SameBoy and no boot ROM, so it runs on every CI job; the dumps
 * themselves are regenerated from SameBoy by sameboy_post_boot_dmg_*.
 */
#include "core.h"
#include "gbt.h"
#include "rom.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifndef GB_POST_BOOT_DIR
#error "GB_POST_BOOT_DIR must name tests/sameboy-compare"
#endif

/* The APU fields of the dump gb-c holds (docs/research/phase-8.md, D15),
 * named as SameBoy's GB_apu_t names them. */
static const char *const apu_names[] = {
    "div_divider",
    "skip_div_event",
    "square_channels[0].pulse_length",
    "square_channels[1].pulse_length",
    "wave_channel.pulse_length",
    "noise_channel.pulse_length",
    "square_channels[0].length_enabled",
    "square_channels[1].length_enabled",
    "wave_channel.length_enabled",
    "noise_channel.length_enabled",
    /* The pulse channels and their envelope (D22, fourth step). */
    "lf_div",
    "samples[0]",
    "samples[1]",
    "square_clock_active[0]",
    "square_clock_active[1]",
    "square_duty_output[0]",
    "square_duty_output[1]",
    "square_channels[0].current_volume",
    "square_channels[0].volume_countdown",
    "square_channels[0].current_sample_index",
    "square_channels[0].sample_surpressed",
    "square_channels[0].sample_countdown",
    "square_channels[0].sample_length",
    "square_channels[0].envelope_clock.locked",
    "square_channels[0].envelope_clock.clock",
    "square_channels[0].envelope_clock.should_lock",
    "square_channels[0].just_reloaded",
    "square_channels[1].current_volume",
    "square_channels[1].volume_countdown",
    "square_channels[1].current_sample_index",
    "square_channels[1].sample_surpressed",
    "square_channels[1].sample_countdown",
    "square_channels[1].sample_length",
    "square_channels[1].envelope_clock.locked",
    "square_channels[1].envelope_clock.clock",
    "square_channels[1].envelope_clock.should_lock",
    "square_channels[1].just_reloaded",
    /* CH1's sweep (D22, fifth step). */
    "square_sweep_countdown",
    "square_sweep_calculate_countdown",
    "square_sweep_calculate_countdown_reload_timer",
    "sweep_length_addend",
    "shadow_sweep_sample_length",
    "unshifted_sweep",
    "square_sweep_instant_calculation_done",
    "channel_1_restart_hold",
    "channel1_completed_addend",
    /* CH3 (D22, sixth step). */
    "samples[2]",
    "wave_channel.enable",
    "wave_channel.shift",
    "wave_channel.sample_length",
    "wave_channel.sample_countdown",
    "wave_channel.current_sample_index",
    "wave_channel.current_sample_byte",
    "wave_channel.wave_form_just_read",
    "wave_channel.pulsed",
    "wave_channel.bugged_read_countdown",
    /* CH4 (D22, seventh step). */
    "samples[3]",
    "noise_channel.current_volume",
    "noise_channel.volume_countdown",
    "noise_channel.envelope_clock.locked",
    "noise_channel.envelope_clock.clock",
    "noise_channel.envelope_clock.should_lock",
    "noise_channel.lfsr",
    "noise_channel.narrow",
    "noise_channel.counter_countdown",
    "noise_channel.counter",
    "noise_channel.alignment",
    "noise_channel.current_lfsr_sample",
    "noise_channel.did_step_counter",
    "noise_channel.countdown_reloaded",
    "noise_channel.dmg_delayed_start",
    "noise_counter_active",
    "noise_background_counter_active",
    "noise_started_with_dac_disabled",
    "noise_feedback_latch",
};
#define APU_FIELDS (sizeof apu_names / sizeof apu_names[0])

/* The fields of one dump that D6 compares. */
typedef struct dump {
    unsigned a, f, b, c, d, e, h, l, sp, pc;
    unsigned ime;
    unsigned div_counter;
    unsigned io[0x80];
    unsigned ie;
    /* The APU fields gb-c models so far, by SameBoy's names (D15). */
    unsigned apu[APU_FIELDS];
    unsigned char apu_found[APU_FIELDS];
} dump;

/* Parses a dump written by sameboy-compare's dump command. Returns 0 if
 * every line D6 needs was found. */
static int read_dump(const char *path, dump *out)
{
    FILE *f = fopen(path, "r");
    char line[256];
    unsigned found = 0;
    size_t k;

    if (f == NULL)
        return -1;
    memset(out, 0, sizeof *out);
    while (fgets(line, sizeof line, f) != NULL) {
        unsigned base, i;
        int pos = 0;

        if (sscanf(line,
                   "CPU A:%2x F:%2x B:%2x C:%2x D:%2x E:%2x H:%2x "
                   "L:%2x SP:%4x PC:%4x",
                   &out->a, &out->f, &out->b, &out->c, &out->d, &out->e,
                   &out->h, &out->l, &out->sp, &out->pc)
            == 10) {
            found |= 1u;
        } else if (sscanf(line, "IME %u", &out->ime) == 1) {
            found |= 2u;
        } else if (sscanf(line, "DIV_COUNTER %4x", &out->div_counter) == 1) {
            found |= 4u;
        } else if (sscanf(line, "IO %4x%n", &base, &pos) == 1 && base >= 0xFF00u
                   && base <= 0xFF70u && (base & 0x0Fu) == 0u) {
            const char *p = line + pos;

            for (i = 0; i < 16u; i++) {
                int n = 0;

                if (sscanf(p, " %2x%n", &out->io[base - 0xFF00u + i], &n) != 1)
                    break;
                p += n;
            }
            if (i == 16u)
                found |= 8u << ((base - 0xFF00u) >> 4);
        } else if (sscanf(line, "IE %2x", &out->ie) == 1) {
            found |= 0x800u;
        } else {
            char name[64];
            unsigned value;

            if (sscanf(line, "APU %63s %x", name, &value) == 2)
                for (i = 0; i < APU_FIELDS; i++)
                    if (strcmp(name, apu_names[i]) == 0) {
                        out->apu[i] = value;
                        out->apu_found[i] = 1u;
                    }
        }
    }
    fclose(f);
    for (k = 0; k < APU_FIELDS; k++)
        if (!out->apu_found[k])
            return -1;
    return found == 0xFFFu ? 0 : -1;
}

typedef struct bench {
    void *memory;
    gb_core_t *gb;
    uint8_t rom[GBSC_ROM_SIZE];
} bench;

static bench *bench_new(const uint8_t *rom)
{
    bench *b = calloc(1, sizeof *b);

    if (b == NULL)
        abort();
    memcpy(b->rom, rom, sizeof b->rom);
    b->memory = malloc(gb_core_size());
    if (b->memory == NULL
        || gb_init(b->memory, gb_core_size(), GB_MODEL_DMG_B, &b->gb) != GB_OK
        || gb_load_rom(b->gb, b->rom, sizeof b->rom) != GB_OK)
        abort();
    gb_reset(b->gb);
    return b;
}

static void bench_free(bench *b)
{
    free(b->memory);
    free(b);
}

/* The registers of $FF00-$FF7F and IE that phase 3 builds (D6), and the
 * PPU registers (phase-4.md, D9), STAT and LY included: they depend on
 * where the PPU is at $0100, which test_boot_handoff ties to the boot ROM
 * path that sameboy-compare checks against SameBoy (D9). DMA is not
 * built until rung 6 and reads $FF, SameBoy's power-on value. */
static const uint8_t compared_io[] = {
    0x01u, /* SB */
    0x02u, /* SC */
    0x04u, /* DIV */
    0x05u, /* TIMA */
    0x06u, /* TMA */
    0x07u, /* TAC */
    0x0Fu, /* IF */
    0x40u, /* LCDC */
    0x41u, /* STAT */
    0x42u, /* SCY */
    0x43u, /* SCX */
    0x44u, /* LY */
    0x45u, /* LYC */
    0x46u, /* DMA */
    0x47u, /* BGP */
    0x48u, /* OBP0 */
    0x49u, /* OBP1 */
    0x4Au, /* WY */
    0x4Bu  /* WX */
};

static void check_against(gbt_ctx *t, gbsc_rom_kind kind, const char *file)
{
    uint8_t rom[GBSC_ROM_SIZE];
    dump want;
    bench *b;
    const gb_cpu *cpu;
    size_t i;

    if (!GBT_CHECK(t, read_dump(file, &want) == 0))
        return;
    gbsc_make_rom(rom, kind);
    b = bench_new(rom);
    cpu = &b->gb->cpu;

    GBT_CHECK(t, cpu->a == want.a);
    GBT_CHECK(t, cpu->f == want.f);
    GBT_CHECK(t, cpu->b == want.b);
    GBT_CHECK(t, cpu->c == want.c);
    GBT_CHECK(t, cpu->d == want.d);
    GBT_CHECK(t, cpu->e == want.e);
    GBT_CHECK(t, cpu->h == want.h);
    GBT_CHECK(t, cpu->l == want.l);
    GBT_CHECK(t, cpu->sp == want.sp);
    GBT_CHECK(t, cpu->pc == want.pc);
    GBT_CHECK(t, cpu->ime == want.ime);
    GBT_CHECK(t, b->gb->timer.counter == want.div_counter);
    for (i = 0; i < sizeof compared_io; i++) {
        uint16_t addr = (uint16_t)(0xFF00u | compared_io[i]);

        if (!GBT_CHECK(t, gb_peek(b->gb, addr) == want.io[compared_io[i]]))
            fprintf(stderr, "  $%04X: gb-c $%02X, SameBoy $%02X\n",
                    (unsigned)addr, (unsigned)gb_peek(b->gb, addr),
                    want.io[compared_io[i]]);
    }
    for (i = 0x10u; i <= 0x3Fu; i++) {
        uint16_t addr = (uint16_t)(0xFF00u | i);

        if (!GBT_CHECK(t, gb_peek(b->gb, addr) == want.io[i]))
            fprintf(stderr, "  $%04X: gb-c $%02X, SameBoy $%02X\n",
                    (unsigned)addr, (unsigned)gb_peek(b->gb, addr), want.io[i]);
    }
    GBT_CHECK(t, gb_peek(b->gb, 0xFFFFu) == want.ie);
    /* The frame sequencer and the lengths (D15; D22, third step), the
     * pulse channels and their envelope (fourth step), CH1's sweep (fifth
     * step), CH3 (sixth step), CH4 (seventh step). */
    {
        const gb_apu *apu = &b->gb->apu;
        const unsigned have[APU_FIELDS] = {
            apu->div_divider,
            apu->skip_div_event,
            apu->length[0],
            apu->length[1],
            apu->length[2],
            apu->length[3],
            apu->length_enabled[0],
            apu->length_enabled[1],
            apu->length_enabled[2],
            apu->length_enabled[3],
            apu->lf_div,
            apu->samples[0],
            apu->samples[1],
            apu->square[0].clock_active,
            apu->square[1].clock_active,
            apu->square[0].duty_output,
            apu->square[1].duty_output,
            apu->square[0].env.volume,
            apu->square[0].env.countdown,
            apu->square[0].index,
            apu->square[0].suppressed,
            apu->square[0].countdown,
            apu->square[0].period,
            apu->square[0].env.locked,
            apu->square[0].env.clock,
            apu->square[0].env.lock_next,
            apu->square[0].just_reloaded,
            apu->square[1].env.volume,
            apu->square[1].env.countdown,
            apu->square[1].index,
            apu->square[1].suppressed,
            apu->square[1].countdown,
            apu->square[1].period,
            apu->square[1].env.locked,
            apu->square[1].env.clock,
            apu->square[1].env.lock_next,
            apu->square[1].just_reloaded,
            apu->sweep_countdown,
            apu->sweep_calc,
            apu->sweep_reload,
            apu->sweep_addend,
            apu->sweep_shadow,
            apu->sweep_unshifted,
            apu->sweep_instant,
            apu->restart_hold,
            apu->completed_addend,
            apu->samples[2],
            (unsigned)apu->regs[0x0Au] >> 7, /* NR30 bit 7 */
            apu->wave.shift,
            apu->wave.period,
            apu->wave.countdown,
            apu->wave.index,
            apu->wave.buffer,
            apu->wave.just_read,
            apu->wave.pulsed,
            apu->wave.bugged_read,
            apu->samples[3],
            apu->noise.env.volume,
            apu->noise.env.countdown,
            apu->noise.env.locked,
            apu->noise.env.clock,
            apu->noise.env.lock_next,
            apu->noise.lfsr,
            apu->noise.narrow,
            apu->noise.countdown,
            apu->noise.counter,
            apu->noise.alignment,
            apu->noise.sample,
            apu->noise.did_step,
            apu->noise.just_reloaded,
            apu->noise.delayed_start,
            apu->noise.counting,
            apu->noise.background,
            apu->noise.started_no_dac,
            apu->noise.feedback,
        };

        for (i = 0; i < APU_FIELDS; i++)
            if (!GBT_CHECK(t, have[i] == want.apu[i]))
                fprintf(stderr, "  APU %s: gb-c %X, SameBoy %X\n", apu_names[i],
                        have[i], want.apu[i]);
    }
    bench_free(b);
}

static void test_checksum_zero(gbt_ctx *t)
{
    check_against(t, GBSC_ROM_CHECKSUM_ZERO,
                  GB_POST_BOOT_DIR "/post-boot-dmg-checksum-zero.txt");
}

static void test_checksum_nonzero(gbt_ctx *t)
{
    check_against(t, GBSC_ROM_CHECKSUM_NONZERO,
                  GB_POST_BOOT_DIR "/post-boot-dmg-checksum-nonzero.txt");
}

/* The flags come from the boot ROM's final ADD A,($014D), not from
 * "checksum is zero or not": with checksum $20 A is $E0 before it, so the
 * sum carries out of bit 7 but not out of bit 3, and F = $90 (Z and C).
 * Pan Docs, "Power Up Sequence", says $B0 for any non-zero checksum; the
 * pinned SameBoy, running the official boot ROM, hands over $90 for this
 * header (sameboy-compare compare on such a ROM: no divergence at entry
 * 0). The test ROM is the checksum-zero one with its tuned title byte
 * lowered by $20, which raises the checksum by $20. */
static void test_checksum_low_nibble_zero(gbt_ctx *t)
{
    uint8_t rom[GBSC_ROM_SIZE];
    bench *b;

    gbsc_make_rom(rom, GBSC_ROM_CHECKSUM_ZERO);
    rom[0x0142] = (uint8_t)(rom[0x0142] - 0x20u);
    rom[0x014D] = 0x20u;
    b = bench_new(rom);
    GBT_CHECK(t, b->gb->cpu.f == 0x90u);
    bench_free(b);
}

int main(void)
{
    static const gbt_case cases[] = {
        {"post-boot state equals the checksum-zero dump", test_checksum_zero},
        {"post-boot state equals the checksum-nonzero dump",
         test_checksum_nonzero},
        {"checksum $20 hands over F = $90", test_checksum_low_nibble_zero},
    };

    return gbt_run(cases, GBT_COUNT(cases));
}
