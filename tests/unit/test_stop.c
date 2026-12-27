/*
 * STOP on the whole core (docs/research/phase-6.md, M5-M7, D4, D5, D9,
 * D11): the DIV reset on entry, the counter, serial clock and PPU frozen
 * while stopped, the frames handed over meanwhile, the wake-up by a
 * selected JOYP line, the 4-clock hold with IME clear, and the selection
 * switch delay running out while stopped.
 *
 * Each case runs code from $0100 with no boot ROM through gb_step() and
 * reads the core's state through its private header, as test_timer does.
 * The CPU's side of the four branches is in test_cpu_control.
 */
#include "core.h"
#include "gbt.h"

#include <stdlib.h>
#include <string.h>

#define ROM_SIZE 0x8000u

typedef struct bench {
    void *memory;
    gb_core_t *gb;
    uint8_t rom[ROM_SIZE];
    gb_pixel frame[GB_SCREEN_WIDTH * GB_SCREEN_HEIGHT];
    unsigned frames;
} bench;

static void on_vblank(void *user)
{
    ((bench *)user)->frames++;
}

/* code at $0100, run from the post-boot state (LCD on, JOYP $CF). */
static bench *bench_new(const uint8_t *code, size_t len)
{
    bench *b = calloc(1, sizeof *b);
    gb_callbacks callbacks;

    if (b == NULL)
        abort();
    memcpy(b->rom + 0x0100, code, len);
    b->memory = malloc(gb_core_size());
    if (b->memory == NULL
        || gb_init(b->memory, gb_core_size(), GB_MODEL_DMG_B, &b->gb) != GB_OK
        || gb_load_rom(b->gb, b->rom, sizeof b->rom) != GB_OK)
        abort();
    memset(&callbacks, 0, sizeof callbacks);
    callbacks.user = b;
    callbacks.vblank = on_vblank;
    gb_set_callbacks(b->gb, &callbacks);
    gb_set_framebuffer(b->gb, b->frame);
    gb_reset(b->gb);
    return b;
}

static void bench_free(bench *b)
{
    free(b->memory);
    free(b);
}

static void steps(bench *b, unsigned n)
{
    while (n-- > 0u)
        gb_step(b->gb);
}

/* Steps until the CPU is stopped, at most 32 steps. */
static int run_to_stop(bench *b)
{
    unsigned n;

    for (n = 0; n < 32u && !b->gb->cpu.stopped; n++)
        gb_step(b->gb);
    return b->gb->cpu.stopped;
}

/* --- Entry ---------------------------------------------------------------- */

/* Entering STOP mode writes DIV as the CPU's DIV write does: the counter
 * is zeroed, and the timer's bit falling with it increments TIMA (Pan
 * Docs, "Reducing Power Consumption" and "Timer Obscure Behaviour";
 * SameBoy enter_stop_mode, sm83_cpu.c:359). Post-boot the counter is
 * $ABCC, whose bit 9 (TAC = 4) stays set for the few M-cycles before. */
static void test_entry_resets_div(gbt_ctx *t)
{
    static const uint8_t code[] = {
        0x3E, 0x04, 0xE0, 0x07, /* LD A,$04; LDH (TAC),A */
        0x10, 0x00,             /* STOP */
    };
    bench *b = bench_new(code, sizeof code);

    GBT_CHECK(t, run_to_stop(b));
    GBT_CHECK(t, b->gb->timer.counter == 0x0000u);
    GBT_CHECK(t, b->gb->timer.tima == 0x01u);
    GBT_CHECK(t, b->gb->cpu.pc == 0x0106u);
    bench_free(b);
}

/* --- While stopped -------------------------------------------------------- */

/* The counter is frozen while stopped, so DIV and TIMA stand still, at the
 * timer's fastest rate too (Pan Docs: DIV "only begins ticking again once
 * stop mode ends"; SameBoy timers_run returns while stopped, timing.c:
 * 297-305). */
