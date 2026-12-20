/*
 * cpu.h - contract between the SM83 CPU and the bus that carries its
 * memory accesses (docs/research/phase-1.md, D6).
 *
 * Phase 1 fixed this interface and the phase 2 dossier completed it
 * (docs/research/phase-2.md, D3, D4 and D8). Two parties implement it:
 *
 *   - The CPU implements gb_cpu_run().
 *   - Whoever owns the CPU implements the six gb_cpu_cycle_*() functions,
 *     the two interrupt inputs and the opcode fetch report: the system
 *     bus inside the core
 *     (phase 3), or the flat fake memory of the SingleStepTests runner
 *     (tests/sst/), which records every call.
 *
 * The two sides meet at link time, not through function pointers: the core
 * links the CPU with its bus, the test runner links the same CPU with its
 * fake memory. Every M-cycle therefore costs a direct call, as in SameBoy,
 * whose CPU calls cycle_read(), cycle_write(), cycle_no_access() and
 * cycle_oam_bug() on the whole system (Core/sm83_cpu.c); the names below
 * follow SameBoy's, with cycle_oam_bug() named after the unit that drives
 * the bus (the IDU) rather than after one of its effects.
 *
 * Timing: each gb_cpu_cycle_*() call is exactly one M-cycle (4 clocks on
 * DMG; Pan Docs, "CPU Instruction Set"). The bus implementation is where
 * the rest of the system is advanced by that M-cycle; the CPU never counts
 * time on its own. An instruction's length in M-cycles is thus the number
 * of calls it makes, and SingleStepTests checks that number, and every
 * address and data byte, cycle by cycle.
 *
 * Instruction boundary: gb_cpu_run() starts by fetching the opcode at PC
 * (one read cycle) and ends after the instruction's last M-cycle. On the
 * real SM83 that opcode fetch overlaps the last M-cycle of the previous
 * instruction (GBCTR, CPU chapter, fetch/execute overlap). Counting it at
 * the start of the instruction is how SameBoy's GB_cpu_run() and
 * SingleStepTests both slice the stream, so their per-instruction cycle
 * lists line up.
 */
#ifndef GB_CORE_CPU_H
#define GB_CORE_CPU_H

#include <stdint.h>

/*
 * Architectural state of the SM83. Registers are kept as separate bytes
 * so that no code depends on how a uint16_t pair is laid out in memory
 * (AGENTS.md, portability rule 4); 16-bit views are built with shifts.
 *
 * The fields below are the CPU's observable state: the SingleStepTests
 * runner, the CPU unit tests and tools/sameboy-compare read and write them,
 * and they keep these names and meanings. At most one of halted, stopped
 * and locked is set at a time (docs/research/phase-2.md, D8).
 */
typedef struct gb_cpu {
    uint8_t a, f; /* f: Z N H C in bits 7-4; bits 3-0 always read 0 */
    uint8_t b, c;
    uint8_t d, e;
    uint8_t h, l;
    uint16_t sp;
    uint16_t pc;
    uint8_t ime; /* interrupt master enable, 0 or 1 */
    /* 1 after EI while IME is still clear: IME becomes 1 once the next
     * instruction has run (Pan Docs, "Interrupts", EI). Same role as
     * SameBoy's ime_toggle; SingleStepTests calls it "ei". */
    uint8_t ime_toggle;
    /* 1 while HALT has stopped the CPU (Pan Docs, "halt"). Same role as
     * SameBoy's halted. SingleStepTests does not record it. */
    uint8_t halted;
    /* 1 for the first step after HALT: that step samples the requests as
     * it starts, the later ones in the middle of their M-cycle
     * (gb_cpu_cycle_halted()). Same role as SameBoy's just_halted. */
    uint8_t just_halted;
    /* 1 after HALT ran with IME clear and an interrupt pending: the CPU did
     * not halt, and the next opcode fetch reads [PC] without incrementing
     * PC, so that byte runs twice (Pan Docs, "halt", HALT bug). Consumed by
     * that fetch. Same role as SameBoy's halt_bug. */
    uint8_t halt_bug;
    /* 1 while STOP mode holds the CPU (Pan Docs, "Reducing Power
     * Consumption", STOP), until a selected JOYP line goes low (phase-6.md,
     * M7). Same role as SameBoy's stopped. */
    uint8_t stopped;
    /* 1 for the 8 clocks that follow the end of STOP mode, in which the
     * OAM DMA stays frozen while the timer and the PPU run (phase-6.md,
     * D15). SameBoy has no such state: it runs the DMA through them. */
    uint8_t waking;
    /* 1 after an illegal opcode ($D3 $DB $DD $E3 $E4 $EB $EC $ED $F4 $FC
     * $FD) hung the CPU (Pan Docs, "CPU Instruction Set"). Like halted, but
     * no interrupt wakes it. SameBoy clears IE instead; gb-c cannot, since
     * IE belongs to the owner (phase-2.md, D8). */
    uint8_t locked;
} gb_cpu;

