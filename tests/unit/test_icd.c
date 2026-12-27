/*
 * The ICD interface on the SGB models, against a fake host that records
 * every call (docs/research/phase-13.md, D7): the pixels of each line and
 * the two resets, the JOYP writes, and the four lines the host drives.
 *
 * The sources are SameBoy's _NO_SFC models, the Game Boy side alone, which
 * is what gb-c's core is: the pixel as it leaves the FIFO (Core/display.c,
 * render_pixel_if_possible, :731-794), the horizontal reset as a visible
 * line ends (:2147), the vertical one as line 153 ends (:2247), a JOYP
 * write handed to the host (Core/memory.c:1593) and the lines the host
 * sets, with the interrupt on a falling one (GB_icd_set_joyp,
 * Core/joypad.c:146). The core's own frame on these models, the vblank
 * callback, ends with the 144th line counted since the vertical reset
 * (current_lcd_line, Core/display.c:2142-2146, 2245; D30).
 *
 * Each case runs from $0100 with no boot ROM, through the public API.
 */
#include "gb/gb.h"

#include <stdlib.h>
#include <string.h>

#include "gbt.h"

#define ROM_SIZE  0x8000u
#define IF_JOYPAD 0x10u
#define FRAME     (GB_SCREEN_WIDTH * GB_SCREEN_HEIGHT)

enum { CALL_PIXEL, CALL_HRESET, CALL_VRESET, CALL_JOYP };

typedef struct host {
    void *memory;
    gb_core_t *gb;
    uint8_t rom[ROM_SIZE];
    gb_pixel picture[FRAME];
    /* What the calls drew: a pixel goes to (x, y), a horizontal reset
     * starts the next row, a vertical one the first. */
    uint8_t drawn[FRAME];
    unsigned x, y;
    unsigned pixels, hresets, vresets;
    unsigned bad_x;   /* a pixel past column 159, or a short line */
    unsigned bad_row; /* a line that was not the framebuffer's row */
    int last;         /* the last call */
    int vreset_after_hreset;
    uint8_t writes[8];
    unsigned write_count;
    int answer; /* joyp_write answers with gb_icd_set_joyp(answer) */
    /* The vblank callbacks: with LCDC.7 set, and LY at the last of them;
     * those that did not come after a line's 160 pixels with 143 lines
     * reset before it; and with LCDC.7 clear. */
    unsigned lit, lit_ly, lit_bad, dark;
} host;

static void on_pixel(void *user, uint8_t pixel)
{
    host *h = user;

    h->pixels++;
    h->last = CALL_PIXEL;
    if (h->x >= GB_SCREEN_WIDTH || h->y >= GB_SCREEN_HEIGHT) {
        h->bad_x++;
        return;
    }
    h->drawn[h->y * GB_SCREEN_WIDTH + h->x++] = pixel;
}

static void on_hreset(void *user)
{
    host *h = user;
    unsigned x;

    h->hresets++;
    if (h->x != GB_SCREEN_WIDTH || h->last != CALL_PIXEL)
        h->bad_x++;
    for (x = 0; x < GB_SCREEN_WIDTH && h->y < GB_SCREEN_HEIGHT; x++) {
        if (h->drawn[h->y * GB_SCREEN_WIDTH + x]
            != h->picture[h->y * GB_SCREEN_WIDTH + x])
            h->bad_row++;
    }
    h->last = CALL_HRESET;
    h->x = 0u;
    h->y++;
}

static void on_vreset(void *user)
{
    host *h = user;

    h->vresets++;
    if (h->last == CALL_HRESET && h->y == GB_SCREEN_HEIGHT)
        h->vreset_after_hreset++;
    h->last = CALL_VRESET;
    h->x = 0u;
    h->y = 0u;
}

static void on_joyp_write(void *user, uint8_t value)
{
    host *h = user;

    if (h->write_count < sizeof h->writes)
        h->writes[h->write_count] = value;
    h->write_count++;
    if (h->answer >= 0)
        gb_icd_set_joyp(h->gb, (uint8_t)h->answer);
}

static void on_vblank(void *user)
{
    host *h = user;

    if (!(gb_peek(h->gb, 0xFF40u) & 0x80u)) {
        h->dark++;
        return;
    }
    h->lit++;
    h->lit_ly = gb_peek(h->gb, 0xFF44u);
    if (h->y != GB_SCREEN_HEIGHT - 1u || h->x != GB_SCREEN_WIDTH
        || h->last != CALL_PIXEL)
        h->lit_bad++;
}

