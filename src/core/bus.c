/*
 * bus.c - the DMG memory map and the CPU's owner side of src/core/cpu.h
 * (docs/research/phase-3.md, M1-M3, M7, D4, D5).
 *
 * Timing (D4): an access acts at the start of its M-cycle, and the system
 * is then advanced by that M-cycle's 4 clocks before the next access. That
 * is SameBoy's lazy model: cycle_read() and cycle_write() first apply the
 * cycles the previous M-cycle left pending, then access, then leave 4
 * pending (sm83_cpu.c:85-94 and 113-125), and GB_cpu_run() flushes what is
 * left at the end of every step (flush_pending_cycles, sm83_cpu.c:1718).
 * Applying each M-cycle's clocks right after its access is the same
 * sequence of events, with nothing left pending between steps.
 *
 * Phase 4 (docs/research/phase-4.md, M8, D8): some accesses land later
 * inside their M-cycle, so the PPU is first advanced by that offset, the
 * access is applied, and the rest of the M-cycle follows. The timer still
 * steps once per M-cycle, at its end, where SameBoy's div state machine
 * steps (timers_run, timing.c:297-322).
 *
 * Rung 4 (M9): a DMG LCDC write lands before its M-cycle starts, so the
 * PPU's side of SameBoy's lazy model comes back: the bus hands the PPU an
 * M-cycle's clocks only when the next access starts (gb_bus_sync), and an
 * access that lands early holds some of them back. Every other access
 * syncs first and sees what it saw before; the CPU's IF reads sync too,
 * and gb.c syncs after every instruction, as SameBoy does.
 */
#include "core.h"

/* The CPU is the core's first member (core.h). */
static gb_core_t *core_of(gb_cpu *cpu)
{
    return (gb_core_t *)(void *)cpu;
}

/* --- Memory map (Pan Docs, "Memory Map"; GBCTR, memory map appendix) ----- */

/* $FF00-$FF7F. Only the registers phases 3, 4, 6 and 8 build are mapped;
 * every other address is driven by nothing and reads $FF, because the
 * internal bus is precharged at the start of each M-cycle (GBCTR,
 * "Undriven bus values"; D5). $FF10-$FF3F are the APU's (SameBoy
 * memory.c:741-742, 1780-1782). */
static int is_apu(uint8_t reg)
{
    return reg >= 0x10u && reg <= 0x3Fu;
}

static uint8_t read_io(const gb_core_t *gb, uint8_t reg)
{
    if (is_apu(reg))
        return gb_apu_read(gb, reg);
    switch (reg) {
    case 0x00: /* JOYP */
        return gb_joypad_read(gb);
    case 0x01: /* SB */
    case 0x02: /* SC */
        return gb_serial_read(gb, reg);
    case 0x04: /* DIV */
    case 0x05: /* TIMA */
    case 0x06: /* TMA */
    case 0x07: /* TAC */
        return gb_timer_read(gb, reg);
    case 0x0F: /* IF: bits 7-5 read 1 (Pan Docs, "Interrupts") */
        return (uint8_t)(gb->iflag | 0xE0u);
    case 0x40:
    case 0x41:
    case 0x42:
    case 0x43:
    case 0x44:
    case 0x45:
    case 0x47:
    case 0x48:
    case 0x49:
    case 0x4A:
    case 0x4B:
        return gb_ppu_read(gb, reg);
    case 0x46: /* DMA */
        return gb_dma_read(gb);
    case 0x50: /* BANK: bit 0 set once the boot ROM is unmapped, bits 7-1
                * read 1 (GBCTR, "Boot ROM registers"; SameBoy
                * read_high_memory, memory.c:719-720) */
        return (uint8_t)(0xFEu | !gb->boot_rom_mapped);
    default:
        return 0xFFu;
    }
}

static void write_io(gb_core_t *gb, uint8_t reg, uint8_t value)
{
    if (is_apu(reg)) {
        gb_apu_write(gb, reg, value);
        return;
    }
    switch (reg) {
    case 0x00:
        gb_joypad_write(gb, value);
        break;
    case 0x01:
    case 0x02:
        gb_serial_write(gb, reg, value);
        break;
    case 0x04:
    case 0x05:
    case 0x06:
    case 0x07:
        gb_timer_write(gb, reg, value);
        break;
    case 0x0F:
        gb->iflag = (uint8_t)(value & 0x1Fu);
        break;
    case 0x40:
    case 0x41:
    case 0x42:
    case 0x43:
    case 0x44:
    case 0x45:
    case 0x47:
    case 0x48:
    case 0x49:
    case 0x4A:
    case 0x4B:
        gb_ppu_write(gb, reg, value);
        break;
    case 0x46: /* DMA: a new transfer starts (dma.c) */
        gb_dma_write(gb, value);
        break;
    case 0x50: /* BANK: bit 0 only goes from 0 to 1, which unmaps the boot
                * ROM until the next power cycle (GBCTR, "Boot ROM
                * registers"; SameBoy memory.c:1629-1630; M11) */
        if (value & 1u)
            gb->boot_rom_mapped = 0u;
        break;
    default:
        break; /* nothing listens (D5) */
    }
}

/* $FE00-$FEFF (M7). On DMG a read is blocked by either OAM lock and reads
 * $FF (SameBoy read_high_memory, memory.c:548-560); $FEA0-$FEFF, past the
 * 160 bytes of OAM, reads $00 when not blocked (Pan Docs, "FEA0-FEFF
 * range"; SameBoy GB_read_oam, memory.c:502, DMG-B). An OAM DMA reads
 * $FF over the whole range too (dma.c). The OAM corruption a read
 * triggers is cpu_read()'s; a write's is cpu_write()'s. */
