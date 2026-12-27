/*
 * state.c - save states: the whole emulated state of gb_core_t in a buffer
 * (docs/research/phase-11.md; include/gb/gb.h, "Save states").
 *
 * One walk per unit, in declaration order, serves every direction (D7):
 * measuring the size, saving, and the two passes of a load (M4). A field
 * is written byte by byte, low byte first, at its width, and an array of
 * bytes in index order (M3), so a state holds the same bytes on every
 * target whatever its byte order, data model or padding. The first pass of
 * a load reads every field without storing it and refuses the state on a
 * value no hardware path reaches where the core uses it as an index, a
 * count or a step (D21); only a state that passed is read again and
 * stored, so a refused load leaves the core untouched without a copy of
 * it (rule 6).
 *
 * Left out (M2): the lent ROM and framebuffer, the LCD's capture of
 * column 0 that goes with it (ppu.h, first_px), the callbacks, the layer
 * masks, the power-on seed, the boot ROM's bytes and whether one is
 * loaded, and what gb_load_rom() reads off the header. The rewind keeps its
 * byte copy of the core (D13); the round trip of D22 proves this walk restores
 * the same machine.
 */
#include "state.h"
#include "core.h"

#include <string.h>

/* The primitives state_cgb.c shares (state.h), by their short names. */
#define u8    gb_state_u8
#define bytes gb_state_bytes
#define need  gb_state_need

/* The header (D8): its magic, the format version, raised by one on any change
 * to what is written that its size does not tell, but the joypad filter's
 * (phase-6.md, D16), with the hashes of tests/roms/state.cmake, the model. */
#define STATE_MAGIC   "GBCS"
#define STATE_VERSION 1u

/* Writes the n low bytes of v, or reads n bytes; returns the value read,
 * or v when writing or counting. */
static uint64_t field(walker *w, uint64_t v, unsigned n)
{
    unsigned i;

    if (w->size - w->pos < n) {
        w->bad = 1u;
        return 0u;
    }
    if (w->out != NULL) {
        for (i = 0; i < n; i++)
            w->out[w->pos + i] = (uint8_t)(v >> (8u * i));
    } else if (w->in != NULL) {
        v = 0u;
        for (i = 0; i < n; i++)
            v |= (uint64_t)w->in[w->pos + i] << (8u * i);
    }
    w->pos += n;
    return v;
}

unsigned u8(walker *w, uint8_t *p)
{
    uint8_t v = (uint8_t)field(w, *p, 1u);

    if (!w->dry)
        *p = v;
    return v;
}

static unsigned u16(walker *w, uint16_t *p)
{
    uint16_t v = (uint16_t)field(w, *p, 2u);

    if (!w->dry)
        *p = v;
    return v;
}

static uint32_t u32(walker *w, uint32_t *p)
{
    uint32_t v = (uint32_t)field(w, *p, 4u);

    if (!w->dry)
        *p = v;
    return v;
}

static uint64_t u64(walker *w, uint64_t *p)
{
    uint64_t v = field(w, *p, 8u);

    if (!w->dry)
        *p = v;
    return v;
}

void bytes(walker *w, uint8_t *p, size_t n)
{
    if (w->size - w->pos < n) {
        w->bad = 1u;
        return;
    }
    if (w->out != NULL)
        memcpy(w->out + w->pos, p, n);
    else if (w->in != NULL && !w->dry)
        memcpy(p, w->in + w->pos, n);
    w->pos += n;
}

/* A value the core uses as an index, a count or a step must lie in the
 * range the hardware reaches (M5, D21). */
void need(walker *w, int ok)
{
    if (!ok)
        w->bad = 1u;
}

/* A time the core counts in ticks of 8 MiHz (bus.h) is in a state in
 * clocks, as it was before the core counted them (phase-15.md, D6): a
 * state is taken between two instructions, a whole number of clocks. A
 * time that does not fit in ticks is refused. */