/* code at `at`, $0100 or past the header with a JP to it at $0100; $0060,
 * the joypad vector, loops on itself. */
static host *host_new_at(gb_model model, const uint8_t *code, size_t len,
                         uint16_t at)
{
    host *h = calloc(1, sizeof *h);
    gb_callbacks cb;

    if (h == NULL)
        abort();
    h->rom[0x0060] = 0x18; /* JR -2 */
    h->rom[0x0061] = 0xFE;
    if (at != 0x0100u) {
        h->rom[0x0100] = 0xC3; /* JP at */
        h->rom[0x0101] = (uint8_t)(at & 0xFFu);
        h->rom[0x0102] = (uint8_t)(at >> 8);
    }
    memcpy(h->rom + at, code, len);
    h->memory = malloc(gb_core_size());
    if (h->memory == NULL
        || gb_init(h->memory, gb_core_size(), model, &h->gb) != GB_OK
        || gb_load_rom(h->gb, h->rom, sizeof h->rom) != GB_OK)
        abort();
    memset(&cb, 0, sizeof cb);
    cb.user = h;
    cb.icd_pixel = on_pixel;
    cb.icd_hreset = on_hreset;
    cb.icd_vreset = on_vreset;
    cb.joyp_write = on_joyp_write;
    cb.vblank = on_vblank;
    gb_set_callbacks(h->gb, &cb);
    gb_set_framebuffer(h->gb, h->picture);
    h->answer = -1;
    h->last = CALL_VRESET;
    gb_reset(h->gb);
    return h;
}

static host *host_new(gb_model model, const uint8_t *code, size_t len)
{
    return host_new_at(model, code, len, 0x0100u);
}

static void host_free(host *h)
{
    free(h->memory);
    free(h);
}

static void steps(host *h, unsigned n)
{
    while (n-- > 0u)
        gb_step(h->gb);
}

static uint8_t joyp(const host *h)
{
    return gb_peek(h->gb, 0xFF00u);
}

static int joypad_requested(const host *h)
{
    return (gb_peek(h->gb, 0xFF0Fu) & IF_JOYPAD) != 0u;
}

static const gb_model sgb_models[] = {GB_MODEL_SGB_NTSC, GB_MODEL_SGB_PAL,
                                      GB_MODEL_SGB2};

/* BGP counts up for ever, so colour 0 changes shade along every line and
 * a pixel taken from the wrong place shows. */
static const uint8_t bgp_loop[] = {
    0x3C,       /* 0100 INC A */
    0xE0, 0x47, /* 0101 LDH ($47),A */
    0x18, 0xFB, /* 0103 JR $0100 */
};

/* Writes select to JOYP, clears IF, reads JOYP into B and loops. */
static host *host_select(gb_model model, uint8_t select)
{
    const uint8_t code[] = {
        0x3E, select, /* 0100 LD A,select */
        0xE0, 0x00,   /* 0102 LDH ($00),A */
        0xAF,         /* 0104 XOR A */
        0xE0, 0x0F,   /* 0105 LDH ($0F),A */
        0xF0, 0x00,   /* 0107 LDH A,($00) */
        0x47,         /* 0109 LD B,A */
        0x18, 0xFE,   /* 010A JR $010A */
    };

    return host_new(model, code, sizeof code);
}

/* 160 pixels and a horizontal reset for each of the 144 lines, the pixels
 * those of the framebuffer's row, then one vertical reset as line 153
 * ends, on each SGB model. */
static void test_pixels_and_resets(gbt_ctx *t)
{
    unsigned m, f;

    for (m = 0; m < GBT_COUNT(sgb_models); m++) {
        host *h = host_new(sgb_models[m], bgp_loop, sizeof bgp_loop);
        unsigned shades = 0u;
        size_t i;

        /* The reset leaves the PPU on line 153: the first frame boundary
         * comes a whole frame later. */
        gb_run_frame(h->gb);
        GBT_CHECK(t, h->vresets == 1u);
        for (f = 1; f <= 3u; f++) {
            unsigned pixels = h->pixels, hresets = h->hresets;

            gb_run_frame(h->gb);
            GBT_CHECK(t, h->pixels - pixels == FRAME);
            GBT_CHECK(t, h->hresets - hresets == GB_SCREEN_HEIGHT);
            GBT_CHECK(t, h->vresets == 1u + f);
        }
        GBT_CHECK(t, h->vreset_after_hreset == (int)h->vresets - 1);
        GBT_CHECK(t, h->bad_x == 0u);
        GBT_CHECK(t, h->bad_row == 0u);
        for (i = 0; i < FRAME; i++)
            shades |= 1u << h->drawn[i];
        GBT_CHECK(t, shades == 0x0Fu); /* the four shades, and no other */
        host_free(h);
    }
}

