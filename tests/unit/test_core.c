/*
 * The core behind include/gb/gb.h (docs/research/phase-3.md, M2, M3, M7,
 * M9; D4, D5): lifecycle, execution, callbacks and the DMG memory map, run
 * on synthetic ROMs whose code is written byte by byte below.
 *
 * Every test builds its own core in its own buffer: nothing is shared, as
 * the core keeps no global state (AGENTS.md, rule 5).
 */
#include "gb/gb.h"

#include <stddef.h>
#include <stdlib.h>
#include <string.h>

#include "gbt.h"

#define ROM_SIZE 0x8000u

/* A core with its memory and its ROM. */
typedef struct bench {
    void *memory;
    gb_core_t *gb;
    uint8_t rom[ROM_SIZE];
    /* Instruction callback log. */
    unsigned instructions;
    uint16_t first_pc;
    uint8_t first_opcode;
    uint64_t first_clock;
    unsigned stop_after; /* request a stop at this instruction; 0 never */
} bench;

static void on_instruction(void *user, uint16_t pc, uint8_t opcode)
{
    bench *b = user;

    if (b->instructions == 0u) {
        b->first_pc = pc;
        b->first_opcode = opcode;
        b->first_clock = gb_clock_count(b->gb);
    }
    b->instructions++;
    if (b->instructions == b->stop_after)
        gb_request_stop(b->gb);
}

/* A ROM with no mapper (type $00), filled with HALT, with code at $0100
 * (Pan Docs, "The Cartridge Header": the entry point). */
static bench *bench_new(const uint8_t *code, size_t len)
{
    bench *b = calloc(1, sizeof *b);
    gb_callbacks cb;

    if (b == NULL)
        abort();
    memset(b->rom, 0x76, sizeof b->rom);
    memset(b->rom + 0x0104, 0x00, 0x4C); /* header: type $00, sizes 0 */
    memcpy(b->rom + 0x0100, code, len);
    b->memory = malloc(gb_core_size());
    if (b->memory == NULL
        || gb_init(b->memory, gb_core_size(), GB_MODEL_DMG_B, &b->gb) != GB_OK
        || gb_load_rom(b->gb, b->rom, sizeof b->rom) != GB_OK)
        abort();
    memset(&cb, 0, sizeof cb);
    cb.user = b;
    cb.instruction = on_instruction;
    gb_set_callbacks(b->gb, &cb);
    gb_reset(b->gb);
    return b;
}

static void bench_free(bench *b)
{
    free(b->memory);
    free(b);
}

/* Runs n instructions (or halted M-cycles). */
static void steps(bench *b, unsigned n)
{
    while (n--)
        gb_step(b->gb);
}

/* --- Lifecycle ------------------------------------------------------------ */

