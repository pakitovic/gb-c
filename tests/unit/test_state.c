/*
 * Save states (docs/research/phase-11.md; include/gb/gb.h, "Save states"):
 * the layout of a state, the refusals, the boot ROM, the MBC3's clock, a
 * state flipped and truncated byte by byte, and cuts at every step of an
 * OAM DMA, a HALT and a STOP.
 *
 * The field table (D14) is the walk of src/core/state.c written out by
 * hand, in its order, with each field's width: the core's format keeps no
 * names. test_layout checks it against the state's size and against
 * planted values, and a failing comparison prints the first field that
 * differs.
 */
#include "core.h"
#include "gbt.h"
#include "scramble.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define ROM_SIZE 0x8000u

/* --- The field table (D14) ----------------------------------------------- */

typedef struct field {
    const char *name;
    unsigned bytes;
    unsigned count;
} field;

static const field header_fields[] = {
    {"magic", 1u, 4u},
    {"version", 4u, 1u},
    {"model", 1u, 1u},
};
static const field cpu_fields[] = {
    {"a", 1u, 1u},       {"f", 1u, 1u},           {"b", 1u, 1u},
    {"c", 1u, 1u},       {"d", 1u, 1u},           {"e", 1u, 1u},
    {"h", 1u, 1u},       {"l", 1u, 1u},           {"sp", 2u, 1u},
    {"pc", 2u, 1u},      {"ime", 1u, 1u},         {"ime_toggle", 1u, 1u},
    {"halted", 1u, 1u},  {"just_halted", 1u, 1u}, {"halt_bug", 1u, 1u},
    {"stopped", 1u, 1u}, {"waking", 1u, 1u},      {"locked", 1u, 1u},
};
static const field core_fields[] = {
    {"clocks", 8u, 1u},          {"cart_clock", 8u, 1u},
    {"ppu_owed", 4u, 1u},        {"dma_owed", 4u, 1u},
    {"dma_due", 4u, 1u},         {"dma_paid", 4u, 1u},
    {"stretch_clock", 4u, 1u},   {"ppu_clock", 8u, 1u},
    {"dma_bus_clock", 8u, 1u},   {"stop_requested", 1u, 1u},
    {"ext_bus", 1u, 1u},         {"ext_bus_clock", 8u, 1u},
    {"boot_rom_mapped", 1u, 1u}, {"ie", 1u, 1u},
    {"iflag", 1u, 1u},
};
static const field mbc3_fields[] = {
    {"ramg", 1u, 1u},       {"romb", 1u, 1u}, {"ramb", 1u, 1u},
    {"rtc_mapped", 1u, 1u}, {"live", 1u, 5u}, {"latched", 1u, 5u},
    {"sub_second", 4u, 1u},
};
static const field mmm01_fields[] = {
    {"ramg", 1u, 1u},          {"rom_bank_low", 1u, 1u},
    {"rom_bank_mid", 1u, 1u},  {"rom_bank_high", 1u, 1u},
    {"rom_bank_mask", 1u, 1u}, {"ram_bank_low", 1u, 1u},
    {"ram_bank_high", 1u, 1u}, {"ram_bank_mask", 1u, 1u},
    {"mode", 1u, 1u},          {"mode_locked", 1u, 1u},
    {"multiplex", 1u, 1u},     {"locked", 1u, 1u},
};
static const field huc3_fields[] = {
    {"mode", 1u, 1u},    {"romb", 1u, 1u},       {"ramb", 1u, 1u},
    {"command", 1u, 1u}, {"argument", 1u, 1u},   {"result", 1u, 1u},
    {"address", 1u, 1u}, {"second", 1u, 1u},     {"minutes", 2u, 1u},
    {"days", 2u, 1u},    {"sub_second", 4u, 1u}, {"memory", 1u, 256u},
};
static const field mbc1_fields[] = {
    {"ramg", 1u, 1u},
    {"bank1", 1u, 1u},
    {"bank2", 1u, 1u},
    {"mode", 1u, 1u},
};
static const field mbc2_fields[] = {
    {"ramg", 1u, 1u},
    {"romb", 1u, 1u},
};
static const field mbc5_fields[] = {
    {"ramg", 1u, 1u},
    {"romb", 2u, 1u},
    {"ramb", 1u, 1u},
    {"motor", 1u, 1u},
};
static const field m161_fields[] = {
    {"bank", 1u, 1u},
    {"locked", 1u, 1u},
};
static const field huc1_fields[] = {
    {"romb", 1u, 1u},
    {"ramb", 1u, 1u},
    {"ir", 1u, 1u},
};
static const field timer_fields[] = {
    {"counter", 2u, 1u}, {"tima", 1u, 1u},   {"tma", 1u, 1u},  {"tac", 1u, 1u},
    {"input", 1u, 1u},   {"reload", 1u, 1u}, {"held", 1u, 1u},
};
static const field serial_fields[] = {
    {"sb", 1u, 1u},    {"sc", 1u, 1u},   {"clock", 1u, 1u},
    {"count", 1u, 1u}, {"sent", 1u, 1u},
};
static const field joypad_fields[] = {
    {"buttons", 1u, 1u}, {"changed", 1u, 1u}, {"select", 1u, 1u},
    {"wired", 1u, 1u},   {"delay", 1u, 1u},   {"lines", 1u, 1u},
};
static const field ppu_fields[] = {
    {"lcdc", 1u, 1u},
    {"stat", 1u, 1u},
    {"scy", 1u, 1u},
    {"scx", 1u, 1u},
    {"ly", 1u, 1u},
    {"lyc", 1u, 1u},
    {"bgp", 1u, 1u},
    {"obp0", 1u, 1u},
    {"obp1", 1u, 1u},
    {"wy", 1u, 1u},
    {"wx", 1u, 1u},
    {"line", 1u, 1u},
    {"dot", 2u, 1u},
    {"mode", 1u, 1u},
    {"first_line", 1u, 1u},
    {"ly_cmp", 1u, 1u},
    {"ly_cmp_valid", 1u, 1u},
    {"lyc_flag", 1u, 1u},
    {"lyc_line", 1u, 1u},
    {"irq_mode", 1u, 1u},
    {"stat_line", 1u, 1u},
    {"scan_index", 1u, 1u},
    {"object_count", 1u, 1u},
    {"object_index", 1u, 10u},
    {"object_y", 1u, 10u},
    {"object_x", 1u, 10u},
    {"oam_even", 1u, 1u},
    {"oam_odd", 1u, 1u},
    {"obj_step", 1u, 1u},
    {"obj_run_fetched", 1u, 1u},
    {"obj_lo", 1u, 1u},
    {"obj_fifo_lo", 1u, 1u},
    {"obj_fifo_hi", 1u, 1u},
    {"obj_fifo_pal", 1u, 1u},
    {"obj_fifo_behind", 1u, 1u},
    {"obj_fifo_count", 1u, 1u},
    {"wy_triggered", 1u, 1u},
    {"wy_check_in", 1u, 1u},
    {"window_y", 1u, 1u},
    {"wx_triggered", 1u, 1u},
    {"window_tile_x", 1u, 1u},
    {"window_fetching", 1u, 1u},
    {"insert_pixel", 1u, 1u},
    {"no_insertion_glitch", 1u, 1u},
    {"wx_just_changed", 1u, 1u},
    {"drawing", 1u, 1u},
    {"x_pos", 1u, 1u},
    {"lcd_x", 1u, 1u},
    {"fifo_lo", 1u, 1u},
    {"fifo_hi", 1u, 1u},
    {"fifo_count", 1u, 1u},
    {"fifo_window", 1u, 1u},
    {"fetch_step", 1u, 1u},
    {"fetch_tile", 1u, 1u},
    {"fetch_lo", 1u, 1u},
    {"fetch_hi", 1u, 1u},
    {"fetch_addr", 2u, 1u},
    {"batched", 1u, 1u},
    {"batch_start", 2u, 1u},
    {"batch_end", 2u, 1u},
    {"frame_ended", 1u, 1u},
    {"clocks_since_vblank", 4u, 1u},
    {"frame_hidden", 1u, 1u},
};
static const field dma_fields[] = {
    {"reg", 1u, 1u},   {"dest", 1u, 1u},       {"src", 2u, 1u},
    {"phase", 1u, 1u}, {"restarting", 1u, 1u},
};
static const field apu_fields[] = {
    {"regs", 1u, GB_APU_REGS},
    {"enabled", 1u, 1u},
    {"active", 1u, 4u},
    {"div_divider", 1u, 1u},
    {"skip_div_event", 1u, 1u},
    {"length", 2u, 4u},
    {"length_enabled", 1u, 4u},
    {"cycles", 2u, 1u},
    {"clock", 8u, 1u},
    {"lf_div", 1u, 1u},
    {"square0.period", 2u, 1u},
    {"square0.countdown", 2u, 1u},
    {"square0.index", 1u, 1u},
    {"square0.env.volume", 1u, 1u},
    {"square0.env.countdown", 1u, 1u},
    {"square0.env.clock", 1u, 1u},
    {"square0.env.locked", 1u, 1u},
    {"square0.env.lock_next", 1u, 1u},
    {"square0.just_reloaded", 1u, 1u},
    {"square0.suppressed", 1u, 1u},
    {"square0.clock_active", 1u, 1u},
    {"square0.duty_output", 1u, 1u},
    {"square1.period", 2u, 1u},
    {"square1.countdown", 2u, 1u},
    {"square1.index", 1u, 1u},
    {"square1.env.volume", 1u, 1u},
    {"square1.env.countdown", 1u, 1u},
    {"square1.env.clock", 1u, 1u},
    {"square1.env.locked", 1u, 1u},
    {"square1.env.lock_next", 1u, 1u},
    {"square1.just_reloaded", 1u, 1u},
    {"square1.suppressed", 1u, 1u},
    {"square1.clock_active", 1u, 1u},
    {"square1.duty_output", 1u, 1u},
    {"wave.period", 2u, 1u},
    {"wave.countdown", 2u, 1u},
    {"wave.index", 1u, 1u},
    {"wave.buffer", 1u, 1u},
    {"wave.shift", 1u, 1u},
    {"wave.just_read", 1u, 1u},
    {"wave.pulsed", 1u, 1u},
    {"wave.bugged_read", 1u, 1u},
    {"wave.bus", 1u, 1u},
    {"noise.env.volume", 1u, 1u},
    {"noise.env.countdown", 1u, 1u},
    {"noise.env.clock", 1u, 1u},
    {"noise.env.locked", 1u, 1u},
    {"noise.env.lock_next", 1u, 1u},
    {"noise.lfsr", 2u, 1u},
    {"noise.counter", 2u, 1u},
    {"noise.countdown", 1u, 1u},
    {"noise.alignment", 1u, 1u},
    {"noise.narrow", 1u, 1u},
    {"noise.sample", 1u, 1u},
    {"noise.did_step", 1u, 1u},
    {"noise.just_reloaded", 1u, 1u},
    {"noise.delayed_start", 1u, 1u},
    {"noise.counting", 1u, 1u},
    {"noise.background", 1u, 1u},
    {"noise.started_no_dac", 1u, 1u},
    {"noise.feedback", 1u, 1u},
    {"sweep_countdown", 1u, 1u},
    {"sweep_calc", 1u, 1u},
    {"sweep_reload", 1u, 1u},
    {"sweep_unshifted", 1u, 1u},
    {"sweep_instant", 1u, 1u},
    {"restart_hold", 1u, 1u},
    {"sweep_addend", 2u, 1u},
    {"sweep_shadow", 2u, 1u},
    {"completed_addend", 2u, 1u},
    {"samples", 1u, 4u},
    {"reported", 1u, GB_AUDIO_WHAT_COUNT},
};

