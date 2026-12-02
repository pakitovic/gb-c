/*
 * cpu.c - the SM83 CPU (docs/research/phase-2.md).
 *
 * Structure (phase-2.md, D1): gb_cpu_run() fetches one opcode and calls
 * its handler from a 256-entry table, as SameBoy's GB_cpu_run() does with
 * opcodes[] (Core/sm83_cpu.c). A handler covers a whole family and
 * decodes its registers from the opcode's bit fields, which is how the
 * SM83 encodes them (Pan Docs, "CPU Instruction Set"; GBCTR, opcode
 * tables): for example LD r,r' is 01 ddd sss, with B C D E H L (HL) A as
 * register numbers 0-7.
 *
 * Timing: every memory access is one call to gb_cpu_cycle_*() and every
 * call is one M-cycle (src/core/cpu.h). Handlers make exactly the calls of
 * GBCTR's instruction tables, in their order, and never count time.
 *
 * Arithmetic is done in unsigned int and masked back to 8 or 16 bits, so
 * that integer promotion never reaches a signed overflow or a shift of a
 * signed value (AGENTS.md, portability rule 3).
 */
#include "cpu.h"

typedef void opcode_handler(gb_cpu *cpu, uint8_t opcode);

/* --- Register file ------------------------------------------------------- */

static uint16_t get_hl(const gb_cpu *cpu)
{
    return (uint16_t)((unsigned)cpu->h << 8 | cpu->l);
}

static void set_hl(gb_cpu *cpu, uint16_t value)
{
    cpu->h = (uint8_t)(value >> 8);
    cpu->l = (uint8_t)(value & 0xFFu);
}

/* The 8-bit register numbered n (0-7) in an opcode's bit field: B C D E H
 * L (HL) A. Number 6 is the byte at HL, not a register; handlers that
 * accept it call read_r() and write_r(), which spend its M-cycle. */
static uint8_t *reg8(gb_cpu *cpu, unsigned n)
{
    switch (n) {
    case 0: return &cpu->b;
    case 1: return &cpu->c;
    case 2: return &cpu->d;
    case 3: return &cpu->e;
    case 4: return &cpu->h;
    case 5: return &cpu->l;
    default: return &cpu->a; /* 7; 6 never reaches here */
    }
}

static uint8_t read_r(gb_cpu *cpu, unsigned n)
{
    if (n == 6)
        return gb_cpu_cycle_read(cpu, get_hl(cpu));
    return *reg8(cpu, n);
}

static void write_r(gb_cpu *cpu, unsigned n, uint8_t value)
{
    if (n == 6)
        gb_cpu_cycle_write(cpu, get_hl(cpu), value);
    else
        *reg8(cpu, n) = value;
}

/* --- Operand fetch --------------------------------------------------------- */

/* Reads the byte at PC as an operand: one read M-cycle, PC + 1. */
static uint8_t read_pc(gb_cpu *cpu)
{
    uint8_t value = gb_cpu_cycle_read(cpu, cpu->pc);
    cpu->pc = (uint16_t)(cpu->pc + 1u);
    return value;
}

/* Reads a 16-bit operand, low byte first (Pan Docs, "CPU Instruction
 * Set": n16 is little-endian): two read M-cycles. */
static uint16_t read_pc16(gb_cpu *cpu)
{
    unsigned low = read_pc(cpu);
    unsigned high = read_pc(cpu);
    return (uint16_t)(high << 8 | low);
}

/* --- Handlers: 8-bit loads (Pan Docs, "CPU Instruction Set", "Load
 * instructions"; GBCTR, "8-bit load instructions") ------------------------ */

/* An opcode whose family is not implemented yet: it only fetches. Its
 * SingleStepTests files are listed as pending (phase-2.md, D10), and the
 * handler goes away once every family is in the table. */
static void unimplemented(gb_cpu *cpu, uint8_t opcode)
{
    (void)cpu;
    (void)opcode;
}

/* NOP: the fetch is the whole instruction, 1 M-cycle. */
static void nop(gb_cpu *cpu, uint8_t opcode)
{
    (void)cpu;
    (void)opcode;
}

/* LD r,r' (01 ddd sss): 1 M-cycle, or 2 when r or r' is (HL), whose
 * access is the second M-cycle. 01 110 110 is HALT, not LD (HL),(HL). */
static void ld_r_r(gb_cpu *cpu, uint8_t opcode)
{
    write_r(cpu, (opcode >> 3) & 7u, read_r(cpu, opcode & 7u));
}

/* LD r,n (00 ddd 110): the operand read, then for (HL) the write. */
static void ld_r_n(gb_cpu *cpu, uint8_t opcode)
{
    write_r(cpu, (opcode >> 3) & 7u, read_pc(cpu));
}

/* The address of the indirect loads 00 pp0 010 (LD (rr),A) and 00 pp1 010
 * (LD A,(rr)): pp = BC, DE, HL+, HL-. For HL+ and HL- the IDU steps HL
 * in the same M-cycle as the access, with the old HL on the bus (GBCTR,
 * LD (HL+),A and LD A,(HL-)). */
static uint16_t indirect_address(gb_cpu *cpu, uint8_t opcode)
{
    uint16_t hl;

    switch ((opcode >> 4) & 3u) {
    case 0: return (uint16_t)((unsigned)cpu->b << 8 | cpu->c);
    case 1: return (uint16_t)((unsigned)cpu->d << 8 | cpu->e);
    case 2:
        hl = get_hl(cpu);
        set_hl(cpu, (uint16_t)(hl + 1u));
        return hl;
    default:
        hl = get_hl(cpu);
        set_hl(cpu, (uint16_t)(hl - 1u));
        return hl;
    }
}

