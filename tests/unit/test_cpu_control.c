/*
 * Unit tests for what SingleStepTests does not cover (docs/research/
 * phase-2.md, D2): interrupt dispatch, EI, DI, RETI, HALT and its exits,
 * the HALT bug, STOP's four branches and its wake-up, and illegal opcodes.
 *
 * The CPU runs on a flat fake memory, like the SingleStepTests one, that
 * also owns IE and IF (phase-2.md, D3): a test sets them, a write to $FFFF
 * or $FF0F lands on them, and every M-cycle is logged with its kind,
 * address and data. Each test states the trace, PC, IME and CPU flags it
 * expects and cites where that comes from. SameBoy line numbers refer to
 * Core/sm83_cpu.c at the commit the dossier pins (ea667ad7).
 *
 * These tests encode a reading of the sources, not the hardware; Mooneye's
 * ei_sequence, ei_timing, rapid_di_ei, halt_ime1_timing, reti_intr_timing
 * and intr_timing check that reading in phase 3 (phase-2.md, D2).
 */
#include "cpu.h"
#include "gbt.h"

#include <stddef.h>
#include <string.h>

#define MAX_LOG 32u

enum { READ = 1, WRITE, NO_ACCESS, IDU };

typedef struct entry {
    uint8_t kind;
    uint16_t addr; /* 0 for NO_ACCESS, which drives none */
    uint8_t data;  /* 0 for NO_ACCESS and IDU */
} entry;

/* The CPU is the first member, so the owner functions can convert the
 * gb_cpu pointer back into the machine (C17 6.7.2.1p15). */
typedef struct machine {
    gb_cpu cpu;
    uint8_t memory[0x10000];
    uint8_t ie;    /* IE, $FFFF */
    uint8_t iflag; /* IF, $FF0F, bits 4-0 */
    size_t count;  /* M-cycles since the last mark */
    entry log[MAX_LOG];
    /* gb_cpu_opcode_fetched() calls since the last mark, and the last
     * one's arguments and M-cycle (its value of count). */
    size_t fetched;
    uint16_t fetched_pc;
    uint8_t fetched_opcode;
    size_t fetched_at;
    /* Requests raised inside the next gb_cpu_cycle_halted() or
     * gb_cpu_cycle_dispatch_push(): before IF is sampled (early) or after
     * the dispatch's IF bit is cleared (late). */
    uint8_t raise_early;
    uint8_t raise_late;
    /* gb_cpu_woken() calls since the last mark, and the M-cycle of the
     * last one (its value of count). */
    size_t woken;
    size_t woken_at;
    /* JOYP's input lines P10-P13 as gb_cpu_joypad_lines() answers, $F with
     * none low; and the gb_cpu_div_reset() calls since the last mark, the
     * last one's held clocks and M-cycle (its value of count). */
    uint8_t lines;
    size_t div_resets;
    unsigned div_held;
    size_t div_reset_at;
} machine;

static machine m;

static machine *machine_of(gb_cpu *cpu)
{
    return (machine *)(void *)cpu;
}

static void record(machine *x, uint8_t kind, uint16_t addr, uint8_t data)
{
    if (x->count < MAX_LOG) {
        x->log[x->count].kind = kind;
        x->log[x->count].addr = addr;
        x->log[x->count].data = data;
    }
    x->count++;
}

uint8_t gb_cpu_cycle_read(gb_cpu *cpu, uint16_t addr)
{
    machine *x = machine_of(cpu);
    uint8_t value;

    if (addr == 0xFFFFu)
        value = x->ie;
    else if (addr == 0xFF0Fu)
        value = (uint8_t)(x->iflag | 0xE0u); /* bits 7-5 read 1 (Pan Docs) */
    else
        value = x->memory[addr];
    record(x, READ, addr, value);
    return value;
}

void gb_cpu_cycle_write(gb_cpu *cpu, uint16_t addr, uint8_t value)
{
    machine *x = machine_of(cpu);

    if (addr == 0xFFFFu)
        x->ie = value;
    else if (addr == 0xFF0Fu)
        x->iflag = (uint8_t)(value & 0x1Fu);
    else
        x->memory[addr] = value;
    record(x, WRITE, addr, value);
}

void gb_cpu_cycle_no_access(gb_cpu *cpu)
{
    record(machine_of(cpu), NO_ACCESS, 0, 0);
}

/* A halted M-cycle after the first: logged as one with no access, IF
 * sampled in its middle. */
uint8_t gb_cpu_cycle_halted(gb_cpu *cpu)
{
    machine *x = machine_of(cpu);
    uint8_t sampled;

    x->iflag = (uint8_t)(x->iflag | x->raise_early);
    sampled = x->iflag;
    x->iflag = (uint8_t)(x->iflag | x->raise_late);
    x->raise_early = 0u;
    x->raise_late = 0u;
    record(x, NO_ACCESS, 0, 0);
    return sampled;
}

void gb_cpu_cycle_idu(gb_cpu *cpu, uint16_t addr)
{
    record(machine_of(cpu), IDU, addr, 0);
}

uint8_t gb_cpu_interrupt_enable(gb_cpu *cpu)
{
    return machine_of(cpu)->ie;
}

uint8_t gb_cpu_interrupt_flags(gb_cpu *cpu)
{
    return machine_of(cpu)->iflag;
}

/* The PCL push: IF sampled before the write, which is logged as one, and
 * the request taken cleared after it. */