static uint8_t read_oam(const gb_core_t *gb, uint16_t addr)
{
    if ((gb_ppu_locks(gb) & (GB_LOCK_OAM_READ | GB_LOCK_OAM_WRITE))
        || gb_dma_blocks_oam_read(gb))
        return 0xFFu;
    return addr < 0xFEA0u ? gb->oam[addr - 0xFE00u] : 0x00u;
}

/* --- The external data bus (phase-8.md, step 8) ---------------------------
 *
 * ROM, cartridge RAM, WRAM and, on a DMG, OAM share the external bus;
 * VRAM has its own, and I/O and HRAM are inside the SoC (SameBoy
 * bus_for_addr(), memory.c:15-27, and addr < $FF00). A read nothing
 * answers (disabled or absent cartridge RAM, gb_cart_drives()) returns
 * the last value an access drove on it and leaves it be; the value
 * decays to $FF 12 of SameBoy's 8 MiHz ticks after it was driven
 * (GB_read_memory(), memory.c:805-818; GB_write_memory(), :1828-1832;
 * GB_advance_cycles(), timing.c:543-551; GBCTR, "Undriven bus values").
 * The CPU's accesses drive it, and so do the OAM DMA's reads, which go
 * through GB_read_memory() too (GB_dma_run(), memory.c:1899-1906; dma.c).
 * SameBoy calls its model naive; it is the maintainer's choice (phase-7.md,
 * D24, reopened by Blargg oam_bug/7-timing_effect). */
#define EXT_BUS_HOLD 6u /* clocks: 12 ticks of 8 MiHz */

static int on_ext_bus(uint16_t addr)
{
    return addr < 0xFF00u && (addr < 0x8000u || addr >= 0xA000u);
}

/* Whether something answers a read at addr: the boot ROM, the cartridge
 * where it drives the bus, or anything else. */
int gb_bus_answers(const gb_core_t *gb, uint16_t addr)
{
    if (addr < GB_DMG_BOOT_ROM_SIZE && gb->boot_rom_mapped)
        return 1;
    if (addr < 0x8000u || (addr >= 0xA000u && addr < 0xC000u))
        return gb_cart_drives(&gb->cart, addr);
    return 1;
}

/* The bus at clock: a value driven at or after it is still there. */
uint8_t gb_ext_bus_at(const gb_core_t *gb, uint64_t clock)
{
    return clock < gb->ext_bus_clock || clock - gb->ext_bus_clock < EXT_BUS_HOLD
               ? gb->ext_bus
               : 0xFFu;
}

void gb_ext_bus_drive(gb_core_t *gb, uint16_t addr, uint8_t value,
                      uint64_t clock)
{
    if (on_ext_bus(addr)) {
        gb->ext_bus = value;
        gb->ext_bus_clock = clock;
    }
}

uint8_t gb_bus_read(const gb_core_t *gb, uint16_t addr)
{
    if (!gb_bus_answers(gb, addr))
        return gb_ext_bus_at(gb, gb->clocks);
    /* The boot ROM answers $0000-$00FF while mapped (M11; SameBoy
     * read_rom, memory.c:273). */
    if (addr < GB_DMG_BOOT_ROM_SIZE && gb->boot_rom_mapped)
        return gb->boot_rom[addr];
    if (addr < 0x8000u)
        return gb_cart_read(&gb->cart, addr);
    if (addr < 0xA000u) /* VRAM: a locked read is $FF (M7) */
        return (gb_ppu_locks(gb) & GB_LOCK_VRAM_READ)
                   ? 0xFFu
                   : gb->vram[addr - 0x8000u];
    if (addr < 0xC000u)
        return gb_cart_read(&gb->cart, addr);
    if (addr < 0xFE00u) /* WRAM, and its echo at $E000-$FDFF */
        return gb->wram[addr & 0x1FFFu];
    if (addr < 0xFF00u) /* OAM and $FEA0-$FEFF */
        return read_oam(gb, addr);
    if (addr < 0xFF80u)
        return read_io(gb, (uint8_t)(addr & 0x7Fu));
    if (addr < 0xFFFFu)
        return gb->hram[addr - 0xFF80u];
    return gb->ie;
}

/* A write to the cartridge, after its own clock has run up to now. Only
 * a write can see that clock: one to a clock register, its halt bit or
 * the latch; a read shows the latched copy, which only the latch fills.
 * So the clock runs in one block per write, however long the program
 * left the cartridge alone, as SameBoy's runs every clock (rtc_run(),
 * timing.c:560), STOP and HALT included (phase-7.md, M3, D11). */
static void write_cart(gb_core_t *gb, uint16_t addr, uint8_t value)
{
    gb_cart_advance(&gb->cart, gb->clocks - gb->cart_clock);
    gb->cart_clock = gb->clocks;
    gb_cart_write(&gb->cart, addr, value);
}

/* A write to the cartridge's registers, which may change its motor line
 * (MBC5's RAMB bit 3): the frontend hears of each change, with the clock
 * of the write (gb.h, rumble; docs/research/phase-7.md, D16). */
static void write_cart_register(gb_core_t *gb, uint16_t addr, uint8_t value)
{
    uint8_t motor = gb_cart_motor(&gb->cart);

    write_cart(gb, addr, value);
    if (gb_cart_motor(&gb->cart) != motor && gb->callbacks.rumble != NULL)
        gb->callbacks.rumble(gb->callbacks.user, !motor, gb->clocks);
}