static void test_init_rejects_bad_arguments(gbt_ctx *t)
{
    size_t size = gb_core_size();
    unsigned char *memory = malloc(size + 1u);
    gb_core_t *gb = NULL;

    GBT_CHECK(t, size > 0u);
    GBT_CHECK(t, memory != NULL);
    if (memory == NULL)
        return;
    GBT_CHECK(t, gb_init(NULL, size, GB_MODEL_DMG_B, &gb)
                     == GB_ERR_INVALID_ARGUMENT);
    GBT_CHECK(t, gb_init(memory, size - 1u, GB_MODEL_DMG_B, &gb)
                     == GB_ERR_INVALID_ARGUMENT);
    GBT_CHECK(t, gb_init(memory, size, GB_MODEL_DMG_B, NULL)
                     == GB_ERR_INVALID_ARGUMENT);
    GBT_CHECK(t, gb_init(memory + 1, size, GB_MODEL_DMG_B, &gb)
                     == GB_ERR_INVALID_ARGUMENT);
    GBT_CHECK(t, gb_init(memory, size, (gb_model)0, &gb) == GB_ERR_UNSUPPORTED);
    /* The models the core runs so far (docs/research/phase-12.md, D17):
     * the DMG-0, the DMG-C, the DMG-A as the DMG-B's name, and the MGB,
     * with the Game Boy Light as its name. */
    GBT_CHECK(t,
              gb_init(memory, size, (gb_model)13, &gb) == GB_ERR_UNSUPPORTED);
    /* The CGB-E runs from phase 15's third step on, the CGB-D from its
     * sixteenth and the CGB-C from its seventeenth; the other two CGB
     * models have a name and no core yet, each landing with its step
     * (docs/research/phase-15.md, D3, D17). */
    GBT_CHECK(t, gb_init(memory, size, GB_MODEL_CGB_E, &gb) == GB_OK);
    GBT_CHECK(t, gb_init(memory, size, GB_MODEL_CGB_D, &gb) == GB_OK);
    GBT_CHECK(t, gb_init(memory, size, GB_MODEL_CGB_C, &gb) == GB_OK);
    GBT_CHECK(t,
              gb_init(memory, size, GB_MODEL_CGB_B, &gb) == GB_ERR_UNSUPPORTED);
    GBT_CHECK(t,
              gb_init(memory, size, GB_MODEL_CGB_A, &gb) == GB_ERR_UNSUPPORTED);
    GBT_CHECK(t,
              gb_init(memory, size, GB_MODEL_CGB_0, &gb) == GB_ERR_UNSUPPORTED);
    /* The three SGB models, the SGB by its other name too
     * (docs/research/phase-13.md, D4, D17, second step). */
    GBT_CHECK(t, gb_init(memory, size, GB_MODEL_SGB_NTSC, &gb) == GB_OK);
    GBT_CHECK(t, gb_init(memory, size, GB_MODEL_SGB, &gb) == GB_OK);
    GBT_CHECK(t, gb_init(memory, size, GB_MODEL_SGB_PAL, &gb) == GB_OK);
    GBT_CHECK(t, gb_init(memory, size, GB_MODEL_SGB2, &gb) == GB_OK);
    GBT_CHECK(t, gb_init(memory, size, GB_MODEL_MGB, &gb) == GB_OK);
    GBT_CHECK(t, gb_init(memory, size, GB_MODEL_MGL, &gb) == GB_OK);
    GBT_CHECK(t, gb_init(memory, size, GB_MODEL_DMG_0, &gb) == GB_OK);
    GBT_CHECK(t, gb_init(memory, size, GB_MODEL_DMG_C, &gb) == GB_OK);
    GBT_CHECK(t, gb_init(memory, size, GB_MODEL_DMG_A, &gb) == GB_OK);
    GBT_CHECK(t, gb_init(memory, size, GB_MODEL_DMG_B, &gb) == GB_OK);
    GBT_CHECK(t, gb == (gb_core_t *)(void *)memory);
    free(memory);
}

/* Each model's clock (docs/research/phase-13.md, M2, D4): 4,194,304 Hz
 * for every model with its own crystal, the SGB2 among them (Pan Docs,
 * "Timing"), and the Super NES's master clock divided by 5 for the SGB,
 * 21,477,272 Hz on NTSC and 21,281,370 Hz on PAL (SameBoy
 * SGB_NTSC_FREQUENCY, SGB_PAL_FREQUENCY, Core/gb.h:67-70), and the CGB-E
 * the CGB-D and the CGB-C in single speed, double speed a step of its own
 * (phase-15.md, steps 12, 16 and 17). What is not a model, or a model
 * with no core yet, has no rate. */
static void test_clock_rate_is_the_models(gbt_ctx *t)
{
    GBT_CHECK(t, gb_clock_rate(GB_MODEL_DMG_0) == GB_CLOCK_HZ);
    GBT_CHECK(t, gb_clock_rate(GB_MODEL_DMG_A) == GB_CLOCK_HZ);
    GBT_CHECK(t, gb_clock_rate(GB_MODEL_DMG_B) == GB_CLOCK_HZ);
    GBT_CHECK(t, gb_clock_rate(GB_MODEL_DMG_C) == GB_CLOCK_HZ);
    GBT_CHECK(t, gb_clock_rate(GB_MODEL_MGB) == GB_CLOCK_HZ);
    GBT_CHECK(t, gb_clock_rate(GB_MODEL_MGL) == GB_CLOCK_HZ);
    GBT_CHECK(t, gb_clock_rate(GB_MODEL_SGB2) == GB_CLOCK_HZ);
    GBT_CHECK(t, gb_clock_rate(GB_MODEL_SGB_NTSC) == UINT32_C(4295454));
    GBT_CHECK(t, gb_clock_rate(GB_MODEL_SGB) == UINT32_C(4295454));
    GBT_CHECK(t, gb_clock_rate(GB_MODEL_SGB_PAL) == UINT32_C(4256274));
    GBT_CHECK(t, gb_clock_rate((gb_model)0) == 0u);
    GBT_CHECK(t, gb_clock_rate(GB_MODEL_CGB_E) == GB_CLOCK_HZ);
    GBT_CHECK(t, gb_clock_rate(GB_MODEL_CGB_D) == GB_CLOCK_HZ);
    GBT_CHECK(t, gb_clock_rate(GB_MODEL_CGB_C) == GB_CLOCK_HZ);
    GBT_CHECK(t, gb_clock_rate(GB_MODEL_CGB_B) == 0u); /* no core yet */
    GBT_CHECK(t, gb_clock_rate((gb_model)13) == 0u);
}