typedef struct entry {
    const char *unit;
    const char *name;
    size_t offset;
    unsigned bytes;
    size_t count;
} entry;

typedef struct layout {
    entry e[300];
    size_t n, size;
} layout;

static void add(layout *l, const char *unit, const char *name, unsigned bytes,
                size_t count)
{
    entry *e = &l->e[l->n++];

    e->unit = unit;
    e->name = name;
    e->offset = l->size;
    e->bytes = bytes;
    e->count = count;
    l->size += bytes * count;
}

static void add_all(layout *l, const char *unit, const field *f, size_t n)
{
    size_t i;

    for (i = 0; i < n; i++)
        add(l, unit, f[i].name, f[i].bytes, f[i].count);
}

#define ADD_ALL(l, unit, table) add_all(l, unit, table, GBT_COUNT(table))

/* The CGB's system registers (state_cgb.c, D13, D23), a CGB model's
 * only. */
static const field cgb_fields[] = {
    {"mode", 1u, 1u},      {"key0", 1u, 1u},          {"key1", 1u, 1u},
    {"vram_bank", 1u, 1u}, {"svbk", 1u, 1u},          {"wram_bank", 1u, 1u},
    {"opri", 1u, 1u},      {"priority_by_x", 1u, 1u}, {"rp", 1u, 1u},
    {"ff72", 1u, 1u},      {"ff73", 1u, 1u},          {"ff74", 1u, 1u},
    {"ff75", 1u, 1u},
};

/* Step 4's: the palette memories and the pipeline's CGB bits (ppu.h). */
static const field cgb_ppu_fields[] = {
    {"bg_palettes", 1u, 64u},   {"obj_palettes", 1u, 64u},
    {"fetch_attr", 1u, 1u},     {"fifo_attr", 1u, 1u},
    {"obj_fifo_pal1", 1u, 1u},  {"obj_fifo_pal2", 1u, 1u},
    {"obj_fifo_index", 1u, 8u}, {"obj_fifo_head", 1u, 1u},
};

/* Step 5's: the VRAM DMA (dma.h), its addresses low byte first. */
static const field cgb_hdma_fields[] = {
    {"hdma_src", 1u, 2u},        {"hdma_dest", 1u, 2u},
    {"hdma_steps_left", 1u, 1u}, {"hdma_on_hblank", 1u, 1u},
    {"hdma_on", 1u, 1u},         {"hdma_wake", 1u, 1u},
};

/* Step 6's: the PPU's CGB line state (ppu.h), the dot low byte first. */
static const field cgb_line_fields[] = {
    {"wx_glitch", 1u, 1u},
    {"fractional", 1u, 1u},
    {"hblank_dot", 1u, 2u},
    /* Step 7's: the fetcher's row and the two flags of a write. */
    {"fetch_row", 1u, 1u},
    {"sel_data", 1u, 1u},
    {"tile_sel_glitch", 1u, 1u},
    {"wy_just_checked", 1u, 1u},
    /* Step 8's: the reads STOP mode blocks. */
    {"stop_blocked", 1u, 1u},
};

/* Step 9's: the VRAM bus the PPU and the OAM DMA met on (dma.h). */
static const field cgb_dma_fields[] = {
    {"ppu_clash", 1u, 1u},
    {"ppu_clash_addr", 1u, 2u},
};

/* And the fetcher's last addresses and the VRAM bus's last byte, which a
 * read on the dot after mode 3 sees (ppu.h). */
static const field cgb_vram_bus_fields[] = {
    {"index_addr", 1u, 2u},
    {"data_addr", 1u, 2u},
    {"vram_bus", 1u, 1u},
};

/* Step 11's: what a CGB's APU keeps that a DMG's does not (apu.h), and
 * step 14's two: the envelope step double speed delays, and H6's flag. */
static const field cgb_apu_fields[] = {
    {"square_delay", 1u, 2u},   {"bit7_before", 1u, 1u},
    {"stepped_narrow", 1u, 1u}, {"env_pending", 1u, 1u},
    {"did_tick", 1u, 2u},
};

/* Step 12's: the speed and a switch under way (cgb.h), the pause low
 * byte first. */
static const field cgb_speed_fields[] = {
    {"double_speed", 1u, 1u},
    {"switch_in", 1u, 1u},
    {"freeze", 1u, 1u},
    {"pause", 1u, 3u},
    {"lcd_phase", 1u, 1u},
    /* Step 21's: the clocks since a line of VBlank started, in the PPU. */
    {"vblank_line", 1u, 3u},
};

static int is_cgb(gb_model m)
{
    return m >= GB_MODEL_CGB_E && m <= GB_MODEL_AGB_A;
}

/* The layout of gb's state, with the registers of its board's mapper. */
static void layout_of(layout *l, const gb_core_t *gb)
{
    l->n = 0u;
    l->size = 0u;
    ADD_ALL(l, "header", header_fields);
    ADD_ALL(l, "cpu", cpu_fields);
    ADD_ALL(l, "core", core_fields);
    switch (gb->cart.mapper) {
    case GB_MAPPER_MBC1:
        ADD_ALL(l, "mbc1", mbc1_fields);
        break;
    case GB_MAPPER_MBC2:
        ADD_ALL(l, "mbc2", mbc2_fields);
        break;
    case GB_MAPPER_MBC3:
        ADD_ALL(l, "mbc3", mbc3_fields);
        break;
    case GB_MAPPER_MBC5:
        ADD_ALL(l, "mbc5", mbc5_fields);
        break;
    case GB_MAPPER_MMM01:
        ADD_ALL(l, "mmm01", mmm01_fields);
        break;
    case GB_MAPPER_M161:
        ADD_ALL(l, "m161", m161_fields);
        break;
    case GB_MAPPER_HUC1:
        ADD_ALL(l, "huc1", huc1_fields);
        break;
    case GB_MAPPER_HUC3:
        ADD_ALL(l, "huc3", huc3_fields);
        break;
    default:
        break;
    }
    add(l, "cart", "ram", 1u, gb->cart.ram_size);
    ADD_ALL(l, "timer", timer_fields);
    ADD_ALL(l, "serial", serial_fields);
    ADD_ALL(l, "joypad", joypad_fields);
    ADD_ALL(l, "ppu", ppu_fields);
    ADD_ALL(l, "dma", dma_fields);
    ADD_ALL(l, "apu", apu_fields);
    add(l, "core", "vram", 1u, 0x2000u); /* bank 0 */
    add(l, "core", "wram", 1u, 0x2000u); /* banks 0 and 1 */
    add(l, "core", "oam", 1u, sizeof gb->oam);
    add(l, "core", "hram", 1u, sizeof gb->hram);
    if (is_cgb(
            (gb_model)gb->model)) { /* state_cgb.c, after every other block */
        ADD_ALL(l, "cgb", cgb_fields);
        add(l, "ppu", "bgpi", 1u, 1u);
        add(l, "ppu", "obpi", 1u, 1u);
        add(l, "cgb", "vram", 1u, sizeof gb->vram - 0x2000u);
        add(l, "cgb", "wram", 1u, sizeof gb->wram - 0x2000u);
        ADD_ALL(l, "ppu", cgb_ppu_fields);
        ADD_ALL(l, "dma", cgb_hdma_fields);
        ADD_ALL(l, "ppu", cgb_line_fields);
        ADD_ALL(l, "dma", cgb_dma_fields);
        ADD_ALL(l, "ppu", cgb_vram_bus_fields);
        ADD_ALL(l, "cgb_apu", cgb_apu_fields);
        ADD_ALL(l, "cgb_speed", cgb_speed_fields);
        if (gb->model != GB_MODEL_CGB_E && gb->model != GB_MODEL_AGB_A)
            /* steps 16 to 18: a RAM at $FEA0 */
            add(l, "cgb", "fea0", 1u, sizeof gb->cgb.fea0);
    }
}