static uint64_t clk(walker *w, uint64_t *ticks)
{
    uint64_t v = field(w, *ticks / GB_TICKS_PER_CLOCK, 8u);

    need(w, v <= UINT64_MAX / GB_TICKS_PER_CLOCK);
    if (!w->dry)
        *ticks = v * GB_TICKS_PER_CLOCK;
    return v;
}

/* --- Units, each in its header's declaration order (D7) ------------------ */

static void walk_cpu(walker *w, gb_cpu *c)
{
    u8(w, &c->a);
    u8(w, &c->f);
    u8(w, &c->b);
    u8(w, &c->c);
    u8(w, &c->d);
    u8(w, &c->e);
    u8(w, &c->h);
    u8(w, &c->l);
    u16(w, &c->sp);
    u16(w, &c->pc);
    u8(w, &c->ime);
    u8(w, &c->ime_toggle);
    u8(w, &c->halted);
    u8(w, &c->just_halted);
    u8(w, &c->halt_bug);
    u8(w, &c->stopped);
    u8(w, &c->waking);
    u8(w, &c->locked);
}

/* The core's own fields (core.h) but the boot ROM's bytes, the seed and
 * the lent members. A state is taken between two calls (D11), where every
 * step has handed the PPU and the DMA all it owed them (gb.c,
 * run_instruction; bus.c, run_stretch): the owed counts are 0 there, and
 * any other value would make the next step run up to 2^32 clocks. The
 * cartridge's clock never runs ahead of the core's (bus.c), and a gap
 * the other way of 2^64 - 1 clocks would run its clock for ever. A state
 * with the boot ROM mapped needs one loaded: its bytes are never in a
 * state (D20). */
static void walk_core(walker *w, gb_core_t *gb)
{
    uint64_t clocks = clk(w, &gb->ticks);

    need(w, clk(w, &gb->cart_tick) <= clocks);
    need(w, u32(w, &gb->ppu_owed) == 0u);
    need(w, u32(w, &gb->dma_owed) == 0u);
    need(w, u32(w, &gb->dma_due) == 0u);
    need(w, u32(w, &gb->dma_paid) == 0u);
    u32(w, &gb->stretch_clock);
    clk(w, &gb->ppu_tick);
    clk(w, &gb->dma_bus_tick);
    u8(w, &gb->stop_requested);
    u8(w, &gb->ext_bus);
    clk(w, &gb->ext_bus_tick);
    need(w, !u8(w, &gb->boot_rom_mapped) || gb->boot_rom_loaded);
    u8(w, &gb->ie);
    u8(w, &gb->iflag);
}

static void walk_timer(walker *w, gb_timer *t)
{
    u16(w, &t->counter);
    u8(w, &t->tima);
    u8(w, &t->tma);
    u8(w, &t->tac);
    u8(w, &t->input);
    need(w, u8(w, &t->reload) <= 2u); /* TIMA_RUNNING to TIMA_RELOADED */
    u8(w, &t->held);
}

static void walk_serial(walker *w, gb_serial *s)
{
    u8(w, &s->sb);
    u8(w, &s->sc);
    u8(w, &s->clock);
    u8(w, &s->count);
    u8(w, &s->sent);
}

/* The buttons held are emulated state in gb-c (D12). The delay is in
 * clocks, as clk()'s times are; the lines carry the filter. */
static void walk_joypad(walker *w, gb_joypad *j)
{
    uint8_t delay = (uint8_t)(j->delay / GB_TICKS_PER_CLOCK);
    uint8_t lines = gb_joypad_packed(j);

    u8(w, &j->buttons);
    u8(w, &j->changed);
    u8(w, &j->select);
    u8(w, &j->wired);
    need(w, u8(w, &delay) <= UINT8_MAX / GB_TICKS_PER_CLOCK);
    u8(w, &lines);
    if (!w->dry) {
        j->delay = (uint8_t)(delay * GB_TICKS_PER_CLOCK);
        j->lines = lines & 0x0Fu;
        j->filter = (uint8_t)(lines >> 4 ^ gb_joypad_full(j->lines));
    }
}

