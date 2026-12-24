/*
 * gbc_side.c - gb-c as one side of tools/sameboy-compare. See gbc_side.h.
 *
 * The entry is taken at the instruction callback, which gb.h defines at the
 * same point as SameBoy's execution callback: once the opcode fetch M-cycle
 * has ended (docs/research/phase-1.md, D5).
 */
#include "gbc_side.h"

#include "gb/gb_link.h"
#include "gb/gb_sgb.h"
#include "script.h"

#include "gb/gb.h"
#include "gb/gb_audio.h"

#include <stdlib.h>
#include <string.h>

/* Two frames of emulated time: an instruction takes at most 24 T-cycles,
 * a halted CPU is woken by the next VBlank at the latest when it is on,
 * and a CGB's switch back to single speed pauses the CPU 131,080 clocks,
 * interrupts off (src/core/cgb.c). */
#define DEFAULT_BUDGET ((uint64_t)GB_CLOCKS_PER_FRAME * 2u)

/* With an input script a stopped or halted CPU may wait for an input far
 * later than a frame: SameBoy's side's budget, 10 s of emulated time. */
#define SCRIPT_BUDGET ((uint64_t)GB_CLOCKS_PER_FRAME * 600u)

struct gbsc_gbc {
    gb_core_t *gb;
    void *memory;
    uint8_t *rom;
    uint64_t budget;
    int have_entry;
    gbsc_entry entry;
    rt_script script;
    int frame_ended;       /* the vblank callback ran */
    gbsc_audio_log *audio; /* set_audio(): where the changes go */
    gb_audio_t *pcm;       /* set_pcm(): the output module fed */
    gb_pixel pixels[GB_SCREEN_WIDTH * GB_SCREEN_HEIGHT];
    /* The last picture, which a repeated frame shows again. */
    gb_pixel shown[GB_SCREEN_WIDTH * GB_SCREEN_HEIGHT];
    int icd; /* an SGB model: the picture is the ICD's */
    unsigned icd_x, icd_y;
    uint8_t icd_pixels[GB_SCREEN_WIDTH * GB_SCREEN_HEIGHT];
    int vblank_seen; /* the vblank callback ran in this step: 1, or 2
                      * with LCDC.7 set */
    gbsc_vblanks vblanks;
    gb_sgb_t *sgb; /* new_sgb(): the Super Game Boy library is the host */
    /* Clocks the host held the CPU for in a linked pair, which no core
     * ran and SameBoy's count of its own includes (pair_step()). */
    uint64_t held;
    /* link(): the cable and the session, the link library's, kept by the
     * pair's first console, and which end of it this console is. */
    gb_link_t *link;
    unsigned console;
    gb_link_t cable;
};

/* The ICD interface's picture (docs/research/phase-13.md, D7, "Step 4 as
 * built"): a pixel goes to the column and row the two resets count, and
 * the frame is whole at the 144th horizontal reset since the vertical one.
 * That is the host's frame, the one SameBoy's own SGB keeps
 * (current_lcd_line, Core/display.c:2143-2150, 2245): it is not the vblank
 * callback's, which on an SGB a screen turned off and on again moves. */
static void on_icd_pixel(void *user, uint8_t pixel)
{
    gbsc_gbc *g = user;

    if (g->icd_x < GB_SCREEN_WIDTH && g->icd_y < GB_SCREEN_HEIGHT)
        g->icd_pixels[g->icd_y * GB_SCREEN_WIDTH + g->icd_x] = pixel;
    g->icd_x++;
    if (g->sgb != NULL)
        gb_sgb_pixel(g->sgb, pixel);
}

static void on_icd_hreset(void *user)
{
    gbsc_gbc *g = user;

    g->icd_x = 0u;
    if (++g->icd_y == GB_SCREEN_HEIGHT)
        g->frame_ended = 1;
    if (g->sgb != NULL)
        gb_sgb_hreset(g->sgb);
}

static void on_icd_vreset(void *user)
{
    gbsc_gbc *g = user;

    g->icd_x = 0u;
    g->icd_y = 0u;
    if (g->sgb != NULL)
        gb_sgb_vreset(g->sgb);
}

/* The library answers a JOYP write on the four lines, inside the write
 * (docs/research/phase-13.md, D8). */
static void on_joyp_write(void *user, uint8_t value)
{
    gbsc_gbc *g = user;

    gb_icd_set_joyp(g->gb, gb_sgb_joyp_write(g->sgb, value));
}

