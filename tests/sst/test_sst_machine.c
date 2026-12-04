/*
 * Unit tests for the SingleStepTests fake machine: the owner side of the
 * CPU contract in src/core/cpu.h, as the phase 2 dossier fixes it
 * (docs/research/phase-2.md, D3, D4 and D8). The machine is what the CPU
 * is measured against, so each owner function must do exactly what the
 * dossier says for SingleStepTests and nothing more.
 */
#include "gbt.h"
#include "sst.h"

#include <string.h>

static sst_machine machine;

static void reset(void)
{
    memset(&machine, 0, sizeof machine);
}

/* D4: an ALU-only cycle is one M-cycle with no access and no address. */
static void test_no_access_is_one_cycle_without_access(gbt_ctx *t)
{
    reset();
    gb_cpu_cycle_no_access(&machine.cpu);
    GBT_CHECK(t, machine.cycle_count == 1u);
    GBT_CHECK(t, machine.cycles[0].kind == SST_CYCLE_NO_ACCESS);
    GBT_CHECK(t, machine.cycles[0].has_addr == 0u);
    GBT_CHECK(t, machine.cycles[0].has_data == 0u);
}

/* D4: an IDU cycle is one M-cycle with no access whose address is the
 * value the IDU drives on the bus. SingleStepTests records "---" for it
 * too, so the runner keeps the address for reports only. */
static void test_idu_is_one_cycle_carrying_its_address(gbt_ctx *t)
{
    reset();
    gb_cpu_cycle_idu(&machine.cpu, 0xFE42u);
    GBT_CHECK(t, machine.cycle_count == 1u);
    GBT_CHECK(t, machine.cycles[0].kind == SST_CYCLE_NO_ACCESS);
    GBT_CHECK(t, machine.cycles[0].has_addr == 1u);
    GBT_CHECK(t, machine.cycles[0].addr == 0xFE42u);
    GBT_CHECK(t, machine.cycles[0].has_data == 0u);
}

/* D3: SingleStepTests assumes no interrupt is ever dispatched (it ignores
 * initial.ie), so IE and IF read 0 whatever the flat RAM holds at $FFFF
 * and $FF0F, and reading them costs no M-cycle. */
static void test_interrupt_inputs_read_zero_without_a_cycle(gbt_ctx *t)
{
    reset();
    machine.memory[0xFFFFu] = 0x1Fu;
    machine.memory[0xFF0Fu] = 0x1Fu;
    GBT_CHECK(t, gb_cpu_interrupt_enable(&machine.cpu) == 0u);
    GBT_CHECK(t, gb_cpu_interrupt_flags(&machine.cpu) == 0u);
    GBT_CHECK(t, machine.cycle_count == 0u);
}

/* D3: with IF fixed at 0 the dispatch push takes no request: it is one
 * plain write M-cycle, and $FF0F in the flat RAM is plain memory, not
 * IF, so no bit of it is cleared. */
static void test_dispatch_push_takes_nothing(gbt_ctx *t)
{
    reset();
    machine.memory[0xFF0Fu] = 0x1Fu;
    GBT_CHECK(t, gb_cpu_cycle_dispatch_push(&machine.cpu, 0xC000u, 0x12u,
                                            0x1Fu) == 0u);
    GBT_CHECK(t, machine.memory[0xC000u] == 0x12u);
    GBT_CHECK(t, machine.memory[0xFF0Fu] == 0x1Fu);
    GBT_CHECK(t, machine.cycle_count == 1u);
    GBT_CHECK(t, machine.cycles[0].kind == SST_CYCLE_WRITE);
}

/* D8: every case starts with the CPU running, never halted, stopped,
 * locked or owing a HALT bug from the previous case. */
static void test_case_starts_with_clear_cpu_flags(gbt_ctx *t)
{
    sst_case c;

    memset(&c, 0, sizeof c);
    strcpy(c.name, "flags are cleared");
    reset();
    machine.cpu.halted = 1u;
    machine.cpu.halt_bug = 1u;
    machine.cpu.stopped = 1u;
    machine.cpu.locked = 1u;
    /* The empty CPU fails the case; only the loaded state matters here. */
    (void)sst_run_case(&machine, &c, 0u, NULL);
    GBT_CHECK(t, machine.cpu.halted == 0u);
    GBT_CHECK(t, machine.cpu.halt_bug == 0u);
    GBT_CHECK(t, machine.cpu.stopped == 0u);
    GBT_CHECK(t, machine.cpu.locked == 0u);
}

int main(void)
{
    static const gbt_case cases[] = {
        {"no_access is one cycle without access",
         test_no_access_is_one_cycle_without_access},
        {"idu is one cycle carrying its address",
         test_idu_is_one_cycle_carrying_its_address},
        {"interrupt inputs read zero without a cycle",
         test_interrupt_inputs_read_zero_without_a_cycle},
        {"dispatch push takes nothing",
         test_dispatch_push_takes_nothing},
        {"case starts with clear cpu flags",
         test_case_starts_with_clear_cpu_flags},
    };
    return gbt_run(cases, GBT_COUNT(cases));
}
