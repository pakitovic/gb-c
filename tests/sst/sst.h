/*
 * sst: SingleStepTests SM83 cases and the flat fake machine that runs them
 * (docs/research/phase-1.md, D6).
 *
 * A case holds an initial CPU and RAM state, the state expected after one
 * instruction, and the bus activity expected in each M-cycle. The machine
 * is a CPU over 64 KiB of flat RAM, with no I/O registers and no memory
 * map, as the tests assume (SingleStepTests sm83 README). It implements the
 * owner side of src/core/cpu.h: it records every M-cycle, and its interrupt
 * inputs read 0 (docs/research/phase-2.md, D3).
 */
#ifndef SST_H
#define SST_H

#include "cpu.h"
#include "sst_json.h"

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

/* Bounds of what one case may hold. The pinned files need at most 5 RAM
 * entries and 6 M-cycles per case; a larger case is a parse error. */
#define SST_MAX_RAM    16u
#define SST_MAX_CYCLES 16u
#define SST_NAME_MAX   64u

/* Kinds of M-cycle, from the R, W and MREQ pins of each cycles entry:
 * "r-m" is a read, "-wm" a write and "---" a cycle with no access. */
#define SST_CYCLE_READ      1u
#define SST_CYCLE_WRITE     2u
#define SST_CYCLE_NO_ACCESS 3u

typedef struct sst_ram {
    uint16_t addr;
    uint8_t value;
} sst_ram;

typedef struct sst_state {
    uint8_t a, f, b, c, d, e, h, l;
    uint16_t sp, pc;
    uint8_t ime;
    uint8_t ime_toggle; /* the files' "ei"; 0 when absent */
    size_t ram_count;
    sst_ram ram[SST_MAX_RAM];
} sst_state;

typedef struct sst_cycle {
    uint16_t addr;
    uint8_t data;
    uint8_t kind;     /* SST_CYCLE_* */
    uint8_t has_addr; /* 0 when the file gives null (not compared), or
                       * for an ALU-only cycle, which drives none */
    uint8_t has_data; /* 0 when the file gives null: not compared */
} sst_cycle;

typedef struct sst_case {
    char name[SST_NAME_MAX];
    sst_state initial;
    sst_state final;
    size_t cycle_count;
    sst_cycle cycles[SST_MAX_CYCLES];
} sst_case;

/* Parses one case object. */
int sst_parse_case(sst_json *j, sst_case *c);

/* The fake machine. The CPU is the first member, so the cycle functions can
 * convert the gb_cpu pointer they receive back into the machine (C17
 * 6.7.2.1p15). */
typedef struct sst_machine {
    gb_cpu cpu;
    uint8_t memory[0x10000];
    size_t cycle_count; /* M-cycles run; may exceed SST_MAX_CYCLES */
    sst_cycle cycles[SST_MAX_CYCLES];
} sst_machine;

/*
 * Documented exceptions: fields SingleStepTests records as Ares models them
 * rather than as GBCTR, Pan Docs and SameBoy describe the hardware
 * (docs/research/phase-1.md, D6). The list is closed; tests/sst/
 * CMakeLists.txt names the opcode files each one applies to and why.
 */
#define SST_EXCEPT_EI_WITH_IME_SET 0x1u /* skip "ei" when IME was already 1 */
#define SST_EXCEPT_CYCLES          0x2u /* skip the M-cycle log */

/* Loads the initial state, runs gb_cpu_run() once (and again while the CPU
 * is halted, up to the case's M-cycle count) and compares the result,
 * minus the fields the exceptions mask (SST_EXCEPT_*) removes. Returns 1 if
 * the case passes. Every mismatch is described on report when it is not
 * NULL. */
int sst_run_case(sst_machine *m, const sst_case *c, unsigned exceptions,
                 FILE *report);

#endif /* SST_H */