/* The SGB's frame is 144 lines counted from the vertical reset: SameBoy
 * counts each visible line as it ends and calls its vblank callback at
 * the 144th, before that line's horizontal reset, and not at line 144's
 * VBlank (current_lcd_line, display.c:2142-2150, 2189-2199; phase-13.md,
 * M3, f and g; D30). So at the callback the host has 143 lines reset and
 * the 160 pixels of the last one, LY still reads 143, and gb_run_frame()
 * returns with that line's reset made. */
static void test_frame_ends_with_the_144th_line(gbt_ctx *t)
{
    unsigned m, f;

    for (m = 0; m < GBT_COUNT(sgb_models); m++) {
        host *h = host_new(sgb_models[m], bgp_loop, sizeof bgp_loop);

        for (f = 1; f <= 3u; f++) {
            gb_run_frame(h->gb);
            GBT_CHECK(t, h->lit == f && h->lit_ly == 143u);
            GBT_CHECK(t, h->hresets == f * GB_SCREEN_HEIGHT);
            GBT_CHECK(t, h->last == CALL_HRESET);
        }
        GBT_CHECK(t, h->vresets == 3u);
        GBT_CHECK(t, h->lit_bad == 0u && h->dark == 0u);
        GBT_CHECK(t, h->bad_row == 0u);
        host_free(h);
    }
}

/* Waits for line 144, so that a first frame has ended, then for LY = ly,
 * turns the LCD off and at once on again, and loops. */
static host *host_off_on(gb_model model, uint8_t ly)
{
    /* clang-format off */
    const uint8_t code[] = {
        0xF0, 0x44, 0xFE, 0x90, /* 0150 LDH A,(LY); CP 144 */
        0x20, 0xFA,             /* 0154 JR NZ,$0150 */
        0xF0, 0x44, 0xFE, ly,   /* 0156 LDH A,(LY); CP ly */
        0x20, 0xFA,             /* 015A JR NZ,$0156 */
        0x3E, 0x11, 0xE0, 0x40, /* 015C LD A,$11; LDH ($40),A */
        0x3E, 0x91, 0xE0, 0x40, /* 0160 LD A,$91; LDH ($40),A */
        0x18, 0xFE,             /* 0164 JR $0164 */
    };
    /* clang-format on */
    host *h = host_new_at(model, code, sizeof code, 0x0150u);
    gb_cpu_regs r;
    unsigned guard;

    for (guard = 0; guard < 200000u; guard++) {
        gb_step(h->gb);
        gb_get_cpu_regs(h->gb, &r);
        if (r.pc == 0x0164u)
            return h;
    }
    abort();
}

/* Turning the LCD off and on does not start the count over, only the end
 * of line 153 does (display.c:2245), and the frame after the LCD is turned
 * on is not hidden (memory.c:1530-1531). Turned off and on in line 2, the
 * frame ends 142 lines later, as line 141 does, with the picture drawn;
 * the count then runs on to the vertical reset, and the next frame is a
 * whole one. The write that turns the LCD off ends a frame of its own,
 * with the LCD off: SameBoy's SGB puts LCDC's old value back for an
 * instant, which turns the LCD on once more, and more than 10 lines have
 * passed since the last frame (sm83_cpu.c:248-259; memory.c:1519-1524). */
static void test_lcd_off_and_on_keeps_the_line_count(gbt_ctx *t)
{
    unsigned m;

    for (m = 0; m < GBT_COUNT(sgb_models); m++) {
        host *h = host_off_on(sgb_models[m], 2u);
        size_t i;
        unsigned off = 0u;

        GBT_CHECK(t, h->lit == 1u && h->dark == 1u);
        gb_run_frame(h->gb);
        GBT_CHECK(t, h->lit == 2u && h->lit_ly == 141u);
        for (i = 0; i < FRAME; i++)
            off += h->picture[i] == GB_PIXEL_LCD_OFF;
        GBT_CHECK(t, off == 0u);
        gb_run_frame(h->gb);
        GBT_CHECK(t, h->lit == 3u && h->lit_ly == 143u);
        GBT_CHECK(t, h->lit_bad == 0u && h->dark == 1u);
        host_free(h);
    }
}