/* --- Implemented by the CPU ---------------------------------------------- */

/* Runs one step through the cycle functions below, as one call of
 * SameBoy's GB_cpu_run() does: one instruction, opcode fetch included; or
 * one interrupt dispatch (5 M-cycles) when an enabled request is pending
 * and IME is set; or, while halted, stopped or locked, one M-cycle with no
 * access (gb_cpu_cycle_halted() for a halted one after its first step),
 * since such a CPU finishes no instruction. A halted CPU that an
 * enabled request wakes with IME set dispatches it in the same call, after
 * that M-cycle (phase-2.md, D5-D8). */
void gb_cpu_run(gb_cpu *cpu);

/* --- Implemented by the CPU's owner (bus or fake memory) ----------------- */

/* One M-cycle reading addr; returns the byte on the data bus. */
uint8_t gb_cpu_cycle_read(gb_cpu *cpu, uint16_t addr);

/* One M-cycle writing value to addr. */
void gb_cpu_cycle_write(gb_cpu *cpu, uint16_t addr, uint8_t value);

/* One M-cycle with no memory access in which only the ALU works: JP nn,
 * RET, RETI, RET cc, ADD HL,rr, ADD SP,e, LD HL,SP+e, and each M-cycle of a
 * halted, stopped or locked CPU. SameBoy's cycle_no_access() leaves the
 * address bus as it was; GBCTR puts $0000 on it. Neither is in
 * $FE00-$FEFF, so the difference cannot be seen (phase-2.md, D4). */
void gb_cpu_cycle_no_access(gb_cpu *cpu);

/* One M-cycle of a halted CPU after the first, with no memory access;
 * returns IF (bits 4-0) as the CPU samples it 2 clocks into the M-cycle.
 * On DMG a halted CPU looks at the requests in the middle of each M-cycle
 * but the first, so a request raised in the first half wakes it one
 * M-cycle earlier than one raised in the second (SameBoy GB_cpu_run,
 * sm83_cpu.c:1625-1633; docs/research/phase-4.md, M8; Mooneye
 * halt_ime1_timing2-GS, di_timing-GS). A CGB's looks at them at the
 * start of the M-cycle (:1625, 1632). An owner with nothing that raises
 * requests mid-cycle returns IF as it is. */
uint8_t gb_cpu_cycle_halted(gb_cpu *cpu);

/* One M-cycle with no memory access in which the IDU (increment/decrement
 * unit) drives addr on the address bus: rr for INC rr and DEC rr, SP for
 * the internal cycle of PUSH, CALL, RST and interrupt dispatch, HL for
 * LD SP,HL, PC for JR and for the second cycle of interrupt dispatch
 * (GBCTR, instruction tables; SameBoy's cycle_oam_bug(); docboy's IDU).
 * The bus needs addr for the DMG OAM corruption bug (phase 5), which it
 * applies from the cycle kind, never from the opcode (phase-2.md, D4). */
void gb_cpu_cycle_idu(gb_cpu *cpu, uint16_t addr);

/*
 * Interrupt inputs (phase-2.md, D3). IE and IF live with the owner, not in
 * the CPU; the CPU reads them without spending an M-cycle, as SameBoy reads
 * gb->interrupt_enable and io_registers[GB_IO_IF] directly. Interrupt
 * dispatch reads IE after pushing PCH and IF only in the M-cycle that
 * pushes PCL (SameBoy, sm83_cpu.c:1672-1697): a PCH push onto $FFFF can
 * cancel the dispatch and a PCL push cannot (Mooneye ie_push).
 */

/* IE ($FFFF). */
uint8_t gb_cpu_interrupt_enable(gb_cpu *cpu);

/* IF ($FF0F), bits 4-0: the pending requests. */
uint8_t gb_cpu_interrupt_flags(gb_cpu *cpu);