void gb_bus_write(gb_core_t *gb, uint16_t addr, uint8_t value)
{
    /* ROM ($0000-$7FFF) and external RAM ($A000-$BFFF) are two separate
     * ranges of the map that both reach the cartridge (Pan Docs, "Memory
     * Map"), with VRAM between them. */
    if (addr < 0x8000u)
        write_cart_register(gb, addr, value);
    else if (addr < 0xA000u) {
        if (!(gb_ppu_locks(gb) & GB_LOCK_VRAM_WRITE))
            gb->vram[addr - 0x8000u] = value;
    } else if (addr < 0xC000u)
        write_cart(gb, addr, value);
    else if (addr < 0xFE00u)
        gb->wram[addr & 0x1FFFu] = value;
    else if (addr < 0xFEA0u) {
        /* Nothing written while the PPU locks OAM or an OAM DMA is
         * active (SameBoy GB_write_memory, memory.c:1374-1383). */
        if (!(gb_ppu_locks(gb) & GB_LOCK_OAM_WRITE) && !gb_dma_active(gb))
            gb->oam[addr - 0xFE00u] = value;
    } else if (addr < 0xFF00u)
        ; /* $FEA0-$FEFF: nothing to write on DMG (read_oam) */
    else if (addr < 0xFF80u)
        write_io(gb, (uint8_t)(addr & 0x7Fu), value);
    else if (addr < 0xFFFFu)
        gb->hram[addr - 0xFF80u] = value;
    else
        gb->ie = value;
}

/* --- Time ----------------------------------------------------------------- */

/* One stretch of owed time: the PPU runs it, then the DMA runs over the
 * same clocks those the CPU was running in (dma_owed counts them from the
 * stretch's start), as SameBoy's GB_advance_cycles runs GB_display_run and
 * then GB_dma_run (timing.c:555-558). In mode 3 the PPU catches the DMA up
 * before each read, as SameBoy's dma_sync does (ppu.c, gb_ppu_dma_sync);
 * dma_due and dma_paid tell it how far it may go. The joypad comes first,
 * as SameBoy's GB_joypad_run (timing.c:553): buttons the frontend set land
 * at the first clock run after the call (phase-6.md, M4, D2), and a JOYP
 * selection switch ends within the stretch it runs out in (M3). */
static void run_stretch(gb_core_t *gb, unsigned clocks)
{
    unsigned dma = clocks < gb->dma_owed ? clocks : gb->dma_owed;

    gb_joypad_advance(gb, clocks);
    gb->dma_owed -= dma;
    gb->ppu_owed -= clocks;
    gb->dma_due = dma;
    gb->dma_paid = 0u;
    gb->ppu_clock += clocks;
    gb_ppu_advance(gb, clocks);
    gb_dma_advance(gb, gb->dma_due - gb->dma_paid);
    gb->dma_due = 0u;
    gb->dma_paid = 0u;
}

/* Runs the owed clocks but the last `early`. SameBoy advances its PPU and
 * DMA M-cycle by M-cycle, as each access starts; gb-c owes the PPU the
 * clocks since the last access, M-cycles with no access included. Without
 * a transfer the PPU runs them in one go; with one, M-cycle by M-cycle, so
 * the PPU sees the DMA after each, as SameBoy's does. The owed clocks end
 * on an M-cycle boundary (m_cycle_rest), so the next boundary is
 * ppu_owed % 4 clocks away. */
static void run_owed(gb_core_t *gb, unsigned early)
{
    unsigned left;

    if (early > gb->ppu_owed)
        early = gb->ppu_owed;
    left = gb->ppu_owed - early;
    /* SameBoy's data bus decay runs at the start of GB_advance_cycles,
     * before GB_dma_run (timing.c:543-558): a DMA read in it sees and
     * drives the bus as it is at the end of the time run. */
    gb->dma_bus_clock = gb->ppu_clock + left;
    while (left > 0u) {
        unsigned n = left;

        if (gb_dma_active(gb)) {
            n = gb->ppu_owed & 3u;
            if (n == 0u || n > left)
                n = left < 4u ? left : 4u;
        }
        run_stretch(gb, n);
        left -= n;
    }
}

void gb_bus_sync(gb_core_t *gb)
{
    run_owed(gb, 0u);
}

/* Whether the OAM DMA runs the clocks of this M-cycle (m_cycle_rest). */
static int dma_runs(const gb_core_t *gb)
{
    return !gb->cpu.halted && !gb->cpu.stopped && !gb->cpu.waking
           && !gb->cpu.locked;
}

/* Clocks run at once, in the M-cycle under way, after a sync: the DMA
 * runs them too unless the CPU is halted (m_cycle_rest). */
static void run_now(gb_core_t *gb, unsigned clocks)
{
    gb->ppu_owed += clocks;
    if (dma_runs(gb))
        gb->dma_owed += clocks;
    run_owed(gb, 0u);
}

/* The rest of the system after one M-cycle (D4), of which the PPU and the
 * DMA have already run `done` clocks (run_now): the rest is owed to them.
 *
 * The OAM DMA does not run while the CPU is halted (SameBoy GB_dma_run
 * returns when halted or stopped, memory.c:1882, and GB_advance_cycles
 * does not call it while stopped, timing.c:556-558; maintainer's
 * decision, 2026-12-04, aligning with SameBoy). Only an M-cycle that
 * starts with the CPU running counts: SameBoy's HALT flushes its fetch
 * before halting (halt, sm83_cpu.c:1034-1036) and advances each halted
 * M-cycle at once (GB_cpu_run, :1625-1634), so the fetch of HALT counts
 * and the M-cycles spent halted do not. A locked CPU, which SameBoy halts
 * with IE cleared (ill, :346-351), is treated the same. The M-cycle that
 * wakes the CPU is given back by gb_cpu_woken(). A halted M-cycle syncs
 * (gb_cpu_cycle_halted), so the clocks the DMA is owed are always the
 * first of those the PPU is owed. Nor does it run in the 8 clocks after
 * STOP mode ends (waking; phase-6.md, D15), where SameBoy runs it
 * (GB_cpu_run, sm83_cpu.c:1614-1617) and docboy's hardware-verified
 * dma_stop_during_transfer_timing_round1/2 do not. */