uint8_t gb_cpu_cycle_dispatch_push(gb_cpu *cpu, uint16_t addr, uint8_t value,
                                   uint8_t enabled)
{
    machine *x = machine_of(cpu);
    unsigned taken;

    x->iflag = (uint8_t)(x->iflag | x->raise_early);
    taken = (unsigned)enabled & x->iflag & 0x1Fu;
    taken &= ~taken + 1u;
    gb_cpu_cycle_write(cpu, addr, value);
    x->iflag = (uint8_t)((x->iflag & ~taken & 0x1Fu) | x->raise_late);
    x->raise_early = 0u;
    x->raise_late = 0u;
    return (uint8_t)taken;
}

void gb_cpu_woken(gb_cpu *cpu)
{
    machine *x = machine_of(cpu);

    x->woken++;
    x->woken_at = x->count;
}

uint8_t gb_cpu_joypad_lines(gb_cpu *cpu)
{
    return machine_of(cpu)->lines;
}

int gb_cpu_speed_switch(gb_cpu *cpu, int pause)
{
    (void)cpu;
    (void)pause;
    return 0;
}

void gb_cpu_div_reset(gb_cpu *cpu, unsigned held)
{
    machine *x = machine_of(cpu);

    x->div_resets++;
    x->div_held = held;
    x->div_reset_at = x->count;
}

void gb_cpu_opcode_fetched(gb_cpu *cpu, uint16_t pc, uint8_t opcode)
{
    machine *x = machine_of(cpu);

    x->fetched++;
    x->fetched_pc = pc;
    x->fetched_opcode = opcode;
    x->fetched_at = x->count;
}

/* --- Helpers -------------------------------------------------------------- */

/* A running CPU at pc with SP at $D000, the given code at pc, IE and IF. */
static void setup(uint16_t pc, const uint8_t *code, size_t len, uint8_t ime,
                  uint8_t ie, uint8_t iflag)
{
    size_t i;

    memset(&m, 0, sizeof m);
    m.cpu.pc = pc;
    m.cpu.sp = 0xD000u;
    m.cpu.ime = ime;
    m.ie = ie;
    m.iflag = iflag;
    m.lines = 0x0Fu;
    for (i = 0; i < len; i++)
        m.memory[(uint16_t)(pc + i)] = code[i];
}

/* Runs one gb_cpu_run() and returns its M-cycle count; the log then holds
 * exactly that call's cycles. */
static size_t run(void)
{
    m.count = 0;
    m.fetched = 0;
    m.woken = 0;
    m.div_resets = 0;
    gb_cpu_run(&m.cpu);
    return m.count;
}

static int is(size_t i, uint8_t kind, uint16_t addr, uint8_t data)
{
    return i < m.count && i < MAX_LOG && m.log[i].kind == kind
           && m.log[i].addr == addr && m.log[i].data == data;
}

/* At most one of halted, stopped and locked is set (phase-2.md, D8). */
static int flags_exclusive(void)
{
    return (unsigned)m.cpu.halted + m.cpu.stopped + m.cpu.locked <= 1u;
}

/* Checks the five M-cycles of a dispatch from pc with SP at sp and the
 * jump to vector (SameBoy GB_cpu_run, sm83_cpu.c:1653-1700; phase-2.md,
 * D5): the aborted fetch of [pc], an IDU cycle with pc + 1 on the bus
 * while PC is decremented back, an IDU cycle with SP on the bus, then PCH
 * at SP - 1 and PCL at SP - 2. The log starts at first. */
static void check_dispatch(gbt_ctx *t, size_t first, uint16_t pc, uint16_t sp,
                           uint16_t vector)
{
    GBT_CHECK(t, is(first, READ, pc, m.memory[pc]));
    GBT_CHECK(t, is(first + 1u, IDU, (uint16_t)(pc + 1u), 0));
    GBT_CHECK(t, is(first + 2u, IDU, sp, 0));
    GBT_CHECK(t,
              is(first + 3u, WRITE, (uint16_t)(sp - 1u), (uint8_t)(pc >> 8)));
    GBT_CHECK(
        t, is(first + 4u, WRITE, (uint16_t)(sp - 2u), (uint8_t)(pc & 0xFFu)));
    GBT_CHECK(t, m.cpu.pc == vector);
    GBT_CHECK(t, m.cpu.sp == (uint16_t)(sp - 2u));
    GBT_CHECK(t, m.cpu.ime == 0u);
}

/* --- Interrupt dispatch --------------------------------------------------- */

/* An enabled, requested interrupt with IME set is dispatched instead of
 * fetching the next instruction: 5 M-cycles, IME cleared, its IF bit
 * cleared, PC = $40 + 8 * bit (Pan Docs, "Interrupts", interrupt
 * handling; SameBoy GB_cpu_run, sm83_cpu.c:1653-1700). */
static void test_dispatch_trace(gbt_ctx *t)
{
    static const uint8_t code[] = {0x00};

    setup(0x1234u, code, 1u, 1u, 0x01u, 0x01u);
    GBT_CHECK(t, run() == 5u);
    check_dispatch(t, 0u, 0x1234u, 0xD000u, 0x0040u);
    GBT_CHECK(t, m.iflag == 0x00u);
}

/* Several pending: the lowest bit wins (VBlank, STAT, Timer, Serial,
 * Joypad) and only its IF bit is cleared (Pan Docs, "Interrupts",
 * interrupt priorities; SameBoy sm83_cpu.c:1683-1695). Requests that are
 * not enabled in IE are ignored. */
static void test_dispatch_priority(gbt_ctx *t)
{
    static const uint8_t code[] = {0x00};

    setup(0x1234u, code, 1u, 1u, 0x1Cu, 0x17u);
    GBT_CHECK(t, run() == 5u);
    check_dispatch(t, 0u, 0x1234u, 0xD000u, 0x0050u); /* Timer, bit 2 */
    GBT_CHECK(t, m.iflag == 0x13u);
}