static const entry *find(const layout *l, const char *unit, const char *name)
{
    size_t i;

    for (i = 0; i < l->n; i++)
        if (strcmp(l->e[i].unit, unit) == 0 && strcmp(l->e[i].name, name) == 0)
            return &l->e[i];
    abort();
}

static uint64_t value_at(const uint8_t *s, size_t at, unsigned bytes)
{
    uint64_t v = 0u;
    unsigned i;

    for (i = 0; i < bytes; i++)
        v |= (uint64_t)s[at + i] << (8u * i);
    return v;
}

static void put_at(uint8_t *s, size_t at, unsigned bytes, uint64_t v)
{
    unsigned i;

    for (i = 0; i < bytes; i++)
        s[at + i] = (uint8_t)(v >> (8u * i));
}

/* Prints every field of a state that is not a memory, one per line. */
static void dump(const layout *l, const uint8_t *s, const char *title)
{
    size_t i, k;

    printf("  %s:\n", title);
    for (i = 0; i < l->n; i++) {
        const entry *e = &l->e[i];

        if (e->count > 16u)
            continue;
        for (k = 0; k < e->count; k++)
            printf("    %s.%s[%lu] = %llx\n", e->unit, e->name,
                   (unsigned long)k,
                   (unsigned long long)value_at(s, e->offset + k * e->bytes,
                                                e->bytes));
    }
}

/* Equal states pass; otherwise the first field that differs is named and
 * both states dumped. */
static int same_state(const layout *l, const uint8_t *a, const uint8_t *b)
{
    size_t at, i;

    for (at = 0; at < l->size && a[at] == b[at]; at++)
        ;
    if (at == l->size)
        return 1;
    for (i = 0; i < l->n; i++) {
        const entry *e = &l->e[i];

        if (at >= e->offset && at < e->offset + e->bytes * e->count) {
            printf("  first difference: %s.%s[%lu]\n", e->unit, e->name,
                   (unsigned long)((at - e->offset) / e->bytes));
            break;
        }
    }
    dump(l, a, "expected");
    dump(l, b, "got");
    return 0;
}

/* --- Benches ----------------------------------------------------------------
 */

typedef struct bench {
    gb_core_t *gb;
    uint8_t *rom;
    uint8_t boot[GB_CGB_BOOT_ROM_SIZE];
} bench;

/* The model of the next bench: the DMG-B but in test_models. */
static gb_model bench_model = GB_MODEL_DMG_B;

/* A core running a ROM of header type `type` with RAM size code `ram`
 * and title `title` (NULL: none), whose code at $0100 is `code`, from the
 * post-boot state, or from the boot ROM (a made-up one, recognisable byte
 * by byte) with `boot` set. */
static bench *bench_titled(uint8_t type, uint8_t ram, const char *title,
                           const uint8_t *code, size_t code_size, int boot)
{
    bench *b = calloc(1, sizeof *b);
    void *memory = malloc(gb_core_size());
    size_t i;

    if (b == NULL || memory == NULL || (b->rom = calloc(1, ROM_SIZE)) == NULL)
        abort();
    b->rom[0x0147u] = type;
    b->rom[0x0149u] = ram;
    memcpy(b->rom + 0x0100u, code, code_size);
    for (i = 0; title != NULL && title[i] != '\0'; i++)
        b->rom[0x0134u + i] = (uint8_t)title[i]; /* no terminator */
    for (i = 0; i < sizeof b->boot; i++)
        b->boot[i] = (uint8_t)(i * 7u + 3u);
    if (gb_init(memory, gb_core_size(), bench_model, &b->gb) != GB_OK
        || gb_load_rom(b->gb, b->rom, ROM_SIZE) != GB_OK
        || (boot
            && gb_load_boot_rom(b->gb, b->boot,
                                is_cgb(bench_model) ? GB_CGB_BOOT_ROM_SIZE
                                                    : GB_DMG_BOOT_ROM_SIZE)
                   != GB_OK))
        abort();
    gb_reset(b->gb);
    return b;
}

static bench *bench_new(uint8_t type, uint8_t ram, const uint8_t *code,
                        size_t code_size, int boot)
{
    return bench_titled(type, ram, NULL, code, code_size, boot);
}

static void bench_free(bench *b)
{
    free(b->gb);
    free(b->rom);
    free(b);
}

static void steps(bench *b, unsigned n)
{
    while (n-- > 0u)
        (void)gb_step(b->gb);
}

static uint8_t *save(const bench *b)
{
    size_t size = gb_state_size(b->gb);
    uint8_t *s = malloc(size);

    if (s == NULL || gb_save_state(b->gb, s, size) != GB_OK)
        abort();
    return s;
}

/* A copy of the whole core, to show a refused load changed nothing. */
static uint8_t *snapshot(const bench *b)
{
    uint8_t *copy = malloc(gb_core_size());

    if (copy == NULL)
        abort();
    memcpy(copy, b->gb, gb_core_size());
    return copy;
}

static int untouched(const bench *b, const uint8_t *copy)
{
    return memcmp(copy, b->gb, gb_core_size()) == 0;
}

/* A loop of NOPs; JR back to $0100. */
static const uint8_t nops[] = {0x00, 0x00, 0x00, 0x18, 0xFB};

/* --- Layout -------------------------------------------------------------- */

/* The table matches the state's size, with no mapper and with an MBC3
 * with its clock and 32 KiB of RAM, and points at the bytes each field is
 * written to (M3: low byte first). */
static void test_layout(gbt_ctx *t)
{
    bench *b = bench_new(0x00u, 0x00u, nops, sizeof nops, 0);
    bench *m = bench_new(0x10u, 0x03u, nops, sizeof nops, 0);
    layout l;
    uint8_t *s;

    layout_of(&l, b->gb);
    GBT_CHECK(t, l.size == gb_state_size(b->gb));
    layout_of(&l, m->gb);
    GBT_CHECK(t, l.size == gb_state_size(m->gb));
    GBT_CHECK(t, gb_state_size(m->gb) - gb_state_size(b->gb)
                     == 0x8000u + 18u); /* D10: RAM at the header's size */

    steps(b, 1000u);
    b->gb->ppu.line = 77u;
    b->gb->dma.src = 0xC123u;
    b->gb->apu.clock = UINT64_C(0x0102030405060708);
    b->gb->apu.reported[GB_AUDIO_NR51] = 0x5Du;
    b->gb->hram[0x7E] = 0x99u;
    layout_of(&l, b->gb);
    s = save(b);
    GBT_CHECK(t, memcmp(s, "GBCS", 4u) == 0);
    GBT_CHECK(t, value_at(s, find(&l, "header", "version")->offset, 4u) == 1u);
    GBT_CHECK(t, s[find(&l, "header", "model")->offset] == GB_MODEL_DMG_B);
    GBT_CHECK(t,
              value_at(s, find(&l, "cpu", "pc")->offset, 2u) == b->gb->cpu.pc);
    GBT_CHECK(t, s[find(&l, "ppu", "line")->offset] == 77u);
    GBT_CHECK(t, value_at(s, find(&l, "dma", "src")->offset, 2u) == 0xC123u);
    GBT_CHECK(t, value_at(s, find(&l, "apu", "clock")->offset, 8u)
                     == UINT64_C(0x0102030405060708));
    GBT_CHECK(t,
              s[find(&l, "apu", "reported")->offset + GB_AUDIO_NR51] == 0x5Du);
    GBT_CHECK(t, s[l.size - 1u] == 0x99u);
    free(s);
    bench_free(b);
    bench_free(m);
}

/* Saving into a short buffer or from nothing is refused; saving changes
 * nothing; a load puts back what was saved into a scrambled core. */
static void test_save_and_load(gbt_ctx *t)
{
    bench *b = bench_new(0x00u, 0x00u, nops, sizeof nops, 0);
    size_t size = gb_state_size(b->gb);
    uint8_t *s, *again, *copy;
    layout l;

    steps(b, 5000u);
    copy = snapshot(b);
    s = save(b);
    GBT_CHECK(t, untouched(b, copy));
    GBT_CHECK(t, gb_save_state(b->gb, s, size - 1u) == GB_ERR_INVALID_ARGUMENT);
    GBT_CHECK(t, gb_save_state(b->gb, NULL, size) == GB_ERR_INVALID_ARGUMENT);
    GBT_CHECK(t, gb_load_state(b->gb, NULL, size) == GB_ERR_INVALID_ARGUMENT);
    GBT_CHECK(t, gbt_scramble_core(b->gb, 0xA5u) == 1);
    GBT_CHECK(t, gb_load_state(b->gb, s, size) == GB_OK);
    again = save(b);
    layout_of(&l, b->gb);
    GBT_CHECK(t, same_state(&l, s, again));
    free(again);
    free(copy);
    free(s);
    bench_free(b);
}