static void test_counter_frozen(gbt_ctx *t)
{
    static const uint8_t code[] = {
        0x3E, 0x05, 0xE0, 0x07, /* LD A,$05; LDH (TAC),A: every 16 clocks */
        0x10, 0x00,             /* STOP */
    };
    bench *b = bench_new(code, sizeof code);
    uint8_t tima;

    GBT_CHECK(t, run_to_stop(b));
    tima = b->gb->timer.tima;
    steps(b, 20000u);
    GBT_CHECK(t, b->gb->cpu.stopped);
    GBT_CHECK(t, b->gb->timer.counter == 0x0000u);
    GBT_CHECK(t, b->gb->timer.tima == tima);
    bench_free(b);
}

/* The serial clock is an edge of the counter (serial.c), so a transfer
 * with the internal clock shifts no bit while stopped (SameBoy's serial
 * clock comes from GB_set_internal_div_counter, which timers_run does not
 * reach while stopped; phase-6.md, M6). Unfrozen, 8 bits at 8,192 Hz take
 * 4,096 clocks. */
static void test_serial_frozen(gbt_ctx *t)
{
    static const uint8_t code[] = {
        0x3E, 0x55, 0xE0, 0x01, /* LD A,$55; LDH (SB),A */
        0x3E, 0x81, 0xE0, 0x02, /* LD A,$81; LDH (SC),A */
        0x10, 0x00,             /* STOP */
    };
    bench *b = bench_new(code, sizeof code);

    GBT_CHECK(t, run_to_stop(b));
    steps(b, 4000u);
    GBT_CHECK(t, gb_peek(b->gb, 0xFF02u) == 0xFFu); /* bit 7: under way */
    GBT_CHECK(t, gb_peek(b->gb, 0xFF01u) == 0x55u);
    bench_free(b);
}

/* With the LCD on, the DMG PPU does not advance while stopped: LY, the
 * dot and STAT keep their values (SameBoy display.c:1593-1599; D9). The
 * core hands over a frame of shade 0 every frame's clocks instead, SameBoy's
 * DMG palette entry 0, which BGP does not reach (GB_display_vblank,
 * display.c:221-232; GB_update_dmg_palette, :13-28): BGP = $1B maps
 * colour 0 to shade 3 and is not applied. */
static void test_ppu_frozen(gbt_ctx *t)
{
    static const uint8_t code[] = {
        0x3E, 0x1B, 0xE0, 0x47, /* LD A,$1B; LDH (BGP),A */
        0x10, 0x00,             /* STOP */
    };
    bench *b = bench_new(code, sizeof code);
    uint8_t ly, stat;
    uint16_t dot;
    unsigned i;
    int all_shade_0 = 1;

    GBT_CHECK(t, run_to_stop(b));
    gb_bus_sync(b->gb);
    ly = gb_peek(b->gb, 0xFF44u);
    stat = gb_peek(b->gb, 0xFF41u);
    dot = b->gb->ppu.dot;
    for (i = 0; i < GB_SCREEN_WIDTH * GB_SCREEN_HEIGHT; i++)
        b->frame[i] = 2u; /* overwritten by the frames handed over */
    b->frames = 0u;
    steps(b, 2u * GB_CLOCKS_PER_FRAME / 4u + 16u);
    gb_bus_sync(b->gb);
    GBT_CHECK(t, gb_peek(b->gb, 0xFF44u) == ly);
    GBT_CHECK(t, gb_peek(b->gb, 0xFF41u) == stat);
    GBT_CHECK(t, b->gb->ppu.dot == dot);
    GBT_CHECK(t, b->frames == 2u);
    for (i = 0; i < GB_SCREEN_WIDTH * GB_SCREEN_HEIGHT; i++)
        all_shade_0 = all_shade_0 && b->frame[i] == 0u;
    GBT_CHECK(t, all_shade_0);
    bench_free(b);
}