/* LD (BC),A, LD (DE),A, LD (HL+),A, LD (HL-),A: 2 M-cycles. */
static void ld_drr_a(gb_cpu *cpu, uint8_t opcode)
{
    gb_cpu_cycle_write(cpu, indirect_address(cpu, opcode), cpu->a);
}

/* LD A,(BC), LD A,(DE), LD A,(HL+), LD A,(HL-): 2 M-cycles. */
static void ld_a_drr(gb_cpu *cpu, uint8_t opcode)
{
    cpu->a = gb_cpu_cycle_read(cpu, indirect_address(cpu, opcode));
}

/* LDH (n),A (E0) and LDH A,(n) (F0): the operand read, then the access
 * at $FF00 + n; 3 M-cycles. Bit 4 of the opcode gives the direction. */
static void ldh_n(gb_cpu *cpu, uint8_t opcode)
{
    uint16_t addr = (uint16_t)(0xFF00u | read_pc(cpu));

    if (opcode & 0x10u)
        cpu->a = gb_cpu_cycle_read(cpu, addr);
    else
        gb_cpu_cycle_write(cpu, addr, cpu->a);
}

/* LDH (C),A (E2) and LDH A,(C) (F2): the access at $FF00 + C; 2 M-cycles. */
static void ldh_c(gb_cpu *cpu, uint8_t opcode)
{
    uint16_t addr = (uint16_t)(0xFF00u | cpu->c);

    if (opcode & 0x10u)
        cpu->a = gb_cpu_cycle_read(cpu, addr);
    else
        gb_cpu_cycle_write(cpu, addr, cpu->a);
}

/* LD (nn),A (EA) and LD A,(nn) (FA): two operand reads, then the access;
 * 4 M-cycles. */
static void ld_nn_a(gb_cpu *cpu, uint8_t opcode)
{
    uint16_t addr = read_pc16(cpu);

    if (opcode & 0x10u)
        cpu->a = gb_cpu_cycle_read(cpu, addr);
    else
        gb_cpu_cycle_write(cpu, addr, cpu->a);
}

/* --- Decoding ------------------------------------------------------------ */

#define U unimplemented

static opcode_handler *const opcodes[256] = {
    /* 0x00 */
    nop,    U,      ld_drr_a, U,     U,      U,      ld_r_n, U,
    U,      U,      ld_a_drr, U,     U,      U,      ld_r_n, U,
    /* 0x10 */
    U,      U,      ld_drr_a, U,     U,      U,      ld_r_n, U,
    U,      U,      ld_a_drr, U,     U,      U,      ld_r_n, U,
    /* 0x20 */
    U,      U,      ld_drr_a, U,     U,      U,      ld_r_n, U,
    U,      U,      ld_a_drr, U,     U,      U,      ld_r_n, U,
    /* 0x30 */
    U,      U,      ld_drr_a, U,     U,      U,      ld_r_n, U,
    U,      U,      ld_a_drr, U,     U,      U,      ld_r_n, U,
    /* 0x40 */
    ld_r_r, ld_r_r, ld_r_r, ld_r_r, ld_r_r, ld_r_r, ld_r_r, ld_r_r,
    ld_r_r, ld_r_r, ld_r_r, ld_r_r, ld_r_r, ld_r_r, ld_r_r, ld_r_r,
    /* 0x50 */
    ld_r_r, ld_r_r, ld_r_r, ld_r_r, ld_r_r, ld_r_r, ld_r_r, ld_r_r,
    ld_r_r, ld_r_r, ld_r_r, ld_r_r, ld_r_r, ld_r_r, ld_r_r, ld_r_r,
    /* 0x60 */
    ld_r_r, ld_r_r, ld_r_r, ld_r_r, ld_r_r, ld_r_r, ld_r_r, ld_r_r,
    ld_r_r, ld_r_r, ld_r_r, ld_r_r, ld_r_r, ld_r_r, ld_r_r, ld_r_r,
    /* 0x70: 0x76 is HALT */
    ld_r_r, ld_r_r, ld_r_r, ld_r_r, ld_r_r, ld_r_r, U,      ld_r_r,
    ld_r_r, ld_r_r, ld_r_r, ld_r_r, ld_r_r, ld_r_r, ld_r_r, ld_r_r,
    /* 0x80 */
    U, U, U, U, U, U, U, U, U, U, U, U, U, U, U, U,
    /* 0x90 */
    U, U, U, U, U, U, U, U, U, U, U, U, U, U, U, U,
    /* 0xA0 */
    U, U, U, U, U, U, U, U, U, U, U, U, U, U, U, U,
    /* 0xB0 */
    U, U, U, U, U, U, U, U, U, U, U, U, U, U, U, U,
    /* 0xC0 */
    U, U, U, U, U, U, U, U, U, U, U, U, U, U, U, U,
    /* 0xD0 */
    U, U, U, U, U, U, U, U, U, U, U, U, U, U, U, U,
    /* 0xE0 */
    ldh_n,  U,      ldh_c,  U,      U,      U,      U,      U,
    U,      U,      ld_nn_a, U,     U,      U,      U,      U,
    /* 0xF0 */
    ldh_n,  U,      ldh_c,  U,      U,      U,      U,      U,
    U,      U,      ld_nn_a, U,     U,      U,      U,      U,
};

#undef U

void gb_cpu_run(gb_cpu *cpu)
{
    uint8_t opcode = read_pc(cpu);

    opcodes[opcode](cpu, opcode);
}