/* Every board: the table matches the state's size, and every field is
 * stored by a load and written back by a save. Each field's low bit is
 * flipped in turn (each byte of a memory's first 16), the state loaded,
 * and saved again: a field the load reads but does not store keeps the
 * core's old value and the two buffers differ (review of PR #159, S1). A
 * flip the load refuses (a value out of its range) is skipped. On the
 * DMG-B and on the CGB-E, whose state adds the CGB's blocks (D13, D23). */
typedef struct board {
    const char *name, *title;
    uint8_t type, ram, mapper;
} board;

static const board boards[] = {
    {"none", NULL, 0x00u, 0x00u, GB_MAPPER_NONE},
    {"mbc1", NULL, 0x03u, 0x02u, GB_MAPPER_MBC1},
    {"mbc2", NULL, 0x06u, 0x00u, GB_MAPPER_MBC2},
    {"mbc3", NULL, 0x10u, 0x03u, GB_MAPPER_MBC3},
    {"mbc5", NULL, 0x1Bu, 0x03u, GB_MAPPER_MBC5},
    {"mmm01", NULL, 0x0Du, 0x02u, GB_MAPPER_MMM01},
    {"m161", "TETRIS SET", 0x00u, 0x00u, GB_MAPPER_M161},
    {"huc1", NULL, 0xFFu, 0x02u, GB_MAPPER_HUC1},
    {"huc3", NULL, 0xFEu, 0x02u, GB_MAPPER_HUC3},
};

static void test_every_field_stored(gbt_ctx *t)
{
    static const gb_model models[] = {
        GB_MODEL_DMG_B, GB_MODEL_CGB_E, GB_MODEL_CGB_D, GB_MODEL_CGB_C,
        GB_MODEL_CGB_B, GB_MODEL_CGB_A, GB_MODEL_CGB_0, GB_MODEL_AGB_A};
    size_t k;

    for (k = 0; k < GBT_COUNT(boards) * GBT_COUNT(models); k++) {
        const board *d = &boards[k % GBT_COUNT(boards)];
        bench *b;
        size_t size, i, j, stored = 0u, lost = 0u;
        uint8_t *s, *flipped, *again;
        layout l;

        bench_model = models[k / GBT_COUNT(boards)];
        b = bench_titled(d->type, d->ram, d->title, nops, sizeof nops, 0);
        bench_model = GB_MODEL_DMG_B;
        size = gb_state_size(b->gb);
        flipped = malloc(size);
        again = malloc(size);
        if (flipped == NULL || again == NULL)
            abort();
        GBT_CHECK(t, b->gb->cart.mapper == d->mapper);
        steps(b, 3000u);
        s = save(b);
        layout_of(&l, b->gb);
        GBT_CHECK(t, l.size == size);
        for (i = 0; i < l.n && l.size == size; i++) {
            const entry *e = &l.e[i];
            size_t n = e->count > 16u ? 16u : e->count;

            for (j = 0; j < n; j++) {
                memcpy(flipped, s, size);
                flipped[e->offset + j * e->bytes] ^= 0x01u;
                if (gb_load_state(b->gb, flipped, size) != GB_OK)
                    continue;
                if (gb_save_state(b->gb, again, size) != GB_OK
                    || memcmp(again, flipped, size) != 0) {
                    printf("  %s: %s.%s[%lu] not stored\n", d->name, e->unit,
                           e->name, (unsigned long)j);
                    lost++;
                }
                stored++;
            }
        }
        GBT_CHECK(t, lost == 0u && stored > 200u);
        free(again);
        free(flipped);
        free(s);
        bench_free(b);
    }
}

/* --- Refusals (D8, D9, D17, D20, D21), each leaving the core untouched --- */

static void check_refused(gbt_ctx *t, bench *b, const uint8_t *s, size_t size)
{
    uint8_t *copy = snapshot(b);

    GBT_CHECK(t, gb_load_state(b->gb, s, size) == GB_ERR_BAD_STATE);
    GBT_CHECK(t, untouched(b, copy));
    free(copy);
}

static void test_refuses_header_and_length(gbt_ctx *t)
{
    bench *b = bench_new(0x00u, 0x00u, nops, sizeof nops, 0);
    bench *other = bench_new(0x00u, 0x00u, nops, sizeof nops, 0);
    size_t size = gb_state_size(b->gb), i;
    uint8_t *s, *bad = malloc(size + 1u);

    steps(b, 3000u);
    s = save(b);
    if (bad == NULL)
        abort();
    for (i = 0; i < 4u; i++) { /* another magic */
        memcpy(bad, s, size);
        bad[i] ^= 0x20u;
        check_refused(t, other, bad, size);
    }
    memcpy(bad, s, size); /* another version */
    bad[4] = 2u;
    check_refused(t, other, bad, size);
    memcpy(bad, s, size);
    bad[7] = 1u;
    check_refused(t, other, bad, size);
    memcpy(bad, s, size); /* another model */
    bad[8] = 2u;
    check_refused(t, other, bad, size);
    memcpy(bad, s, size); /* one byte short or long */
    bad[size] = 0u;
    check_refused(t, other, bad, size - 1u);
    check_refused(t, other, bad, size + 1u);
    check_refused(t, other, bad, 0u);
    free(bad);
    free(s);
    bench_free(b);
    bench_free(other);
}

/* Each value the core uses as an index, a count or a step one past its
 * range is refused; the last value inside it loads. */
typedef struct limit {
    const char *unit, *name;
    unsigned index;
    uint64_t bad, good;
} limit;

static const limit limits[] = {
    {"timer", "reload", 0u, 3u, 2u},
    {"ppu", "line", 0u, 154u, 153u},
    {"ppu", "dot", 0u, 457u, 456u},
    {"ppu", "mode", 0u, 4u, 3u},
    {"ppu", "irq_mode", 0u, 4u, 3u},
    {"ppu", "scan_index", 0u, 41u, 40u},
    {"ppu", "object_count", 0u, 11u, 10u},
    {"ppu", "object_index", 9u, 40u, 39u},
    {"ppu", "obj_step", 0u, 9u, 8u},
    {"ppu", "obj_fifo_count", 0u, 9u, 8u},
    {"ppu", "window_tile_x", 0u, 32u, 31u},
    {"ppu", "drawing", 0u, 3u, 2u},
    {"ppu", "lcd_x", 0u, 161u, 160u},
    {"ppu", "fifo_count", 0u, 9u, 8u},
    {"ppu", "fifo_window", 0u, 2u, 1u},
    {"ppu", "fetch_step", 0u, 7u, 6u},
    {"ppu", "fetch_addr", 0u, 0x2000u, 0x1FFFu},
    {"dma", "dest", 0u, 0xA2u, 0xA1u},
    {"dma", "phase", 0u, 4u, 3u},
    {"apu", "lf_div", 0u, 2u, 1u},
    {"apu", "square0.index", 0u, 8u, 7u},
    {"apu", "square1.index", 0u, 8u, 7u},
    {"apu", "wave.index", 0u, 32u, 31u},
    {"apu", "wave.shift", 0u, 3u, 4u},
    {"apu", "wave.bus", 0u, 16u, 15u},
    {"mbc3", "ramb", 0u, 8u, 7u},
};