/* Ranges (ppu.c): the line 0-153 and dot 0-456; the mode and interrupt
 * mode 0-3; the scan's next entry 0-40 and its selection of at most 10
 * objects, each an OAM entry 0-39 (scan_oam); the object fetch's steps
 * PPU_OBJ_NONE to PPU_OBJ_ABORTED, 0-8, and the fetcher's FETCH_MAP_ADDR
 * to FETCH_PUSH, 0-6; the FIFOs' 8 pixels; the window's map column 0-31
 * and the fetch address inside VRAM (fetcher_step, vram_read); the FIFO
 * load's window flag, an index of layer_bg_mask; and the screen column
 * 0-160. The relations the PPU keeps between them, since the core
 * indexes with several at once (review of PR #159, B1): the steps from
 * PPU_OBJ_WAIT to PPU_OBJ_HIGH fetch the last selected object, so one is
 * selected (object_fetch, object_row_addr); pixels are drawn while
 * drawing is 1, on lines 0-143 only, one per x_pos 0-159, each moving
 * lcd_x on by one and the window's desync moving it back
 * (pop_pixel, window_check, mode3_end), so lcd_x is at most x_pos, and 0
 * while x_pos counts -16..-1; a batch is a mode 3 that started drawing
 * and runs to its end dot, 167 dots and SCX % 8 after its start
 * (batch_start), and draws its line whole (batch_finish). */
static void walk_ppu(walker *w, gb_ppu *p, int sgb)
{
    unsigned line, dot, count, step, drawing, x_pos, lcd_x, i;
    unsigned batched, start, end, win;

    u8(w, &p->lcdc);
    u8(w, &p->stat);
    u8(w, &p->scy);
    u8(w, &p->scx);
    u8(w, &p->ly);
    u8(w, &p->lyc);
    u8(w, &p->bgp);
    u8(w, &p->obp0);
    u8(w, &p->obp1);
    u8(w, &p->wy);
    u8(w, &p->wx);
    need(w, (line = u8(w, &p->line)) <= 153u);
    need(w, (w->dot = dot = u16(w, &p->dot)) <= 456u);
    need(w, (w->mode = u8(w, &p->mode)) <= 3u);
    u8(w, &p->first_line);
    u8(w, &p->ly_cmp);
    u8(w, &p->ly_cmp_valid);
    u8(w, &p->lyc_flag);
    u8(w, &p->lyc_line);
    need(w, u8(w, &p->irq_mode) <= 3u);
    u8(w, &p->stat_line);
    need(w, u8(w, &p->scan_index) <= 40u);
    need(w, (count = u8(w, &p->object_count)) <= 10u);
    for (i = 0; i < 10u; i++)
        need(w, u8(w, &p->object_index[i]) < 40u);
    bytes(w, p->object_y, sizeof p->object_y);
    bytes(w, p->object_x, sizeof p->object_x);
    u8(w, &p->oam_even);
    u8(w, &p->oam_odd);
    need(w, (step = u8(w, &p->obj_step)) <= 8u);
    need(w, step < 2u || step > 7u || count > 0u);
    u8(w, &p->obj_run_fetched);
    u8(w, &p->obj_lo);
    u8(w, &p->obj_fifo_lo);
    u8(w, &p->obj_fifo_hi);
    u8(w, &p->obj_fifo_pal);
    u8(w, &p->obj_fifo_behind);
    need(w, u8(w, &p->obj_fifo_count) <= 8u);
    u8(w, &p->wy_triggered);
    u8(w, &p->wy_check_in);
    u8(w, &p->window_y);
    win = u8(w, &p->wx_triggered);
    need(w, u8(w, &p->window_tile_x) <= 0x1Fu);
    u8(w, &p->window_fetching);
    u8(w, &p->insert_pixel);
    u8(w, &p->no_insertion_glitch);
    u8(w, &p->wx_just_changed);
    w->drawing = drawing = u8(w, &p->drawing);
    need(w, drawing <= 2u && (drawing != 1u || line < 144u));
    need(w, win <= (drawing == 1u ? 1u : PPU_WX_REQUESTED)); /* ppu.h */
    x_pos = u8(w, &p->x_pos);
    need(w, (lcd_x = u8(w, &p->lcd_x)) <= GB_SCREEN_WIDTH);
    need(w, drawing != 1u || lcd_x <= (x_pos <= GB_SCREEN_WIDTH ? x_pos : 0u));
    u8(w, &p->fifo_lo);
    u8(w, &p->fifo_hi);
    need(w, u8(w, &p->fifo_count) <= 8u);
    need(w, u8(w, &p->fifo_window) <= 1u);
    need(w, u8(w, &p->fetch_step) <= 6u);
    u8(w, &p->fetch_tile);
    u8(w, &p->fetch_lo);
    u8(w, &p->fetch_hi);
    need(w, u16(w, &p->fetch_addr) < 0x2000u);
    batched = u8(w, &p->batched);
    start = u16(w, &p->batch_start);
    end = u16(w, &p->batch_end);
    need(w, !batched
                || (drawing == 1u && start <= dot && dot <= end
                    && end - start <= 167u + 7u));
    u8(w, &p->frame_ended);
    u32(w, &p->clocks_since_vblank);
    u8(w, &p->frame_hidden);
    /* The SGB's own: no other model's state holds it, so theirs keep
     * their bytes (phase-13.md, D30). */
    if (sgb)
        u8(w, &p->lcd_line);
    if (!w->dry)
        p->first_px = 0u; /* the panel's, not saved (ppu.h) */
}

