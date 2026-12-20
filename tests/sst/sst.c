#include "sst.h"

#include <string.h>

/* --- Parsing -------------------------------------------------------------- */

static int key_is(const char *s, size_t len, const char *name)
{
    return len == strlen(name) && memcmp(s, name, len) == 0;
}

static int parse_u8(sst_json *j, uint8_t *out)
{
    uint32_t v;
    if (!sst_json_uint(j, 0xFFu, &v))
        return 0;
    *out = (uint8_t)v;
    return 1;
}

static int parse_u16(sst_json *j, uint16_t *out)
{
    uint32_t v;
    if (!sst_json_uint(j, 0xFFFFu, &v))
        return 0;
    *out = (uint16_t)v;
    return 1;
}

static int parse_flag(sst_json *j, uint8_t *out)
{
    uint32_t v;
    if (!sst_json_uint(j, 1u, &v))
        return 0;
    *out = (uint8_t)v;
    return 1;
}

/* "ram": [[address, value], ...] */
static int parse_ram(sst_json *j, sst_state *s)
{
    size_t entries = 0;

    if (!sst_json_expect(j, '['))
        return 0;
    while (sst_json_more(j, ']', &entries)) {
        sst_ram *r;
        if (entries > SST_MAX_RAM)
            return sst_json_fail(j, "too many ram entries");
        r = &s->ram[entries - 1u];
        if (!sst_json_expect(j, '[') || !parse_u16(j, &r->addr)
            || !sst_json_expect(j, ',') || !parse_u8(j, &r->value)
            || !sst_json_expect(j, ']'))
            return 0;
    }
    s->ram_count = entries;
    return sst_json_ok(j);
}

/* Bits recording which members of a state object were present. */
#define S_A   0x0001u
#define S_F   0x0002u
#define S_B   0x0004u
#define S_C   0x0008u
#define S_D   0x0010u
#define S_E   0x0020u
#define S_H   0x0040u
#define S_L   0x0080u
#define S_SP  0x0100u
#define S_PC  0x0200u
#define S_IME 0x0400u
#define S_RAM 0x0800u
#define S_ALL 0x0FFFu
#define S_EI  0x1000u
#define S_IE  0x2000u

static int parse_state(sst_json *j, sst_state *s)
{
    size_t members = 0;
    unsigned seen = 0;

    memset(s, 0, sizeof *s);
    if (!sst_json_expect(j, '{'))
        return 0;
    while (sst_json_more(j, '}', &members)) {
        const char *k;
        size_t n;
        unsigned bit;
        int ok;
        uint8_t ignored;

        if (!sst_json_key(j, &k, &n))
            return 0;
        if (key_is(k, n, "a")) {
            bit = S_A;
            ok = parse_u8(j, &s->a);
        } else if (key_is(k, n, "f")) {
            bit = S_F;
            ok = parse_u8(j, &s->f);
        } else if (key_is(k, n, "b")) {
            bit = S_B;
            ok = parse_u8(j, &s->b);
        } else if (key_is(k, n, "c")) {
            bit = S_C;
            ok = parse_u8(j, &s->c);
        } else if (key_is(k, n, "d")) {
            bit = S_D;
            ok = parse_u8(j, &s->d);
        } else if (key_is(k, n, "e")) {
            bit = S_E;
            ok = parse_u8(j, &s->e);
        } else if (key_is(k, n, "h")) {
            bit = S_H;
            ok = parse_u8(j, &s->h);
        } else if (key_is(k, n, "l")) {
            bit = S_L;
            ok = parse_u8(j, &s->l);
        } else if (key_is(k, n, "sp")) {
            bit = S_SP;
            ok = parse_u16(j, &s->sp);
        } else if (key_is(k, n, "pc")) {
            bit = S_PC;
            ok = parse_u16(j, &s->pc);
        } else if (key_is(k, n, "ime")) {
            bit = S_IME;
            ok = parse_flag(j, &s->ime);
        } else if (key_is(k, n, "ei")) {
            bit = S_EI;
            ok = parse_flag(j, &s->ime_toggle);
        } else if (key_is(k, n, "ie")) {
            /* Present in every initial state with a random 0 or 1 and
             * never in a final one; the README says to ignore it. IE
             * itself is the byte at 0xFFFF of the flat RAM. */
            bit = S_IE;
            ok = parse_flag(j, &ignored);
        } else if (key_is(k, n, "ram")) {
            bit = S_RAM;
            ok = parse_ram(j, s);
        } else
            return sst_json_fail(j, "unknown state member");

        if (!ok)
            return 0;
        if (seen & bit)
            return sst_json_fail(j, "duplicate state member");
        seen |= bit;
    }
    if (!sst_json_ok(j))
        return 0;
    if ((seen & S_ALL) != S_ALL)
        return sst_json_fail(j, "missing state member");
    return 1;
}

