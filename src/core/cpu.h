/*
 * cpu.h - contract between the SM83 CPU and the bus that carries its
 * memory accesses (docs/research/phase-1.md, D6).
 *
 * Phase 1 fixes this interface; the CPU behind it is phase 2. Two parties
 * implement it:
 *
 *   - The CPU implements gb_cpu_run().
 *   - Whoever owns the CPU implements the three gb_cpu_cycle_*() functions:
 *     the system bus inside the core (phase 3), or the flat fake memory of
 *     the SingleStepTests runner (tests/sst/), which records every call.
 *
 * The two sides meet at link time, not through function pointers: the core
 * links the CPU with its bus, the test runner links the same CPU with its
 * fake memory. Every M-cycle therefore costs a direct call, as in SameBoy,
 * whose CPU calls cycle_read(), cycle_write() and cycle_no_access() on the
 * whole system (Core/sm83_cpu.c); the names below follow SameBoy's.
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
 * Phase 2 may add internal fields (the current opcode, the HALT bug...).
 * The fields below are the CPU's observable state: the SingleStepTests
 * runner and tools/sameboy-compare read and write them, and they keep
 * these names and meanings.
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
} gb_cpu;

/* --- Implemented by the CPU ---------------------------------------------- */

/* Runs one instruction, opcode fetch included, through the cycle functions
 * below; while halted, runs one M-cycle instead, since a halted CPU never
 * finishes an instruction. Each call is one step of SameBoy's GB_cpu_run(),
 * which behaves the same way. */
void gb_cpu_run(gb_cpu *cpu);

/* --- Implemented by the CPU's owner (bus or fake memory) ----------------- */

/* One M-cycle reading addr; returns the byte on the data bus. */
uint8_t gb_cpu_cycle_read(gb_cpu *cpu, uint16_t addr);

/* One M-cycle writing value to addr. */
void gb_cpu_cycle_write(gb_cpu *cpu, uint16_t addr, uint8_t value);

/* One M-cycle with no memory access (internal ALU or IDU work). addr is
 * the value the CPU drives on the address bus during that cycle: rr for
 * INC rr and DEC rr, SP for the internal cycle of PUSH, CALL and RST, HL
 * for LD SP,HL (GBCTR, instruction tables; SameBoy's cycle_oam_bug()). The
 * bus needs it for the DMG OAM corruption bug (phase 4b). Where GBCTR and
 * SameBoy disagree on the value (GBCTR's $0000 cycles), the phase 2
 * dossier decides. */
void gb_cpu_cycle_no_access(gb_cpu *cpu, uint16_t addr);

#endif /* GB_CORE_CPU_H */