/* The LCD turned off and left off: the write ends a frame, with the LCD
 * off, when more than 10 lines' clocks have passed since the last one,
 * and none otherwise (SameBoy's SGB turns the LCD on for an instant in
 * that write, sm83_cpu.c:248-259, and memory.c:1519-1524 ends the
 * frame). Line 2 is 12 lines after the frame line 143 ended, line 150
 * is 6. */
static unsigned dark_after_off(gb_model model, uint8_t ly)
{
    /* clang-format off */
    const uint8_t code[] = {
        0xF0, 0x44, 0xFE, 0x90, /* 0150 LDH A,(LY); CP 144 */
        0x20, 0xFA,             /* 0154 JR NZ,$0150 */
        0xF0, 0x44, 0xFE, ly,   /* 0156 LDH A,(LY); CP ly */
        0x20, 0xFA,             /* 015A JR NZ,$0156 */
        0x3E, 0x11, 0xE0, 0x40, /* 015C LD A,$11; LDH ($40),A */
        0x18, 0xFE,             /* 0160 JR $0160 */
    };
    /* clang-format on */
    host *h = host_new_at(model, code, sizeof code, 0x0150u);
    gb_cpu_regs r;
    unsigned guard, dark;

    for (guard = 0; guard < 200000u; guard++) {
        gb_step(h->gb);
        gb_get_cpu_regs(h->gb, &r);
        if (r.pc == 0x0160u)
            break;
    }
    dark = guard < 200000u && h->lit == 1u ? h->dark : 99u;
    host_free(h);
    return dark;
}

static void test_lcd_off_ends_a_frame(gbt_ctx *t)
{
    unsigned m;

    for (m = 0; m < GBT_COUNT(sgb_models); m++) {
        GBT_CHECK(t, dark_after_off(sgb_models[m], 2u) == 1u);
        GBT_CHECK(t, dark_after_off(sgb_models[m], 150u) == 0u);
    }
}

/* Turned off and on in line 145, the count stands at 144 and the 144
 * lines that follow take it past 255 and round to 32, so no frame ends
 * until the vertical reset has cleared it and 144 lines more have ended
 * (current_lcd_line is a uint8_t, gb.h:619): nearly two LCD frames go by
 * with no frame boundary, and less than 10 lines had passed for one at
 * the writes. */
static void test_lcd_off_in_vblank_skips_a_frame(gbt_ctx *t)
{
    host *h = host_off_on(GB_MODEL_SGB_NTSC, 145u);
    uint64_t on = gb_clock_count(h->gb);

    GBT_CHECK(t, h->lit == 1u && h->dark == 0u);
    while (gb_clock_count(h->gb) - on < GB_CLOCKS_PER_FRAME + 100u * 456u)
        gb_step(h->gb);
    GBT_CHECK(t, h->lit == 1u && h->dark == 0u);
    gb_run_frame(h->gb);
    GBT_CHECK(t, h->lit == 2u && h->lit_ly == 143u);
    GBT_CHECK(t, gb_clock_count(h->gb) - on > 297u * 456u);
    GBT_CHECK(t, h->lit_bad == 0u && h->dark == 0u);
    host_free(h);
}

/* The count is state: a core that loads a state taken after the LCD was
 * turned off and on ends its frame where the core that saved it does. */
static void test_line_count_in_the_state(gbt_ctx *t)
{
    host *a = host_off_on(GB_MODEL_SGB_NTSC, 2u);
    host *b = host_off_on(GB_MODEL_SGB_NTSC, 145u);
    size_t size = gb_state_size(a->gb);
    uint8_t *state = malloc(size);

    if (state == NULL)
        abort();
    GBT_CHECK(t, gb_save_state(a->gb, state, size) == GB_OK);
    GBT_CHECK(t, gb_load_state(b->gb, state, size) == GB_OK);
    gb_run_frame(a->gb);
    gb_run_frame(b->gb);
    GBT_CHECK(t, a->lit_ly == 141u && b->lit_ly == 141u);
    GBT_CHECK(t, gb_clock_count(a->gb) == gb_clock_count(b->gb));
    free(state);
    host_free(a);
    host_free(b);
}