/* One cycles entry: [address or null, data or null, "pins"]. */
static int parse_cycle(sst_json *j, sst_cycle *cy)
{
    const char *pins;
    size_t n;

    memset(cy, 0, sizeof *cy);
    if (!sst_json_expect(j, '['))
        return 0;
    if (!sst_json_null(j)) {
        if (!parse_u16(j, &cy->addr))
            return 0;
        cy->has_addr = 1;
    }
    if (!sst_json_expect(j, ','))
        return 0;
    if (!sst_json_null(j)) {
        if (!parse_u8(j, &cy->data))
            return 0;
        cy->has_data = 1;
    }
    if (!sst_json_expect(j, ',') || !sst_json_string(j, &pins, &n))
        return 0;
    if (key_is(pins, n, "r-m"))
        cy->kind = SST_CYCLE_READ;
    else if (key_is(pins, n, "-wm"))
        cy->kind = SST_CYCLE_WRITE;
    else if (key_is(pins, n, "---"))
        cy->kind = SST_CYCLE_NO_ACCESS;
    else
        return sst_json_fail(j, "unknown bus pin state");
    return sst_json_expect(j, ']');
}

int sst_parse_case(sst_json *j, sst_case *c)
{
    size_t members = 0;
    unsigned seen = 0;

    memset(c, 0, sizeof *c);
    if (!sst_json_expect(j, '{'))
        return 0;
    while (sst_json_more(j, '}', &members)) {
        const char *k;
        size_t n;
        unsigned bit;

        if (!sst_json_key(j, &k, &n))
            return 0;
        if (key_is(k, n, "name")) {
            const char *s;
            size_t len;
            bit = 1u;
            if (!sst_json_string(j, &s, &len))
                return 0;
            if (len >= SST_NAME_MAX)
                len = SST_NAME_MAX - 1u;
            memcpy(c->name, s, len);
            c->name[len] = '\0';
        } else if (key_is(k, n, "initial")) {
            bit = 2u;
            if (!parse_state(j, &c->initial))
                return 0;
        } else if (key_is(k, n, "final")) {
            bit = 4u;
            if (!parse_state(j, &c->final))
                return 0;
        } else if (key_is(k, n, "cycles")) {
            size_t count = 0;
            bit = 8u;
            if (!sst_json_expect(j, '['))
                return 0;
            while (sst_json_more(j, ']', &count)) {
                if (count > SST_MAX_CYCLES)
                    return sst_json_fail(j, "too many cycles");
                if (!parse_cycle(j, &c->cycles[count - 1u]))
                    return 0;
            }
            c->cycle_count = count;
        } else {
            return sst_json_fail(j, "unknown case member");
        }
        if (!sst_json_ok(j))
            return 0;
        if (seen & bit)
            return sst_json_fail(j, "duplicate case member");
        seen |= bit;
    }
    if (!sst_json_ok(j))
        return 0;
    if (seen != 15u)
        return sst_json_fail(j, "missing case member");
    return 1;
}

/* --- Fake machine: the cycle functions of src/core/cpu.h ------------------ */

static sst_machine *machine_of(gb_cpu *cpu)
{
    /* cpu is the first member of sst_machine (C17 6.7.2.1p15). */
    return (sst_machine *)(void *)cpu;
}

/* has_addr is 0 for an ALU-only cycle, which drives no address (D4). */
static void record(sst_machine *m, uint8_t kind, uint8_t has_addr,
                   uint16_t addr, uint8_t data)
{
    if (m->cycle_count < SST_MAX_CYCLES) {
        sst_cycle *cy = &m->cycles[m->cycle_count];
        cy->kind = kind;
        cy->addr = addr;
        cy->data = data;
        cy->has_addr = has_addr;
        cy->has_data = (uint8_t)(kind != SST_CYCLE_NO_ACCESS);
    }
    m->cycle_count++;
}

uint8_t gb_cpu_cycle_read(gb_cpu *cpu, uint16_t addr)
{
    sst_machine *m = machine_of(cpu);
    uint8_t value = m->memory[addr];
    record(m, SST_CYCLE_READ, 1u, addr, value);
    return value;
}

void gb_cpu_cycle_write(gb_cpu *cpu, uint16_t addr, uint8_t value)
{
    sst_machine *m = machine_of(cpu);
    m->memory[addr] = value;
    record(m, SST_CYCLE_WRITE, 1u, addr, value);
}

void gb_cpu_cycle_no_access(gb_cpu *cpu)
{
    record(machine_of(cpu), SST_CYCLE_NO_ACCESS, 0u, 0, 0);
}

