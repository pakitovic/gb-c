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
 * steps (timers_run, timing.c:297-322). Offsets before the M-cycle starts
 * (SameBoy's READ_NEW and the palette cases) are not needed yet.
 */
#include "core.h"

/* The CPU is the core's first member (core.h). */
static gb_core_t *core_of(gb_cpu *cpu)
{
    return (gb_core_t *)(void *)cpu;
}

/* --- Memory map (Pan Docs, "Memory Map"; GBCTR, memory map appendix) ----- */

/* $FF00-$FF7F. Only the registers phases 3 and 4 build are mapped; every
 * other address, including the joypad, OAM DMA, APU and wave RAM registers
 * until their phases, is driven by nothing and reads $FF, because the internal
 * bus is precharged at the start of each M-cycle (GBCTR, "Undriven bus
 * values"; D5). */
static uint8_t read_io(const gb_core_t *gb, uint8_t reg)
{
    switch (reg) {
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
    case 0x40: case 0x41: case 0x42: case 0x43: case 0x44: case 0x45:
    case 0x47: case 0x48: case 0x49: case 0x4A: case 0x4B:
        return gb_ppu_read(gb, reg);
    default:
        return 0xFFu;
    }
}

static void write_io(gb_core_t *gb, uint8_t reg, uint8_t value)
{
    switch (reg) {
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
    case 0x40: case 0x41: case 0x42: case 0x43: case 0x44: case 0x45:
    case 0x47: case 0x48: case 0x49: case 0x4A: case 0x4B:
        gb_ppu_write(gb, reg, value);
        break;
    default:
        break; /* nothing listens (D5) */
    }
}

/* $FE00-$FEFF (M7). On DMG a read is blocked by either OAM lock and reads
 * $FF (SameBoy read_high_memory, memory.c:548-560); $FEA0-$FEFF, past the
 * 160 bytes of OAM, reads $00 when not blocked (Pan Docs, "FEA0-FEFF
 * range"; SameBoy GB_read_oam, memory.c:502, DMG-B). The OAM corruption
 * these accesses trigger is phase 5's. */
static uint8_t read_oam(const gb_core_t *gb, uint16_t addr)
{
    if (gb_ppu_locks(gb) & (GB_LOCK_OAM_READ | GB_LOCK_OAM_WRITE))
        return 0xFFu;
    return addr < 0xFEA0u ? gb->oam[addr - 0xFE00u] : 0x00u;
}

uint8_t gb_bus_read(const gb_core_t *gb, uint16_t addr)
{
    if (addr < 0x8000u)
        return gb_cart_read(&gb->cart, addr);
    if (addr < 0xA000u) /* VRAM: a locked read is $FF (M7) */
        return (gb_ppu_locks(gb) & GB_LOCK_VRAM_READ)
                   ? 0xFFu : gb->vram[addr - 0x8000u];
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

void gb_bus_write(gb_core_t *gb, uint16_t addr, uint8_t value)
{
    if (addr < 0x8000u)
        gb_cart_write(&gb->cart, addr, value);
    else if (addr < 0xA000u) {
        if (!(gb_ppu_locks(gb) & GB_LOCK_VRAM_WRITE))
            gb->vram[addr - 0x8000u] = value;
    } else if (addr < 0xC000u)
        gb_cart_write(&gb->cart, addr, value);
    else if (addr < 0xFE00u)
        gb->wram[addr & 0x1FFFu] = value;
    else if (addr < 0xFEA0u) {
        if (!(gb_ppu_locks(gb) & GB_LOCK_OAM_WRITE))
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

/* The rest of the system after one M-cycle (D4), of which the PPU has
 * already run `done` clocks. */
static void m_cycle_rest(gb_core_t *gb, unsigned done)
{
    gb->clocks += 4u;
    gb_timer_m_cycle(gb);
    gb_ppu_advance(gb, 4u - done);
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
 *     hack" (sm83_cpu.c:135-141), is not copied (D8).
 * Every other write lands as the M-cycle starts (GB_CONFLICT_READ_OLD),
 * LYC included. */
static void write_m_cycle(gb_core_t *gb, uint16_t addr, uint8_t value)
{
    if (addr == 0xFF0Fu) {
        gb_ppu_advance(gb, 1u);
        gb_bus_write(gb, addr, value);
        m_cycle_rest(gb, 1u);
    } else if (addr == 0xFF41u) {
        gb_bus_write(gb, addr, 0xFFu);
        gb_ppu_advance(gb, 1u);
        gb_bus_write(gb, addr, value);
        m_cycle_rest(gb, 1u);
    } else {
        gb_bus_write(gb, addr, value);
        m_cycle(gb);
    }
}

/* --- The CPU's owner (src/core/cpu.h) ------------------------------------- */

uint8_t gb_cpu_cycle_read(gb_cpu *cpu, uint16_t addr)
{
    gb_core_t *gb = core_of(cpu);
    uint8_t value = gb_bus_read(gb, addr);

    m_cycle(gb);
    return value;
}

void gb_cpu_cycle_write(gb_cpu *cpu, uint16_t addr, uint8_t value)
{
    write_m_cycle(core_of(cpu), addr, value);
}

/* SameBoy's cycle_no_access() only adds 4 pending clocks (D4). */
void gb_cpu_cycle_no_access(gb_cpu *cpu)
{
    m_cycle(core_of(cpu));
}

/* The halted CPU samples IF 2 clocks into the M-cycle (cpu.h). */
uint8_t gb_cpu_cycle_halted(gb_cpu *cpu)
{
    gb_core_t *gb = core_of(cpu);
    uint8_t flags;

    gb_ppu_advance(gb, 2u);
    flags = gb->iflag;
    m_cycle_rest(gb, 2u);
    return flags;
}

/* The IDU's address matters for the OAM corruption bug only (phase 5). */
void gb_cpu_cycle_idu(gb_cpu *cpu, uint16_t addr)
{
    (void)addr;
    m_cycle(core_of(cpu));
}

uint8_t gb_cpu_interrupt_enable(gb_cpu *cpu)
{
    return core_of(cpu)->ie;
}

uint8_t gb_cpu_interrupt_flags(gb_cpu *cpu)
{
    return core_of(cpu)->iflag;
}

void gb_cpu_clear_interrupt_flag(gb_cpu *cpu, uint8_t bit)
{
    gb_core_t *gb = core_of(cpu);

    gb->iflag = (uint8_t)(gb->iflag & ~(1u << bit) & 0x1Fu);
}

/* gb.h's instruction callback, at SameBoy's execution callback point. */
void gb_cpu_opcode_fetched(gb_cpu *cpu, uint16_t pc, uint8_t opcode)
{
    gb_core_t *gb = core_of(cpu);

    if (gb->callbacks.instruction != NULL)
        gb->callbacks.instruction(gb->callbacks.user, pc, opcode);
}