/* IE is read after the PCH push (SameBoy sm83_cpu.c:1671-1672; Mooneye
 * ie_push; phase-2.md, D3 and D5). With SP at $0000 that push writes PCH
 * to IE at $FFFF, and the new IE decides: here PCH = $02 leaves no enabled
 * request, so the dispatch is cancelled to $0000, IF is untouched and IME
 * is still cleared (sm83_cpu.c:1696-1699). */
static void test_dispatch_cancelled_by_pch_push_on_ie(gbt_ctx *t)
{
    static const uint8_t code[] = {0x00};

    setup(0x0234u, code, 1u, 1u, 0x01u, 0x01u);
    m.cpu.sp = 0x0000u;
    GBT_CHECK(t, run() == 5u);
    check_dispatch(t, 0u, 0x0234u, 0x0000u, 0x0000u);
    GBT_CHECK(t, m.ie == 0x02u);
    GBT_CHECK(t, m.iflag == 0x01u);
}

/* Same mechanism, other outcome: PCH = $04 enables only Timer, so the new
 * IE redirects the dispatch from VBlank to Timer. */
static void test_dispatch_redirected_by_pch_push_on_ie(gbt_ctx *t)
{
    static const uint8_t code[] = {0x00};

    setup(0x0434u, code, 1u, 1u, 0x01u, 0x05u);
    m.cpu.sp = 0x0000u;
    GBT_CHECK(t, run() == 5u);
    check_dispatch(t, 0u, 0x0434u, 0x0000u, 0x0050u);
    GBT_CHECK(t, m.iflag == 0x01u);
}

/* The PCL push comes after IE was read, so landing on $FFFF (SP at $0001)
 * changes IE but not this dispatch (SameBoy sm83_cpu.c:1672-1681; Mooneye
 * ie_push). */
static void test_dispatch_not_cancelled_by_pcl_push_on_ie(gbt_ctx *t)
{
    static const uint8_t code[] = {0x00};

    setup(0x1200u, code, 1u, 1u, 0x01u, 0x01u);
    m.cpu.sp = 0x0001u;
    GBT_CHECK(t, run() == 5u);
    check_dispatch(t, 0u, 0x1200u, 0x0001u, 0x0040u);
    GBT_CHECK(t, m.ie == 0x00u);
    GBT_CHECK(t, m.iflag == 0x00u);
}

/* The request is taken in the PCL push's M-cycle, from IF as the owner
 * samples it there (cpu.h, gb_cpu_cycle_dispatch_push(); SameBoy
 * sm83_cpu.c:1674-1697; docs/research/phase-4.md, the CPU/IF change): a
 * request of higher priority raised before the sample redirects the
 * dispatch, one raised after it does not and stays pending. */
static void test_dispatch_takes_the_push_sample(gbt_ctx *t)
{
    static const uint8_t code[] = {0x00};

    setup(0x1234u, code, 1u, 1u, 0x06u, 0x04u);
    m.raise_early = 0x02u;
    GBT_CHECK(t, run() == 5u);
    check_dispatch(t, 0u, 0x1234u, 0xD000u, 0x0048u); /* STAT */
    GBT_CHECK(t, m.iflag == 0x04u);
    setup(0x1234u, code, 1u, 1u, 0x06u, 0x04u);
    m.raise_late = 0x02u;
    GBT_CHECK(t, run() == 5u);
    check_dispatch(t, 0u, 0x1234u, 0xD000u, 0x0050u); /* Timer */
    GBT_CHECK(t, m.iflag == 0x02u);
}

/* A second request from the source being dispatched survives when the
 * owner raises it after clearing the first (on DMG, in the last 2 clocks
 * of the M-cycle; SameBoy sm83_cpu.c:1689-1693). */
static void test_dispatch_keeps_a_late_second_request(gbt_ctx *t)
{
    static const uint8_t code[] = {0x00};

    setup(0x1234u, code, 1u, 1u, 0x02u, 0x02u);
    m.raise_late = 0x02u;
    GBT_CHECK(t, run() == 5u);
    check_dispatch(t, 0u, 0x1234u, 0xD000u, 0x0048u);
    GBT_CHECK(t, m.iflag == 0x02u);
}

/* With IME clear a pending interrupt is not dispatched: the instruction
 * runs (Pan Docs, "Interrupts", IME). */
static void test_no_dispatch_with_ime_clear(gbt_ctx *t)
{
    static const uint8_t code[] = {0x00};

    setup(0x1234u, code, 1u, 0u, 0x01u, 0x01u);
    GBT_CHECK(t, run() == 1u);
    GBT_CHECK(t, is(0u, READ, 0x1234u, 0x00u));
    GBT_CHECK(t, m.cpu.pc == 0x1235u);
    GBT_CHECK(t, m.iflag == 0x01u);
}

/* --- EI, DI, RETI --------------------------------------------------------- */

/* EI sets IME only after the next instruction: EI; NOP with a request
 * pending dispatches after the NOP, returning past it (Pan Docs,
 * "Interrupts", EI; SameBoy ei, sm83_cpu.c:1352-1358, and GB_cpu_run's
 * effective_ime, :1636-1640). */