/* The ROM must hold a header (Pan Docs, "The Cartridge Header", $0100-
 * $014F); a mapper this build lacks is unsupported, not bad. */
static void test_load_rom_checks_the_cartridge(gbt_ctx *t)
{
    static const uint8_t nop[] = {0x00};
    bench *b = bench_new(nop, 1u);

    GBT_CHECK(t, gb_load_rom(b->gb, NULL, ROM_SIZE) == GB_ERR_INVALID_ARGUMENT);
    GBT_CHECK(t, gb_load_rom(b->gb, b->rom, 0x14Fu) == GB_ERR_BAD_ROM);
    b->rom[0x0147] = 0x22; /* MBC7: phase 21 */
    GBT_CHECK(t, gb_load_rom(b->gb, b->rom, ROM_SIZE) == GB_ERR_UNSUPPORTED);
    b->rom[0x0147] = 0x00;
    GBT_CHECK(t, gb_load_rom(b->gb, b->rom, ROM_SIZE) == GB_OK);
    bench_free(b);
}

/* A boot ROM is 256 bytes (Pan Docs, "Power Up Sequence"); NULL removes
 * it. */
static void test_load_boot_rom_checks_the_size(gbt_ctx *t)
{
    static const uint8_t nop[] = {0x00};
    static const uint8_t boot[GB_DMG_BOOT_ROM_SIZE] = {0};
    bench *b = bench_new(nop, 1u);

    GBT_CHECK(t, gb_load_boot_rom(b->gb, boot, 255u) == GB_ERR_BAD_ROM);
    GBT_CHECK(t, gb_load_boot_rom(b->gb, boot, sizeof boot) == GB_OK);
    GBT_CHECK(t, gb_load_boot_rom(b->gb, NULL, 0u) == GB_OK);
    bench_free(b);
}

/* A synthetic boot ROM: every byte its own low address byte, except the
 * code at $0000 below, so a read shows which memory answered. */
static void boot_rom_with(uint8_t *boot, const uint8_t *code, size_t len)
{
    unsigned i;

    for (i = 0; i < GB_DMG_BOOT_ROM_SIZE; i++)
        boot[i] = (uint8_t)i;
    memcpy(boot, code, len);
}

/* With a boot ROM, gb_reset() powers the machine on at $0000 (gb.h): every
 * CPU register 0, as SameBoy's GB_reset() leaves them (gb.c:1716, memset
 * of the whole state), the LCD off (LCDC $00, LY 0, STAT mode 0), IF
 * empty, SC $7E and the system counter at 8, so DIV reads 0
 * (GB_set_internal_div_counter(gb, 8), gb.c:1768); OBP0 and OBP1 power on
 * at $FF (gb.c:1781-1783; phase-4.md, D9). $FF50 reads $FE while the boot
 * ROM is mapped (SameBoy read_high_memory, memory.c:719-720; GBCTR, "Boot
 * ROM registers": bits 7-1 read 1). */