static void test_refuses_out_of_range(gbt_ctx *t)
{
    bench *b = bench_new(0x10u, 0x03u, nops, sizeof nops, 0);
    static const char *const times[] = {"clocks", "cart_clock", "ppu_clock",
                                        "dma_bus_clock", "ext_bus_clock"};
    size_t size = gb_state_size(b->gb), i;
    uint8_t *s, *bad = malloc(size);
    layout l;

    if (bad == NULL)
        abort();
    steps(b, 2000u);
    /* Not drawing, so that line 153 below is a reachable value. */
    b->gb->ppu.drawing = 0u;
    b->gb->ppu.batched = 0u;
    s = save(b);
    layout_of(&l, b->gb);
    for (i = 0; i < GBT_COUNT(limits); i++) {
        const entry *e = find(&l, limits[i].unit, limits[i].name);
        size_t at = e->offset + limits[i].index * e->bytes;

        memcpy(bad, s, size);
        put_at(bad, at, e->bytes, limits[i].bad);
        check_refused(t, b, bad, size);
        put_at(bad, at, e->bytes, limits[i].good);
        GBT_CHECK(t, gb_load_state(b->gb, bad, size) == GB_OK);
        GBT_CHECK(t, gb_load_state(b->gb, s, size) == GB_OK);
    }
    /* A visible line's pixels are drawn on lines 0-143 only. */
    memcpy(bad, s, size);
    bad[find(&l, "ppu", "drawing")->offset] = 1u;
    bad[find(&l, "ppu", "line")->offset] = 144u;
    check_refused(t, b, bad, size);
    bad[find(&l, "ppu", "line")->offset] = 143u;
    GBT_CHECK(t, gb_load_state(b->gb, bad, size) == GB_OK);
    /* The relations the PPU keeps (review of PR #159, B1): the screen
     * column cannot outrun the pixel count while drawing ... */
    bad[find(&l, "ppu", "x_pos")->offset] = 0u;
    bad[find(&l, "ppu", "lcd_x")->offset] = 160u;
    check_refused(t, b, bad, size);
    bad[find(&l, "ppu", "lcd_x")->offset] = 0u;
    GBT_CHECK(t, gb_load_state(b->gb, bad, size) == GB_OK);
    /* ... an object is fetched only while one is selected ... */
    bad[find(&l, "ppu", "obj_step")->offset] = 3u;
    bad[find(&l, "ppu", "object_count")->offset] = 0u;
    check_refused(t, b, bad, size);
    bad[find(&l, "ppu", "object_count")->offset] = 1u;
    GBT_CHECK(t, gb_load_state(b->gb, bad, size) == GB_OK);
    /* ... and a batch is a mode 3 under way, up to its end dot. */
    memcpy(bad, s, size);
    bad[find(&l, "ppu", "batched")->offset] = 1u;
    check_refused(t, b, bad, size);
    /* Between two calls nothing is owed (B2), and the cartridge's clock
     * is not ahead of the core's. */
    memcpy(bad, s, size);
    bad[find(&l, "core", "ppu_owed")->offset + 3u] = 0xFFu;
    check_refused(t, b, bad, size);
    memcpy(bad, s, size);
    put_at(bad, find(&l, "core", "cart_clock")->offset, 8u,
           gb_clock_count(b->gb) + 1u);
    check_refused(t, b, bad, size);
    /* A state holds clocks and the core counts ticks, two to a clock
     * (bus.h; phase-15.md, D6): a time or a joypad delay that does not
     * fit doubled is refused. */
    for (i = 0; i < sizeof times / sizeof times[0]; i++) {
        memcpy(bad, s, size);
        bad[find(&l, "core", times[i])->offset + 7u] = 0x80u;
        check_refused(t, b, bad, size);
    }
    memcpy(bad, s, size);
    bad[find(&l, "joypad", "delay")->offset] = 0x80u;
    check_refused(t, b, bad, size);
    free(bad);
    free(s);
    bench_free(b);
}

/* --- The boot ROM (M2, D20) ---------------------------------------------- */

static int contains(const uint8_t *s, size_t size, const uint8_t *what,
                    size_t n)
{
    size_t i;

    for (i = 0; i + n <= size; i++)
        if (memcmp(s + i, what, n) == 0)
            return 1;
    return 0;
}

/* The boot ROM's bytes are not in a state, nor is whether one is loaded;
 * a state saved with it mapped loads only into a core that has one. */
static void test_boot_rom(gbt_ctx *t)
{
    bench *with = bench_new(0x00u, 0x00u, nops, sizeof nops, 1);
    bench *without = bench_new(0x00u, 0x00u, nops, sizeof nops, 0);
    bench *other = bench_new(0x00u, 0x00u, nops, sizeof nops, 1);
    size_t size = gb_state_size(with->gb), i;
    uint8_t *s, *later;

    GBT_CHECK(t, size == gb_state_size(without->gb));
    steps(with, 20u); /* still in the boot ROM */
    GBT_CHECK(t, with->gb->boot_rom_mapped == 1u);
    s = save(with);
    for (i = 0; i + 16u <= sizeof with->boot; i += 16u)
        GBT_CHECK(t, !contains(s, size, with->boot + i, 16u));
    check_refused(t, without, s, size);
    GBT_CHECK(t, gb_load_state(other->gb, s, size) == GB_OK);
    GBT_CHECK(t, other->gb->boot_rom_mapped == 1u);
    steps(with, 1000u);
    steps(other, 1000u);
    later = save(with);
    free(s);
    s = save(other);
    GBT_CHECK(t, memcmp(s, later, size) == 0);
    /* Once unmapped, the state loads without a boot ROM. */
    with->gb->boot_rom_mapped = 0u;
    free(s);
    s = save(with);
    GBT_CHECK(t, gb_load_state(without->gb, s, size) == GB_OK);
    free(later);
    free(s);
    bench_free(with);
    bench_free(without);
    bench_free(other);
}

/* --- Times (docs/research/phase-15.md, D6) -------------------------------- */

/* The core counts ticks of 8 MiHz, two to a clock (bus.h), and a state
 * holds clocks, as it did when the core counted them: the times and the
 * joypad's delay are halved on the way out and doubled on the way in. */
static void test_times_are_in_clocks(gbt_ctx *t)
{
    bench *b = bench_new(0x00u, 0x00u, nops, sizeof nops, 0);
    uint64_t ticks, bus_tick;
    layout l;
    uint8_t *s;

    steps(b, 1000u);
    b->gb->joypad.delay = 48u; /* P14 let go of: 24 clocks (joypad.c) */
    ticks = b->gb->ticks;
    bus_tick = b->gb->ext_bus_tick;
    s = save(b);
    layout_of(&l, b->gb);
    GBT_CHECK(t, ticks == gb_clock_count(b->gb) * GB_TICKS_PER_CLOCK);
    GBT_CHECK(t, value_at(s, find(&l, "core", "clocks")->offset, 8u)
                     == gb_clock_count(b->gb));
    GBT_CHECK(t, value_at(s, find(&l, "core", "ppu_clock")->offset, 8u)
                     == gb_clock_count(b->gb));
    GBT_CHECK(t, value_at(s, find(&l, "core", "ext_bus_clock")->offset, 8u)
                     == bus_tick / GB_TICKS_PER_CLOCK);
    GBT_CHECK(t, s[find(&l, "joypad", "delay")->offset] == 24u);
    steps(b, 1000u);
    b->gb->joypad.delay = 0u;
    GBT_CHECK(t, gb_load_state(b->gb, s, gb_state_size(b->gb)) == GB_OK);
    GBT_CHECK(t, b->gb->ticks == ticks && b->gb->ppu_tick == ticks);
    GBT_CHECK(t, b->gb->ext_bus_tick == bus_tick);
    GBT_CHECK(t, b->gb->joypad.delay == 48u);
    free(s);
    bench_free(b);
}

/* --- The MBC3's clock (D5, M6) ------------------------------------------- */

/* The clock comes back as saved: registers, latch and sub-second count,
 * with no time elapsed applied, however long the core ran after it. */
static void test_rtc_restored_as_saved(gbt_ctx *t)
{
    bench *b = bench_new(0x10u, 0x03u, nops, sizeof nops, 0);
    gb_mbc3 *m = &b->gb->cart.regs.mbc3;
    gb_mbc3 saved;
    uint64_t ticks, cart_tick;
    uint8_t *s;

    m->live[0] = 58u;
    m->live[1] = 59u;
    m->live[2] = 23u;
    m->latched[3] = 0x42u;
    steps(b, 300000u);
    gb_bus_run_cart(b->gb);
    saved = *m;
    ticks = b->gb->ticks;
    cart_tick = b->gb->cart_tick;
    s = save(b);
    steps(b, 2000000u); /* about two emulated seconds */
    gb_bus_run_cart(b->gb);
    GBT_CHECK(t, memcmp(m->live, saved.live, sizeof saved.live) != 0);
    GBT_CHECK(t, gb_load_state(b->gb, s, gb_state_size(b->gb)) == GB_OK);
    GBT_CHECK(t, memcmp(m->live, saved.live, sizeof saved.live) == 0);
    GBT_CHECK(t, memcmp(m->latched, saved.latched, sizeof saved.latched) == 0);
    GBT_CHECK(t, m->sub_second == saved.sub_second);
    GBT_CHECK(t, b->gb->ticks == ticks && b->gb->cart_tick == cart_tick);
    free(s);
    bench_free(b);
}

/* --- Untrusted input (D21) ------------------------------------------------ */

/* Every byte of a state flipped in turn, under ASan and UBSan: the load
 * either refuses it or takes it, never faults, and a core that took a
 * flipped single-byte field runs on without a fault. Every truncation is
 * refused. */
static void test_flipped_and_truncated(gbt_ctx *t)
{
    bench *b = bench_new(0x10u, 0x02u, nops, sizeof nops, 0);
    size_t size = gb_state_size(b->gb), i, j, taken = 0u, run = 0u;
    size_t refused = 0u;
    uint8_t *s, *copy, *bad = malloc(size);
    layout l;

    if (bad == NULL)
        abort();
    steps(b, 4000u);
    s = save(b);
    layout_of(&l, b->gb);
    for (i = 0; i < l.n; i++) {
        const entry *e = &l.e[i];
        size_t n = e->bytes * e->count;

        for (j = 0; j < n; j++) {
            gb_status st;

            memcpy(bad, s, size);
            bad[e->offset + j] ^= 0xFFu;
            st = gb_load_state(b->gb, bad, size);
            GBT_CHECK(t, st == GB_OK || st == GB_ERR_BAD_STATE);
            if (st != GB_OK)
                continue;
            taken++;
            if (e->bytes == 1u && e->count <= 16u) {
                steps(b, 300u);
                run++;
            }
        }
    }
    GBT_CHECK(t, taken > 0u && run > 0u);
    copy = snapshot(b);
    for (i = 0; i < size; i++)
        refused += gb_load_state(b->gb, s, i) == GB_ERR_BAD_STATE;
    GBT_CHECK(t, refused == size);
    GBT_CHECK(t, untouched(b, copy));
    free(copy);
    free(bad);
    free(s);
    bench_free(b);
}