static void test_ei_delay(gbt_ctx *t)
{
    static const uint8_t code[] = {0xFB, 0x00, 0x00}; /* EI; NOP; NOP */

    setup(0x0200u, code, sizeof code, 0u, 0x01u, 0x01u);
    GBT_CHECK(t, run() == 1u); /* EI */
    GBT_CHECK(t, m.cpu.ime == 0u && m.cpu.ime_toggle == 1u);
    GBT_CHECK(t, run() == 1u); /* NOP runs; IME becomes 1 */
    GBT_CHECK(t, is(0u, READ, 0x0201u, 0x00u));
    GBT_CHECK(t, m.cpu.ime == 1u && m.cpu.ime_toggle == 0u);
    GBT_CHECK(t, run() == 5u);
    check_dispatch(t, 0u, 0x0202u, 0xD000u, 0x0040u);
}

/* EI; EI does not restart the delay: the second EI sees IME already set
 * and does nothing, so the dispatch comes right after it (SameBoy ei sets
 * ime_toggle only when IME and ime_toggle are clear, sm83_cpu.c:1355). */
static void test_ei_ei_does_not_restart_the_delay(gbt_ctx *t)
{
    static const uint8_t code[] = {0xFB, 0xFB, 0x00}; /* EI; EI; NOP */

    setup(0x0200u, code, sizeof code, 0u, 0x01u, 0x01u);
    GBT_CHECK(t, run() == 1u);
    GBT_CHECK(t, run() == 1u);
    GBT_CHECK(t, m.cpu.ime == 1u && m.cpu.ime_toggle == 0u);
    GBT_CHECK(t, run() == 5u);
    check_dispatch(t, 0u, 0x0202u, 0xD000u, 0x0040u);
}

/* EI; DI: IME is set as DI starts and DI clears it at once, so nothing is
 * dispatched (SameBoy GB_cpu_run applies ime_toggle before the opcode,
 * :1637-1640, and di clears IME, :1345-1350). */
static void test_ei_di_cancels(gbt_ctx *t)
{
    static const uint8_t code[] = {0xFB, 0xF3, 0x00}; /* EI; DI; NOP */

    setup(0x0200u, code, sizeof code, 0u, 0x01u, 0x01u);
    GBT_CHECK(t, run() == 1u);
    GBT_CHECK(t, run() == 1u);
    GBT_CHECK(t, m.cpu.ime == 0u && m.cpu.ime_toggle == 0u);
    GBT_CHECK(t, run() == 1u);
    GBT_CHECK(t, is(0u, READ, 0x0202u, 0x00u));
    GBT_CHECK(t, m.cpu.pc == 0x0203u);
}

/* DI is not delayed: the instruction right after it is not interrupted
 * (SameBoy di, "DI is NOT delayed", sm83_cpu.c:1345-1350; Pan Docs,
 * "Interrupts", DI). */
static void test_di_is_immediate(gbt_ctx *t)
{
    static const uint8_t code[] = {0xF3, 0x00}; /* DI; NOP */

    setup(0x0200u, code, sizeof code, 1u, 0x01u, 0x00u);
    GBT_CHECK(t, run() == 1u);
    GBT_CHECK(t, m.cpu.ime == 0u);
    m.iflag = 0x01u; /* a request raised during DI */
    GBT_CHECK(t, run() == 1u);
    GBT_CHECK(t, is(0u, READ, 0x0201u, 0x00u));
}

/* RETI sets IME with no delay: a pending request is dispatched right after
 * it, before the instruction it returns to (SameBoy reti, sm83_cpu.c:
 * 1249-1253; GBCTR, RETI, IME <- 1 in its last M-cycle). */
static void test_reti_is_immediate(gbt_ctx *t)
{
    static const uint8_t code[] = {0xD9}; /* RETI */

    setup(0x0200u, code, 1u, 0u, 0x01u, 0x01u);
    m.memory[0xD000u] = 0x34u;
    m.memory[0xD001u] = 0x12u;
    GBT_CHECK(t, run() == 4u);
    GBT_CHECK(t, m.cpu.ime == 1u && m.cpu.pc == 0x1234u);
    GBT_CHECK(t, run() == 5u);
    check_dispatch(t, 0u, 0x1234u, 0xD002u, 0x0040u);
}

/* --- HALT ----------------------------------------------------------------- */

/* No request pending: the CPU halts. HALT is its fetch alone, 1 M-cycle:
 * SameBoy's untimed read of [PC] on entry is not emitted (phase-2.md, D6;
 * Pan Docs, "halt"; SameBoy halt, sm83_cpu.c:1032-1055). Each later call
 * is one M-cycle with no access (sm83_cpu.c:1629-1634). */
static void test_halt_halts(gbt_ctx *t)
{
    static const uint8_t code[] = {0x76, 0x00}; /* HALT; NOP */

    setup(0x0200u, code, sizeof code, 1u, 0x01u, 0x00u);
    GBT_CHECK(t, run() == 1u);
    GBT_CHECK(t, is(0u, READ, 0x0200u, 0x76u));
    GBT_CHECK(t, m.cpu.halted == 1u && m.cpu.pc == 0x0201u);
    GBT_CHECK(t, run() == 1u);
    GBT_CHECK(t, is(0u, NO_ACCESS, 0, 0));
    GBT_CHECK(t, m.cpu.halted == 1u && m.cpu.pc == 0x0201u);
    GBT_CHECK(t, flags_exclusive());
}

/* Halted with IME clear: an enabled request wakes the CPU without a
 * dispatch. The waking call is the halted M-cycle alone; the next call
 * fetches the instruction after HALT, and IF is left set (Pan Docs,
 * "halt"; SameBoy GB_cpu_run, "Wake up from HALT mode without calling
 * interrupt code", sm83_cpu.c:1642-1651). */