/* The last M-cycle of interrupt dispatch: writes value (PCL) to addr as
 * gb_cpu_cycle_write() does and takes the request of highest priority,
 * the lowest bit (Pan Docs, "Interrupts"), of `enabled` (IE as read after
 * the PCH push) and IF as the owner samples it in this M-cycle; that IF
 * bit is cleared inside the M-cycle. Returns the request's bit as a mask,
 * or 0 when none is left. On DMG IF is sampled as the write lands, before
 * it when the write is to IF itself, and the bit is cleared 2 clocks into
 * the M-cycle, so a second request from the same source survives only
 * from then on (SameBoy GB_cpu_run, sm83_cpu.c:1674-1697, and
 * cycle_write_if, :96-111; docs/research/phase-4.md, the CPU/IF change).
 * An owner with nothing that raises requests mid-cycle samples IF before
 * the write and clears the bit after it. */
uint8_t gb_cpu_cycle_dispatch_push(gb_cpu *cpu, uint16_t addr, uint8_t value,
                                   uint8_t enabled);

/* A pending request ends HALT with IME clear, or starts an interrupt
 * dispatch (halted or not), before the dispatch's first M-cycle; or STOP
 * leaves STOP mode, or takes a branch with a JOYP line low, after its
 * last M-cycle (SameBoy leave_stop_mode, "TODO: verify this", sm83_cpu.c:
 * 370-382; phase-6.md, M7). SameBoy
 * runs one M-cycle of OAM DMA there, which a halted CPU had frozen
 * (GB_cpu_run, sm83_cpu.c:1640-1661, "TODO: verify the timing!";
 * docs/research/phase-4.md, M10). It costs no M-cycle. A halted CPU is
 * still halted during the call: SameBoy's PPU runs the halted M-cycle to
 * its end with the CPU halted (:1625-1634). Owners with no DMA implement
 * it empty. */
void gb_cpu_woken(gb_cpu *cpu);

/*
 * STOP (docs/research/phase-6.md, M5, M7, D4, D5). The CPU asks its owner
 * for JOYP's input lines and drives the DIV reset; while stopped the owner
 * freezes what counts clocks, the CPU's cpu->stopped telling it so.
 */

/* JOYP's input lines P10-P13 in bits 3-0, low where a selected button is
 * pressed, $F with none low (Pan Docs, "Joypad Input"), as they stand at
 * the end of the M-cycles run so far. STOP's branch and its wake-up read
 * them (SameBoy stop and GB_cpu_run read io_registers[GB_IO_JOYP] & $F
 * after flushing their clocks, sm83_cpu.c:385-397, 1608-1614). Costs no
 * M-cycle. */
uint8_t gb_cpu_joypad_lines(gb_cpu *cpu);

/* STOP mode is entered: the CPU resets DIV as a write to it does (Pan
 * Docs, "Reducing Power Consumption"; a falling edge of the timer's bit
 * increments TIMA, "Timer Obscure Behaviour"), and holds the reset signal
 * `held` clocks more, which keeps the counter at 0 that long once it runs
 * again (SameBoy enter_stop_mode, sm83_cpu.c:357-362; D11). Costs no
 * M-cycle. */
void gb_cpu_div_reset(gb_cpu *cpu, unsigned held);

/* STOP has entered STOP mode with no JOYP line low, its last M-cycle
 * run: 1 if the owner starts a speed switch instead (a CGB with KEY1's
 * bit 0 set; Pan Docs, "FF4D - KEY1/SPD"), and the CPU then leaves STOP
 * mode at once. With `pause`, no request pending, the CPU goes on into
 * HALT mode, and the owner clears cpu->halted when the switch's pause
 * has passed (SameBoy stop, sm83_cpu.c:408-452). Costs no M-cycle.
 * Owners with no speed switch return 0. */
int gb_cpu_speed_switch(gb_cpu *cpu, int pause);

/*
 * Opcode fetch report (docs/research/phase-3.md, M9). Called once the read
 * M-cycle that fetched an instruction's opcode has ended and before the
 * instruction's other M-cycles, with the address it was read from: the
 * point of SameBoy's execution callback (GB_cpu_run, sm83_cpu.c:1704-1710),
 * where gb.h's instruction callback fires. It costs no M-cycle. Interrupt
 * dispatch, whose read of [PC] is aborted, and a halted, stopped or locked
 * CPU report nothing. Owners with no use for it implement it empty.
 */
void gb_cpu_opcode_fetched(gb_cpu *cpu, uint16_t pc, uint8_t opcode);

#endif /* GB_CORE_CPU_H */
