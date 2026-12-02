/*
 * The empty CPU: the phase 1 stand-in for the SM83 of phase 2. It runs no
 * M-cycle and changes no register, so the SingleStepTests runner must
 * report every case as failed: each case expects at least the opcode fetch.
 * The runner now measures the real CPU (src/core/cpu.c); this stand-in
 * still backs the runner self-test that an empty CPU fails every case.
 */
#include "cpu.h"

void gb_cpu_run(gb_cpu *cpu)
{
    (void)cpu;
}
