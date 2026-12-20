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
 *
 * Units (docs/research/phase-15.md, M2, D6; bus.h): where an access lands
 * inside its M-cycle is counted in the CPU's T-cycles, as SameBoy's
 * pending_cycles are, and what the bus owes the PPU in ticks of 8 MiHz,
 * as GB_advance_cycles() hands them on (timing.c:518-558). In single
 * speed a T-cycle is one clock, so the comments below that give a landing
 * point in clocks hold as written.
 */
#include "core.h"
#include "oam_bug.h"

/* The CPU is the core's first member (core.h). */
static gb_core_t *core_of(gb_cpu *cpu)
{
    return (gb_core_t *)(void *)cpu;
}

/* --- Memory map (Pan Docs, "Memory Map"; GBCTR, memory map appendix) ----- */

/* $FF00-$FF7F. Only the registers phases 3, 4, 6, 8 and 15 build are
 * mapped (the CGB's system registers in cgb.c); every other address is
 * driven by nothing and reads $FF, because the internal bus is
 * precharged at the start of each M-cycle (GBCTR, "Undriven bus values";
 * D5). $FF10-$FF3F are the APU's (SameBoy memory.c:741-742, 1780-1782). */
static int is_apu(uint8_t reg)
{
    return reg >= 0x10u && reg <= 0x3Fu;
}

