/*
 * Test double for the runner's own tests: a CPU that knows nothing but the
 * one-M-cycle opcode fetch of NOP (Pan Docs, "CPU Instruction Set": NOP,
 * 1 M-cycle). It is not an SM83: it treats every opcode as NOP. It exists
 * so that hand-written cases can show that the runner reports pass when
 * the CPU's state and bus activity match, and fail when any one of them
 * differs (tests/sst/synthetic/).
 */
#include "cpu.h"

void gb_cpu_run(gb_cpu *cpu)
{
    (void)gb_cpu_cycle_read(cpu, cpu->pc);
    cpu->pc = (uint16_t)(cpu->pc + 1u);
}
