/*
 * STOP on a CGB-E with the LCD on (docs/research/phase-15.md, step 8,
 * M13): the PPU keeps running (SameBoy, display.c:1593-1599: the DMG's
 * alone stops), but as STOP mode is entered it latches the reads the CPU
 * could make then, and while STOP mode lasts the PPU cannot make them:
 * OAM and VRAM read $FF and the palettes give black (enter_stop_mode,
 * sm83_cpu.c:356-367; display.c:597-599, 631-633, 760-761, 784-785,
 * 826-828, at ea667ad7). Entered in mode 3, with the palettes locked to
 * the CPU, the picture goes on (Pan Docs, "Reducing Power Consumption",
 * "Using the STOP Instruction": "On CGB, leaving the LCD enabled when
 * invoking STOP will result in a black screen. Except if the LCD is in
 * Mode 3, where it will keep drawing the current screen"; daid's
 * stop_instr and stop_instr_gbc_mode3 photograph both).
 *
 * Each case runs code from $0100 with no boot ROM: palette 0 of the
 * background white, the button row selected, a wait for a STAT mode and
 * STOP. The DMG's own case is test_stop's ppu_frozen.
 */
#include "core.h"
#include "gbt.h"

#include <stdlib.h>
#include <string.h>

#define ROM_SIZE  0x8000u
#define WHITE     ((gb_pixel)0x7FFFu)
#define NOT_DRAWN ((gb_pixel)0x1234u)
#define CODE_MODE 0x1Au /* the CP operand: the mode STOP waits for */
#define OBJ_LINE  50u

typedef struct bench {
    void *memory;
    gb_core_t *gb;
    uint8_t rom[ROM_SIZE];
    gb_pixel frame[GB_SCREEN_WIDTH * GB_SCREEN_HEIGHT];
} bench;

/* Palette 0 white, the buttons selected (none pressed: STOP mode), STOP
 * once STAT reads `mode`. */
static bench *bench_new(uint8_t mode)
{
    static const uint8_t code[] = {
        0x3E, 0x80, 0xE0, 0x68, /* LD A,$80; LDH (BCPS),A */
        0x0E, 0x04,             /* LD C,4 */
        0x3E, 0xFF, 0xE0, 0x69, /* LD A,$FF; LDH (BCPD),A */
        0x3E, 0x7F, 0xE0, 0x69, /* LD A,$7F; LDH (BCPD),A */
        0x0D, 0x20, 0xF5,       /* DEC C; JR NZ,-11 */
        0x3E, 0x10, 0xE0, 0x00, /* LD A,$10; LDH (JOYP),A: the buttons */
        0xF0, 0x41, 0xE6, 0x03, /* LDH A,(STAT); AND 3 */
        0xFE, 0x00, 0x20, 0xF8, /* CP mode; JR NZ,-8 */
        0x10, 0x00,             /* STOP */
        0x18, 0xFE,             /* JR -2 */
    };
    bench *b = calloc(1, sizeof *b);
    size_t i;

    if (b == NULL)
        abort();
    memcpy(b->rom + 0x0100, code, sizeof code);
    b->rom[0x0100u + CODE_MODE] = mode;
    b->rom[0x0143u] = 0x80u;
    b->memory = malloc(gb_core_size());
    if (b->memory == NULL
        || gb_init(b->memory, gb_core_size(), GB_MODEL_CGB_E, &b->gb) != GB_OK
        || gb_load_rom(b->gb, b->rom, sizeof b->rom) != GB_OK)
        abort();
    gb_set_framebuffer(b->gb, b->frame);
    gb_reset(b->gb);
    for (i = 0; i < 0x1800u; i++) /* tile 0 everywhere, colour 0 */
        b->gb->vram[i] = 0x00u;
    for (i = 0x1800u; i < 0x2000u; i++) {
        b->gb->vram[i] = 0x00u;
        b->gb->vram[0x2000u + i] = 0x00u; /* attributes: palette 0 */
    }
    for (i = 0; i < 0xA0u; i++)
        b->gb->oam[i] = 0x00u;
    b->gb->oam[0] = (uint8_t)(16u + OBJ_LINE); /* one object on OBJ_LINE */
    b->gb->oam[1] = 50u;
    return b;
}

static void bench_free(bench *b)
{
    free(b->memory);
    free(b);
}

static int run_to_stop(bench *b)
{
    unsigned n;

    for (n = 0; n < 20000u && !b->gb->cpu.stopped; n++)
        gb_step(b->gb);
    return b->gb->cpu.stopped;
}

static void mark(bench *b)
{
    size_t i;

    for (i = 0; i < GB_SCREEN_WIDTH * GB_SCREEN_HEIGHT; i++)
        b->frame[i] = NOT_DRAWN;
}

/* 1 if every pixel of the frame is `colour`. */
static int frame_is(const bench *b, gb_pixel colour)
{
    size_t i;

    for (i = 0; i < GB_SCREEN_WIDTH * GB_SCREEN_HEIGHT; i++)
        if (b->frame[i] != colour)
            return 0;
    return 1;
}