static uint8_t read_io(const gb_core_t *gb, uint8_t reg)
{
    if (is_apu(reg))
        return gb_apu_read(gb, reg);
    if (gb_cgb_owns(reg))
        return gb_cgb_read(gb, reg);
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
    case 0x68: /* BGPI, BGPD, OBPI, OBPD: the CGB's palettes */
    case 0x69:
    case 0x6A:
    case 0x6B:
        return gb_ppu_read(gb, reg);
    case 0x76: /* PCM12, PCM34: the CGB's digital outputs */
    case 0x77:
        return gb_apu_pcm(gb, reg);
    case 0x46: /* DMA */
        return gb_dma_read(gb);
    case 0x55: /* HDMA5; HDMA1-HDMA4 read $FF (dma.c) */
        return gb_hdma_read(gb);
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
    if (gb_cgb_owns(reg)) {
        gb_cgb_write(gb, reg, value);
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
    case 0x68:
    case 0x69:
    case 0x6A:
    case 0x6B:
        gb_ppu_write(gb, reg, value);
        break;
    case 0x46: /* DMA: a new transfer starts (dma.c) */
        gb_dma_write(gb, value);
        break;
    case 0x51: /* HDMA1-HDMA5: the CGB's VRAM DMA (dma.c) */
    case 0x52:
    case 0x53:
    case 0x54:
    case 0x55:
        if (gb_is_cgb(gb))
            gb_hdma_write(gb, reg, value);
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
 * triggers is cpu_read()'s; a write's is cpu_write()'s. The CGB-E has no
 * RAM past OAM either: the range reads its address's high nibble twice
 * (GB_read_oam, memory.c:508-511; docs/research/phase-15.md, M3). On a
 * CGB only the read lock blocks a read (memory.c:548). The CGB-D's and
 * older models' RAM there is steps 16 to 18's. */
static uint8_t read_oam(const gb_core_t *gb, uint16_t addr)
{
    uint8_t low = (uint8_t)addr;
    unsigned locks =
        GB_LOCK_OAM_READ | (gb_is_cgb(gb) ? 0u : GB_LOCK_OAM_WRITE);

    if ((gb_ppu_locks(gb) & locks) || gb_dma_blocks_oam_read(gb))
        return 0xFFu;
    if (addr < 0xFEA0u)
        return gb->oam[low];
    return gb_is_cgb(gb) ? (uint8_t)((low & 0xF0u) | (low >> 4)) : 0x00u;
}

/* --- The external data bus (phase-8.md, step 8) ---------------------------
 *
 * ROM, cartridge RAM, WRAM and, on a DMG, OAM share the external bus;
 * VRAM has its own, on a CGB so do WRAM and everything up to $FEFF, and
 * I/O and HRAM are inside the SoC (SameBoy bus_for_addr(), memory.c:15-27,
 * and addr < $FF00; docs/research/phase-15.md, step 9). A read nothing
 * answers (disabled or absent cartridge RAM, gb_cart_drives()) returns
 * the last value an access drove on it and leaves it be; the value
 * decays to $FF 12 of SameBoy's 8 MiHz ticks after it was driven
 * (GB_read_memory(), memory.c:805-818; GB_write_memory(), :1828-1832;
 * GB_advance_cycles(), timing.c:543-551; GBCTR, "Undriven bus values").
 * The CPU's accesses drive it, and so do the OAM DMA's reads, which go
 * through GB_read_memory() too (GB_dma_run(), memory.c:1899-1906; dma.c).
 * SameBoy calls its model naive; it is the maintainer's choice (phase-7.md,
 * D24, reopened by Blargg oam_bug/7-timing_effect). */
#define EXT_BUS_HOLD 12u /* ticks */

static int on_ext_bus(const gb_core_t *gb, uint16_t addr)
{
    if (addr >= 0xC000u && gb_is_cgb(gb))
        return 0;
    return addr < 0xFF00u && (addr < 0x8000u || addr >= 0xA000u);
}

/* The boot ROM is mapped at $0000-$00FF, and a CGB's, 2,304 bytes, at
 * $0200-$08FF too, with the cartridge's header showing through between
 * them (Pan Docs, "Power-Up Sequence", "Size"; SameBoy read_rom,
 * memory.c:273-283; docs/research/phase-15.md, M3). */
int gb_boot_rom_at(const gb_core_t *gb, uint16_t addr)
{
    if (!gb->boot_rom_mapped)
        return 0;
    if (addr < 0x0100u)
        return 1;
    return addr >= 0x0200u && addr < GB_CGB_BOOT_ROM_SIZE && gb_is_cgb(gb);
}

/* VBK picks the bank at $8000-$9FFF, and SVBK the one at $D000-$DFFF and
 * its echo; $C000-$CFFF is always bank 0 (SameBoy read_vram,
 * memory.c:294; read_ram and read_banked_ram, :461-469; M3). */
uint16_t gb_vram_index(const gb_core_t *gb, uint16_t addr)
{
    return (uint16_t)(gb->cgb.vram_bank * 0x2000u + (addr & 0x1FFFu));
}

uint16_t gb_wram_index(const gb_core_t *gb, uint16_t addr)
{
    if (!(addr & 0x1000u))
        return (uint16_t)(addr & 0x0FFFu);
    return (uint16_t)(gb->cgb.wram_bank * 0x1000u + (addr & 0x0FFFu));
}

/* Whether something answers a read at addr: the boot ROM, the cartridge
 * where it drives the bus, or anything else. */
int gb_bus_answers(const gb_core_t *gb, uint16_t addr)
{
    if (gb_boot_rom_at(gb, addr))
        return 1;
    if (addr < 0x8000u || (addr >= 0xA000u && addr < 0xC000u))
        return gb_cart_drives(&gb->cart, addr);
    return 1;
}

/* The bus at a tick: a value driven at or after it is still there. */
uint8_t gb_ext_bus_at(const gb_core_t *gb, uint64_t tick)
{
    return tick < gb->ext_bus_tick || tick - gb->ext_bus_tick < EXT_BUS_HOLD
               ? gb->ext_bus
               : 0xFFu;
}

void gb_ext_bus_drive(gb_core_t *gb, uint16_t addr, uint8_t value,
                      uint64_t tick)
{
    if (on_ext_bus(gb, addr)) {
        gb->ext_bus = value;
        gb->ext_bus_tick = tick;
    }
}

uint8_t gb_bus_read(const gb_core_t *gb, uint16_t addr)
{
    if (!gb_bus_answers(gb, addr))
        return gb_ext_bus_at(gb, gb->ticks);
    /* The boot ROM answers while mapped (M11; SameBoy read_rom,
     * memory.c:273). */
    if (gb_boot_rom_at(gb, addr))
        return gb->boot_rom[addr];
    if (addr < 0x8000u)
        return gb_cart_read(&gb->cart, addr);
    if (addr < 0xA000u) /* VRAM: a locked read is $FF (M7) */
        return (gb_ppu_locks(gb) & GB_LOCK_VRAM_READ)
                   ? 0xFFu
                   : gb->vram[gb_vram_index(gb, addr)];
    if (addr < 0xC000u)
        return gb_cart_read(&gb->cart, addr);
    if (addr < 0xFE00u) /* WRAM, and its echo at $E000-$FDFF */
        return gb->wram[gb_wram_index(gb, addr)];
    if (addr < 0xFF00u) /* OAM and $FEA0-$FEFF */
        return read_oam(gb, addr);
    if (addr < 0xFF80u)
        return read_io(gb, (uint8_t)(addr & 0x7Fu));
    if (addr < 0xFFFFu)
        return gb->hram[addr - 0xFF80u];
    return gb->ie;
}

/* The cartridge's clock runs on real time, which it counts in clocks
 * (cart.h): the whole clocks since its last run, with a half clock left
 * for the next. */
void gb_bus_run_cart(gb_core_t *gb)
{
    uint64_t clocks = (gb->ticks - gb->cart_tick) / GB_TICKS_PER_CLOCK;

    gb_cart_advance(&gb->cart, clocks, gb_clock_rate((gb_model)gb->model));
    gb->cart_tick += clocks * GB_TICKS_PER_CLOCK;
}

/* A write to the cartridge, after its own clock has run up to now. Only
 * a write can see that clock: one to a clock register, its halt bit or
 * the latch; a read shows the latched copy, which only the latch fills.
 * So the clock runs in one block per write, however long the program
 * left the cartridge alone, as SameBoy's runs every clock (rtc_run(),
 * timing.c:560), STOP and HALT included (phase-7.md, M3, D11). */
static void write_cart(gb_core_t *gb, uint16_t addr, uint8_t value)
{
    gb_bus_run_cart(gb);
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
        gb->callbacks.rumble(gb->callbacks.user, !motor,
                             gb->ticks / GB_TICKS_PER_CLOCK);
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
            gb->vram[gb_vram_index(gb, addr)] = value;
    } else if (addr < 0xC000u)
        write_cart(gb, addr, value);
    else if (addr < 0xFE00u)
        gb->wram[gb_wram_index(gb, addr)] = value;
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
 * same time those of its T-cycles the CPU was running in (dma_owed counts
 * them from the stretch's start), as SameBoy's GB_advance_cycles runs
 * GB_display_run and then GB_dma_run (timing.c:555-558). In mode 3 the PPU
 * catches the DMA up before each read, as SameBoy's dma_sync does (ppu.c,
 * gb_ppu_dma_sync); dma_due and dma_paid tell it how far it may go. The joypad
 * comes first, as SameBoy's GB_joypad_run (timing.c:553): buttons the frontend
 * set land at the first clock run after the call (phase-6.md, M4, D2), and a
 * JOYP selection switch ends within the stretch it runs out in (M3). */
static void run_stretch(gb_core_t *gb, unsigned ticks)
{
    unsigned cycles = ticks / GB_TICKS_PER_T;
    unsigned dma = cycles < gb->dma_owed ? cycles : gb->dma_owed;

    gb_joypad_advance(gb, ticks);
    gb->dma_owed -= dma;
    gb->ppu_owed -= ticks;
    gb->dma_due = dma;
    gb->dma_paid = 0u;
    gb->ppu_tick += ticks;
    gb_ppu_advance(gb, ticks);
    gb_dma_advance(gb, gb->dma_due - gb->dma_paid);
    gb->dma_due = 0u;
    gb->dma_paid = 0u;
}

/* Runs the owed ticks but those of the last `early` T-cycles. SameBoy
 * advances its PPU and DMA M-cycle by M-cycle, as each access starts; gb-c
 * owes the PPU the ticks since the last access, M-cycles with no access
 * included. Without a transfer the PPU runs them in one go; with one,
 * M-cycle by M-cycle, so the PPU sees the DMA after each, as SameBoy's
 * does. The owed ticks end on an M-cycle boundary (m_cycle_rest), so the
 * next boundary is ppu_owed modulo an M-cycle's ticks away. */
static void run_owed(gb_core_t *gb, unsigned early)
{
    const unsigned m_cycle_ticks = 4u * GB_TICKS_PER_T;
    unsigned left;

    early *= GB_TICKS_PER_T;
    if (early > gb->ppu_owed)
        early = gb->ppu_owed;
    left = gb->ppu_owed - early;
    /* SameBoy's data bus decay runs at the start of GB_advance_cycles,
     * before GB_dma_run (timing.c:543-558): a DMA read in it sees and
     * drives the bus as it is at the end of the time run. */
    gb->dma_bus_tick = gb->ppu_tick + left;
    while (left > 0u) {
        unsigned n = left;

        if (gb_dma_active(gb)) {
            n = gb->ppu_owed % m_cycle_ticks;
            if (n == 0u || n > left)
                n = left < m_cycle_ticks ? left : m_cycle_ticks;
        }
        run_stretch(gb, n);
        left -= n;
    }
}

void gb_bus_sync(gb_core_t *gb)
{
    run_owed(gb, 0u);
}

/* Whether the OAM DMA runs the T-cycles of this M-cycle (m_cycle_rest). */
static int dma_runs(const gb_core_t *gb)
{
    return !gb->cpu.halted && !gb->cpu.stopped && !gb->cpu.waking
           && !gb->cpu.locked;
}

/* T-cycles run at once, in the M-cycle under way, after a sync: the DMA
 * runs them too unless the CPU is halted (m_cycle_rest). */
static void run_now(gb_core_t *gb, unsigned cycles)
{
    gb->ppu_owed += cycles * GB_TICKS_PER_T;
    if (dma_runs(gb))
        gb->dma_owed += cycles;
    run_owed(gb, 0u);
}

/* The rest of the system after one M-cycle (D4), of which the PPU and the
 * DMA have already run `done` T-cycles (run_now): the rest is owed to them.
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
    gb->ticks += 4u * GB_TICKS_PER_T;
    gb_timer_m_cycle(gb);
    gb->ppu_owed += (4u - done) * GB_TICKS_PER_T;
    if (dma_runs(gb))
        gb->dma_owed += 4u - done;
}

static void m_cycle(gb_core_t *gb)
{
    m_cycle_rest(gb, 0u);
}

/* T-cycles a general transfer holds the CPU for, after its opcode's
 * fetch (dma.c, gb_hdma_run). SameBoy runs them with the fetch's 4
 * T-cycles still pending (cycle_read, then GB_hdma_run; sm83_cpu.c:
 * 1704-1706), so the PPU is caught up to all but those 4 before each of
 * the transfer's accesses; they run with the next sync. The OAM DMA runs
 * through them as through any M-cycle of a running CPU, and the timer
 * steps at each whole M-cycle: a transfer's time is whole M-cycles. */
void gb_bus_stall(gb_core_t *gb, unsigned cycles)
{
    gb_hdma *h = &gb->dma.hdma;

    h->stall = (uint8_t)(h->stall + cycles);
    gb->ticks += cycles * GB_TICKS_PER_T;
    gb->ppu_owed += cycles * GB_TICKS_PER_T;
    gb->dma_owed += cycles;
    for (; h->stall >= 4u; h->stall = (uint8_t)(h->stall - 4u))
        gb_timer_m_cycle(gb);
    run_owed(gb, 4u);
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
 * A single-speed CGB has a map of its own (cgb_conflict_map, sm83_cpu.c:
 * 31-42; docs/research/phase-15.md, M9): its palettes land whole 2 clocks
 * before the M-cycle on the CGB-D and E (GB_CONFLICT_PALETTE_CGB, :205-216),
 * LCDC, SCX and SCY as it starts, and WX a clock in.
 * Every other write lands as the M-cycle starts (GB_CONFLICT_READ_OLD),
 * LYC included. */

/* The DMG-C (docs/research/phase-12.md, M5, D13): LCDC's first step
 * carries bits 2, 3, 4 and 6, the fetcher's, where the DMG-B's carries bit
 * 0 when it is set, and SCY lands with SCX, 2 clocks before the M-cycle.
 * Photographs of the blob revision show both (Mealybug *_dmg_blob.png;
 * docs/research/dmg-revisions.md, 1 and 2); SameBoy has no DMG-C. */
#define DMG_C_LCDC_EARLY 0x5Cu

/* The SGB and the SGB2 (docs/research/phase-13.md, M3, a and b; D19):
 * SameBoy's sgb_conflict_map (sm83_cpu.c:70-82), which it heads "Todo:
 * Verify on an SGB1". A palette lands whole 1 clock before the M-cycle
 * (GB_CONFLICT_READ_NEW). LCDC's new value lands 2 clocks before and
 * the old one comes back at once, then the new one lands for good a
 * clock later (GB_CONFLICT_SGB_LCDC, sm83_cpu.c:248-259, "Hack to force
 * aborting object fetch"): what a write does as it lands happens a clock
 * early, an object fetch's abort and the LCD turning off among them,
 * but the PPU reads the old value for that clock, with no OR of bit 0
 * and no pixel 0 case. */
static int is_sgb(const gb_core_t *gb)
{
    return gb->model == GB_MODEL_SGB_NTSC || gb->model == GB_MODEL_SGB_PAL
           || gb->model == GB_MODEL_SGB2;
}

/* The T-cycles before its M-cycle at which a write to addr lands. */
static unsigned lands_early(const gb_core_t *gb, uint16_t addr)
{
    if (gb_is_cgb(gb)) /* the D and E; 1 on the C's family, step 17's */
        return addr >= 0xFF47u && addr <= 0xFF49u ? 2u : 0u;
    switch (addr) {
    case 0xFF40u:
        return 2u; /* LCDC: its first step; the rest 1 */
    case 0xFF42u:  /* SCY: with SCX on the DMG-C */
        return gb->model == GB_MODEL_DMG_C ? 2u : 1u;
    case 0xFF43u: /* SCX */
        return 2u;
    case 0xFF47u: /* BGP */
    case 0xFF48u: /* OBP0 */
    case 0xFF49u: /* OBP1 */
        return is_sgb(gb) ? 1u : 2u;
    default:
        return 0u;
    }
}

/* Runs the PPU (and the DMA) up to `early` T-cycles before the end of
 * what it is owed. */
static void sync_but(gb_core_t *gb, unsigned early)
{
    run_owed(gb, early);
}

/* $FE00-$FEFF, where a CPU access or an IDU cycle in mode 2 triggers the
 * OAM corruption bug (oam_bug.c). */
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
 * HRAM and I/O are on neither bus and stay free. A CGB's rules are in
 * dma.c (gb_dma_conflict, gb_dma_cpu_write; phase-15.md, step 9). */
static uint8_t cpu_read(gb_core_t *gb, uint16_t addr)
{
    uint8_t value = 0xFFu;

    /* A read the PPU's OAM write lock covers corrupts the row being read
     * and returns $FF, before the OAM DMA is considered (SameBoy
     * read_high_memory, memory.c:546-552; M6, D3). */
    if (in_oam_range(addr) && (gb_ppu_locks(gb) & GB_LOCK_OAM_WRITE)
        && !gb_is_cgb(gb)) {
        gb_oam_bug_read(gb);
    } else if (in_oam_range(addr) && !gb_dma_blocks_oam_read(gb)
               && (gb_ppu_locks(gb) & GB_LOCK_OAM_READ)) {
        /* Where only reads are locked, after the DMA's own $FF (memory.c:
         * 555-561), a read at the edge rows corrupts by its address. */
        gb_oam_bug_edge_read(gb, addr);
    } else {
        if (gb_dma_conflict(gb, addr, &addr) == GB_DMA_OPEN)
            return 0xFFu; /* nothing driven */
        if (addr >= 0x8000u && addr < 0xA000u
            && !(gb_ppu_locks(gb) & GB_LOCK_VRAM_READ))
            return gb_ppu_vram_bus_read(gb, addr); /* its own bus */
        value = gb_bus_read(gb, addr);
        if (!gb_bus_answers(gb, addr))
            return value; /* the bus keeps its value */
    }
    gb_ext_bus_drive(gb, addr, value, gb->ticks);
    return value;
}

static void cpu_write(gb_core_t *gb, uint16_t addr, uint8_t value)
{
    /* Before any lock or conflict (memory.c:1828). */
    gb_ext_bus_drive(gb, addr, value, gb->ticks);
    /* A write the PPU's OAM lock drops corrupts the row being read, checked
     * before the OAM DMA as SameBoy does (write_high_memory,
     * memory.c:1373-1383; M6, D3). Here the order changes nothing: the DMA
     * never claims $FE00 and up (gb_dma_conflict) and a blocked write never
     * reaches gb_bus_write. The lock is SameBoy's oam_write_blocked (rung
     * 2), lifted from dot 80 while the row is still $98; the row is none
     * in mode 3. */
    if (in_oam_range(addr) && (gb_ppu_locks(gb) & GB_LOCK_OAM_WRITE)) {
        gb_oam_bug_write(gb);
        return;
    }
    /* A write that goes through, with no OAM DMA, at the edge rows
     * (memory.c:1380-1417). */
    if (in_oam_range(addr) && !gb_dma_active(gb)) {
        gb_oam_bug_edge_write(gb, addr, value);
        return;
    }
    if (gb_dma_cpu_write(gb, &addr, value))
        gb_bus_write(gb, addr, value);
}

/* Lands a CPU write where D8 puts it and returns how many T-cycles of its
 * M-cycle the PPU has run; m_cycle_rest() then ends the M-cycle. */
static unsigned land_write(gb_core_t *gb, uint16_t addr, uint8_t value)
{
    unsigned early = lands_early(gb, addr);

    if (early > 0u) {
        sync_but(gb, early);
        if (is_sgb(gb)) {
            if (addr == 0xFF40u) {
                uint8_t old = gb_bus_read(gb, addr);

                /* A PPU just turned on does nothing in its first clock
                 * (display.c:1660-1662), so the clock of the old value
                 * shows only in an LCD that stays on: one turned off is
                 * off from here, and one turned on a clock later. */
                if (!((old ^ value) & 0x80u) || (old & 0x80u))
                    gb_bus_write(gb, addr, value);
                if (!((old ^ value) & 0x80u))
                    gb_bus_write(gb, addr, old);
                sync_but(gb, 1u);
            }
        } else if (!gb_is_cgb(gb) && addr != 0xFF42u && addr != 0xFF43u) {
            /* One clock of the old value OR the new bits: LCDC's BG enable
             * bit, or the whole palette; on the DMG-C, LCDC's fetcher bits
             * replace the old ones instead. */
            uint8_t ored = addr == 0xFF40u ? (uint8_t)(value & 0x01u) : value;
            uint8_t old = gb_bus_read(gb, addr);

            if (addr == 0xFF40u && gb->model == GB_MODEL_DMG_C) {
                ored = (uint8_t)(value & DMG_C_LCDC_EARLY);
                old = (uint8_t)(old & ~DMG_C_LCDC_EARLY);
            }

            /* Clearing LCDC.5 travels with this step on the DMG-0, B and
             * C, a clock before SameBoy's DMG lands it: Mealybug's
             * m3_lcdc_win_en_change_multiple_wx photographs, _dmg_b and
             * _dmg_blob (phase-12.md, D25). The MGB keeps SameBoy's. */
            if (addr == 0xFF40u && gb->model != GB_MODEL_MGB)
                old = (uint8_t)(old & (value | ~0x20u));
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
    /* IF, and a CGB's LYC and WX, a clock into the landing
     * (GB_CONFLICT_WRITE_CPU, sm83_cpu.c:33-34, 41, 143-147). */
    if (addr == 0xFF0Fu
        || ((addr == 0xFF45u || addr == 0xFF4Bu) && gb_is_cgb(gb))) {
        run_now(gb, 1u);
        gb_bus_write(gb, addr, value);
        return 1u;
    }
    if (addr == 0xFF41u && gb_is_cgb(gb)) {
        /* A CGB's STAT keeps its old bit 6 for the write's first clock
         * (GB_CONFLICT_STAT_CGB, sm83_cpu.c:168-178). */
        uint8_t old = gb_bus_read(gb, addr);

        gb_bus_write(gb, addr, (uint8_t)((old & 0x40u) | (value & ~0x40u)));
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
    /* A DMG's WX, and a CGB's LCDC when its bit 4 changes: the PPU's
     * flag of each is up for the write's first clock (GB_CONFLICT_WX_DMG,
     * GB_CONFLICT_LCDC_CGB, sm83_cpu.c:263-281, which raises LCDC's when
     * the bit is cleared only; ppu.c, tile_data_read). */
    if (addr == 0xFF4Bu
        || (addr == 0xFF40u && gb_is_cgb(gb)
            && ((gb->ppu.lcdc ^ value) & 0x10u))) {
        gb_bus_write(gb, addr, value);
        gb->ppu.wx_just_changed = addr == 0xFF4Bu ? 1u : 0u;
        gb->ppu.tile_sel_glitch = addr == 0xFF40u ? 1u : 0u;
        run_now(gb, 1u);
        gb->ppu.wx_just_changed = gb->ppu.tile_sel_glitch = 0u;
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

    gb_apu_address(gb, addr);
    gb_bus_sync(gb);
    /* The APU runs what it owes before a read of its registers (SameBoy
     * GB_apu_read(), Core/apu.c:1181): NR52's channel flags see a sweep
     * calculation that landed in this instruction. So it does before a
     * read of PCM12 and PCM34 (memory.c:637-646). */
    if ((addr >= 0xFF10u && addr <= 0xFF3Fu) || addr == 0xFF76u
        || addr == 0xFF77u)
        gb_apu_run(gb);
    value = cpu_read(gb, addr);
    m_cycle(gb);
    return value;
}

void gb_cpu_cycle_write(gb_cpu *cpu, uint16_t addr, uint8_t value)
{
    gb_apu_address(core_of(cpu), addr);
    write_m_cycle(core_of(cpu), addr, value);
}

/* SameBoy's cycle_no_access() only adds 4 pending clocks (D4): nothing
 * here needs the PPU caught up. */
void gb_cpu_cycle_no_access(gb_cpu *cpu)
{
    if (cpu->halted) /* HALT's first M-cycle, the one run here (dma.c) */
        gb_hdma_halted(core_of(cpu));
    m_cycle(core_of(cpu));
}

/* The halted CPU samples IF 2 clocks into the M-cycle, and a CGB's at
 * its start (cpu.h). */
uint8_t gb_cpu_cycle_halted(gb_cpu *cpu)
{
    gb_core_t *gb = core_of(cpu);
    uint8_t flags;
    unsigned at = gb_is_cgb(gb) ? 0u : 2u;

    gb_bus_sync(gb);
    run_now(gb, at);
    flags = gb->iflag;
    m_cycle_rest(gb, at);
    return flags;
}

/* The IDU's address matters for the OAM corruption bug only: with the PPU
 * caught up to the start of the M-cycle, a value in $FE00-$FEFF corrupts
 * as a write does, whatever the locks and the OAM DMA (SameBoy
 * cycle_oam_bug, sm83_cpu.c:326-333, and GB_trigger_oam_bug,
 * memory.c:93-108, which checks neither).
 *
 * The PPU is caught up whatever the address, as cycle_oam_bug applies
 * its pending clocks (:326-334): the clocks since the last frame are
 * counted by the stretch (ppu.c, gb_ppu_advance; display.c:1581), so a
 * frame that ends in the M-cycle before this one is 4 clocks old when it
 * starts, and the write that turns the LCD on sees them
 * (memory.c:1519-1524; phase-13.md, D31). */
void gb_cpu_cycle_idu(gb_cpu *cpu, uint16_t addr)
{
    gb_core_t *gb = core_of(cpu);

    gb_apu_address(gb, addr);
    gb_bus_sync(gb);
    if (in_oam_range(addr))
        gb_oam_bug_write(gb);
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

    gb_apu_address(gb, addr);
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
    gb_hdma_woken(gb);
    gb->dma_bus_tick = gb->ppu_tick; /* outside any advance */
    gb_dma_advance(gb, 4u);
}

/* gb.h's instruction callback, at SameBoy's execution callback point,
 * then a general transfer HDMA5 started, which SameBoy runs just before
 * that callback (GB_cpu_run, sm83_cpu.c:1704-1710). Every entry of a
 * trace reports the clock at its opcode's fetch, as SameBoy's frontends
 * read it, which count GB_run's time when an instruction ends; the
 * transfer's time follows the fetch, so it shows in the next entry on
 * both. */
void gb_cpu_opcode_fetched(gb_cpu *cpu, uint16_t pc, uint8_t opcode)
{
    gb_core_t *gb = core_of(cpu);

    if (gb->callbacks.instruction != NULL)
        gb->callbacks.instruction(gb->callbacks.user, pc, opcode);
    if (gb->dma.hdma.on)
        gb_hdma_run(gb);
}