static void on_instruction(void *user, uint16_t pc, uint8_t opcode)
{
    gbsc_gbc *g = user;
    gb_cpu_regs r;
    unsigned i;

    rt_script_fetched(&g->script, opcode);
    gb_get_cpu_regs(g->gb, &r);
    g->entry.a = r.a;
    g->entry.f = r.f;
    g->entry.b = r.b;
    g->entry.c = r.c;
    g->entry.d = r.d;
    g->entry.e = r.e;
    g->entry.h = r.h;
    g->entry.l = r.l;
    g->entry.sp = r.sp;
    g->entry.pc = pc;
    for (i = 0; i < 4u; i++)
        g->entry.pcmem[i] = gb_peek(g->gb, (uint16_t)(pc + i));
    g->entry.cy = gb_clock_count(g->gb) + g->held;
    g->have_entry = 1;
}

static void on_vblank(void *user)
{
    gbsc_gbc *g = user;

    if (!g->icd) {
        g->frame_ended = 1;
        if (gb_frame_repeated(g->gb))
            memcpy(g->pixels, g->shown, sizeof g->pixels);
        else
            memcpy(g->shown, g->pixels, sizeof g->shown);
    }
    g->vblank_seen = 1 + ((gb_peek(g->gb, 0xFF40u) & 0x80u) != 0u);
}

static void on_audio(void *user, uint64_t clock, gb_audio_what what,
                     uint8_t value)
{
    gbsc_gbc *g = user;

    if (g->audio != NULL)
        gbsc_audio_log_push(g->audio, clock, (unsigned)what, value);
    if (g->pcm != NULL)
        gb_audio_change(g->pcm, clock, what, value);
}

/* The link port's two moments go to the cable, when there is one
 * (gb/gb_link.h); with nothing plugged in the bit that comes in is 1, as
 * with no callback (gb/gb.h). */
static void on_serial_bit_start(void *user, int bit)
{
    gbsc_gbc *g = user;

    if (g->link != NULL)
        gb_link_bit_start(g->link, g->console, bit);
}

static int on_serial_bit_end(void *user)
{
    gbsc_gbc *g = user;

    return g->link != NULL ? gb_link_bit_end(g->link, g->console) : 1;
}

gbsc_gbc *gbsc_gbc_new(const uint8_t *rom, size_t rom_size,
                       const uint8_t *boot_rom, size_t boot_size)
{
    return gbsc_gbc_new_model(RT_MODEL_DMG_B, rom, rom_size, boot_rom,
                              boot_size);
}

int gbsc_gbc_runs_model(rt_model model)
{
    void *memory = malloc(gb_core_size());
    gb_core_t *gb;
    int runs =
        memory != NULL
        && gb_init(memory, gb_core_size(), (gb_model)rt_model_core(model), &gb)
               == GB_OK;

    free(memory);
    return runs;
}

gbsc_gbc *gbsc_gbc_new_model(rt_model model, const uint8_t *rom,
                             size_t rom_size, const uint8_t *boot_rom,
                             size_t boot_size)
{
    gbsc_gbc *g = calloc(1, sizeof *g);
    gb_callbacks cb;

    if (g == NULL)
        return NULL;
    g->memory = malloc(gb_core_size());
    g->rom = malloc(rom_size);
    if (g->memory == NULL || g->rom == NULL
        || gb_init(g->memory, gb_core_size(), (gb_model)rt_model_core(model),
                   &g->gb)
               != GB_OK) {
        gbsc_gbc_free(g);
        return NULL;
    }
    memcpy(g->rom, rom, rom_size);
    if (gb_load_rom(g->gb, g->rom, rom_size) != GB_OK
        || gb_load_boot_rom(g->gb, boot_rom, boot_size) != GB_OK) {
        gbsc_gbc_free(g);
        return NULL;
    }
    memset(&cb, 0, sizeof cb);
    cb.user = g;
    cb.instruction = on_instruction;
    cb.vblank = on_vblank;
    cb.audio = on_audio;
    cb.serial_bit_start = on_serial_bit_start;
    cb.serial_bit_end = on_serial_bit_end;
    g->icd = model == RT_MODEL_SGB || model == RT_MODEL_SGB_PAL
             || model == RT_MODEL_SGB2;
    if (g->icd) {
        cb.icd_pixel = on_icd_pixel;
        cb.icd_hreset = on_icd_hreset;
        cb.icd_vreset = on_icd_vreset;
        /* The core takes the ICD's pixels from the framebuffer. */
        gb_set_framebuffer(g->gb, g->pixels);
    }
    gb_set_callbacks(g->gb, &cb);
    gb_reset(g->gb);
    g->budget = DEFAULT_BUDGET;
    rt_script_init(&g->script);
    return g;
}