static void m_cycle_rest(gb_core_t *gb, unsigned done)
{
    gb->clocks += 4u;
    gb_timer_m_cycle(gb);
    gb->ppu_owed += 4u - done;
    if (dma_runs(gb))
        gb->dma_owed += 4u - done;
}

static void m_cycle(gb_core_t *gb)
{
    m_cycle_rest(gb, 0u);
}

/* A CPU write to $FF00-$FF7F lands where SameBoy's dmg_conflict_map puts
 * it (sm83_cpu.c:56-68, 113-178; phase-4.md, D8). Those rung 3 needs:
 *   - IF one clock into the M-cycle (GB_CONFLICT_WRITE_CPU): a request
 *     the PPU raises in that first clock is overwritten by the CPU's
 *     value (Mooneye di_timing-GS, intr_1_2_timing-GS);
 *   - STAT, on DMG, as $FF for one clock and then the value
 *     (GB_CONFLICT_STAT_DMG; Pan Docs, "Spurious STAT interrupts"): every
 *     select bit is set for that clock, so the line rises if any condition
 *     holds. SameBoy's special case at display_state 7, which it calls "a
 *     hack" (sm83_cpu.c:153-159), was not copied by D8; F-1 Race needs
 *     it, and it is hack H2 (docs/HACKS.md; phase-7.md).
 * Rung 4 adds LCDC, on DMG one clock BEFORE the M-cycle starts
 * (GB_CONFLICT_DMG_LCDC, sm83_cpu.c:218-243: it applies the pending clocks
 * but 2, writes the old value with the new BG enable bit, applies one
 * more clock and writes the new value; "these interact directly with the
 * LCD, so they appear to be affected by it"): turning the LCD on or off is
 * seen one dot earlier than any other write (Mooneye lcdon_timing-GS), and
 * setting the BG enable bit one dot earlier still, by the pixel leaving
 * the FIFO on that dot (rung 5). The earlier write is the old value OR
 * the new bit 0 (sm83_cpu.c:237), so clearing the bit lands with the rest
 * of LCDC, 1 clock early. Of SameBoy's object fetch cases ("Hacks
 * ahead"), clearing LCDC.1 lands with the earlier write during an object
 * fetch or at pixel 0, a last-resort hack (docs/HACKS.md, H1). Rung 5
 * adds the scroll registers, which the fetcher reads: SCX 2 clocks before
 * the M-cycle (GB_CONFLICT_SCX_DMG_AND_CGB_DOUBLE, sm83_cpu.c:302-306) and
 * SCY 1 clock before (GB_CONFLICT_READ_NEW, sm83_cpu.c:137-141). WX lands as
 * the M-cycle starts, but for its first clock the window does not start on WX
 * being 6 more than the pixel about to leave (GB_CONFLICT_WX_DMG,
 * wx_just_changed, sm83_cpu.c:263-269).
 * An early write runs the PPU through the owed clocks but those it lands
 * before, and those clocks stay owed; nothing is owed only when a test
 * drives the bus with no M-cycle before, and the write then lands as the
 * M-cycle starts.
 * Rung 5's last part adds the palettes, which the pixel leaving the FIFO
 * reads: on DMG, BGP, OBP0 and OBP1 land 2 clocks before the M-cycle, and
 * for that first clock the PPU sees the old value OR the new one
 * (GB_CONFLICT_PALETTE_DMG, sm83_cpu.c:195-203; docboy last_bgp, citing
 * Mealybug m3_bgp_change; daid ppu_scanline_bgp). The OR is the same step
 * as LCDC's earlier write, whose OR covers the BG enable bit only.
 * These landing points are DMG's: a CGB lands its palettes 1 or 2 clocks
 * early with no OR (GB_CONFLICT_PALETTE_CGB, sm83_cpu.c:205-216) and LCDC
 * and SCX otherwise, so phase 18 splits this table by model.
 * Every other write lands as the M-cycle starts (GB_CONFLICT_READ_OLD),
 * LYC included. */

/* The clocks before its M-cycle at which a write to addr lands. */
static unsigned lands_early(uint16_t addr)
{
    switch (addr) {
    case 0xFF40u:
        return 2u; /* LCDC: setting bit 0; the rest 1 */
    case 0xFF42u:
        return 1u; /* SCY */
    case 0xFF43u:  /* SCX */
    case 0xFF47u:  /* BGP */
    case 0xFF48u:  /* OBP0 */
    case 0xFF49u:
        return 2u; /* OBP1 */
    default:
        return 0u;
    }
}

/* Runs the PPU (and the DMA) up to `early` clocks before the end of what
 * it is owed. */
static void sync_but(gb_core_t *gb, unsigned early)
{
    run_owed(gb, early);
}