/* The next OAM byte copied, $00-$9F, $A0 at the end, $A1 idle, $FF the
 * warm-up (dma.h), and the clocks toward the next step, 0-3. */
static void walk_dma(walker *w, gb_dma *d)
{
    unsigned dest;

    u8(w, &d->reg);
    dest = u8(w, &d->dest);
    need(w, dest <= 0xA1u || dest == 0xFFu);
    u16(w, &d->src);
    need(w, u8(w, &d->phase) <= 3u);
    u8(w, &d->restarting);
}

static void walk_envelope(walker *w, gb_apu_envelope *e)
{
    u8(w, &e->volume);
    u8(w, &e->countdown);
    u8(w, &e->clock);
    u8(w, &e->locked);
    u8(w, &e->lock_next);
}

/* The duty position 0-7 indexes the duty table (apu.c, duty_step). */
static void walk_square(walker *w, gb_apu_square *s)
{
    u16(w, &s->period);
    u16(w, &s->countdown);
    need(w, u8(w, &s->index) <= 7u);
    walk_envelope(w, &s->env);
    u8(w, &s->just_reloaded);
    u8(w, &s->suppressed);
    u8(w, &s->clock_active);
    u8(w, &s->duty_output);
}

/* The sample 0-31 and the late read's address nibble index wave RAM;
 * the shift is NR32's 4, 0, 1 or 2 (apu.c). */
static void walk_wave(walker *w, gb_apu_wave *v)
{
    unsigned shift;

    u16(w, &v->period);
    u16(w, &v->countdown);
    need(w, u8(w, &v->index) <= 0x1Fu);
    u8(w, &v->buffer);
    shift = u8(w, &v->shift);
    need(w, shift <= 2u || shift == 4u);
    u8(w, &v->just_read);
    u8(w, &v->pulsed);
    u8(w, &v->bugged_read);
    need(w, u8(w, &v->bus) <= 0x0Fu);
}

static void walk_noise(walker *w, gb_apu_noise *n)
{
    walk_envelope(w, &n->env);
    u16(w, &n->lfsr);
    u16(w, &n->counter);
    u8(w, &n->countdown);
    u8(w, &n->alignment);
    u8(w, &n->narrow);
    u8(w, &n->sample);
    u8(w, &n->did_step);
    u8(w, &n->just_reloaded);
    u8(w, &n->delayed_start);
    u8(w, &n->counting);
    u8(w, &n->background);
    u8(w, &n->started_no_dac);
    u8(w, &n->feedback);
}