static void test_halt_exit_ime_clear(gbt_ctx *t)
{
    static const uint8_t code[] = {0x76, 0x00};

    setup(0x0200u, code, sizeof code, 0u, 0x01u, 0x00u);
    (void)run();
    GBT_CHECK(t, run() == 1u); /* still halted */
    m.iflag = 0x01u;
    GBT_CHECK(t, run() == 1u);
    GBT_CHECK(t, is(0u, NO_ACCESS, 0, 0));
    GBT_CHECK(t, m.cpu.halted == 0u && m.cpu.pc == 0x0201u);
    GBT_CHECK(t, run() == 1u);
    GBT_CHECK(t, is(0u, READ, 0x0201u, 0x00u));
    GBT_CHECK(t, m.iflag == 0x01u);
}

/* Halted with IME set: the request is dispatched in the same call, after
 * the halted M-cycle, and returns to the instruction after HALT (Pan
 * Docs, "halt"; SameBoy GB_cpu_run advances the halted cycle, :1632-1634,
 * then calls the interrupt, :1653-1700). */
static void test_halt_exit_ime_set(gbt_ctx *t)
{
    static const uint8_t code[] = {0x76, 0x00};

    setup(0x0200u, code, sizeof code, 1u, 0x01u, 0x00u);
    (void)run();
    m.iflag = 0x01u;
    GBT_CHECK(t, run() == 6u);
    GBT_CHECK(t, is(0u, NO_ACCESS, 0, 0));
    check_dispatch(t, 1u, 0x0201u, 0xD000u, 0x0040u);
    GBT_CHECK(t, m.cpu.halted == 0u);
}

/* After its first step a halted CPU samples the requests in the middle of
 * its M-cycle (SameBoy GB_cpu_run, sm83_cpu.c:1625-1633, DMG): a request
 * raised in the first half wakes it in that call, one raised in the second
 * half only in the next. The first step after HALT samples as it starts
 * (just_halted, :1053 and :1632). */
static void test_halt_samples_mid_cycle(gbt_ctx *t)
{
    static const uint8_t code[] = {0x76, 0x00};

    setup(0x0200u, code, sizeof code, 0u, 0x01u, 0x00u);
    (void)run();           /* HALT */
    m.raise_early = 0x01u; /* not raised: the first step samples first */
    GBT_CHECK(t, run() == 1u);
    GBT_CHECK(t, m.cpu.halted == 1u && m.raise_early == 0x01u);
    m.raise_early = 0x00u;
    m.raise_late = 0x01u;
    GBT_CHECK(t, run() == 1u);
    GBT_CHECK(t, m.cpu.halted == 1u); /* raised after the sample */
    GBT_CHECK(t, run() == 1u);
    GBT_CHECK(t, m.cpu.halted == 0u);

    setup(0x0200u, code, sizeof code, 0u, 0x01u, 0x00u);
    (void)run();
    (void)run();
    m.raise_early = 0x01u;
    GBT_CHECK(t, run() == 1u);
    GBT_CHECK(t, m.cpu.halted == 0u); /* raised before the sample */
}

/* HALT with IME set and a request already pending does not halt: PC is
 * moved back to the HALT, the interrupt is dispatched next and returns to
 * the HALT, which then runs again (Pan Docs, "halt"; SameBoy halt,
 * sm83_cpu.c:1039-1042). */
static void test_halt_with_ime_and_pending_returns_to_halt(gbt_ctx *t)
{
    static const uint8_t code[] = {0x76, 0x00};

    setup(0x0200u, code, sizeof code, 1u, 0x01u, 0x01u);
    m.cpu.ime = 0u;
    m.cpu.ime_toggle = 1u; /* EI ran last: IME is set as HALT starts */
    GBT_CHECK(t, run() == 1u);
    GBT_CHECK(t, m.cpu.halted == 0u && m.cpu.halt_bug == 0u);
    GBT_CHECK(t, m.cpu.pc == 0x0200u && m.cpu.ime == 1u);
    GBT_CHECK(t, run() == 5u);
    check_dispatch(t, 0u, 0x0200u, 0xD000u, 0x0040u);
}

/* EI; HALT with a request pending: the HALT runs with IME just set, so it
 * is the case above, and the routine returns to the HALT (Pan Docs,
 * "halt": "ei; halt" with a pending interrupt). */
static void test_ei_halt_returns_to_halt(gbt_ctx *t)
{
    static const uint8_t code[] = {0xFB, 0x76, 0x00}; /* EI; HALT; NOP */

    setup(0x0200u, code, sizeof code, 0u, 0x01u, 0x01u);
    GBT_CHECK(t, run() == 1u);
    GBT_CHECK(t, run() == 1u);
    GBT_CHECK(t, m.cpu.halted == 0u && m.cpu.pc == 0x0201u);
    GBT_CHECK(t, run() == 5u);
    check_dispatch(t, 0u, 0x0201u, 0xD000u, 0x0040u);
}

/* The HALT bug: HALT with IME clear and a request pending does not halt,
 * and the next opcode fetch does not increment PC, so the byte after HALT
 * runs twice (Pan Docs, "halt", HALT bug; SameBoy halt sets halt_bug,
 * sm83_cpu.c:1043-1046, consumed after the fetch, :1711-1714). */