/* --- The DMG OAM corruption bug (phase-5.md, M1-M4, M6, D1, D3) ----------
 *
 * While the PPU scans OAM in mode 2, an address in $FE00-$FEFF on the bus
 * shorts the row the scan is reading with the row before (Pan Docs, "OAM
 * Corruption Bug"). Two triggers reach it: a CPU access to that range,
 * and an IDU cycle, whose 16-bit value the IDU drives on the address bus
 * (GBCTR; cpu.h). The PPU owns the row (gb_ppu_oam_row(), D2); which
 * instruction caused the access does not matter (docs/ROADMAP.md: "never
 * from a list of opcodes"). Each trigger asks for the row with the PPU
 * caught up to the start of its M-cycle, as SameBoy's cycle_write and
 * cycle_oam_bug apply their pending clocks first (sm83_cpu.c:113-135,
 * 326-333; D3). DMG only: gb_core_t holds a DMG-B (D1).
 *
 * The write pattern, which the IDU cycle shares (Pan Docs; SameBoy
 * GB_trigger_oam_bug, memory.c:93-108; docboy oam_bug_write): the row's
 * first word becomes ((a ^ c) & (b ^ c)) ^ c, the bitwise majority of
 * itself (a) and the first (b) and third (c) words of the row before, and
 * its other three words are copied from the row before. The words are
 * read byte by byte: each bit only meets the same bit of the other words.
 * Row $00 is not affected (Pan Docs: "objects 0 and 1"), and row $A0,
 * which SameBoy reports after the scan's last entry, is past OAM: there
 * SameBoy writes beyond its OAM array, into CGB palette memory, and no
 * OAM byte changes, so gb-c changes nothing (M2). */
static void oam_bug_write(gb_core_t *gb)
{
    uint8_t row = gb_ppu_oam_row(gb);
    uint8_t *cur;
    const uint8_t *prev;
    unsigned i;

    if (row < 0x08u || row >= 0xA0u) /* also GB_OAM_ROW_NONE */
        return;
    cur = &gb->oam[row];
    prev = cur - 8;
    for (i = 0; i < 2u; i++)
        cur[i] = (uint8_t)(((cur[i] ^ prev[4u + i]) & (prev[i] ^ prev[4u + i]))
                           ^ prev[4u + i]);
    for (i = 2; i < 8u; i++)
        cur[i] = prev[i];
}

/* The read pattern, SameBoy's DMG-B GB_trigger_oam_bug_read (memory.c:
 * 196-250; phase-5.md, M3, D6, D7): selected by the row's bits 4-3, never
 * by the instruction (no "read with IDU" kind, D6). As in the write
 * pattern, every formula is bitwise, so each word is two independent
 * bytes. With `row` the row's first word, `prev` and `prev2` the rows one
 * and two before (`[n]` their n-th word) and `prev4` the row four before:
 *   - bits 4-3 = 01 or 11 (rows $08, $18, $28 ... $98), the base read
 *     (bitwise_glitch_read): row[0] and prev[0] become
 *     prev[0] | (row[0] & prev[2]);
 *   - 10 (rows $10, $30 ... $90), the secondary read (bitwise_glitch_read_
 *     secondary): prev[0] = (prev[0] & (prev2[0] | row[0] | prev[2]))
 *     | (prev2[0] & row[0] & prev[2]), then prev is copied over prev2;
 *   - 00 (rows $20, $40, $60, $80), the tertiary and quaternary reads,
 *     which SameBoy calls "*extremely* revision and instance specific":
 *     prev[0] takes the DMG-B formula of its row (below), then prev is
 *     copied over prev2 and prev4;
 * and then prev is copied over the row, and row $80 over row $00. The
 * MGB and SGB2 branches wait for their phases (D7). */
static uint8_t oam_bug_tertiary(uint8_t row, uint8_t a, uint8_t b, uint8_t c,
                                uint8_t d, uint8_t e)
{
    /* a = row[0], b = prev[2], c = prev[0], d = prev2[0], e = prev4[0]. */
    switch (row) {
    case 0x20u: /* bitwise_glitch_tertiary_read_2 */
        return (uint8_t)((c & (a | b | d | e)) | (a & b & d & e));
    case 0x60u: /* bitwise_glitch_tertiary_read_3 */
        return (uint8_t)((c & (a | b | d | e)) | (b & d & e));
    default: /* $80: bitwise_glitch_tertiary_read_1 */
        return (uint8_t)(c | (a & b & d & e));
    }
}

static void oam_bug_read(gb_core_t *gb)
{
    uint8_t row = gb_ppu_oam_row(gb);
    uint8_t *oam = gb->oam;
    unsigned kind, i;

    /* Row $A0 never comes under the write lock, which lifts while the row
     * is still $98 (display.c:1815-1822); were it reached, SameBoy would
     * copy past its OAM array (memory.c:239-240), so it stays excluded as
     * in oam_bug_write(). */
    if (row < 0x08u || row >= 0xA0u) /* also GB_OAM_ROW_NONE */
        return;
    kind = row & 0x18u;
    for (i = 0; i < 2u; i++) {
        uint8_t cur = oam[row + i];
        uint8_t prev = oam[row - 8u + i];
        uint8_t prev_2 = oam[row - 4u + i]; /* prev[2] */

        if (kind == 0x10u) {
            uint8_t prev2 = oam[row - 16u + i];

            oam[row - 8u + i] = (uint8_t)((prev & (prev2 | cur | prev_2))
                                          | (prev2 & cur & prev_2));
        } else if (kind == 0x00u && row == 0x40u) {
            /* bitwise_glitch_quaternary_read_dmg, which SameBoy's author
             * found non-deterministic on their DMG and takes from "the
             * DMGs that output zeros": with prev[1] and prev2[1]. */
            uint8_t prev_1 = oam[row - 6u + i];
            uint8_t prev2 = oam[row - 16u + i];
            uint8_t prev2_1 = oam[row - 14u + i];
            uint8_t prev4 = oam[row - 32u + i];

            oam[row - 8u + i] =
                (uint8_t)((prev
                           & (prev4 | prev2 | (~prev_1 & prev2_1) | prev_2
                              | cur))
                          | (prev_2 & prev2 & prev4));
        } else if (kind == 0x00u) {
            oam[row - 8u + i] = oam_bug_tertiary(
                row, cur, prev_2, prev, oam[row - 16u + i], oam[row - 32u + i]);
        } else {
            oam[row + i] = oam[row - 8u + i] = (uint8_t)(prev | (cur & prev_2));
        }
    }
    for (i = 0; i < 8u; i++) {
        if (kind == 0x10u || kind == 0x00u)
            oam[row - 16u + i] = oam[row - 8u + i];
        if (kind == 0x00u)
            oam[row - 32u + i] = oam[row - 8u + i];
        oam[row + i] = oam[row - 8u + i];
    }
    if (row == 0x80u)
        for (i = 0; i < 8u; i++)
            oam[i] = oam[0x80u + i];
}