static void test_reset_with_a_boot_rom_powers_on_at_0000(gbt_ctx *t)
{
    static const uint8_t nop[] = {0x00};
    uint8_t boot[GB_DMG_BOOT_ROM_SIZE];
    bench *b = bench_new(nop, 1u);
    gb_cpu_regs r;

    boot_rom_with(boot, nop, 0u);
    GBT_CHECK(t, gb_load_boot_rom(b->gb, boot, sizeof boot) == GB_OK);
    gb_reset(b->gb);
    gb_get_cpu_regs(b->gb, &r);
    GBT_CHECK(t, r.pc == 0x0000u && r.sp == 0x0000u);
    GBT_CHECK(t, r.a == 0u && r.f == 0u && r.b == 0u && r.c == 0u && r.d == 0u
                     && r.e == 0u && r.h == 0u && r.l == 0u);
    GBT_CHECK(t, gb_clock_count(b->gb) == 0u);
    GBT_CHECK(t, gb_peek(b->gb, 0xFF50u) == 0xFEu);
    GBT_CHECK(t, gb_peek(b->gb, 0xFF40u) == 0x00u);
    GBT_CHECK(t, gb_peek(b->gb, 0xFF44u) == 0x00u);
    GBT_CHECK(t, (gb_peek(b->gb, 0xFF41u) & 3u) == 0u);
    GBT_CHECK(t, gb_peek(b->gb, 0xFF47u) == 0x00u);
    GBT_CHECK(t, gb_peek(b->gb, 0xFF48u) == 0xFFu);
    GBT_CHECK(t, gb_peek(b->gb, 0xFF49u) == 0xFFu);
    GBT_CHECK(t, gb_peek(b->gb, 0xFF0Fu) == 0xE0u);
    GBT_CHECK(t, gb_peek(b->gb, 0xFF02u) == 0x7Eu);
    GBT_CHECK(t, gb_peek(b->gb, 0xFF04u) == 0x00u);
    bench_free(b);
}

/* $0000-$00FF reads the boot ROM until $FF50 bit 0 is written with 1; the
 * bit only goes from 0 to 1, and $FF50 then reads $FF (GBCTR, "Boot ROM
 * registers"; SameBoy read_rom, memory.c:273, and the $FF50 write,
 * memory.c:1629-1630; phase-4.md, M11). $0100 on is the cartridge's. */
static void test_ff50_unmaps_the_boot_rom_for_good(gbt_ctx *t)
{
    static const uint8_t nop[] = {0x00};
    static const uint8_t code[] = {
        0x3E, 0xFE, /* LD A,$FE: bit 0 clear */
        0xE0, 0x50, /* LDH ($FF50),A: still mapped */
        0x3C,       /* INC A: $FF */
        0xE0, 0x50, /* LDH ($FF50),A: unmapped */
        0xAF,       /* XOR A */
        0xE0, 0x50, /* LDH ($FF50),A: stays unmapped */
    };
    uint8_t boot[GB_DMG_BOOT_ROM_SIZE];
    bench *b = bench_new(nop, 1u);

    boot_rom_with(boot, code, sizeof code);
    b->rom[0x00F0] = 0x5A;
    GBT_CHECK(t, gb_load_boot_rom(b->gb, boot, sizeof boot) == GB_OK);
    gb_reset(b->gb);
    GBT_CHECK(t, gb_peek(b->gb, 0x00F0u) == 0xF0u);
    GBT_CHECK(t, gb_peek(b->gb, 0x0100u) == 0x00u);
    steps(b, 2u);
    GBT_CHECK(t, gb_peek(b->gb, 0x00F0u) == 0xF0u);
    GBT_CHECK(t, gb_peek(b->gb, 0xFF50u) == 0xFEu);
    steps(b, 2u);
    GBT_CHECK(t, gb_peek(b->gb, 0x00F0u) == 0x5Au);
    GBT_CHECK(t, gb_peek(b->gb, 0xFF50u) == 0xFFu);
    steps(b, 2u);
    GBT_CHECK(t, gb_peek(b->gb, 0x00F0u) == 0x5Au);
    GBT_CHECK(t, gb_peek(b->gb, 0xFF50u) == 0xFFu);
    /* A power cycle maps it again. */
    gb_reset(b->gb);
    GBT_CHECK(t, gb_peek(b->gb, 0x00F0u) == 0xF0u);
    bench_free(b);
}