/* A halted M-cycle after the first: no access, and IF reads 0 here as in
 * gb_cpu_interrupt_flags() below. */
uint8_t gb_cpu_cycle_halted(gb_cpu *cpu)
{
    record(machine_of(cpu), SST_CYCLE_NO_ACCESS, 0u, 0, 0);
    return 0;
}

void gb_cpu_cycle_idu(gb_cpu *cpu, uint16_t addr)
{
    /* The address is recorded for reports, never compared: SingleStepTests
     * gives "---" for every cycle with no access and repeats the last
     * address there (see cycle_matches()). */
    record(machine_of(cpu), SST_CYCLE_NO_ACCESS, 1u, addr, 0);
}

/*
 * Interrupt inputs (phase-2.md, D3). SingleStepTests assumes no interrupt
 * is ever dispatched: it ignores initial.ie, and $FFFF and $FF0F are plain
 * RAM in its cases. IE and IF therefore read 0, so the CPU never dispatches
 * and HALT always halts. The dispatch push is never reached; it would be
 * an ordinary write that takes no request.
 */
uint8_t gb_cpu_interrupt_enable(gb_cpu *cpu)
{
    (void)cpu;
    return 0;
}

uint8_t gb_cpu_interrupt_flags(gb_cpu *cpu)
{
    (void)cpu;
    return 0;
}

uint8_t gb_cpu_cycle_dispatch_push(gb_cpu *cpu, uint16_t addr, uint8_t value,
                                   uint8_t enabled)
{
    (void)enabled;
    gb_cpu_cycle_write(cpu, addr, value);
    return 0;
}

/* SingleStepTests has no OAM DMA. */
void gb_cpu_woken(gb_cpu *cpu)
{
    (void)cpu;
}

/* SingleStepTests does not run STOP (10.json; phase-2.md, D7), and has no
 * joypad or timer: no line low, nothing to reset. */
uint8_t gb_cpu_joypad_lines(gb_cpu *cpu)
{
    (void)cpu;
    return 0x0Fu;
}

int gb_cpu_speed_switch(gb_cpu *cpu, int pause)
{
    (void)cpu;
    (void)pause;
    return 0;
}

void gb_cpu_div_reset(gb_cpu *cpu, unsigned held)
{
    (void)cpu;
    (void)held;
}

/* SingleStepTests has no instruction boundary event to compare. */
void gb_cpu_opcode_fetched(gb_cpu *cpu, uint16_t pc, uint8_t opcode)
{
    (void)cpu;
    (void)pc;
    (void)opcode;
}

/* --- Running and comparing ------------------------------------------------ */

static void load(sst_machine *m, const sst_state *s)
{
    size_t i;

    /* Every case starts from the same zeroed machine, so one case can never
     * leak memory or CPU state into the next. */
    memset(m, 0, sizeof *m);
    m->cpu.a = s->a;
    m->cpu.f = s->f;
    m->cpu.b = s->b;
    m->cpu.c = s->c;
    m->cpu.d = s->d;
    m->cpu.e = s->e;
    m->cpu.h = s->h;
    m->cpu.l = s->l;
    m->cpu.sp = s->sp;
    m->cpu.pc = s->pc;
    m->cpu.ime = s->ime;
    m->cpu.ime_toggle = s->ime_toggle;
    for (i = 0; i < s->ram_count; i++)
        m->memory[s->ram[i].addr] = s->ram[i].value;
}

typedef struct checker {
    const char *name;
    FILE *report;
    unsigned long mismatches;
} checker;

static void mismatch(checker *k)
{
    if (k->mismatches == 0 && k->report != NULL)
        fprintf(k->report, "FAIL %s\n", k->name);
    k->mismatches++;
}

static void check_u16(checker *k, const char *what, unsigned expected,
                      unsigned actual, int width)
{
    if (expected == actual)
        return;
    mismatch(k);
    if (k->report != NULL)
        fprintf(k->report, "  %s: expected %0*X, got %0*X\n", what, width,
                expected, width, actual);
}

static const char *kind_name(uint8_t kind)
{
    switch (kind) {
    case SST_CYCLE_READ:
        return "read";
    case SST_CYCLE_WRITE:
        return "write";
    default:
        return "no access";
    }
}

static void print_cycle(FILE *f, const sst_cycle *cy)
{
    fprintf(f, "%s", kind_name(cy->kind));
    if (cy->kind == SST_CYCLE_NO_ACCESS && !cy->has_addr)
        return; /* an ALU-only cycle drives no address */
    if (cy->has_addr)
        fprintf(f, " %04X", (unsigned)cy->addr);
    else
        fprintf(f, " ????");
    if (cy->kind == SST_CYCLE_NO_ACCESS)
        return;
    if (cy->has_data)
        fprintf(f, "=%02X", (unsigned)cy->data);
    else
        fprintf(f, "=??");
}