/* --- Cuts inside an OAM DMA, a HALT and a STOP (D22, amended) ------------- */

/* Runs `total` steps of code uncut, then for every cut from 0 to `cuts`
 * steps runs a fresh core to the cut, saves it, scrambles it, loads the
 * state back and runs on to `total`: the states at the end must match.
 * `press` is the step at which A is pressed, on both runs; `inside`
 * tells the cuts that land in what the test is about, at least `want_in`
 * of them. */
static void check_cuts(gbt_ctx *t, const uint8_t *code, size_t code_size,
                       unsigned cuts, unsigned total, unsigned press,
                       int (*inside)(const gb_core_t *gb), unsigned want_in)
{
    bench *ref = bench_new(0x00u, 0x00u, code, code_size, 0);
    uint8_t *want, *s, *got;
    unsigned cut, i, failed = 0u, in = 0u;
    layout l;

    for (i = 0; i < total; i++) {
        in += i <= cuts && inside(ref->gb);
        if (i == press)
            gb_set_joypad(ref->gb, GB_BUTTON_A);
        (void)gb_step(ref->gb);
    }
    GBT_CHECK(t, in >= want_in);
    want = save(ref);
    layout_of(&l, ref->gb);
    for (cut = 0; cut <= cuts && !failed; cut++) {
        bench *b = bench_new(0x00u, 0x00u, code, code_size, 0);

        for (i = 0; i < total; i++) {
            if (i == cut) {
                s = save(b);
                if (gbt_scramble_core(b->gb, (uint8_t)(0xA5u ^ cut)) != 1
                    || gb_load_state(b->gb, s, l.size) != GB_OK)
                    failed = 1u;
                free(s);
            }
            if (i == press)
                gb_set_joypad(b->gb, GB_BUTTON_A);
            (void)gb_step(b->gb);
        }
        got = save(b);
        if (!same_state(&l, want, got)) {
            printf("  cut after step %u\n", cut);
            failed = 1u;
        }
        free(got);
        bench_free(b);
    }
    GBT_CHECK(t, !failed);
    free(want);
    bench_free(ref);
}

static int in_dma(const gb_core_t *gb)
{
    return gb->dma.dest != 0xA1u;
}

static int in_halt(const gb_core_t *gb)
{
    return gb->cpu.halted;
}

static int in_stop(const gb_core_t *gb)
{
    return gb->cpu.stopped || gb->cpu.waking;
}

/* LD A,$C0; LDH ($46),A starts a DMA from WRAM; NOPs run through its 160
 * M-cycles, one step each. */
static void test_cuts_in_oam_dma(gbt_ctx *t)
{
    static const uint8_t code[] = {0x3E, 0xC0, 0xE0, 0x46, 0x00,
                                   0x00, 0x00, 0x00, 0x18, 0xFA};

    check_cuts(t, code, sizeof code, 200u, 400u, 0xFFFFFFFFu, in_dma, 160u);
}

/* The timer interrupt every 16 clocks wakes a HALT with IME clear, over
 * and over: IE = $04, TAC = $05, then HALT, clear IF, JR back. Each halted
 * M-cycle is one step. */
static void test_cuts_in_halt(gbt_ctx *t)
{
    static const uint8_t code[] = {0x3E, 0x04, 0xE0, 0xFF, 0x3E,
                                   0x05, 0xE0, 0x07, 0x76, 0x00,
                                   0xAF, 0xE0, 0x0F, 0x18, 0xF9};

    check_cuts(t, code, sizeof code, 300u, 600u, 0xFFFFFFFFu, in_halt, 100u);
}

/* Both button rows selected, then STOP: no button is held, so STOP mode
 * starts, resets DIV and waits; A pressed at step 60 wakes it. */
static void test_cuts_in_stop(gbt_ctx *t)
{
    static const uint8_t code[] = {0xAF, 0xE0, 0x00, 0x10, 0x00,
                                   0x00, 0x00, 0x18, 0xFC};

    check_cuts(t, code, sizeof code, 200u, 400u, 60u, in_stop, 50u);
}

/* The model is state (docs/research/phase-12.md, M1, D7, D14): a state
 * names its core's model and only a core of that model loads it. The
 * DMG-A is the DMG-B, one enumerator, so their states are the same bytes
 * and each loads the other's; the Game Boy Light is the MGB in the same
 * way (D15, amended). */
static void test_models(gbt_ctx *t)
{
    bench *dmg_b = bench_new(0x00u, 0x00u, nops, sizeof nops, 0);
    bench *dmg_a, *dmg_0, *other_0, *mgb, *mgl;
    size_t size = gb_state_size(dmg_b->gb);
    layout l;
    uint8_t *sb, *sa, *s0, *sm, *sl;

    layout_of(&l, dmg_b->gb);
    GBT_CHECK(t, GB_MODEL_DMG_A == GB_MODEL_DMG_B);
    GBT_CHECK(t, GB_MODEL_MGL == GB_MODEL_MGB);
    bench_model = GB_MODEL_DMG_A;
    dmg_a = bench_new(0x00u, 0x00u, nops, sizeof nops, 0);
    bench_model = GB_MODEL_DMG_0;
    dmg_0 = bench_new(0x00u, 0x00u, nops, sizeof nops, 0);
    other_0 = bench_new(0x00u, 0x00u, nops, sizeof nops, 0);
    bench_model = GB_MODEL_MGB;
    mgb = bench_new(0x00u, 0x00u, nops, sizeof nops, 0);
    bench_model = GB_MODEL_MGL;
    mgl = bench_new(0x00u, 0x00u, nops, sizeof nops, 0);
    bench_model = GB_MODEL_DMG_B;

    steps(dmg_b, 3000u);
    steps(dmg_a, 3000u);
    steps(dmg_0, 3000u);
    sb = save(dmg_b);
    sa = save(dmg_a);
    s0 = save(dmg_0);
    steps(mgb, 3000u);
    steps(mgl, 3000u);
    sm = save(mgb);
    sl = save(mgl);
    GBT_CHECK(t, gb_state_size(dmg_0->gb) == size);
    GBT_CHECK(t, memcmp(sa, sb, size) == 0);
    GBT_CHECK(t, sb[find(&l, "header", "model")->offset] == GB_MODEL_DMG_B);
    GBT_CHECK(t, s0[find(&l, "header", "model")->offset] == GB_MODEL_DMG_0);

    check_refused(t, dmg_b, s0, size);
    check_refused(t, dmg_a, s0, size);
    check_refused(t, other_0, sb, size);
    GBT_CHECK(t, gb_load_state(other_0->gb, s0, size) == GB_OK);
    GBT_CHECK(t, gb_load_state(dmg_a->gb, sb, size) == GB_OK);
    steps(dmg_b, 500u);
    GBT_CHECK(t, gb_load_state(dmg_b->gb, sa, size) == GB_OK);

    /* The MGB and its other name, the Game Boy Light. */
    GBT_CHECK(t, gb_state_size(mgb->gb) == size);
    GBT_CHECK(t, memcmp(sl, sm, size) == 0);
    GBT_CHECK(t, sm[find(&l, "header", "model")->offset] == GB_MODEL_MGB);
    check_refused(t, mgb, sb, size);
    check_refused(t, mgb, s0, size);
    check_refused(t, dmg_b, sm, size);
    check_refused(t, dmg_0, sl, size);
    GBT_CHECK(t, gb_load_state(mgl->gb, sm, size) == GB_OK);
    steps(mgb, 500u);
    GBT_CHECK(t, gb_load_state(mgb->gb, sl, size) == GB_OK);

    free(sb);
    free(sa);
    free(s0);
    free(sm);
    free(sl);
    bench_free(mgb);
    bench_free(mgl);
    bench_free(dmg_b);
    bench_free(dmg_a);
    bench_free(dmg_0);
    bench_free(other_0);
}

/* The SGB's three models (docs/research/phase-13.md, M2, D4; ROADMAP,
 * phase 13 gate). The SGB on a PAL Super NES is the SGB on an NTSC one
 * but for its rate, which nothing inside the Game Boy counts with: after
 * the same instructions the two states are the same bytes but for the
 * model, and after the same frame too. Each is a model of its own all the
 * same, as is the SGB2: a state of one is refused by the others and by a
 * DMG-B, whose state is a byte shorter. */