/* Removing the boot ROM brings back the $0100 start. */
static void test_removing_the_boot_rom_starts_at_0100(gbt_ctx *t)
{
    static const uint8_t nop[] = {0x00};
    uint8_t boot[GB_DMG_BOOT_ROM_SIZE];
    bench *b = bench_new(nop, 1u);
    gb_cpu_regs r;

    boot_rom_with(boot, nop, 0u);
    GBT_CHECK(t, gb_load_boot_rom(b->gb, boot, sizeof boot) == GB_OK);
    GBT_CHECK(t, gb_load_boot_rom(b->gb, NULL, 0u) == GB_OK);
    gb_reset(b->gb);
    gb_get_cpu_regs(b->gb, &r);
    GBT_CHECK(t, r.pc == 0x0100u);
    GBT_CHECK(t, gb_peek(b->gb, 0xFF50u) == 0xFFu);
    bench_free(b);
}

/* Without a boot ROM execution starts at $0100 with SP = $FFFE (Pan Docs,
 * "Power Up Sequence"); the rest of the post-boot state is phase-3.md, D6
 * (D8, third change). */
static void test_reset_starts_at_0100(gbt_ctx *t)
{
    static const uint8_t nop[] = {0x00};
    bench *b = bench_new(nop, 1u);
    gb_cpu_regs r;

    gb_get_cpu_regs(b->gb, &r);
    GBT_CHECK(t, r.pc == 0x0100u && r.sp == 0xFFFEu);
    GBT_CHECK(t, gb_clock_count(b->gb) == 0u);
    bench_free(b);
}

/* --- Execution ------------------------------------------------------------ */

/* One instruction per gb_step, 4 clocks per M-cycle (cpu.h): NOP is 1
 * M-cycle, LD A,(nn) 4 (Pan Docs, "CPU Instruction Set"). */
static void test_step_counts_clocks(gbt_ctx *t)
{
    static const uint8_t code[] = {0x00, 0xFA, 0x00, 0xC0};
    bench *b = bench_new(code, sizeof code);

    GBT_CHECK(t, gb_step(b->gb) == 4u);
    GBT_CHECK(t, gb_step(b->gb) == 16u);
    GBT_CHECK(t, gb_clock_count(b->gb) == 20u);
    bench_free(b);
}

/* The instruction callback fires once the opcode fetch M-cycle has ended
 * (gb.h; SameBoy's execution callback): the first at $0100 sees 4 clocks. */
static void test_instruction_callback(gbt_ctx *t)
{
    static const uint8_t code[] = {0x00, 0x00};
    bench *b = bench_new(code, sizeof code);

    steps(b, 2u);
    GBT_CHECK(t, b->instructions == 2u);
    GBT_CHECK(t, b->first_pc == 0x0100u && b->first_opcode == 0x00u);
    GBT_CHECK(t, b->first_clock == 4u);
    bench_free(b);
}

/* The boot ROM leaves the LCD on, so a call runs to the next VBlank
 * (gb.h; docs/research/phase-4.md, M3): the frames it returns are one
 * frame apart, give or take the instruction a call ends on. */
static void test_run_frame_runs_a_frame(gbt_ctx *t)
{
    static const uint8_t loop[] = {0x18, 0xFE}; /* JR -2, 3 M-cycles */
    bench *b = bench_new(loop, sizeof loop);
    uint32_t first = gb_run_frame(b->gb);
    uint32_t second = gb_run_frame(b->gb);
    uint32_t third = gb_run_frame(b->gb);

    GBT_CHECK(t, first > 0u && first < GB_CLOCKS_PER_FRAME + 12u);
    GBT_CHECK(t, gb_clock_count(b->gb) == (uint64_t)first + second + third);
    GBT_CHECK(t, second > GB_CLOCKS_PER_FRAME - 12u
                     && second < GB_CLOCKS_PER_FRAME + 12u);
    GBT_CHECK(t,
              (uint64_t)second + third > 2u * GB_CLOCKS_PER_FRAME - 12u
                  && (uint64_t)second + third < 2u * GB_CLOCKS_PER_FRAME + 12u);
    bench_free(b);
}

/* gb_request_stop() from a callback ends gb_run_frame after the current
 * instruction (gb.h). */
static void test_request_stop_ends_the_frame(gbt_ctx *t)
{
    static const uint8_t loop[] = {0x00, 0x00, 0x00, 0x18, 0xFD};
    bench *b = bench_new(loop, sizeof loop);

    b->stop_after = 3u;
    GBT_CHECK(t, gb_run_frame(b->gb) == 12u);
    GBT_CHECK(t, b->instructions == 3u);
    b->stop_after = 0u;
    GBT_CHECK(t, gb_run_frame(b->gb) > 12u);
    bench_free(b);
}