/* The mode 2 edges, SameBoy's DMG address-dependent cases (read_high_
 * memory, memory.c:561-614; write_high_memory, :1390-1417; phase-5.md,
 * M5): outside the write lock the scan still reports row $00 (dots 0-5)
 * or row $A0 (dots 82-83), and a CPU access below $FEA0 then corrupts by
 * its address, against Pan Docs ("the actual read/write address ...
 * ha[s] no effect"). They entered with docboy's held-out oam_bug ROMs,
 * verified on a DMG: 81 fail without them where SameBoy passes, and
 * SameBoy without them fails exactly where gb-c did ("Held-out run").
 * SameBoy calls three of the read's sub-cases "Probably instance
 * specific"; they are fixed formulas of the row, the address and the
 * model, as D7's row $40. Each statement keeps SameBoy's order: OAM is
 * changed in place, byte by byte (every formula is bitwise; SameBoy's
 * words are two bytes). maj() is SameBoy's bitwise_glitch, the bitwise
 * majority. */
static uint8_t maj(uint8_t a, uint8_t b, uint8_t c)
{
    return (uint8_t)(((a ^ c) & (b ^ c)) ^ c);
}

/* A read where only reads are locked (memory.c:561-614). */
static void oam_edge_read(gb_core_t *gb, uint16_t addr)
{
    uint8_t *oam = gb->oam;
    uint8_t row = gb_ppu_oam_row(gb);
    unsigned a = addr & 0xFFu, r = a & 0xF8u, t = 0x98u | (a & 6u), i;

    if (addr >= 0xFEA0u)
        return;
    if (row == 0x00u) {
        /* bitwise_glitch_read(oam[0], row of addr, word at addr) */
        for (i = 0; i < 2u; i++)
            oam[r + i] = oam[i] =
                (uint8_t)(oam[r + i] | (oam[i] & oam[(a & 0xFEu) + i]));
        for (i = 2; i < 8u; i++)
            oam[i] = oam[r + i];
    } else if (row == 0xA0u) {
        /* The word at $98 | (addr & 6), from a = word $9C, b = itself and
         * c = the first word of addr's row, by addr's bits 2-1. */
        for (i = 0; i < 2u; i++) {
            uint8_t wa = oam[0x9Cu + i], wb = oam[t + i], wc = oam[r + i];

            if ((a & 6u) == 0u) /* DMG family */
                oam[t + i] = maj(wa, wb, wc);
            else if ((a & 6u) == 2u) /* c: the word at addr */
                oam[t + i] = maj(wa, wb, oam[(a & 0xFEu) + i]);
            else if ((a & 6u) == 6u) /* bitwise_glitch_read */
                oam[t + i] = (uint8_t)(wb | (wa & wc));
        }
        for (i = 0; i < 8u; i++)
            oam[r + i] = oam[0x98u + i];
    }
}

/* A write that goes through (memory.c:1390-1417): it lands, with addr's
 * row corrupted before it at row $A0 and row 0 after it at row $00; at
 * $FEA0 and up, row $00 takes it at byte addr & 7. */
static void oam_edge_write(gb_core_t *gb, uint16_t addr, uint8_t value)
{
    uint8_t *oam = gb->oam;
    uint8_t row = gb_ppu_oam_row(gb);
    unsigned a = addr & 0xFFu, r = a & 0xF8u, i;

    if (addr >= 0xFEA0u) {
        if (row == 0x00u)
            oam[a & 7u] = value;
        return;
    }
    if (row == 0xA0u)
        for (i = 0; i < 8u; i++)
            oam[r + i] = (i & 6u) != (a & 6u)
                             ? oam[0x98u + i]
                             : maj(oam[r + i], oam[0x9Cu], oam[0x98u + i]);
    oam[a] = value;
    if (row == 0x00u) {
        oam[0] = maj(oam[0], oam[r], oam[a & 0xFEu]);
        oam[1] = maj(oam[1], oam[r + 1u], oam[(a & 0xFEu) | 1u]);
        for (i = 2; i < 8u; i++)
            oam[i] = oam[r + i];
    }
}

static int in_oam_range(uint16_t addr)
{
    return addr >= 0xFE00u && addr < 0xFF00u;
}

/* --- OAM DMA against the CPU (dma.c; phase-4.md, M10) ---------------------
 *
 * While a byte is being copied, a CPU access below $FE00 on the bus the
 * DMA reads from goes to the address the DMA has just read, src - 1 (Pan
 * Docs, "OAM DMA Transfer", bus conflicts; SameBoy GB_read_memory,
 * memory.c:785-801, and GB_write_memory, :1838-1870, DMG):
 *   - a read returns the byte there, through the usual read path (an
 *     address the PPU locks still reads $FF);
 *   - a write below $A000 (ROM, so a mapper register, or VRAM) lands
 *     there; at $A000 or above it does not reach memory, and the byte the
 *     DMA has just copied to OAM is ANDed with the value instead.
 * HRAM and I/O are on neither bus and stay free. */