/* Two frames in STOP: their dots pass (the PPU runs: LY changes, the
 * VBlank request comes), with the frame left as it ends. Returns how many
 * objects the scan selected on OBJ_LINE, read in its mode 3. */
static unsigned two_frames(gbt_ctx *t, bench *b)
{
    unsigned n, lines = 0u, objects = 0u;
    uint8_t ly;

    gb_bus_sync(b->gb);
    ly = b->gb->ppu.line;
    b->gb->iflag = 0x00u;
    for (n = 0; n < 2u * GB_CLOCKS_PER_FRAME / 4u; n++) {
        gb_step(b->gb);
        gb_bus_sync(b->gb);
        if (b->gb->ppu.line != ly) {
            ly = b->gb->ppu.line;
            lines++;
        }
        if (ly == OBJ_LINE && b->gb->ppu.mode == 3u
            && b->gb->ppu.object_count > objects)
            objects = b->gb->ppu.object_count; /* before it is fetched */
    }
    GBT_CHECK(t, b->gb->cpu.stopped);
    GBT_CHECK(t, lines >= 2u * 154u - 1u);
    GBT_CHECK(t, (b->gb->iflag & 0x01u) != 0u);
    return objects;
}

/* Entered in mode 0, mode 2 or mode 1: every pixel the PPU draws in STOP
 * is black, though palette 0 is white (display.c:760-761). OAM reads $FF
 * unless the CPU was locked out of it, in mode 2 (display.c:597-599,
 * 631-633): the object on OBJ_LINE is selected only then. */
static void test_black_outside_mode3(gbt_ctx *t)
{
    static const uint8_t modes[] = {0u, 1u, 2u};
    unsigned m;

    for (m = 0; m < sizeof modes; m++) {
        bench *b = bench_new(modes[m]);

        GBT_CHECK(t, run_to_stop(b));
        mark(b);
        GBT_CHECK(t, two_frames(t, b) == (modes[m] == 2u ? 1u : 0u));
        GBT_CHECK(t, frame_is(b, (gb_pixel)0x0000u));
        bench_free(b);
    }
}

/* Entered in mode 3: the picture goes on, white. */
static void test_drawn_from_mode3(gbt_ctx *t)
{
    bench *b = bench_new(3u);

    GBT_CHECK(t, run_to_stop(b));
    gb_bus_sync(b->gb);
    GBT_CHECK(t, b->gb->ppu.mode == 3u);
    mark(b);
    GBT_CHECK(t, two_frames(t, b) == 1u);
    GBT_CHECK(t, frame_is(b, WHITE));
    bench_free(b);
}

/* Woken by A, the PPU draws the palette's colour again and finds the
 * object: the blocks last as long as STOP mode (leave_stop_mode,
 * sm83_cpu.c:378-381). */
static void test_colour_after_wake(gbt_ctx *t)
{
    bench *b = bench_new(0u);
    unsigned n, objects = 0u;

    GBT_CHECK(t, run_to_stop(b));
    GBT_CHECK(t, two_frames(t, b) == 0u);
    gb_set_joypad(b->gb, GB_BUTTON_A);
    gb_step(b->gb);
    GBT_CHECK(t, !b->gb->cpu.stopped);
    gb_set_joypad(b->gb, 0u);
    mark(b);
    for (n = 0; n < 2u * GB_CLOCKS_PER_FRAME / 4u; n++) {
        gb_step(b->gb);
        gb_bus_sync(b->gb);
        if (b->gb->ppu.line == OBJ_LINE && b->gb->ppu.mode == 3u
            && b->gb->ppu.object_count > objects)
            objects = b->gb->ppu.object_count;
    }
    GBT_CHECK(t, frame_is(b, WHITE));
    GBT_CHECK(t, objects == 1u); /* OAM reads again: leave_stop_mode */
    bench_free(b);
}

/* Woken in the middle of mode 3, the line shows black up to the wake,
 * then the pixels fetched in STOP, VRAM read as $FF (display.c:826-828):
 * tile colour 3 in palette 7, red here, then the palette's own colour,
 * white. The PPU draws the line dot by dot, never as one batch (ppu.c,
 * batch_start). */