/* --- Memory map (phase-3.md, M2, M3, D5) ---------------------------------- */

/* Writes $5A everywhere the map has storage, through the CPU, then checks
 * what reads back: WRAM and its echo, VRAM, OAM, HRAM and IE (Pan Docs,
 * "Memory Map"). The LCD is turned off first, so the PPU locks neither
 * VRAM nor OAM (test_ppu.c). */
static void test_ram_regions(gbt_ctx *t)
{
    static const uint8_t code[] = {
        0xAF, 0xE0, 0x40, /* XOR A; LDH ($FF40),A: LCD off */
        0x3E, 0x5A,       /* LD A,$5A */
        0xEA, 0x00, 0xC0, /* LD ($C000),A */
        0xEA, 0xFF, 0xDF, /* LD ($DFFF),A */
        0xEA, 0x01, 0xE0, /* LD ($E001),A: echo of $C001 */
        0xEA, 0x00, 0x80, /* LD ($8000),A: VRAM */
        0xEA, 0x9F, 0xFE, /* LD ($FE9F),A: OAM */
        0xE0, 0x80,       /* LDH ($FF80),A: HRAM */
        0xEA, 0xFE, 0xFF, /* LD ($FFFE),A */
        0xEA, 0xFF, 0xFF, /* LD ($FFFF),A: IE */
    };
    bench *b = bench_new(code, sizeof code);
    uint8_t c002 = gb_peek(b->gb, 0xC002u); /* its power-on byte */

    steps(b, 11u);
    GBT_CHECK(t, gb_peek(b->gb, 0xC000u) == 0x5Au);
    GBT_CHECK(t, gb_peek(b->gb, 0xE000u) == 0x5Au); /* echo reads WRAM */
    GBT_CHECK(t, gb_peek(b->gb, 0xDFFFu) == 0x5Au);
    GBT_CHECK(t, gb_peek(b->gb, 0xC001u) == 0x5Au); /* echo writes WRAM */
    GBT_CHECK(t, gb_peek(b->gb, 0xC002u) == c002);
    GBT_CHECK(t, gb_peek(b->gb, 0x8000u) == 0x5Au);
    GBT_CHECK(t, gb_peek(b->gb, 0xFE9Fu) == 0x5Au);
    GBT_CHECK(t, gb_peek(b->gb, 0xFF80u) == 0x5Au);
    GBT_CHECK(t, gb_peek(b->gb, 0xFFFEu) == 0x5Au);
    GBT_CHECK(t, gb_peek(b->gb, 0xFFFFu) == 0x5Au); /* IE: all 8 bits */
    bench_free(b);
}

/* With no mapper ROM writes go nowhere (Pan Docs, "No MBC"), and with no
 * cartridge RAM nothing drives the bus at $A000-$BFFF: it reads the last
 * value on the external bus, here the write to $A000 just made (GBCTR,
 * "Undriven bus values"; SameBoy read_mbc_ram(), memory.c:429-433;
 * test_ext_bus.c). */
static void test_rom_is_read_only_and_absent_ram_reads_the_bus(gbt_ctx *t)
{
    static const uint8_t code[] = {
        0x3E, 0x5A,       /* LD A,$5A */
        0xEA, 0x00, 0x21, /* LD ($2100),A */
        0xEA, 0x00, 0x01, /* LD ($0100),A */
        0xEA, 0x00, 0xA0, /* LD ($A000),A */
    };
    bench *b = bench_new(code, sizeof code);

    steps(b, 4u);
    GBT_CHECK(t, gb_peek(b->gb, 0x0100u) == 0x3Eu);
    GBT_CHECK(t, gb_peek(b->gb, 0x4000u) == 0x76u);
    GBT_CHECK(t, gb_peek(b->gb, 0xA000u) == 0x5Au);
    bench_free(b);
}

/* Unused I/O addresses read $FF and ignore writes (phase-3.md, D5),
 * $FF27-$FF2F among them, which the APU leaves unconnected. The APU's
 * registers and wave RAM are phase 8's (test_apu.c), the joypad's JOYP
 * phase 6's (test_joypad.c), $FEA0-$FEFF the PPU's (test_ppu.c), OAM DMA
 * ($FF46) phase 4's (test_dma.c). */