/* With the LCD off, STOP hands over the LCD-off value, as any frame with
 * the LCD off: SameBoy's is_ppu_stopped needs LCDC.7 set, so its blank
 * frame takes palette entry 4 (GB_display_vblank, display.c:221-232;
 * docs/research/phase-9.md, D29). */
static void test_lcd_off_frames(gbt_ctx *t)
{
    static const uint8_t code[] = {
        0xAF, 0xE0, 0x40, /* XOR A; LDH (LCDC),A */
        0x10, 0x00,       /* STOP */
    };
    bench *b = bench_new(code, sizeof code);
    unsigned i;
    int all_off = 1;

    GBT_CHECK(t, run_to_stop(b));
    b->frames = 0u;
    steps(b, 2u * GB_CLOCKS_PER_FRAME / 4u + 16u);
    GBT_CHECK(t, b->frames == 2u);
    for (i = 0; i < GB_SCREEN_WIDTH * GB_SCREEN_HEIGHT; i++)
        all_off = all_off && b->frame[i] == GB_PIXEL_LCD_OFF;
    GBT_CHECK(t, all_off);
    bench_free(b);
}

/* --- Wake-up -------------------------------------------------------------- */

/* Only a selected line going low ends STOP mode, with IME clear and no
 * interrupt enabled (Pan Docs: "STOP is terminated by one of the P10 to
 * P13 lines going low"; SameBoy GB_cpu_run, sm83_cpu.c:1608-1619). With
 * the d-pad selected, A changes no line and Right does. */
static void test_woken_by_selected_line(gbt_ctx *t)
{
    static const uint8_t code[] = {
        0x3E, 0x20, 0xE0, 0x00, /* LD A,$20; LDH (JOYP),A: the d-pad */
        0x00, 0x00, 0x00, 0x00, /* NOPs: the switch lands */
        0x00, 0x00, 0x00, 0x00, /* (24 clocks at most, M3) */
        0x10, 0x00,             /* STOP */
        0x18, 0xFE,             /* JR -2 */
    };
    bench *b = bench_new(code, sizeof code);

    GBT_CHECK(t, run_to_stop(b));
    gb_set_joypad(b->gb, GB_BUTTON_A);
    steps(b, 100u);
    GBT_CHECK(t, b->gb->cpu.stopped && b->gb->cpu.pc == 0x010Eu);
    gb_set_joypad(b->gb, GB_BUTTON_A | GB_BUTTON_RIGHT);
    steps(b, 1u);
    GBT_CHECK(t, !b->gb->cpu.stopped && !b->gb->cpu.halted);
    steps(b, 1u);
    GBT_CHECK(t, b->gb->cpu.pc == 0x010Eu); /* the JR ran */
    bench_free(b);
}

/* With IME clear the DIV reset is held 4 clocks more (SameBoy
 * enter_stop_mode, div_cycles = -4, sm83_cpu.c:360-362; D11): of the 8
 * clocks that run after the wake (GB_cpu_run, :1615-1617) the counter
 * counts 4; with IME set it counts all 8. */
static void test_wake_hold_with_ime_clear(gbt_ctx *t)
{
    static const uint8_t ime_clear[] = {0xF3, 0x10, 0x00};     /* DI; STOP */
    static const uint8_t ime_set[] = {0xFB, 0x00, 0x10, 0x00}; /* EI; NOP */
    const uint8_t *code[2] = {ime_clear, ime_set};
    const size_t len[2] = {sizeof ime_clear, sizeof ime_set};
    static const uint16_t counter[2] = {0x0004u, 0x0008u};
    unsigned i;

    for (i = 0; i < 2u; i++) {
        bench *b = bench_new(code[i], len[i]);

        GBT_CHECK(t, run_to_stop(b));
        GBT_CHECK(t, b->gb->cpu.ime == i);
        steps(b, 10u);
        gb_set_joypad(b->gb, GB_BUTTON_START);
        steps(b, 1u);
        GBT_CHECK(t, !b->gb->cpu.stopped);
        GBT_CHECK(t, b->gb->timer.counter == counter[i]);
        bench_free(b);
    }
}