/* The LCD turned off inside a line (SameBoy hands each pixel over as it
 * leaves and resets only as the line ends, display.c:790-794, 2147): cut
 * in mode 3, the host has the pixels that had left and no reset for the
 * line; cut in HBlank, the 160 pixels and still no reset. The write is
 * swept over line 2 and the start of line 3, one M-cycle at a time. */
static void test_lcd_off_inside_a_line(gbt_ctx *t)
{
    unsigned n, cut_in_mode3 = 0u, cut_in_hblank = 0u;

    for (n = 0; n < 120u; n++) {
        /* clang-format off */
        static const uint8_t wait[] = {
            0xF0, 0x44, 0xFE, 0x02, /* 0150 LDH A,(LY); CP 2 */
            0x20, 0xFA,             /* 0154 JR NZ,$0150 */
        };
        static const uint8_t off[] = {
            0x3E, 0x11, 0xE0, 0x40, /* LD A,$11; LDH ($40),A */
            0x18, 0xFE,             /* JR -2 */
        };
        /* clang-format on */
        uint8_t code[sizeof wait + 120u + sizeof off];
        host *h;
        unsigned k, x, guard;

        memset(code, 0x00, sizeof code); /* n NOPs */
        memcpy(code, wait, sizeof wait);
        memcpy(code + sizeof wait + n, off, sizeof off);
        h = host_new_at(GB_MODEL_SGB_NTSC, code, sizeof wait + n + sizeof off,
                        0x0150u);
        for (guard = 0; guard < 100000u; guard++) {
            gb_step(h->gb);
            if (!(gb_peek(h->gb, 0xFF40u) & 0x80u))
                break;
        }
        GBT_CHECK(t, guard < 100000u);
        GBT_CHECK(t, h->hresets == 2u || h->hresets == 3u);
        k = h->pixels - h->hresets * GB_SCREEN_WIDTH;
        GBT_CHECK(t, k <= GB_SCREEN_WIDTH && k == h->x);
        for (x = 0; x < k && h->y < GB_SCREEN_HEIGHT; x++)
            GBT_CHECK(t, h->drawn[h->y * GB_SCREEN_WIDTH + x]
                             == h->picture[h->y * GB_SCREEN_WIDTH + x]);
        if (k > 0u && k < GB_SCREEN_WIDTH)
            cut_in_mode3++;
        if (k == GB_SCREEN_WIDTH)
            cut_in_hblank++;
        GBT_CHECK(t, h->bad_x == 0u && h->bad_row == 0u);
        host_free(h);
    }
    /* Mode 3 lasts 172 dots or more and HBlank up to 204: both are met. */
    GBT_CHECK(t, cut_in_mode3 >= 40u);
    GBT_CHECK(t, cut_in_hblank >= 40u);
}

/* Every JOYP write reaches the host with the byte written, and bits 5-4
 * read back as written. */
static void test_joyp_writes_reach_the_host(gbt_ctx *t)
{
    const uint8_t code[] = {
        0x3E, 0x10, 0xE0, 0x00, /* 0100 LD A,$10; LDH ($00),A */
        0x3E, 0xEF, 0xE0, 0x00, /* 0104 LD A,$EF; LDH ($00),A */
        0xE0, 0x00,             /* 0108 LDH ($00),A */
        0x3E, 0x30, 0xE0, 0x00, /* 010A LD A,$30; LDH ($00),A */
        0x18, 0xFE,             /* 010E JR $010E */
    };
    unsigned m;

    for (m = 0; m < GBT_COUNT(sgb_models); m++) {
        host *h = host_new(sgb_models[m], code, sizeof code);

        steps(h, 2);
        GBT_CHECK(t, h->write_count == 1u && h->writes[0] == 0x10u);
        GBT_CHECK(t, joyp(h) == 0xDFu);
        steps(h, 2);
        GBT_CHECK(t, h->write_count == 2u && h->writes[1] == 0xEFu);
        GBT_CHECK(t, joyp(h) == 0xEFu);
        steps(h, 1); /* the same value again is a write too */
        GBT_CHECK(t, h->write_count == 3u && h->writes[2] == 0xEFu);
        steps(h, 2);
        GBT_CHECK(t, h->write_count == 4u && h->writes[3] == 0x30u);
        GBT_CHECK(t, joyp(h) == 0xFFu);
        host_free(h);
    }
}