static void test_absent_registers_read_ff(gbt_ctx *t)
{
    static const uint16_t absent[] = {
        0xFF27u, 0xFF2Fu, 0xFF4Cu, 0xFF50u, 0xFF7Fu,
    };
    static const uint8_t code[] = {
        0xAF, /* XOR A */
        0xE0,
        0x27, /* LDH ($FF27),A */
    };
    bench *b = bench_new(code, sizeof code);
    size_t i;

    steps(b, 2u);
    for (i = 0; i < GBT_COUNT(absent); i++)
        GBT_CHECK(t, gb_peek(b->gb, absent[i]) == 0xFFu);
    bench_free(b);
}

/* IF keeps bits 4-0 and reads 1 in bits 7-5 (Pan Docs, "Interrupts";
 * SameBoy read_high_memory). */
static void test_if_register(gbt_ctx *t)
{
    static const uint8_t code[] = {
        0x3E, 0x1F, 0xE0, 0x0F, /* LD A,$1F; LDH ($FF0F),A */
        0xAF, 0xE0, 0x0F,       /* XOR A; LDH ($FF0F),A */
        0x3E, 0x04, 0xE0, 0x0F, /* LD A,$04; LDH ($FF0F),A */
    };
    bench *b = bench_new(code, sizeof code);

    steps(b, 2u);
    GBT_CHECK(t, gb_peek(b->gb, 0xFF0Fu) == 0xFFu);
    steps(b, 2u);
    GBT_CHECK(t, gb_peek(b->gb, 0xFF0Fu) == 0xE0u);
    steps(b, 2u);
    GBT_CHECK(t, gb_peek(b->gb, 0xFF0Fu) == 0xE4u);
    bench_free(b);
}

/* IE and IF are the CPU's interrupt inputs (phase-3.md, M7): a request
 * written to IF and enabled in IE is dispatched to its vector, which
 * clears its IF bit (Pan Docs, "Interrupts"). */
static void test_if_and_ie_reach_the_cpu(gbt_ctx *t)
{
    static const uint8_t code[] = {
        0x3E, 0x04, 0xE0, 0xFF, /* LD A,$04; LDH ($FFFF),A: IE timer */
        0xE0, 0x0F,             /* LDH ($FF0F),A: IF timer */
        0xFB,                   /* EI */
        0x00,                   /* NOP: EI's delay */
        0x00,
    };
    bench *b = bench_new(code, sizeof code);
    gb_cpu_regs r;

    steps(b, 5u);
    GBT_CHECK(t, gb_step(b->gb) == 20u); /* dispatch, 5 M-cycles */
    gb_get_cpu_regs(b->gb, &r);
    GBT_CHECK(t, r.pc == 0x0050u);
    GBT_CHECK(t, gb_peek(b->gb, 0xFF0Fu) == 0xE0u);
    bench_free(b);
}

/* --- Power-on RAM (docs/research/phase-4.md, M13, D6) --------------------- */

/* WRAM, HRAM and OAM power on with SameBoy's DMG-B pattern drawn from the
 * core's fixed seed. The bytes below are SameBoy's at ea667ad7 for that
 * seed (tests/sameboy-compare/test_power_on_ram.c compares every byte on
 * the jobs that build SameBoy); checking a few here keeps the pattern
 * checked on every CI job, big-endian ones included. Two power cycles give
 * the same bytes, and WRAM is neither all $00 nor all $FF (BullyGB,
 * initram.asm). */