static void test_halt_bug_runs_next_byte_twice(gbt_ctx *t)
{
    static const uint8_t code[] = {0x76, 0x3C, 0x00}; /* HALT; INC A; NOP */

    setup(0x0200u, code, sizeof code, 0u, 0x01u, 0x01u);
    GBT_CHECK(t, run() == 1u);
    GBT_CHECK(t, m.cpu.halted == 0u && m.cpu.halt_bug == 1u);
    GBT_CHECK(t, m.cpu.pc == 0x0201u);
    GBT_CHECK(t, run() == 1u);
    GBT_CHECK(t, is(0u, READ, 0x0201u, 0x3Cu));
    GBT_CHECK(t, m.cpu.halt_bug == 0u && m.cpu.pc == 0x0201u);
    GBT_CHECK(t, m.cpu.a == 0x01u);
    GBT_CHECK(t, run() == 1u);
    GBT_CHECK(t, is(0u, READ, 0x0201u, 0x3Cu));
    GBT_CHECK(t, m.cpu.pc == 0x0202u && m.cpu.a == 0x02u);
}

/* HALT; RST with the HALT bug: the RST's fetch leaves PC at the RST, so it
 * pushes its own address and the routine returns to the RST (Pan Docs,
 * "halt", HALT bug). No special case: it follows from the fetch above. */
static void test_halt_bug_rst_pushes_its_own_address(gbt_ctx *t)
{
    static const uint8_t code[] = {0x76, 0xCF}; /* HALT; RST $08 */

    setup(0x0200u, code, sizeof code, 0u, 0x01u, 0x01u);
    GBT_CHECK(t, run() == 1u);
    GBT_CHECK(t, run() == 4u);
    GBT_CHECK(t, is(0u, READ, 0x0201u, 0xCFu));
    GBT_CHECK(t, is(2u, WRITE, 0xCFFFu, 0x02u));
    GBT_CHECK(t, is(3u, WRITE, 0xCFFEu, 0x01u));
    GBT_CHECK(t, m.cpu.pc == 0x0008u && m.cpu.sp == 0xCFFEu);
}

/* --- STOP (phase-2.md, D7; phase-6.md, M5, M7, D4, D5, D11) -------------
 *
 * Pan Docs' chart ("Using the STOP Instruction") for DMG, as SameBoy's
 * stop() (sm83_cpu.c:385-452): whether a selected JOYP line is low and
 * whether a request is pending choose among STOP mode with the DIV reset
 * (2 bytes, or 1 with a request), HALT mode (2 bytes) and nothing (1
 * byte). The lines are $F with none low. */

/* No line low, no request: STOP is 2 bytes, its second byte read like an
 * operand, and the CPU enters STOP mode after resetting DIV; with IME
 * clear the reset signal is held 4 clocks more (SameBoy enter_stop_mode,
 * sm83_cpu.c:357-368; D11). Stopped, each call is one M-cycle with no
 * access, and an interrupt request does not wake it (Pan Docs: only a
 * P10-P13 line going low ends STOP; SameBoy GB_cpu_run, :1608-1619). */
static void test_stop_without_pending_is_two_bytes(gbt_ctx *t)
{
    static const uint8_t code[] = {0x10, 0x00};

    setup(0x0200u, code, sizeof code, 1u, 0x01u, 0x00u);
    GBT_CHECK(t, run() == 2u);
    GBT_CHECK(t, is(0u, READ, 0x0200u, 0x10u));
    GBT_CHECK(t, is(1u, READ, 0x0201u, 0x00u));
    GBT_CHECK(t, m.div_resets == 1u && m.div_held == 0u);
    GBT_CHECK(t, m.div_reset_at == 1u); /* before the second byte */
    GBT_CHECK(t, m.cpu.stopped == 1u && m.cpu.pc == 0x0202u);
    m.iflag = 0x01u;
    GBT_CHECK(t, run() == 1u);
    GBT_CHECK(t, is(0u, NO_ACCESS, 0, 0));
    GBT_CHECK(t, m.cpu.stopped == 1u && m.cpu.pc == 0x0202u);
    GBT_CHECK(t, m.woken == 0u && flags_exclusive());
}

/* With IME clear the CPU-side DIV reset is held 4 clocks more (SameBoy
 * enter_stop_mode, div_cycles = -4, sm83_cpu.c:360-362; D11). */
static void test_stop_ime_clear_holds_div_reset(gbt_ctx *t)
{
    static const uint8_t code[] = {0x10, 0x00};

    setup(0x0200u, code, sizeof code, 0u, 0x00u, 0x00u);
    GBT_CHECK(t, run() == 2u);
    GBT_CHECK(t, m.div_resets == 1u && m.div_held == 4u);
    GBT_CHECK(t, m.cpu.stopped == 1u);
}

/* A request pending, no line low: STOP is 1 byte, the second byte is not
 * read, and the CPU still enters STOP mode with the DIV reset (SameBoy
 * stop, sm83_cpu.c:398-410; Pan Docs' chart). */
static void test_stop_with_pending_is_one_byte(gbt_ctx *t)
{
    static const uint8_t code[] = {0x10, 0x00};

    setup(0x0200u, code, sizeof code, 0u, 0x01u, 0x01u);
    GBT_CHECK(t, run() == 1u);
    GBT_CHECK(t, is(0u, READ, 0x0200u, 0x10u));
    GBT_CHECK(t, m.div_resets == 1u);
    GBT_CHECK(t, m.cpu.stopped == 1u && m.cpu.pc == 0x0201u);
    GBT_CHECK(t, flags_exclusive());
}

/* A selected line low, no request: STOP is 2 bytes and leaves the CPU in
 * HALT mode, as HALT does (just_halted), with no DIV reset; SameBoy calls
 * leave_stop_mode there, which runs 4 clocks of OAM DMA (sm83_cpu.c:
 * 441-449, 370-382): gb_cpu_woken() (Pan Docs' chart; M5). */