static uint8_t cpu_read(gb_core_t *gb, uint16_t addr)
{
    uint8_t value = 0xFFu;

    /* A read the PPU's OAM write lock covers corrupts the row being read
     * and returns $FF, before the OAM DMA is considered (SameBoy
     * read_high_memory, memory.c:546-552; M6, D3). */
    if (in_oam_range(addr) && (gb_ppu_locks(gb) & GB_LOCK_OAM_WRITE)) {
        oam_bug_read(gb);
    } else if (in_oam_range(addr) && !gb_dma_blocks_oam_read(gb)
               && (gb_ppu_locks(gb) & GB_LOCK_OAM_READ)) {
        /* Where only reads are locked, after the DMA's own $FF (memory.c:
         * 555-561), a read at the edge rows corrupts by its address. */
        oam_edge_read(gb, addr);
    } else {
        if (gb_dma_conflict(gb, addr))
            addr = (uint16_t)(gb->dma.src - 1u);
        value = gb_bus_read(gb, addr);
        if (!gb_bus_answers(gb, addr))
            return value; /* the bus keeps its value */
    }
    gb_ext_bus_drive(gb, addr, value, gb->clocks);
    return value;
}

static void cpu_write(gb_core_t *gb, uint16_t addr, uint8_t value)
{
    /* Before any lock or conflict (memory.c:1828). */
    gb_ext_bus_drive(gb, addr, value, gb->clocks);
    /* A write the PPU's OAM lock drops corrupts the row being read, checked
     * before the OAM DMA as SameBoy does (write_high_memory,
     * memory.c:1373-1383; M6, D3). Here the order changes nothing: the DMA
     * never claims $FE00 and up (gb_dma_conflict) and a blocked write never
     * reaches gb_bus_write. The lock is SameBoy's oam_write_blocked (rung
     * 2), lifted from dot 80 while the row is still $98; the row is none
     * in mode 3. */
    if (in_oam_range(addr) && (gb_ppu_locks(gb) & GB_LOCK_OAM_WRITE)) {
        oam_bug_write(gb);
        return;
    }
    /* A write that goes through, with no OAM DMA, at the edge rows
     * (memory.c:1380-1417). */
    if (in_oam_range(addr) && !gb_dma_active(gb)) {
        oam_edge_write(gb, addr, value);
        return;
    }
    if (gb_dma_conflict(gb, addr)) {
        addr = (uint16_t)(gb->dma.src - 1u);
        if (addr >= 0xA000u) {
            uint8_t *copied = &gb->oam[gb->dma.dest - 1u];

            *copied = (uint8_t)(*copied & value);
            return;
        }
    }
    gb_bus_write(gb, addr, value);
}

/* Lands a CPU write where D8 puts it and returns how many clocks of its
 * M-cycle the PPU has run; m_cycle_rest() then ends the M-cycle. */
static unsigned land_write(gb_core_t *gb, uint16_t addr, uint8_t value)
{
    unsigned early = lands_early(addr);

    if (early > 0u) {
        sync_but(gb, early);
        if (addr == 0xFF40u || (addr >= 0xFF47u && addr <= 0xFF49u)) {
            /* One clock of the old value OR the new bits: LCDC's BG enable
             * bit, or the whole palette. */
            uint8_t ored = addr == 0xFF40u ? (uint8_t)(value & 0x01u) : value;
            uint8_t old = gb_bus_read(gb, addr);

#ifdef GB_HACKS
            /* HACK: (docs/HACKS.md, H1; gb_ppu_obj_clear_lands_early)
             * clearing LCDC.1 lands with this write during an object
             * fetch or at pixel 0 (SameBoy sm83_cpu.c:230-235). */
            if (addr == 0xFF40u && !(value & 0x02u)
                && gb_ppu_obj_clear_lands_early(gb))
                old = (uint8_t)(old & ~0x02u);
#endif
            gb_bus_write(gb, addr, (uint8_t)(old | ored));
            sync_but(gb, 1u);
        }
        gb_bus_write(gb, addr, value);
        return 0u;
    }
    gb_bus_sync(gb);
    if (addr == 0xFF0Fu) {
        run_now(gb, 1u);
        gb_bus_write(gb, addr, value);
        return 1u;
    }
    if (addr == 0xFF41u) {
#ifdef GB_HACKS
        /* HACK: (docs/HACKS.md, H2; gb_ppu_stat_write_conflict) not $FF
         * at the HBlank to OAM edge with the mode 0 select alone. */
        gb_bus_write(gb, addr, gb_ppu_stat_write_conflict(gb));
#else
        gb_bus_write(gb, addr, 0xFFu);
#endif
        run_now(gb, 1u);
        gb_bus_write(gb, addr, value);
        return 1u;
    }
    if (addr == 0xFF4Bu) {
        gb_bus_write(gb, addr, value);
        gb->ppu.wx_just_changed = 1u;
        run_now(gb, 1u);
        gb->ppu.wx_just_changed = 0u;
        return 1u;
    }
    cpu_write(gb, addr, value);
    return 0u;
}

static void write_m_cycle(gb_core_t *gb, uint16_t addr, uint8_t value)
{
    m_cycle_rest(gb, land_write(gb, addr, value));
}

/* --- The CPU's owner (src/core/cpu.h) ------------------------------------- */