static void test_power_on_ram(gbt_ctx *t)
{
    static const struct {
        uint16_t addr;
        uint8_t value[4];
    } want[] = {
        {0xC000u, {0x62u, 0xFBu, 0x43u, 0x7Bu}}, /* bit 8 clear: OR */
        {0xC100u, {0xC0u, 0xA0u, 0x04u, 0xA0u}}, /* bit 8 set: AND */
        {0xDFFCu, {0x00u, 0x1Cu, 0x81u, 0xA1u}},
        {0xFF80u, {0x01u, 0x37u, 0x10u, 0xFBu}}, /* HRAM */
    };
    static const struct {
        uint16_t addr;
        uint8_t value[4];
    } oam[] = {
        {0xFE00u, {0xB7u, 0xFFu, 0x00u, 0x00u}},
        {0xFE9Cu, {0x9Fu, 0x9Fu, 0x00u, 0x00u}},
    };
    static const uint8_t code[] = {
        0x3E, 0x77,       /* LD A,$77 */
        0xEA, 0x00, 0xC0, /* LD ($C000),A */
    };
    static const uint8_t halt[] = {0x76}; /* HALT, IE = 0: halted for good */
    bench *b = bench_new(code, sizeof code);
    size_t i, j;
    unsigned addr, zeros = 0, ones = 0;

    for (i = 0; i < GBT_COUNT(want); i++)
        for (j = 0; j < 4u; j++)
            GBT_CHECK(t, gb_peek(b->gb, (uint16_t)(want[i].addr + j))
                             == want[i].value[j]);
    for (addr = 0xC000u; addr < 0xE000u; addr++) {
        zeros += gb_peek(b->gb, (uint16_t)addr) == 0x00u;
        ones += gb_peek(b->gb, (uint16_t)addr) == 0xFFu;
    }
    GBT_CHECK(t, zeros < 0x2000u && ones < 0x2000u);

    steps(b, 2u);
    GBT_CHECK(t, gb_peek(b->gb, 0xC000u) == 0x77u);
    gb_reset(b->gb);
    GBT_CHECK(t, gb_peek(b->gb, 0xC000u) == 0x62u);
    bench_free(b);

    /* OAM: the PPU starts in VBlank (phase-4.md, D9), where it locks no
     * OAM (M7). */
    b = bench_new(halt, sizeof halt);
    GBT_CHECK(t, (gb_peek(b->gb, 0xFF41u) & 3u) == 1u);
    for (i = 0; i < GBT_COUNT(oam); i++)
        for (j = 0; j < 4u; j++)
            GBT_CHECK(t, gb_peek(b->gb, (uint16_t)(oam[i].addr + j))
                             == oam[i].value[j]);
    bench_free(b);
}

/* Instances share nothing (AGENTS.md, rule 5). */
static void test_two_cores_are_independent(gbt_ctx *t)
{
    static const uint8_t code[] = {0x3E, 0x77, 0xEA, 0x00, 0xC0};
    bench *a = bench_new(code, sizeof code);
    bench *b = bench_new(code, sizeof code);
    uint8_t c000 = gb_peek(b->gb, 0xC000u); /* its power-on byte */

    steps(a, 2u);
    GBT_CHECK(t, gb_peek(a->gb, 0xC000u) == 0x77u);
    GBT_CHECK(t, c000 != 0x77u && gb_peek(b->gb, 0xC000u) == c000);
    GBT_CHECK(t, gb_clock_count(b->gb) == 0u);
    bench_free(a);
    bench_free(b);
}

int main(void)
{
    static const gbt_case cases[] = {
        {"init rejects bad arguments", test_init_rejects_bad_arguments},
        {"the clock rate is the model's", test_clock_rate_is_the_models},
        {"load_rom checks the cartridge", test_load_rom_checks_the_cartridge},
        {"load_boot_rom checks the size", test_load_boot_rom_checks_the_size},
        {"reset with a boot ROM powers on at $0000",
         test_reset_with_a_boot_rom_powers_on_at_0000},
        {"$FF50 unmaps the boot ROM for good",
         test_ff50_unmaps_the_boot_rom_for_good},
        {"removing the boot ROM starts at $0100",
         test_removing_the_boot_rom_starts_at_0100},
        {"reset starts at $0100", test_reset_starts_at_0100},
        {"step counts clocks", test_step_counts_clocks},
        {"instruction callback", test_instruction_callback},
        {"run_frame runs a frame", test_run_frame_runs_a_frame},
        {"power-on RAM", test_power_on_ram},
        {"request_stop ends the frame", test_request_stop_ends_the_frame},
        {"RAM regions", test_ram_regions},
        {"ROM is read-only and absent RAM reads the bus",
         test_rom_is_read_only_and_absent_ram_reads_the_bus},
        {"absent registers read $FF", test_absent_registers_read_ff},
        {"IF register", test_if_register},
        {"IF and IE reach the CPU", test_if_and_ie_reach_the_cpu},
        {"two cores are independent", test_two_cores_are_independent},
    };
    return gbt_run(cases, GBT_COUNT(cases));
}
