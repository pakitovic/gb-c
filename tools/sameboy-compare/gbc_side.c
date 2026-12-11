/*
 * gbc_side.c - gb-c as one side of tools/sameboy-compare. See gbc_side.h.
 *
 * The entry is taken at the instruction callback, which gb.h defines at the
 * same point as SameBoy's execution callback: once the opcode fetch M-cycle
 * has ended (docs/research/phase-1.md, D5).
 */
#include "gbc_side.h"
#include "script.h"

#include "gb/gb.h"
#include "gb/gb_audio.h"

#include <stdlib.h>
#include <string.h>

/* One frame of emulated time: an instruction takes at most 24 T-cycles, and
 * a halted CPU is woken by the next VBlank at the latest when it is on. */
#define DEFAULT_BUDGET ((uint64_t)GB_CLOCKS_PER_FRAME)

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
};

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
    g->entry.cy = gb_clock_count(g->gb);
    g->have_entry = 1;
}

static void on_vblank(void *user)
{
    gbsc_gbc *g = user;

    g->frame_ended = 1;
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
    gb_set_callbacks(g->gb, &cb);
    gb_reset(g->gb);
    g->budget = DEFAULT_BUDGET;
    rt_script_init(&g->script);
    return g;
}

void gbsc_gbc_free(gbsc_gbc *g)
{
    if (g == NULL)
        return;
    free(g->memory);
    free(g->rom);
    free(g);
}

void gbsc_gbc_set_audio(gbsc_gbc *g, gbsc_audio_log *log)
{
    g->audio = log;
}

void gbsc_gbc_set_pcm(gbsc_gbc *g, gb_audio_t *a)
{
    g->pcm = a;
}

uint64_t gbsc_gbc_clock(const gbsc_gbc *g)
{
    return gb_clock_count(g->gb);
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
    size_t i;

    gb_set_framebuffer(g->gb, g->pixels);
    if (g->script.count == 0u) {
        gb_run_frame(g->gb);
    } else {
        /* Instruction by instruction, so an input lands at the boundary
         * it names, up to the vblank event where gb_run_frame() returns
         * (gb/gb.h; tools/gb-romtest/main.c runs its frames the same way). */
        g->frame_ended = 0;
        while (!g->frame_ended) {
            feed_script(g);
            gb_step(g->gb);
        }
    }
    for (i = 0; i < GB_SCREEN_WIDTH * GB_SCREEN_HEIGHT; i++)
        shades[i] = (uint8_t)g->pixels[i]; /* 0-3, or GB_PIXEL_LCD_OFF */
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