static void test_sgb_models(gbt_ctx *t)
{
    static const gb_model models[] = {GB_MODEL_SGB_NTSC, GB_MODEL_SGB_PAL,
                                      GB_MODEL_SGB2, GB_MODEL_DMG_B};
    bench *b[4];
    uint8_t *s[4];
    size_t size, at, i, k;
    layout l;

    GBT_CHECK(t, GB_MODEL_SGB == GB_MODEL_SGB_NTSC);
    for (i = 0; i < 4u; i++) {
        bench_model = models[i];
        b[i] = bench_new(0x00u, 0x00u, nops, sizeof nops, 0);
        steps(b[i], 3000u);
        (void)gb_run_frame(b[i]->gb);
        s[i] = save(b[i]);
    }
    bench_model = GB_MODEL_DMG_B;
    size = gb_state_size(b[0]->gb);
    layout_of(&l, b[0]->gb);
    at = find(&l, "header", "model")->offset;

    GBT_CHECK(t, gb_clock_count(b[0]->gb) == gb_clock_count(b[1]->gb));
    GBT_CHECK(t, s[0][at] == GB_MODEL_SGB_NTSC);
    GBT_CHECK(t, s[1][at] == GB_MODEL_SGB_PAL);
    GBT_CHECK(t, s[2][at] == GB_MODEL_SGB2);
    GBT_CHECK(t, gb_state_size(b[1]->gb) == size);
    for (k = 0; k < size; k++)
        if (k != at && s[0][k] != s[1][k])
            break;
    GBT_CHECK(t, k == size);
    GBT_CHECK(t, gb_clock_rate(GB_MODEL_SGB_PAL)
                     != gb_clock_rate(GB_MODEL_SGB_NTSC));

    /* The SGB models' state holds one byte more, their count of lines
     * (D30); the other models' keeps its bytes. */
    GBT_CHECK(t, gb_state_size(b[2]->gb) == size);
    GBT_CHECK(t, gb_state_size(b[3]->gb) == size - 1u);
    for (i = 0; i < 4u; i++)
        for (k = 0; k < 4u; k++) {
            size_t n = gb_state_size(b[k]->gb);

            if (i == k)
                GBT_CHECK(t, gb_load_state(b[i]->gb, s[k], n) == GB_OK);
            else
                check_refused(t, b[i], s[k], n);
        }
    /* The lines the host drives are the core's state (D7, D15): a load
     * brings back the ones it was saved with. */
    for (i = 0; i < 3u; i++) {
        uint8_t *lines;

        gb_icd_set_joyp(b[i]->gb, 0x0Au);
        lines = save(b[i]);
        gb_icd_set_joyp(b[i]->gb, 0x05u);
        GBT_CHECK(t, (gb_peek(b[i]->gb, 0xFF00u) & 0x0Fu) == 0x05u);
        GBT_CHECK(t, gb_load_state(b[i]->gb, lines, size) == GB_OK);
        GBT_CHECK(t, (gb_peek(b[i]->gb, 0xFF00u) & 0x0Fu) == 0x0Au);
        free(lines);
    }
    for (i = 0; i < 4u; i++) {
        free(s[i]);
        bench_free(b[i]);
    }
}

/* The CGB-E's state (docs/research/phase-15.md, D8, D13, D23; ROADMAP,
 * phase 15 gate): the DMG's blocks, then the CGB's system registers, the
 * palette indexes and the banks a DMG does not have, so the state is the
 * DMG-B's plus those bytes. A load brings back the banks and what they
 * hold; a bank SVBK or VBK cannot pick is refused, as is a state of
 * another model either way. */