/* The joypad interrupt's filter has no clock in STOP mode and fills while
 * the CPU waits to go on (joypad.c; phase-6.md, D16): the line that ends
 * STOP mode has its request when the first instruction after it runs.
 * Stopped, it keeps its samples: a button released two M-cycles before
 * STOP mode begins leaves two low ones however long the CPU is stopped. */
static void test_filter_across_stop(gbt_ctx *t)
{
    static const uint8_t code[] = {
        0x00, 0x00, 0x00, 0x00, /* NOPs: the press's request */
        0xAF, 0xE0, 0x0F,       /* $0104: XOR A; LDH (IF),A */
        0x00, 0x10, 0x00,       /* $0107: NOP; STOP */
    };
    bench *b = bench_new(code, sizeof code);

    gb_set_joypad(b->gb, GB_BUTTON_A);
    while (b->gb->cpu.pc != 0x0107u)
        gb_step(b->gb);
    GBT_CHECK(t, b->gb->joypad.filter == 0x0Fu);
    GBT_CHECK(t, (b->gb->iflag & 0x10u) == 0u);
    gb_set_joypad(b->gb, 0u);
    steps(b, 2u); /* one sample in the NOP, one in STOP's fetch */
    GBT_CHECK(t, b->gb->cpu.stopped);
    steps(b, 100u);
    GBT_CHECK(t, b->gb->cpu.stopped);
    GBT_CHECK(t, b->gb->joypad.filter == 0x0Cu);
    GBT_CHECK(t, (b->gb->iflag & 0x10u) == 0u);
    gb_set_joypad(b->gb, GB_BUTTON_A);
    steps(b, 1u);
    GBT_CHECK(t, !b->gb->cpu.stopped);
    GBT_CHECK(t, b->gb->joypad.filter == 0x0Fu);
    GBT_CHECK(t, (b->gb->iflag & 0x10u) != 0u);
    bench_free(b);
}

/* An OAM DMA does not run while stopped (SameBoy GB_dma_run returns,
 * memory.c:1882, and GB_advance_cycles does not call it, timing.c:556; M6).
 * Leaving STOP mode runs 4 of its clocks at once (leave_stop_mode,
 * "TODO: verify this", sm83_cpu.c:376-378), but not the 8 wake clocks
 * after it, which SameBoy runs it through: docboy's hardware-verified
 * dma_stop_during_transfer_timing_round1/2 put the end of the transfer
 * two M-cycles after SameBoy's (phase-6.md, D15). 1 byte copied by the
 * step that wakes: the ROMs pin the total, not its split between the step
 * and the 8 clocks, which is a choice (D15; closing review). The source
 * is VRAM, off the bus the CPU fetches the code from. */
static void test_dma_frozen_and_woken(gbt_ctx *t)
{
    static const uint8_t code[] = {
        0x3E, 0x80, 0xE0, 0x46, /* LD A,$80; LDH (DMA),A: VRAM */
        0x00, 0x00,             /* NOPs: the warm-up */
        0x10, 0x00,             /* STOP */
    };
    bench *b = bench_new(code, sizeof code);
    uint8_t dest;

    GBT_CHECK(t, run_to_stop(b));
    dest = b->gb->dma.dest;
    GBT_CHECK(t, dest > 0u && dest < 0x10u);
    steps(b, 100u);
    GBT_CHECK(t, b->gb->dma.dest == dest);
    gb_set_joypad(b->gb, GB_BUTTON_A);
    steps(b, 1u);
    gb_bus_sync(b->gb);
    GBT_CHECK(t, !b->gb->cpu.stopped);
    GBT_CHECK(t, b->gb->dma.dest == (uint8_t)(dest + 1u));
    bench_free(b);
}