static void test_stop_line_low_halts(gbt_ctx *t)
{
    static const uint8_t code[] = {0x10, 0x00};

    setup(0x0200u, code, sizeof code, 0u, 0x10u, 0x00u);
    m.lines = 0x0Eu;
    GBT_CHECK(t, run() == 2u);
    GBT_CHECK(t, is(1u, READ, 0x0201u, 0x00u));
    GBT_CHECK(t, m.div_resets == 0u);
    GBT_CHECK(t, m.woken == 1u && m.woken_at == 2u);
    GBT_CHECK(t, m.cpu.halted == 1u && m.cpu.just_halted == 1u);
    GBT_CHECK(t, m.cpu.stopped == 0u && m.cpu.pc == 0x0202u);
    GBT_CHECK(t, flags_exclusive());
}

/* A selected line low and a request pending: STOP is a 1-byte NOP, with no
 * DIV reset and no mode (Pan Docs' chart; SameBoy stop, sm83_cpu.c:
 * 398-410, 441-452). */
static void test_stop_line_low_pending_is_nop(gbt_ctx *t)
{
    static const uint8_t code[] = {0x10, 0x00};

    setup(0x0200u, code, sizeof code, 0u, 0x01u, 0x01u);
    m.lines = 0x07u;
    GBT_CHECK(t, run() == 1u);
    GBT_CHECK(t, m.div_resets == 0u && m.woken == 1u);
    GBT_CHECK(t, !m.cpu.stopped && !m.cpu.halted && m.cpu.pc == 0x0201u);
}

/* Stopped, a line going low wakes the CPU with IME clear and no request:
 * the stopped M-cycle, then the OAM DMA's 4 clocks (gb_cpu_woken(); SameBoy
 * leave_stop_mode, sm83_cpu.c:376-378) and 8 more clocks, unfrozen, before
 * the next instruction (GB_cpu_run, :1615-1617; M7, D5). */
static void test_stop_woken_by_line(gbt_ctx *t)
{
    static const uint8_t code[] = {0x10, 0x00, 0x00};

    setup(0x0200u, code, sizeof code, 0u, 0x00u, 0x00u);
    (void)run();
    GBT_CHECK(t, m.cpu.stopped == 1u);
    m.lines = 0x0Bu;
    GBT_CHECK(t, run() == 3u);
    GBT_CHECK(t, is(0u, NO_ACCESS, 0, 0));
    GBT_CHECK(t, is(1u, NO_ACCESS, 0, 0) && is(2u, NO_ACCESS, 0, 0));
    GBT_CHECK(t, m.woken == 1u && m.woken_at == 1u);
    GBT_CHECK(t, m.cpu.stopped == 0u && m.cpu.pc == 0x0202u);
    GBT_CHECK(t, m.div_resets == 0u && flags_exclusive());
    GBT_CHECK(t, run() == 1u && is(0u, READ, 0x0202u, 0x00u));
}

/* --- Illegal opcodes ------------------------------------------------------ */

/* Each of the eleven illegal opcodes hangs the CPU (Pan Docs, "CPU
 * Instruction Set"; SameBoy ill, sm83_cpu.c:346-351): the fetch, then
 * locked (phase-2.md, D8). Afterwards each call is one M-cycle with no
 * access and not even an enabled request with IME set wakes it. */
static void test_illegal_opcodes_lock(gbt_ctx *t)
{
    static const uint8_t illegal[] = {0xD3, 0xDB, 0xDD, 0xE3, 0xE4, 0xEB,
                                      0xEC, 0xED, 0xF4, 0xFC, 0xFD};
    size_t i;

    for (i = 0; i < sizeof illegal; i++) {
        setup(0x0200u, &illegal[i], 1u, 1u, 0x01u, 0x00u);
        GBT_CHECK(t, run() == 1u);
        GBT_CHECK(t, m.cpu.locked == 1u && m.cpu.pc == 0x0201u);
        m.iflag = 0x01u;
        GBT_CHECK(t, run() == 1u);
        GBT_CHECK(t, is(0u, NO_ACCESS, 0, 0));
        GBT_CHECK(t, m.cpu.locked == 1u && m.cpu.pc == 0x0201u);
        GBT_CHECK(t, m.iflag == 0x01u && m.cpu.sp == 0xD000u);
        GBT_CHECK(t, flags_exclusive());
    }
}

/* --- Opcode fetch report (phase-3.md, M9) --------------------------------- */

/* The owner learns of each instruction's opcode fetch once that read
 * M-cycle has ended and before the instruction's other M-cycles, with the
 * address it was read from: SameBoy's execution callback point (GB_cpu_run,
 * sm83_cpu.c:1704-1710), which gb.h's instruction callback promises. */
static void test_opcode_fetch_is_reported_after_its_cycle(gbt_ctx *t)
{
    static const uint8_t code[] = {0xFA, 0x00, 0xC0}; /* LD A,($C000) */

    setup(0x0200u, code, sizeof code, 0u, 0x00u, 0x00u);
    GBT_CHECK(t, run() == 4u);
    GBT_CHECK(t, m.fetched == 1u);
    GBT_CHECK(t, m.fetched_pc == 0x0200u && m.fetched_opcode == 0xFAu);
    GBT_CHECK(t, m.fetched_at == 1u);
}

/* Interrupt dispatch reads [PC] and aborts it (D5), and a halted CPU
 * fetches nothing: neither is an instruction, so neither is reported
 * (SameBoy reports only its "run mode" fetch). */