static void test_cgb_state(gbt_ctx *t)
{
    bench *dmg = bench_new(0x00u, 0x00u, nops, sizeof nops, 0), *cgb;
    size_t size;
    layout l;
    uint8_t *s, *bad;

    bench_model = GB_MODEL_CGB_E;
    cgb = bench_new(0x00u, 0x00u, nops, sizeof nops, 0);
    bench_model = GB_MODEL_DMG_B;
    size = gb_state_size(cgb->gb);
    layout_of(&l, cgb->gb);
    GBT_CHECK(t, l.size == size);
    GBT_CHECK(t, size
                     == gb_state_size(dmg->gb) + GBT_COUNT(cgb_fields) + 2u
                            + 0x2000u + 0x6000u + 128u + 13u + 8u + 4u + 4u + 1u
                            + 3u + 5u + 4u + 7u + 3u + 3u);

    steps(cgb, 2000u);
    cgb->gb->cgb.svbk = 0xFBu;
    cgb->gb->cgb.wram_bank = 3u;
    cgb->gb->cgb.vram_bank = 1u;
    cgb->gb->wram[3u * 0x1000u + 0x123u] = 0x5Au;
    cgb->gb->vram[0x2000u + 0x456u] = 0xA5u;
    cgb->gb->ppu.bgpi = 0xBFu;
    cgb->gb->ppu.obj_palettes[0x3Eu] = 0x6Du;
    cgb->gb->dma.hdma.src = 0xC3A0u;
    cgb->gb->dma.hdma.dest = 0x8D70u;
    cgb->gb->dma.hdma.steps_left = 0x41u;
    cgb->gb->dma.hdma.on_hblank = 1u;
    cgb->gb->dma.hdma.on = 1u; /* an HBlank's block, started (step 10) */
    cgb->gb->dma.hdma.wake = 1u;
    cgb->gb->dma.hdma.busy = 1u; /* never between steps: a load clears it */
    s = save(cgb);
    GBT_CHECK(t, s[find(&l, "header", "model")->offset] == GB_MODEL_CGB_E);
    GBT_CHECK(t, s[find(&l, "cgb", "svbk")->offset] == 0xFBu);
    GBT_CHECK(t, s[find(&l, "ppu", "bgpi")->offset] == 0xBFu);
    GBT_CHECK(t, gbt_scramble_core(cgb->gb, 0x3Cu) == 1);
    GBT_CHECK(t, gb_load_state(cgb->gb, s, size) == GB_OK);
    GBT_CHECK(t, gb_peek(cgb->gb, 0xD123u) == 0x5Au);
    GBT_CHECK(t, gb_peek(cgb->gb, 0x8456u) == 0xA5u);
    GBT_CHECK(t, cgb->gb->ppu.bgpi == 0xBFu);
    GBT_CHECK(t, cgb->gb->ppu.obj_palettes[0x3Eu] == 0x6Du);
    GBT_CHECK(
        t, cgb->gb->dma.hdma.src == 0xC3A0u && cgb->gb->dma.hdma.dest == 0x8D70u
               && cgb->gb->dma.hdma.steps_left == 0x41u
               && cgb->gb->dma.hdma.on_hblank == 1u
               && cgb->gb->dma.hdma.on == 1u && cgb->gb->dma.hdma.wake == 1u
               && cgb->gb->dma.hdma.busy == 0u
               && cgb->gb->dma.hdma.stall == 0u);

    bad = malloc(size);
    if (bad == NULL)
        abort();
    memcpy(bad, s, size); /* a bank SVBK does not pick */
    bad[find(&l, "cgb", "wram_bank")->offset] = 2u;
    check_refused(t, cgb, bad, size);
    memcpy(bad, s, size);
    bad[find(&l, "cgb", "wram_bank")->offset] = 0u;
    bad[find(&l, "cgb", "svbk")->offset] = 0xF8u;
    check_refused(t, cgb, bad, size);
    memcpy(bad, s, size); /* SVBK's bits 7-3 read as written */
    bad[find(&l, "cgb", "svbk")->offset] = 0x03u;
    check_refused(t, cgb, bad, size);
    memcpy(bad, s, size);
    bad[find(&l, "cgb", "vram_bank")->offset] = 2u;
    check_refused(t, cgb, bad, size);
    memcpy(bad, s, size);
    bad[find(&l, "cgb", "mode")->offset] = 2u;
    check_refused(t, cgb, bad, size);
    memcpy(bad, s, size);
    bad[find(&l, "cgb", "key1")->offset] = 2u;
    check_refused(t, cgb, bad, size);
    memcpy(bad, s, size); /* FF75 holds bits 6-4 only */
    bad[find(&l, "cgb", "ff75")->offset] = 0x01u;
    check_refused(t, cgb, bad, size);
    memcpy(bad, s, size);
    bad[find(&l, "cgb", "opri")->offset] = 2u;
    check_refused(t, cgb, bad, size);
    memcpy(bad, s, size); /* an OBJ FIFO entry's object is one of 40 */
    bad[find(&l, "ppu", "obj_fifo_index")->offset + 7u] = 40u;
    check_refused(t, cgb, bad, size);
    memcpy(bad, s, size);
    bad[find(&l, "ppu", "obj_fifo_head")->offset] = 8u;
    check_refused(t, cgb, bad, size);
    memcpy(bad, s, size); /* the BG FIFO's attributes: palette, priority */
    bad[find(&l, "ppu", "fifo_attr")->offset] = 0x01u;
    check_refused(t, cgb, bad, size);
    memcpy(bad, s, size); /* the VRAM DMA's addresses end on a block */
    bad[find(&l, "dma", "hdma_src")->offset] = 0x08u;
    check_refused(t, cgb, bad, size);
    memcpy(bad, s, size);
    bad[find(&l, "dma", "hdma_dest")->offset] = 0x01u;
    check_refused(t, cgb, bad, size);
    memcpy(bad, s, size); /* 128 blocks at most */
    bad[find(&l, "dma", "hdma_steps_left")->offset] = 129u;
    check_refused(t, cgb, bad, size);
    memcpy(bad, s, size); /* an armed HBlank transfer has a block left */
    bad[find(&l, "dma", "hdma_steps_left")->offset] = 0u;
    bad[find(&l, "dma", "hdma_on_hblank")->offset] = 1u;
    check_refused(t, cgb, bad, size);
    memcpy(bad, s, size); /* what HALT or STOP last saw is a flag */
    bad[find(&l, "dma", "hdma_wake")->offset] = 2u;
    check_refused(t, cgb, bad, size);
    memcpy(bad, s, size); /* a started transfer has a block left */
    bad[find(&l, "dma", "hdma_on_hblank")->offset] = 0u;
    bad[find(&l, "dma", "hdma_steps_left")->offset] = 0u;
    bad[find(&l, "dma", "hdma_on")->offset] = 1u;
    check_refused(t, cgb, bad, size);
    memcpy(bad, s, size);
    bad[find(&l, "dma", "hdma_on_hblank")->offset] = 0u;
    bad[find(&l, "dma", "hdma_on")->offset] = 2u;
    check_refused(t, cgb, bad, size);
    memcpy(bad, s, size); /* a trigger's delay is 6 APU cycles at most */
    bad[find(&l, "cgb_apu", "square_delay")->offset + 1u] = 7u;
    check_refused(t, cgb, bad, size);
    memcpy(bad, s, size); /* the LFSR's last shift left two flags */
    bad[find(&l, "cgb_apu", "bit7_before")->offset] = 2u;
    check_refused(t, cgb, bad, size);
    memcpy(bad, s, size);
    bad[find(&l, "cgb_apu", "stepped_narrow")->offset] = 2u;
    check_refused(t, cgb, bad, size);
    memcpy(bad, s, size); /* the delayed envelope step: 2 counter steps */
    bad[find(&l, "cgb_apu", "env_pending")->offset] = 3u;
    check_refused(t, cgb, bad, size);
    memcpy(bad, s, size); /* a step since the trigger is a flag */
    bad[find(&l, "cgb_apu", "did_tick")->offset + 1u] = 2u;
    check_refused(t, cgb, bad, size);
    memcpy(bad, s, size); /* the line's flags */
    bad[find(&l, "ppu", "wx_glitch")->offset] = 2u;
    check_refused(t, cgb, bad, size);
    memcpy(bad, s, size);
    bad[find(&l, "ppu", "fractional")->offset] = 2u;
    check_refused(t, cgb, bad, size);
    memcpy(bad, s, size);
    bad[find(&l, "ppu", "tile_sel_glitch")->offset] = 2u;
    check_refused(t, cgb, bad, size);
    memcpy(bad, s, size); /* no pixel leaves 2,000 NOPs in: line 153 */
    bad[find(&l, "ppu", "wy_just_checked")->offset] = 1u;
    check_refused(t, cgb, bad, size);
    {
        /* Refused by the state's line 153, not the core's line: a core
         * drawing pixels refuses it too (state.h, walker). */
        uint8_t *now = save(cgb);

        while (cgb->gb->ppu.drawing != 1u)
            steps(cgb, 1u);
        check_refused(t, cgb, bad, size);
        GBT_CHECK(t, gb_load_state(cgb->gb, now, size) == GB_OK);
        free(now);
    }
    memcpy(bad, s, size);
    bad[find(&l, "ppu", "stop_blocked")->offset] = 0x20u;
    check_refused(t, cgb, bad, size);
    memcpy(bad, s, size);
    bad[find(&l, "dma", "ppu_clash")->offset] = 2u;
    check_refused(t, cgb, bad, size);
    memcpy(bad, s, size); /* VRAM holds 16 KiB */
    bad[find(&l, "dma", "ppu_clash_addr")->offset + 1u] = 0x40u;
    check_refused(t, cgb, bad, size);
    memcpy(bad, s, size); /* the maps end at $1FFF */
    bad[find(&l, "ppu", "index_addr")->offset + 1u] = 0x20u;
    check_refused(t, cgb, bad, size);
    memcpy(bad, s, size);
    bad[find(&l, "ppu", "data_addr")->offset + 1u] = 0x40u;
    check_refused(t, cgb, bad, size);
    memcpy(bad, s, size); /* 456 is $01C8 */
    bad[find(&l, "ppu", "hblank_dot")->offset] = 0xC8u;
    bad[find(&l, "ppu", "hblank_dot")->offset + 1u] = 0x01u;
    check_refused(t, cgb, bad, size);
    /* The dot mode 0 began on belongs to a line in mode 0, lies behind
     * the PPU and after mode 3's first dot (review of PR #269, S3). */
    {
        const entry *h = find(&l, "ppu", "hblank_dot");
        const gb_ppu *p = &cgb->gb->ppu;
        uint8_t *m;

        while (p->mode != 3u || p->dot < 100u)
            steps(cgb, 1u);
        m = save(cgb);
        memcpy(bad, m, size);
        GBT_CHECK(t, bad[h->offset] == 0u && bad[h->offset + 1u] == 0u);
        bad[h->offset] = 90u;
        check_refused(t, cgb, bad, size);
        GBT_CHECK(t, gb_load_state(cgb->gb, m, size) == GB_OK);
        free(m);
        while (p->mode != 0u || p->hblank_dot == 0u)
            steps(cgb, 1u);
        m = save(cgb);
        memcpy(bad, m, size);
        GBT_CHECK(t, bad[h->offset] == (uint8_t)p->hblank_dot);
        bad[h->offset] = 84u;
        bad[h->offset + 1u] = 0u;
        check_refused(t, cgb, bad, size);
        memcpy(bad, m, size);
        bad[h->offset] = (uint8_t)((p->dot + 1u) & 0xFFu);
        bad[h->offset + 1u] = (uint8_t)((p->dot + 1u) >> 8);
        check_refused(t, cgb, bad, size);
        /* Checked against the state's mode and dot, not the core's: a
         * core gone on to mode 2 takes it (state.h, walker). */
        while (p->mode == 0u)
            steps(cgb, 1u);
        GBT_CHECK(t, gb_load_state(cgb->gb, m, size) == GB_OK);
        free(m);
    }
    free(bad);

    /* A DMG's state holds no bank, yet a load into a scrambled core
     * gives it its fixed ones: WRAM bank 1 at $D000, VRAM bank 0. */
    dmg->gb->wram[0x1000u] = 0x77u;
    dmg->gb->vram[0x0000u] = 0x66u;
    {
        uint8_t *d = save(dmg);

        GBT_CHECK(t, gbt_scramble_core(dmg->gb, 0x5Au) == 1);
        GBT_CHECK(t,
                  gb_load_state(dmg->gb, d, gb_state_size(dmg->gb)) == GB_OK);
        GBT_CHECK(t, gb_peek(dmg->gb, 0xD000u) == 0x77u);
        GBT_CHECK(t, gb_peek(dmg->gb, 0x8000u) == 0x66u);
        GBT_CHECK(t, dmg->gb->cgb.priority_by_x == 1u);
        GBT_CHECK(t, !dmg->gb->dma.hdma.on && dmg->gb->dma.hdma.src == 0u);
        GBT_CHECK(t, dmg->gb->ppu.fetch_attr == 0u
                         && dmg->gb->ppu.fifo_attr == 0u
                         && dmg->gb->ppu.obj_fifo_pal1 == 0u
                         && dmg->gb->ppu.obj_fifo_pal2 == 0u);
        GBT_CHECK(t, dmg->gb->ppu.wx_glitch == 0u
                         && dmg->gb->ppu.fractional == 0u
                         && dmg->gb->ppu.hblank_dot == 0u);
        GBT_CHECK(t, dmg->gb->ppu.fetch_row == 0u
                         && dmg->gb->ppu.tile_sel_glitch == 0u
                         && dmg->gb->ppu.wy_just_checked == 0u
                         && dmg->gb->ppu.sel_data == 0u
                         && dmg->gb->ppu.stop_blocked == 0u);
        GBT_CHECK(t, dmg->gb->dma.ppu_clash == 0u
                         && dmg->gb->dma.ppu_clash_addr == 0u
                         && dmg->gb->ppu.index_addr == 0u
                         && dmg->gb->ppu.data_addr == 0u
                         && dmg->gb->ppu.vram_bus == 0u);
        free(d);
    }

    /* Another model's state, at its own length or at this one's. */
    {
        uint8_t *d = save(dmg);
        size_t n = gb_state_size(dmg->gb);

        check_refused(t, cgb, d, n);
        check_refused(t, dmg, s, size);
        check_refused(t, dmg, s, n);
        free(d);
    }
    free(s);
    bench_free(cgb);
    bench_free(dmg);
}

int main(void)
{
    static const gbt_case cases[] = {
        {"layout", test_layout},
        {"save_and_load", test_save_and_load},
        {"every_field_stored", test_every_field_stored},
        {"refuses_header_and_length", test_refuses_header_and_length},
        {"refuses_out_of_range", test_refuses_out_of_range},
        {"boot_rom", test_boot_rom},
        {"times_are_in_clocks", test_times_are_in_clocks},
        {"rtc_restored_as_saved", test_rtc_restored_as_saved},
        {"flipped_and_truncated", test_flipped_and_truncated},
        {"cuts_in_oam_dma", test_cuts_in_oam_dma},
        {"cuts_in_halt", test_cuts_in_halt},
        {"cuts_in_stop", test_cuts_in_stop},
        {"models", test_models},
        {"the SGB's models", test_sgb_models},
        {"the CGB-E's state", test_cgb_state},
    };

    return gbt_run(cases, GBT_COUNT(cases));
}