/* The mixer values as last reported are state (apu.c, report): the core
 * reports a value only when it differs from them, and the frontend reads
 * them after a load (gb_mixer_value(); D19). */
static void walk_apu(walker *w, gb_apu *a)
{
    unsigned i;

    bytes(w, a->regs, sizeof a->regs);
    u8(w, &a->enabled);
    bytes(w, a->active, sizeof a->active);
    u8(w, &a->div_divider);
    u8(w, &a->skip_div_event);
    for (i = 0; i < 4u; i++)
        u16(w, &a->length[i]);
    bytes(w, a->length_enabled, sizeof a->length_enabled);
    u16(w, &a->cycles);
    u64(w, &a->clock);
    need(w, u8(w, &a->lf_div) <= 1u);
    walk_square(w, &a->square[0]);
    walk_square(w, &a->square[1]);
    walk_wave(w, &a->wave);
    walk_noise(w, &a->noise);
    u8(w, &a->sweep_countdown);
    u8(w, &a->sweep_calc);
    u8(w, &a->sweep_reload);
    u8(w, &a->sweep_unshifted);
    u8(w, &a->sweep_instant);
    u8(w, &a->restart_hold);
    u16(w, &a->sweep_addend);
    u16(w, &a->sweep_shadow);
    u16(w, &a->completed_addend);
    bytes(w, a->samples, sizeof a->samples);
    bytes(w, a->reported, sizeof a->reported);
}

/* --- The cartridge: the one mapper's registers, then its RAM (M1) -------- */

static void walk_mbc3(walker *w, gb_mbc3 *m)
{
    u8(w, &m->ramg);
    u8(w, &m->romb);
    need(w, u8(w, &m->ramb) <= 7u); /* the clock's selectors index live */
    u8(w, &m->rtc_mapped);
    bytes(w, m->live, sizeof m->live);
    bytes(w, m->latched, sizeof m->latched);
    u32(w, &m->sub_second);
}

static void walk_mmm01(walker *w, gb_mmm01 *m)
{
    u8(w, &m->ramg);
    u8(w, &m->rom_bank_low);
    u8(w, &m->rom_bank_mid);
    u8(w, &m->rom_bank_high);
    u8(w, &m->rom_bank_mask);
    u8(w, &m->ram_bank_low);
    u8(w, &m->ram_bank_high);
    u8(w, &m->ram_bank_mask);
    u8(w, &m->mode);
    u8(w, &m->mode_locked);
    u8(w, &m->multiplex);
    u8(w, &m->locked);
}

static void walk_huc3(walker *w, gb_huc3 *h)
{
    u8(w, &h->mode);
    u8(w, &h->romb);
    u8(w, &h->ramb);
    u8(w, &h->command);
    u8(w, &h->argument);
    u8(w, &h->result);
    u8(w, &h->address);
    u8(w, &h->second);
    u16(w, &h->minutes);
    u16(w, &h->days);
    u32(w, &h->sub_second);
    bytes(w, h->memory, sizeof h->memory);
}

/* A union member other than the board's mapper is not written: its bytes
 * mean nothing (M1). The RAM goes at its header's size (D10), which the
 * envelope's ROM digest makes the same as the saved one (D18). */