uint8_t gb_cpu_cycle_read(gb_cpu *cpu, uint16_t addr)
{
    gb_core_t *gb = core_of(cpu);
    uint8_t value;

    gb_bus_sync(gb);
    /* The APU runs what it owes before a read of its registers (SameBoy
     * GB_apu_read(), Core/apu.c:1181): NR52's channel flags see a sweep
     * calculation that landed in this instruction. */
    if (addr >= 0xFF10u && addr <= 0xFF3Fu)
        gb_apu_run(gb);
    value = cpu_read(gb, addr);
    m_cycle(gb);
    return value;
}

void gb_cpu_cycle_write(gb_cpu *cpu, uint16_t addr, uint8_t value)
{
    write_m_cycle(core_of(cpu), addr, value);
}

/* SameBoy's cycle_no_access() only adds 4 pending clocks (D4): nothing
 * here needs the PPU caught up. */
void gb_cpu_cycle_no_access(gb_cpu *cpu)
{
    m_cycle(core_of(cpu));
}

/* The halted CPU samples IF 2 clocks into the M-cycle (cpu.h). */
uint8_t gb_cpu_cycle_halted(gb_cpu *cpu)
{
    gb_core_t *gb = core_of(cpu);
    uint8_t flags;

    gb_bus_sync(gb);
    run_now(gb, 2u);
    flags = gb->iflag;
    m_cycle_rest(gb, 2u);
    return flags;
}

/* The IDU's address matters for the OAM corruption bug only: with the PPU
 * caught up to the start of the M-cycle, a value in $FE00-$FEFF corrupts
 * as a write does, whatever the locks and the OAM DMA (SameBoy
 * cycle_oam_bug, sm83_cpu.c:326-333, and GB_trigger_oam_bug,
 * memory.c:93-108, which checks neither). */
void gb_cpu_cycle_idu(gb_cpu *cpu, uint16_t addr)
{
    gb_core_t *gb = core_of(cpu);

    if (in_oam_range(addr)) {
        gb_bus_sync(gb);
        oam_bug_write(gb);
    }
    m_cycle(gb);
}

uint8_t gb_cpu_interrupt_enable(gb_cpu *cpu)
{
    return core_of(cpu)->ie;
}

uint8_t gb_cpu_interrupt_flags(gb_cpu *cpu)
{
    gb_core_t *gb = core_of(cpu);

    gb_bus_sync(gb);
    return gb->iflag;
}

/* The PCL push of interrupt dispatch (cpu.h; docs/research/phase-4.md,
 * the CPU/IF change), as SameBoy's GB_cpu_run does it on DMG
 * (sm83_cpu.c:1674-1697):
 *   - IF is sampled as the push lands, so a request raised later in the
 *     M-cycle does not take part (it reads io_registers[GB_IO_IF] right
 *     after cycle_write());
 *   - a push onto IF itself lands as the M-cycle starts, not one clock in
 *     as a CPU write to IF does, and IF is sampled just before it:
 *     cycle_write_if() (:96-111) writes past the conflict map and returns
 *     the old value (maintainer's decision; SameBoy marks its timing as
 *     not verified);
 *   - the request taken is the lowest bit of IE & that sample, and its IF
 *     bit is cleared 2 clocks into the M-cycle (pending_cycles - 2,
 *     :1689-1693): a second request from the same source raised in the
 *     M-cycle's first 2 clocks is lost, one raised in the last 2 is kept
 *     pending, and so is one the timer raises as the M-cycle ends. */
uint8_t gb_cpu_cycle_dispatch_push(gb_cpu *cpu, uint16_t addr, uint8_t value,
                                   uint8_t enabled)
{
    gb_core_t *gb = core_of(cpu);
    unsigned done;
    unsigned pending;
    uint8_t sampled;

    if (addr == 0xFF0Fu) {
        gb_bus_sync(gb);
        sampled = gb->iflag;
        gb_bus_write(gb, addr, value);
        done = 0u;
    } else {
        done = land_write(gb, addr, value);
        sampled = gb->iflag;
    }
    pending = (unsigned)enabled & sampled & 0x1Fu;
    pending &= ~pending + 1u; /* the lowest bit */
    gb_bus_sync(gb);
    run_now(gb, 2u - done);
    gb->iflag = (uint8_t)(gb->iflag & ~pending & 0x1Fu);
    m_cycle_rest(gb, 2u);
    return (uint8_t)pending;
}

/* SameBoy runs one M-cycle of OAM DMA as the CPU wakes or starts a
 * dispatch (GB_cpu_run, sm83_cpu.c:1640-1661): what HALT froze resumes
 * with a step at once, and a dispatch from a running CPU is one M-cycle
 * of DMA ahead after it (cpu.h). SameBoy's PPU has run every clock but
 * those of the M-cycles with no access before it; a halted CPU has none
 * (GB_cpu_run advances each halted M-cycle at once, :1625-1634), and a
 * running one has synced to sample the requests (gb_cpu_interrupt_flags),
 * so the step runs after the PPU has caught up. */
void gb_cpu_woken(gb_cpu *cpu)
{
    gb_core_t *gb = core_of(cpu);

    gb_bus_sync(gb);
    gb->dma_bus_clock = gb->ppu_clock; /* outside any advance */
    gb_dma_advance(gb, 4u);
}

/* gb.h's instruction callback, at SameBoy's execution callback point. */
void gb_cpu_opcode_fetched(gb_cpu *cpu, uint16_t pc, uint8_t opcode)
{
    gb_core_t *gb = core_of(cpu);

    if (gb->callbacks.instruction != NULL)
        gb->callbacks.instruction(gb->callbacks.user, pc, opcode);
}