gbsc_gbc *gbsc_gbc_new_sgb(rt_model model, const uint8_t *rom, size_t rom_size,
                           const uint8_t *boot_rom, size_t boot_size)
{
    gbsc_gbc *g = gbsc_gbc_new_model(model, rom, rom_size, boot_rom, boot_size);
    gb_callbacks cb;

    if (g == NULL || !g->icd || (g->sgb = malloc(sizeof *g->sgb)) == NULL) {
        gbsc_gbc_free(g);
        return NULL;
    }
    gb_sgb_reset(g->sgb);
    memset(&cb, 0, sizeof cb);
    cb.user = g;
    cb.instruction = on_instruction;
    cb.vblank = on_vblank;
    cb.audio = on_audio;
    cb.serial_bit_start = on_serial_bit_start;
    cb.serial_bit_end = on_serial_bit_end;
    cb.icd_pixel = on_icd_pixel;
    cb.icd_hreset = on_icd_hreset;
    cb.icd_vreset = on_icd_vreset;
    cb.joyp_write = on_joyp_write;
    gb_set_callbacks(g->gb, &cb);
    return g;
}

void gbsc_gbc_free(gbsc_gbc *g)
{
    if (g == NULL)
        return;
    free(g->sgb);
    free(g->memory);
    free(g->rom);
    free(g);
}

void gbsc_gbc_set_audio(gbsc_gbc *g, gbsc_audio_log *log)
{
    unsigned what;

    g->audio = log;
    /* The values the reset reported, before there was a log: an AGB's
     * mask of DACs, which never changes. */
    if (log != NULL)
        for (what = 0; what < GB_AUDIO_WHAT_COUNT; what++)
            gbsc_audio_log_push(log, gb_clock_count(g->gb), what,
                                gb_mixer_value(g->gb, (gb_audio_what)what));
}

void gbsc_gbc_set_pcm(gbsc_gbc *g, gb_audio_t *a)
{
    g->pcm = a;
}

uint64_t gbsc_gbc_clock(const gbsc_gbc *g)
{
    return gb_clock_count(g->gb) + g->held;
}

void gbsc_gbc_set_budget(gbsc_gbc *g, uint64_t budget)
{
    g->budget = budget;
}

void gbsc_gbc_set_script(gbsc_gbc *g, const rt_script *script)
{
    g->script = *script;
    if (script->count > 0u && g->budget < SCRIPT_BUDGET)
        g->budget = SCRIPT_BUDGET;
}

void gbsc_gbc_hide_layers(gbsc_gbc *g, uint8_t layers)
{
    gb_set_hidden_layers(g->gb, layers);
}

/* An instruction boundary: the next gb_step() fetches at the CPU's PC. */
static void feed_script(gbsc_gbc *g)
{
    gb_cpu_regs r;

    if (g->script.count == 0u)
        return;
    gb_get_cpu_regs(g->gb, &r);
    if (rt_script_boundary(&g->script, r.pc, gb_clock_count(g->gb)))
        gb_set_joypad(g->gb, g->script.pressed);
    /* An SGB's lines are its host's: the library's first controller, or
     * the bench's own host (common/script.h). */
    if (g->sgb != NULL) {
        gb_sgb_set_buttons(g->sgb, 0u, g->script.pressed);
        gb_icd_set_joyp(g->gb, gb_sgb_lines(g->sgb));
    } else if (g->icd) {
        gb_icd_set_joyp(g->gb, rt_script_host_lines(g->script.pressed,
                                                    gb_peek(g->gb, 0xFF00u)));
    }
}

int gbsc_gbc_next(void *ctx, gbsc_entry *out)
{
    gbsc_gbc *g = ctx;
    uint64_t start = gb_clock_count(g->gb);

    g->have_entry = 0;
    while (!g->have_entry) {
        if (gb_clock_count(g->gb) - start > g->budget)
            return GBSC_NEXT_END;
        feed_script(g);
        gb_step(g->gb);
    }
    *out = g->entry;
    return GBSC_NEXT_ENTRY;
}

void gbsc_gbc_frame(gbsc_gbc *g, uint8_t *shades)
{
    gb_set_framebuffer(g->gb, g->pixels);
    if (g->script.count == 0u && !g->icd) {
        gb_run_frame(g->gb);
    } else {
        /* Instruction by instruction, so an input lands at the boundary
         * it names, up to the vblank event where gb_run_frame() returns
         * (gb/gb.h; tools/gb-romtest/main.c runs its frames the same way),
         * or on an SGB up to the host's frame, which is given up after
         * SameBoy's side's budget if the screen stays off. */
        uint64_t start = gb_clock_count(g->gb);

        g->frame_ended = 0;
        while (!g->frame_ended
               && gb_clock_count(g->gb) - start <= SCRIPT_BUDGET) {
            feed_script(g);
            g->vblank_seen = 0;
            gb_step(g->gb);
            if (g->vblank_seen && g->icd)
                gbsc_vblanks_add(&g->vblanks, gb_clock_count(g->gb),
                                 g->vblank_seen == 2);
        }
    }
    gbsc_gbc_shades(g, shades);
}