/* The lines are what the host last gave, and only the low four bits are
 * lines. Four M-cycles with some line low request the joypad interrupt,
 * through the filter every model has (phase-6.md, D16); a line that rises,
 * an unchanged one and one that falls while another is low do not. */
static void test_host_drives_the_lines(gbt_ctx *t)
{
    unsigned m;

    for (m = 0; m < GBT_COUNT(sgb_models); m++) {
        host *h = host_select(sgb_models[m], 0x30u);

        steps(h, 4);
        GBT_CHECK(t, joyp(h) == 0xFFu);
        gb_icd_set_joyp(h->gb, 0xFEu);
        GBT_CHECK(t, joyp(h) == 0xFEu); /* at once, with no clock */
        GBT_CHECK(t, !joypad_requested(h));
        steps(h, 2);
        GBT_CHECK(t, joypad_requested(h));
        {
            gb_cpu_regs r;

            gb_get_cpu_regs(h->gb, &r);
            GBT_CHECK(t, r.b == 0xFEu);
        }
        host_free(h);

        h = host_select(sgb_models[m], 0x10u);
        steps(h, 4);
        gb_icd_set_joyp(h->gb, 0x05u);
        GBT_CHECK(t, joyp(h) == 0xD5u);
        steps(h, 3);
        GBT_CHECK(t, joypad_requested(h)); /* IME is 0: it stays asked */
        host_free(h);

        h = host_select(sgb_models[m], 0x20u);
        gb_icd_set_joyp(h->gb, 0x00u);
        steps(h, 4); /* the request, then XOR A; LDH ($0F),A */
        GBT_CHECK(t, !joypad_requested(h));
        gb_icd_set_joyp(h->gb, 0x00u); /* unchanged */
        steps(h, 6);
        GBT_CHECK(t, !joypad_requested(h));
        gb_icd_set_joyp(h->gb, 0x0Cu); /* two lines rise */
        GBT_CHECK(t, joyp(h) == 0xECu);
        steps(h, 6);
        GBT_CHECK(t, !joypad_requested(h));
        gb_icd_set_joyp(h->gb, 0x0Au); /* one rises, one falls */
        GBT_CHECK(t, joyp(h) == 0xEAu);
        steps(h, 6);
        GBT_CHECK(t, !joypad_requested(h));
        gb_icd_set_joyp(h->gb, 0x0Fu); /* all rise, then one falls */
        steps(h, 6);
        GBT_CHECK(t, !joypad_requested(h));
        gb_icd_set_joyp(h->gb, 0x0Bu);
        steps(h, 6);
        GBT_CHECK(t, joypad_requested(h));
        host_free(h);
    }
}

/* The filter takes one sample an M-cycle here too: over NOPs, the fourth
 * makes the request. */
static void test_host_line_takes_four_samples(gbt_ctx *t)
{
    const uint8_t code[] = {0x00};
    unsigned m;

    for (m = 0; m < GBT_COUNT(sgb_models); m++) {
        host *h = host_new(sgb_models[m], code, sizeof code);

        steps(h, 4);
        gb_icd_set_joyp(h->gb, 0x0Eu);
        steps(h, 3);
        GBT_CHECK(t, !joypad_requested(h));
        steps(h, 1);
        GBT_CHECK(t, joypad_requested(h));
        host_free(h);
    }
}

/* The core computes no lines of its own: the buttons of gb_set_joypad()
 * reach neither JOYP nor IF, whatever the selection, and a selection
 * write moves no line. */
static void test_buttons_have_no_effect(gbt_ctx *t)
{
    static const uint8_t selects[] = {0x00u, 0x10u, 0x20u, 0x30u};
    unsigned m, s;

    for (m = 0; m < GBT_COUNT(sgb_models); m++) {
        for (s = 0; s < GBT_COUNT(selects); s++) {
            host *h = host_select(sgb_models[m], selects[s]);

            gb_set_joypad(h->gb, 0xFFu);
            steps(h, 4);
            GBT_CHECK(t, joyp(h) == (0xCFu | selects[s]));
            GBT_CHECK(t, !joypad_requested(h));
            gb_set_joypad(h->gb, 0x00u);
            steps(h, 1);
            gb_set_joypad(h->gb, 0xFFu);
            steps(h, 4);
            GBT_CHECK(t, joyp(h) == (0xCFu | selects[s]));
            GBT_CHECK(t, !joypad_requested(h));
            host_free(h);
        }
    }
}