/* With a selected line low and nothing pending, STOP halts. Its fetch
 * runs a step of OAM DMA as any running M-cycle; its second byte's does
 * not, as SameBoy flushes it with the CPU halted (GB_dma_run returns when
 * halted, memory.c:1882); leave_stop_mode, which SameBoy calls on this
 * branch too, runs 4 clocks (sm83_cpu.c:441-449). 2 bytes copied by the
 * step, then none while halted (phase-4.md, M10). */
static void test_dma_in_halt_branch(gbt_ctx *t)
{
    static const uint8_t code[] = {
        0x3E, 0x80, 0xE0, 0x46, /* LD A,$80; LDH (DMA),A: VRAM */
        0x00, 0x00,             /* NOPs: the warm-up */
        0x10, 0x00,             /* STOP, at $0106 */
    };
    bench *b = bench_new(code, sizeof code);
    uint8_t dest;

    gb_set_joypad(b->gb, GB_BUTTON_START); /* JOYP $CF: both rows */
    while (b->gb->cpu.pc != 0x0106u)
        gb_step(b->gb);
    dest = b->gb->dma.dest;
    GBT_CHECK(t, dest > 0u && dest < 0x10u);
    gb_step(b->gb);
    gb_bus_sync(b->gb);
    GBT_CHECK(t, b->gb->cpu.halted && !b->gb->cpu.stopped);
    GBT_CHECK(t, b->gb->dma.dest == (uint8_t)(dest + 2u));
    steps(b, 50u);
    GBT_CHECK(t, b->gb->dma.dest == (uint8_t)(dest + 2u));
    bench_free(b);
}

/* A JOYP selection switch runs out while stopped, as SameBoy's
 * GB_joypad_run keeps running (timing.c:553, before its STOP check; M6):
 * once the buttons' row is let go, A changes no line and cannot wake the
 * CPU. From $10 (buttons) to $20 (d-pad) both rows stay wired 12 clocks
 * (M3): 8 have run when STOP enters STOP mode, and the last 4 run in the
 * M-cycle of its second byte, already stopped. */
static void test_switch_runs_out_while_stopped(gbt_ctx *t)
{
    static const uint8_t code[] = {
        0x3E, 0x10, 0xE0, 0x00, /* LD A,$10; LDH (JOYP),A: the buttons */
        0x3E, 0x20, 0xE0, 0x00, /* LD A,$20; LDH (JOYP),A: the d-pad */
        0x10, 0x00,             /* STOP */
    };
    bench *b = bench_new(code, sizeof code);

    GBT_CHECK(t, run_to_stop(b));
    GBT_CHECK(t, b->gb->joypad.delay == 0u);
    GBT_CHECK(t, b->gb->joypad.wired == 0x20u);
    gb_set_joypad(b->gb, GB_BUTTON_A);
    steps(b, 100u);
    GBT_CHECK(t, b->gb->cpu.stopped);
    bench_free(b);
}

int main(void)
{
    static const gbt_case cases[] = {
        {"entry_resets_div", test_entry_resets_div},
        {"counter_frozen", test_counter_frozen},
        {"serial_frozen", test_serial_frozen},
        {"ppu_frozen", test_ppu_frozen},
        {"lcd_off_frames", test_lcd_off_frames},
        {"woken_by_selected_line", test_woken_by_selected_line},
        {"wake_hold_with_ime_clear", test_wake_hold_with_ime_clear},
        {"filter_across_stop", test_filter_across_stop},
        {"dma_frozen_and_woken", test_dma_frozen_and_woken},
        {"dma_in_halt_branch", test_dma_in_halt_branch},
        {"switch_runs_out_while_stopped", test_switch_runs_out_while_stopped},
    };

    return gbt_run(cases, sizeof cases / sizeof cases[0]);
}