void gbsc_gbc_shades(const gbsc_gbc *g, uint8_t *shades)
{
    size_t i;

    for (i = 0; i < GB_SCREEN_WIDTH * GB_SCREEN_HEIGHT; i++)
        shades[i] = g->icd ? g->icd_pixels[i]
                           : (uint8_t)g->pixels[i]; /* or GB_PIXEL_LCD_OFF */
}

void gbsc_gbc_colours(const gbsc_gbc *g, uint16_t *colours)
{
    memcpy(colours, g->pixels, sizeof g->pixels);
}

int gbsc_gbc_link(gbsc_gbc *a, gbsc_gbc *b)
{
    if (gb_link_init(&a->cable, a->gb, b->gb) != GB_OK)
        return -1;
    a->link = b->link = &a->cable;
    a->console = 0u;
    b->console = 1u;
    gb_set_framebuffer(a->gb, a->pixels);
    gb_set_framebuffer(b->gb, b->pixels);
    return 0;
}

/* Where a hosted console's library composes the pictures the traces'
 * comparison does not read. */
static uint16_t host_picture[GB_SGB_WIDTH * GB_SGB_HEIGHT];

int gbsc_gbc_pair_step(gbsc_gbc *a, gbsc_gbc *b, unsigned *console,
                       gbsc_entry *out)
{
    /* The session's rule is the library's: it names the console, the
     * bench feeds that one its script and the library runs it. */
    gbsc_gbc *g = gb_link_next(a->link) == 0u ? a : b;
    int events = 0;

    *console = g->console;
    g->have_entry = 0;
    g->frame_ended = 0;
    if (g->sgb != NULL && gb_sgb_holds_cpu(g->sgb)) {
        /* The host holds the CPU (phase-13.md, D20): no core runs, the
         * session counts the console's time, and each frame of it is one
         * of the library's. */
        g->held += GB_LINK_HELD_CLOCKS;
        if (!gb_link_hold(a->link))
            return 0;
        gb_sgb_frame(g->sgb, host_picture);
        return GBSC_PAIR_FRAME;
    }
    feed_script(g);
    g->vblank_seen = 0;
    if (gb_link_step(a->link) == 0u)
        return -1; /* the empty core runs no clocks */
    if (g->sgb != NULL && g->vblank_seen) {
        /* After the step that ended the frame (gb_sgb.h). */
        gb_sgb_frame(g->sgb, host_picture);
        g->frame_ended = 1;
    }
    if (g->have_entry) {
        *out = g->entry;
        events |= GBSC_PAIR_ENTRY;
    }
    if (g->frame_ended)
        events |= GBSC_PAIR_FRAME;
    return events;
}

_Static_assert(sizeof((gb_sgb_border *)0)->tiles
                       + sizeof((gb_sgb_border *)0)->data
                   == GBSC_BORDER_SIZE,
               "a border handed over is the library's tiles and data");

void gbsc_gbc_border(const gbsc_gbc *g, uint8_t *border)
{
    memcpy(border, g->sgb->border.tiles, sizeof g->sgb->border.tiles);
    memcpy(border + sizeof g->sgb->border.tiles, g->sgb->border.data,
           sizeof g->sgb->border.data);
}

int gbsc_gbc_picture(gbsc_gbc *g, uint16_t *colours)
{
    /* While the console holds the CPU no core runs (D20). Then to the
     * core's frame, the vblank callback, instruction by instruction, and
     * the library's frame after the step that ended it. */
    if (!gb_sgb_holds_cpu(g->sgb)) {
        uint64_t start = gb_clock_count(g->gb);

        g->vblank_seen = 0;
        while (!g->vblank_seen
               && gb_clock_count(g->gb) - start <= SCRIPT_BUDGET) {
            feed_script(g);
            gb_step(g->gb);
        }
        if (!g->vblank_seen)
            return -1;
    }
    gb_sgb_frame(g->sgb, colours);
    return 0;
}

const gbsc_vblanks *gbsc_gbc_vblanks(const gbsc_gbc *g)
{
    return &g->vblanks;
}

size_t gbsc_gbc_battery_size(const gbsc_gbc *g)
{
    return gb_battery_size(g->gb);
}

int gbsc_gbc_save_battery(const gbsc_gbc *g, uint8_t *buffer, size_t size,
                          uint64_t unix_time)
{
    return (int)gb_save_battery(g->gb, buffer, size, unix_time);
}

int gbsc_gbc_load_battery(gbsc_gbc *g, const uint8_t *buffer, size_t size,
                          uint64_t unix_time)
{
    return (int)gb_load_battery(g->gb, buffer, size, unix_time);
}