static void test_wake_mid_line(gbt_ctx *t)
{
    bench *b = bench_new(0u);
    const gb_pixel *row;
    unsigned x, black = 0u, red = 0u, white = 0u, edges = 0u;
    unsigned n = 0u;
    uint8_t line;

    GBT_CHECK(t, run_to_stop(b));
    for (x = 56u; x < 64u; x += 2u) { /* palette 7: all red, $001F */
        b->gb->ppu.bg_palettes[x] = 0x1Fu;
        b->gb->ppu.bg_palettes[x + 1u] = 0x00u;
    }
    b->gb->oam[0] = 0x00u; /* no object */
    two_frames(t, b);
    do {
        gb_step(b->gb);
        gb_bus_sync(b->gb);
    } while ((b->gb->ppu.mode != 3u || b->gb->ppu.dot < 150u
              || b->gb->ppu.line == 0u || b->gb->ppu.line >= 140u)
             && ++n < GB_CLOCKS_PER_FRAME);
    line = b->gb->ppu.line;
    gb_set_joypad(b->gb, GB_BUTTON_A);
    for (n = 0u; b->gb->ppu.line == line && n < 200u; n++) {
        gb_step(b->gb);
        gb_bus_sync(b->gb);
    }
    GBT_CHECK(t, !b->gb->cpu.stopped);
    row = &b->frame[line * GB_SCREEN_WIDTH];
    for (x = 0; x < GB_SCREEN_WIDTH; x++) {
        black += row[x] == 0x0000u;
        red += row[x] == 0x001Fu;
        white += row[x] == WHITE;
        edges += x > 0u && row[x] != row[x - 1u];
    }
    GBT_CHECK(t, black > 0u && red > 0u && white > 0u);
    GBT_CHECK(t, black + red + white == 160u);
    GBT_CHECK(t, row[0] == 0x0000u && row[159] == WHITE && edges == 2u);
    bench_free(b);
}

/* A state taken in STOP keeps the latch: loaded into a core of the same
 * ROM, the next frame is black as the saved core's is. */
static void test_state_keeps_black(gbt_ctx *t)
{
    bench *b = bench_new(0u), *c = bench_new(0u);
    size_t size = gb_state_size(b->gb);
    uint8_t *state = malloc(size);
    unsigned n;

    if (state == NULL)
        abort();
    GBT_CHECK(t, run_to_stop(b));
    gb_step(b->gb);
    GBT_CHECK(t, gb_save_state(b->gb, state, size) == GB_OK);
    GBT_CHECK(t, gb_load_state(c->gb, state, size) == GB_OK);
    GBT_CHECK(t, c->gb->cpu.stopped);
    mark(c);
    for (n = 0; n < 2u * GB_CLOCKS_PER_FRAME / 4u; n++)
        gb_step(c->gb);
    GBT_CHECK(t, frame_is(c, (gb_pixel)0x0000u));
    free(state);
    bench_free(b);
    bench_free(c);
}

/* The palettes stay locked to the CPU for the first dots of mode 0
 * (cgb_palettes_blocked, display.c:2113-2121), so STOP there still keeps
 * the picture, and a dot later it is black: the latch reads the palettes'
 * lock, not the mode (sm83_cpu.c:367). */
static void test_latch_follows_palette_lock(gbt_ctx *t)
{
    bench *b = bench_new(0xFFu); /* never stops */
    gb_ppu *p = &b->gb->ppu;
    unsigned n, locked = 0u, free_ = 0u;

    for (n = 0; n < 2000u; n++)
        gb_step(b->gb);
    gb_bus_sync(b->gb);
    for (n = 0; n < 2u * 456u && !(p->mode == 0u && p->hblank_dot != 0u); n++)
        gb_ppu_advance(b->gb, GB_TICKS_PER_CLOCK);
    for (n = 0; n < 12u && p->mode == 0u; n++) {
        gb_ppu_stop(b->gb);
        if (p->stop_blocked & GB_STOP_PALETTES)
            free_++;
        else {
            GBT_CHECK(t, free_ == 0u); /* locked first, then free */
            locked++;
        }
        gb_ppu_advance(b->gb, GB_TICKS_PER_CLOCK);
    }
    GBT_CHECK(t, locked >= 1u && locked <= 5u);
    GBT_CHECK(t, free_ >= 1u);
    bench_free(b);
}

/* STOP entered in the frame after the LCD turns on, which the panel does not
 * show: a CGB hands that frame over white, as when it is not stopped, since
 * the shade 0 of a stopped LCD is a DMG's (GB_display_vblank, display.c:
 * 221-233: is_ppu_stopped asks !GB_is_cgb). The next one is STOP's black.
 * docboy's stop_during_pixel_transfer_alt showed it against SameBoy. */
static void test_first_frame_is_white(gbt_ctx *t)
{
    bench *b = bench_new(0u);

    gb_bus_write(b->gb, 0xFF40u, 0x11u);
    gb_bus_write(b->gb, 0xFF40u, 0x91u);
    GBT_CHECK(t, run_to_stop(b));
    GBT_CHECK(t, b->gb->ppu.frame_hidden);
    mark(b);
    gb_run_frame(b->gb);
    GBT_CHECK(t, b->gb->cpu.stopped);
    GBT_CHECK(t, frame_is(b, WHITE));
    gb_run_frame(b->gb);
    GBT_CHECK(t, frame_is(b, (gb_pixel)0x0000u));
    bench_free(b);
}

int main(void)
{
    static const gbt_case cases[] = {
        {"black_outside_mode3", test_black_outside_mode3},
        {"drawn_from_mode3", test_drawn_from_mode3},
        {"colour_after_wake", test_colour_after_wake},
        {"wake_mid_line", test_wake_mid_line},
        {"state_keeps_black", test_state_keeps_black},
        {"latch_follows_palette_lock", test_latch_follows_palette_lock},
        {"first_frame_is_white", test_first_frame_is_white},
    };

    return gbt_run(cases, sizeof cases / sizeof cases[0]);
}