/*
 * What a cycles entry pins down. For reads and writes: the kind, the
 * address and the data. For "---" cycles only the kind: the README says the
 * bus is then disconnected from the CPU and the file repeats the last
 * address "for convenience", so those values are not CPU behaviour.
 */
static int cycle_matches(const sst_cycle *expected, const sst_cycle *actual)
{
    if (expected->kind != actual->kind)
        return 0;
    if (expected->kind == SST_CYCLE_NO_ACCESS)
        return 1;
    if (expected->has_addr && expected->addr != actual->addr)
        return 0;
    if (expected->has_data && expected->data != actual->data)
        return 0;
    return 1;
}

static void check_cycles(checker *k, const sst_case *c, const sst_machine *m)
{
    size_t i;
    size_t recorded =
        m->cycle_count < SST_MAX_CYCLES ? m->cycle_count : SST_MAX_CYCLES;
    size_t n = c->cycle_count > recorded ? c->cycle_count : recorded;

    if (m->cycle_count != c->cycle_count) {
        mismatch(k);
        if (k->report != NULL)
            fprintf(k->report, "  M-cycles: expected %lu, got %lu\n",
                    (unsigned long)c->cycle_count,
                    (unsigned long)m->cycle_count);
    }
    for (i = 0; i < n; i++) {
        const sst_cycle *e = i < c->cycle_count ? &c->cycles[i] : NULL;
        const sst_cycle *a = i < recorded ? &m->cycles[i] : NULL;
        if (e != NULL && a != NULL && cycle_matches(e, a))
            continue;
        mismatch(k);
        if (k->report != NULL) {
            fprintf(k->report, "  M-cycle %lu: expected ", (unsigned long)i);
            if (e != NULL)
                print_cycle(k->report, e);
            else
                fprintf(k->report, "none");
            fprintf(k->report, ", got ");
            if (a != NULL)
                print_cycle(k->report, a);
            else
                fprintf(k->report, "none");
            fprintf(k->report, "\n");
        }
    }
}

int sst_run_case(sst_machine *m, const sst_case *c, unsigned exceptions,
                 FILE *report)
{
    const sst_state *x = &c->final;
    const gb_cpu *cpu = &m->cpu;
    checker k;
    size_t i;

    k.name = c->name;
    k.report = report;
    k.mismatches = 0;

    load(m, &c->initial);
    gb_cpu_run(&m->cpu);
    /* A halted CPU spends one M-cycle with no access per gb_cpu_run(), as
     * each halted GB_cpu_run() in SameBoy. SingleStepTests records HALT with
     * two of them, where Ares' generator cut its idle() loop, so the CPU is
     * stepped up to the case's length and the whole log is compared
     * (docs/research/phase-2.md, D6). The cases never raise an interrupt
     * (D3), so nothing wakes it in between. */
    while (m->cpu.halted && m->cycle_count < c->cycle_count)
        gb_cpu_run(&m->cpu);

    check_u16(&k, "a", x->a, cpu->a, 2);
    check_u16(&k, "f", x->f, cpu->f, 2);
    check_u16(&k, "b", x->b, cpu->b, 2);
    check_u16(&k, "c", x->c, cpu->c, 2);
    check_u16(&k, "d", x->d, cpu->d, 2);
    check_u16(&k, "e", x->e, cpu->e, 2);
    check_u16(&k, "h", x->h, cpu->h, 2);
    check_u16(&k, "l", x->l, cpu->l, 2);
    check_u16(&k, "sp", x->sp, cpu->sp, 4);
    check_u16(&k, "pc", x->pc, cpu->pc, 4);
    check_u16(&k, "ime", x->ime, cpu->ime, 1);
    /* Ares sets "ei" after EI even when IME is already 1; SameBoy only sets
     * ime_toggle when IME is clear. With IME set the toggle cannot be
     * observed, so the exception skips only those cases. */
    if (!((exceptions & SST_EXCEPT_EI_WITH_IME_SET) && c->initial.ime))
        check_u16(&k, "ime_toggle (ei)", x->ime_toggle, cpu->ime_toggle, 1);
    for (i = 0; i < x->ram_count; i++) {
        char what[16];
        snprintf(what, sizeof what, "ram[%04X]", (unsigned)x->ram[i].addr);
        check_u16(&k, what, x->ram[i].value, m->memory[x->ram[i].addr], 2);
    }
    if (!(exceptions & SST_EXCEPT_CYCLES))
        check_cycles(&k, c, m);
    return k.mismatches == 0;
}