static void walk_cart(walker *w, gb_cart *c)
{
    switch (c->mapper) {
    case GB_MAPPER_MBC1:
        u8(w, &c->regs.mbc1.ramg);
        u8(w, &c->regs.mbc1.bank1);
        u8(w, &c->regs.mbc1.bank2);
        u8(w, &c->regs.mbc1.mode);
        break;
    case GB_MAPPER_MBC2:
        u8(w, &c->regs.mbc2.ramg);
        u8(w, &c->regs.mbc2.romb);
        break;
    case GB_MAPPER_MBC3:
        walk_mbc3(w, &c->regs.mbc3);
        break;
    case GB_MAPPER_MBC5:
        u8(w, &c->regs.mbc5.ramg);
        u16(w, &c->regs.mbc5.romb);
        u8(w, &c->regs.mbc5.ramb);
        u8(w, &c->regs.mbc5.motor);
        break;
    case GB_MAPPER_MMM01:
        walk_mmm01(w, &c->regs.mmm01);
        break;
    case GB_MAPPER_M161:
        u8(w, &c->regs.m161.bank);
        u8(w, &c->regs.m161.locked);
        break;
    case GB_MAPPER_HUC1:
        u8(w, &c->regs.huc1.romb);
        u8(w, &c->regs.huc1.ramb);
        u8(w, &c->regs.huc1.ir);
        break;
    case GB_MAPPER_HUC3:
        walk_huc3(w, &c->regs.huc3);
        break;
    default: /* no mapper, or ROM+RAM: no registers */
        break;
    }
    bytes(w, c->ram, c->ram_size);
}

/* The header, then every unit in core.h's order, then the memories. The
 * model written is the core's own, and a state of another model is
 * refused (docs/research/phase-12.md, D14). */
static void walk(walker *w, gb_core_t *gb)
{
    unsigned i;

    for (i = 0; i < 4u; i++)
        need(w,
             field(w, (uint8_t)STATE_MAGIC[i], 1u) == (uint8_t)STATE_MAGIC[i]);
    need(w, field(w, STATE_VERSION, 4u) == STATE_VERSION);
    need(w, field(w, gb->model, 1u) == gb->model);
    if (w->bad)
        return; /* another format: nothing after the header is read */
    walk_cpu(w, &gb->cpu);
    walk_core(w, gb);
    walk_cart(w, &gb->cart);
    walk_timer(w, &gb->timer);
    walk_serial(w, &gb->serial);
    walk_joypad(w, &gb->joypad);
    walk_ppu(w, &gb->ppu,
             gb->model == GB_MODEL_SGB_NTSC || gb->model == GB_MODEL_SGB_PAL
                 || gb->model == GB_MODEL_SGB2);
    walk_dma(w, &gb->dma);
    walk_apu(w, &gb->apu);
    bytes(w, gb->vram, 0x2000u); /* bank 0, and WRAM's banks 0 and 1 */
    bytes(w, gb->wram, 0x2000u);
    bytes(w, gb->oam, sizeof gb->oam);
    bytes(w, gb->hram, sizeof gb->hram);
    gb_state_walk_cgb(w, gb);
}

/* --- Public API (include/gb/gb.h, "Save states"; D17) -------------------- */

/* The walks read the core and store nothing when dry; the cast only lets
 * one walk serve both directions. */
size_t gb_state_size(const gb_core_t *gb)
{
    walker w = {NULL, NULL, 0u, SIZE_MAX, 1u, 0u, 0u, 0u, 0u};

    if (gb == NULL)
        return 0u;
    walk(&w, (gb_core_t *)gb);
    return w.pos;
}

gb_status gb_save_state(const gb_core_t *gb, uint8_t *buffer, size_t size)
{
    walker w = {NULL, NULL, 0u, 0u, 1u, 0u, 0u, 0u, 0u};

    if (gb == NULL || buffer == NULL || size < gb_state_size(gb))
        return GB_ERR_INVALID_ARGUMENT;
    w.out = buffer;
    w.size = size;
    walk(&w, (gb_core_t *)gb);
    return GB_OK;
}

/* Two passes over one walk (M4): the first refuses, the second stores. */
gb_status gb_load_state(gb_core_t *gb, const uint8_t *buffer, size_t size)
{
    walker w = {NULL, NULL, 0u, 0u, 1u, 0u, 0u, 0u, 0u};

    if (gb == NULL || buffer == NULL)
        return GB_ERR_INVALID_ARGUMENT;
    if (size != gb_state_size(gb))
        return GB_ERR_BAD_STATE;
    w.in = buffer;
    w.size = size;
    walk(&w, gb);
    if (w.bad)
        return GB_ERR_BAD_STATE;
    w.pos = 0u;
    w.dry = 0u;
    walk(&w, gb);
    return GB_OK;
}