/* The host may answer a write from inside the callback: the read that
 * follows sees its lines, with no switch delay (SameBoy gives the SGB
 * none, memory.c:1598). */
static void test_host_answers_inside_the_write(gbt_ctx *t)
{
    const uint8_t code[] = {
        0x3E, 0x10, /* 0100 LD A,$10 */
        0xE0, 0x00, /* 0102 LDH ($00),A */
        0xF0, 0x00, /* 0104 LDH A,($00) */
        0x18, 0xFE, /* 0106 JR $0106 */
    };
    unsigned m;

    for (m = 0; m < GBT_COUNT(sgb_models); m++) {
        host *h = host_new(sgb_models[m], code, sizeof code);
        gb_cpu_regs r;

        h->answer = 0x0A;
        steps(h, 3);
        gb_get_cpu_regs(h->gb, &r);
        GBT_CHECK(t, r.a == 0xDAu);
        GBT_CHECK(t, joypad_requested(h));
        host_free(h);
    }
}

/* A model that is not an SGB calls nothing and takes no lines from
 * gb_icd_set_joyp(): its joypad is the matrix. */
static void test_other_models_have_no_icd(gbt_ctx *t)
{
    static const gb_model models[] = {GB_MODEL_DMG_0, GB_MODEL_DMG_B,
                                      GB_MODEL_DMG_C, GB_MODEL_MGB};
    unsigned m;

    for (m = 0; m < GBT_COUNT(models); m++) {
        host *h = host_select(models[m], 0x20u);

        h->answer = 0x00;
        gb_run_frame(h->gb);
        gb_run_frame(h->gb);
        GBT_CHECK(t, h->pixels == 0u);
        GBT_CHECK(t, h->hresets == 0u);
        GBT_CHECK(t, h->vresets == 0u);
        GBT_CHECK(t, h->write_count == 0u);
        gb_icd_set_joyp(h->gb, 0x00u);
        steps(h, 2);
        GBT_CHECK(t, joyp(h) == 0xEFu);
        GBT_CHECK(t, !joypad_requested(h));
        gb_set_joypad(h->gb, GB_BUTTON_RIGHT);
        steps(h, 2);
        GBT_CHECK(t, joyp(h) == 0xEEu);
        GBT_CHECK(t, joypad_requested(h));
        host_free(h);
    }
}

/* With no callbacks set the SGB models run as before, and the lines still
 * come from gb_icd_set_joyp(). */
static void test_no_callbacks(gbt_ctx *t)
{
    host *h = host_select(GB_MODEL_SGB_NTSC, 0x20u);
    gb_callbacks none;

    memset(&none, 0, sizeof none);
    gb_set_callbacks(h->gb, &none);
    gb_run_frame(h->gb);
    gb_run_frame(h->gb);
    GBT_CHECK(t, h->pixels == 0u && h->write_count == 0u);
    gb_icd_set_joyp(h->gb, 0x07u);
    GBT_CHECK(t, joyp(h) == 0xE7u);
    host_free(h);
}

int main(void)
{
    static const gbt_case cases[] = {
        {"pixels_and_resets", test_pixels_and_resets},
        {"frame_ends_with_the_144th_line", test_frame_ends_with_the_144th_line},
        {"lcd_off_and_on_keeps_the_line_count",
         test_lcd_off_and_on_keeps_the_line_count},
        {"lcd_off_ends_a_frame", test_lcd_off_ends_a_frame},
        {"lcd_off_in_vblank_skips_a_frame",
         test_lcd_off_in_vblank_skips_a_frame},
        {"line_count_in_the_state", test_line_count_in_the_state},
        {"lcd_off_inside_a_line", test_lcd_off_inside_a_line},
        {"joyp_writes_reach_the_host", test_joyp_writes_reach_the_host},
        {"host_drives_the_lines", test_host_drives_the_lines},
        {"host_line_takes_four_samples", test_host_line_takes_four_samples},
        {"buttons_have_no_effect", test_buttons_have_no_effect},
        {"host_answers_inside_the_write", test_host_answers_inside_the_write},
        {"other_models_have_no_icd", test_other_models_have_no_icd},
        {"no_callbacks", test_no_callbacks},
    };
    return gbt_run(cases, GBT_COUNT(cases));
}
