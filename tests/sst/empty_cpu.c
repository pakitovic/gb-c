/*
 * The empty CPU: the phase 1 stand-in for the SM83 of phase 2. It runs no
 * M-cycle and changes no register, so the SingleStepTests runner must
 * report every case as failed: each case expects at least the opcode fetch.
 * Phase 2 replaces this file with the real CPU (src/core/cpu.c).
 */
#include "cpu.h"

void gb_cpu_run(gb_cpu *cpu)
{
    (void)cpu;
}