static void test_dispatch_and_halt_report_no_fetch(gbt_ctx *t)
{
    static const uint8_t code[] = {0x00};

    setup(0x1234u, code, 1u, 1u, 0x01u, 0x01u);
    GBT_CHECK(t, run() == 5u);
    GBT_CHECK(t, m.fetched == 0u);

    setup(0x1234u, code, 1u, 0u, 0x00u, 0x00u);
    m.cpu.halted = 1u;
    GBT_CHECK(t, run() == 1u);
    GBT_CHECK(t, m.fetched == 0u);
}

/* After the HALT bug the next fetch reads [PC] without incrementing PC, so
 * the byte runs twice and is reported twice from the same address
 * (SameBoy reports pc - 1 before undoing the increment). */
static void test_halt_bug_fetch_is_reported_twice(gbt_ctx *t)
{
    static const uint8_t code[] = {0x04}; /* INC B */

    setup(0x0300u, code, 1u, 0u, 0x00u, 0x00u);
    m.cpu.halt_bug = 1u;
    run();
    GBT_CHECK(t, m.fetched == 1u && m.fetched_pc == 0x0300u);
    run();
    GBT_CHECK(t, m.fetched == 1u && m.fetched_pc == 0x0300u);
    GBT_CHECK(t, m.cpu.b == 2u && m.cpu.pc == 0x0301u);
}

/* The owner hears when a request ends HALT or starts a dispatch, before
 * the dispatch's first M-cycle and after a halted CPU's M-cycle, and at
 * no other time: SameBoy runs one M-cycle of OAM DMA at both points
 * (GB_cpu_run, sm83_cpu.c:1640-1661; docs/research/phase-4.md, M10). */
static void test_owner_hears_the_wake(gbt_ctx *t)
{
    static const uint8_t code[] = {0x76, 0x00};
    static const uint8_t nop[] = {0x00};

    setup(0x0200u, code, sizeof code, 0u, 0x01u, 0x00u);
    (void)run(); /* HALT */
    GBT_CHECK(t, m.woken == 0u);
    GBT_CHECK(t, run() == 1u); /* still halted */
    GBT_CHECK(t, m.woken == 0u);
    m.iflag = 0x01u;
    GBT_CHECK(t, run() == 1u); /* woken, IME clear */
    GBT_CHECK(t, m.woken == 1u && m.woken_at == 1u);
    GBT_CHECK(t, run() == 1u); /* the NOP after HALT */
    GBT_CHECK(t, m.woken == 0u);

    setup(0x0200u, code, sizeof code, 1u, 0x01u, 0x00u);
    (void)run();
    m.iflag = 0x01u;
    GBT_CHECK(t, run() == 6u); /* woken and dispatched */
    GBT_CHECK(t, m.woken == 1u && m.woken_at == 1u);

    setup(0x1234u, nop, sizeof nop, 1u, 0x01u, 0x01u);
    GBT_CHECK(t, run() == 5u); /* dispatched, not halted */
    GBT_CHECK(t, m.woken == 1u && m.woken_at == 0u);
}

int main(void)
{
    static const gbt_case cases[] = {
        {"opcode fetch is reported after its cycle",
         test_opcode_fetch_is_reported_after_its_cycle},
        {"dispatch and HALT report no fetch",
         test_dispatch_and_halt_report_no_fetch},
        {"HALT bug fetch is reported twice",
         test_halt_bug_fetch_is_reported_twice},
        {"dispatch trace", test_dispatch_trace},
        {"dispatch priority", test_dispatch_priority},
        {"dispatch cancelled by PCH push on IE",
         test_dispatch_cancelled_by_pch_push_on_ie},
        {"dispatch redirected by PCH push on IE",
         test_dispatch_redirected_by_pch_push_on_ie},
        {"dispatch not cancelled by PCL push on IE",
         test_dispatch_not_cancelled_by_pcl_push_on_ie},
        {"dispatch takes the push sample", test_dispatch_takes_the_push_sample},
        {"dispatch keeps a late second request",
         test_dispatch_keeps_a_late_second_request},
        {"no dispatch with IME clear", test_no_dispatch_with_ime_clear},
        {"EI delay", test_ei_delay},
        {"EI; EI does not restart the delay",
         test_ei_ei_does_not_restart_the_delay},
        {"EI; DI cancels", test_ei_di_cancels},
        {"DI is immediate", test_di_is_immediate},
        {"RETI is immediate", test_reti_is_immediate},
        {"HALT halts", test_halt_halts},
        {"HALT exit with IME clear", test_halt_exit_ime_clear},
        {"HALT samples mid-cycle", test_halt_samples_mid_cycle},
        {"HALT exit with IME set", test_halt_exit_ime_set},
        {"owner hears the wake", test_owner_hears_the_wake},
        {"HALT with IME and pending returns to HALT",
         test_halt_with_ime_and_pending_returns_to_halt},
        {"EI; HALT returns to HALT", test_ei_halt_returns_to_halt},
        {"HALT bug runs next byte twice", test_halt_bug_runs_next_byte_twice},
        {"HALT bug: RST pushes its own address",
         test_halt_bug_rst_pushes_its_own_address},
        {"STOP without pending is two bytes",
         test_stop_without_pending_is_two_bytes},
        {"STOP with pending is one byte", test_stop_with_pending_is_one_byte},
        {"STOP with IME clear holds the DIV reset",
         test_stop_ime_clear_holds_div_reset},
        {"STOP with a line low halts", test_stop_line_low_halts},
        {"STOP with a line low and pending is a NOP",
         test_stop_line_low_pending_is_nop},
        {"STOP is woken by a line", test_stop_woken_by_line},
        {"illegal opcodes lock", test_illegal_opcodes_lock},
    };
    return gbt_run(cases, GBT_COUNT(cases));
}
