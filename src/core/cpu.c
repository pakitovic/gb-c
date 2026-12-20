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
    case 0:
        return &cpu->b;
    case 1:
        return &cpu->c;
    case 2:
        return &cpu->d;
    case 3:
        return &cpu->e;
    case 4:
        return &cpu->h;
    case 5:
        return &cpu->l;
    default:
        return &cpu->a; /* 7; 6 never reaches here */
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

/* --- Operand fetch -------------------------------------------------------- */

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
    case 0:
        return (uint16_t)((unsigned)cpu->b << 8 | cpu->c);
    case 1:
        return (uint16_t)((unsigned)cpu->d << 8 | cpu->e);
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

/* --- Handlers: 16-bit loads and the stack (Pan Docs, "CPU Instruction
 * Set", "16-bit load instructions"; GBCTR, "16-bit load instructions") --- */

/* The register pair numbered n (0-3) in bits 5-4: BC DE HL SP for loads,
 * BC DE HL AF for PUSH and POP, where af selects the latter. */
static uint16_t get_rr(const gb_cpu *cpu, unsigned n, int af)
{
    switch (n) {
    case 0:
        return (uint16_t)((unsigned)cpu->b << 8 | cpu->c);
    case 1:
        return (uint16_t)((unsigned)cpu->d << 8 | cpu->e);
    case 2:
        return get_hl(cpu);
    default:
        return af ? (uint16_t)((unsigned)cpu->a << 8 | cpu->f) : cpu->sp;
    }
}

static void set_rr(gb_cpu *cpu, unsigned n, int af, uint16_t value)
{
    uint8_t high = (uint8_t)(value >> 8);
    uint8_t low = (uint8_t)(value & 0xFFu);

    switch (n) {
    case 0:
        cpu->b = high;
        cpu->c = low;
        break;
    case 1:
        cpu->d = high;
        cpu->e = low;
        break;
    case 2:
        cpu->h = high;
        cpu->l = low;
        break;
    default:
        if (af) {
            /* Bits 3-0 of F do not exist and always read 0 (Pan Docs,
             * "CPU Registers and Flags"; SameBoy pop_rr masks 0xFFF0). */
            cpu->a = high;
            cpu->f = (uint8_t)(low & 0xF0u);
        } else {
            cpu->sp = value;
        }
        break;
    }
}

/* LD rr,nn (00 pp0 001): two operand reads, low byte first; 3 M-cycles. */
static void ld_rr_nn(gb_cpu *cpu, uint8_t opcode)
{
    set_rr(cpu, (opcode >> 4) & 3u, 0, read_pc16(cpu));
}

/* LD (nn),SP (08): two operand reads, then SP written low byte first at
 * nn and nn + 1; 5 M-cycles (GBCTR, LD (nn),SP). */
static void ld_nn_sp(gb_cpu *cpu, uint8_t opcode)
{
    uint16_t addr = read_pc16(cpu);

    (void)opcode;
    gb_cpu_cycle_write(cpu, addr, (uint8_t)(cpu->sp & 0xFFu));
    gb_cpu_cycle_write(cpu, (uint16_t)(addr + 1u), (uint8_t)(cpu->sp >> 8));
}

/* LD SP,HL (F9): the IDU copies HL to SP in one internal M-cycle with HL
 * on the address bus (GBCTR; SameBoy ld_sp_hl, cycle_oam_bug(HL)). */
static void ld_sp_hl(gb_cpu *cpu, uint8_t opcode)
{
    (void)opcode;
    gb_cpu_cycle_idu(cpu, get_hl(cpu));
    cpu->sp = get_hl(cpu);
}

/* Pops a 16-bit value: the low byte at SP, then the high byte at SP + 1,
 * the IDU stepping SP after each; 2 read M-cycles. Shared by POP, RET and
 * RETI (GBCTR, POP rr and RET). */
static uint16_t pop16(gb_cpu *cpu)
{
    unsigned low, high;

    low = gb_cpu_cycle_read(cpu, cpu->sp);
    cpu->sp = (uint16_t)(cpu->sp + 1u);
    high = gb_cpu_cycle_read(cpu, cpu->sp);
    cpu->sp = (uint16_t)(cpu->sp + 1u);
    return (uint16_t)(high << 8 | low);
}

/* Pushes a 16-bit value: an internal M-cycle in which the IDU decrements
 * SP with SP on the address bus, then the high byte written at SP - 1 and
 * the low byte at SP - 2; 3 M-cycles. Shared by PUSH, CALL and RST
 * (GBCTR, PUSH rr, CALL nn, RST n; SameBoy push_rr, call_a16 and rst,
 * cycle_oam_bug(SP)). Interrupt dispatch pushes the same way but reads IE
 * between the two writes, so it spells the push out (dispatch()). */
static void push16(gb_cpu *cpu, uint16_t value)
{
    gb_cpu_cycle_idu(cpu, cpu->sp);
    cpu->sp = (uint16_t)(cpu->sp - 1u);
    gb_cpu_cycle_write(cpu, cpu->sp, (uint8_t)(value >> 8));
    cpu->sp = (uint16_t)(cpu->sp - 1u);
    gb_cpu_cycle_write(cpu, cpu->sp, (uint8_t)(value & 0xFFu));
}

/* POP rr (11 pp0 001): 3 M-cycles. */
static void pop_rr(gb_cpu *cpu, uint8_t opcode)
{
    set_rr(cpu, (opcode >> 4) & 3u, 1, pop16(cpu));
}

/* PUSH rr (11 pp0 101): 4 M-cycles. */
static void push_rr(gb_cpu *cpu, uint8_t opcode)
{
    push16(cpu, get_rr(cpu, (opcode >> 4) & 3u, 1));
}

/* --- Handlers: 8-bit ALU (Pan Docs, "CPU Instruction Set", "8-bit
 * arithmetic and logic instructions"; GBCTR, "8-bit arithmetic and logical
 * instructions") ---------------------------------------------------------- */

#define FLAG_Z 0x80u
#define FLAG_N 0x40u
#define FLAG_H 0x20u
#define FLAG_C 0x10u

/* The eight ALU operations, selected by bits 5-3 of 10 ooo sss (A,r) and
 * 11 ooo 110 (A,n): ADD ADC SUB SBC AND XOR OR CP. H is the carry out of
 * bit 3 (borrow into bit 4 for subtraction) and C the carry out of bit 7
 * (borrow); AND sets H, XOR and OR clear N, H and C (Pan Docs, "CPU
 * Instruction Set"; SameBoy alu helpers). */
static void alu(gb_cpu *cpu, unsigned op, uint8_t value)
{
    unsigned a = cpu->a;
    unsigned v = value;
    unsigned carry = (cpu->f & FLAG_C) ? 1u : 0u;
    unsigned result;
    unsigned f;

    switch (op) {
    case 1: /* ADC */
        result = a + v + carry;
        f = ((a & 0xFu) + (v & 0xFu) + carry > 0xFu ? FLAG_H : 0u)
            | (result > 0xFFu ? FLAG_C : 0u);
        break;
    case 0: /* ADD */
        result = a + v;
        f = ((a & 0xFu) + (v & 0xFu) > 0xFu ? FLAG_H : 0u)
            | (result > 0xFFu ? FLAG_C : 0u);
        break;
    case 3: /* SBC */
        result = a - v - carry;
        f = FLAG_N | ((a & 0xFu) < (v & 0xFu) + carry ? FLAG_H : 0u)
            | (a < v + carry ? FLAG_C : 0u);
        break;
    case 4: /* AND */
        result = a & v;
        f = FLAG_H;
        break;
    case 5: /* XOR */
        result = a ^ v;
        f = 0;
        break;
    case 6: /* OR */
        result = a | v;
        f = 0;
        break;
    default: /* 2 SUB, 7 CP */
        result = a - v;
        f = FLAG_N | ((a & 0xFu) < (v & 0xFu) ? FLAG_H : 0u)
            | (a < v ? FLAG_C : 0u);
        break;
    }
    result &= 0xFFu;
    if (result == 0)
        f |= FLAG_Z;
    cpu->f = (uint8_t)f;
    if (op != 7) /* CP only sets the flags */
        cpu->a = (uint8_t)result;
}

/* ALU A,r (10 ooo sss): 1 M-cycle, 2 with (HL). */
static void alu_a_r(gb_cpu *cpu, uint8_t opcode)
{
    alu(cpu, (opcode >> 3) & 7u, read_r(cpu, opcode & 7u));
}

/* ALU A,n (11 ooo 110): the operand read; 2 M-cycles. */
static void alu_a_n(gb_cpu *cpu, uint8_t opcode)
{
    alu(cpu, (opcode >> 3) & 7u, read_pc(cpu));
}

/* INC r (00 rrr 100) and DEC r (00 rrr 101): C is kept, H is the carry
 * out of (borrow into) bit 4. With (HL), a read then a write; 3 M-cycles. */
static void inc_dec_r(gb_cpu *cpu, uint8_t opcode)
{
    unsigned n = (opcode >> 3) & 7u;
    unsigned value = read_r(cpu, n);
    unsigned f = cpu->f & FLAG_C;

    if (opcode & 1u) {
        value = (value - 1u) & 0xFFu;
        f |= FLAG_N | ((value & 0xFu) == 0xFu ? FLAG_H : 0u);
    } else {
        value = (value + 1u) & 0xFFu;
        f |= (value & 0xFu) == 0 ? FLAG_H : 0u;
    }
    if (value == 0)
        f |= FLAG_Z;
    cpu->f = (uint8_t)f;
    write_r(cpu, n, (uint8_t)value);
}

/* RLCA, RRCA, RLA, RRA (00 0oo 111): rotate A left or right (bit 3),
 * circularly or through C (bit 4). C receives the bit shifted out; Z, N
 * and H are cleared, unlike the CB rotates, which set Z from the result
 * (Pan Docs, "CPU Instruction Set", RLCA). */
static void rotate_a(gb_cpu *cpu, uint8_t opcode)
{
    unsigned a = cpu->a;
    unsigned carry_in = (cpu->f & FLAG_C) ? 1u : 0u;
    unsigned carry_out;

    if (opcode & 0x08u) { /* right */
        carry_out = a & 1u;
        a = a >> 1 | ((opcode & 0x10u) ? carry_in : carry_out) << 7;
    } else {
        carry_out = a >> 7;
        a = (a << 1 | ((opcode & 0x10u) ? carry_in : carry_out)) & 0xFFu;
    }
    cpu->a = (uint8_t)a;
    cpu->f = (uint8_t)(carry_out ? FLAG_C : 0u);
}

/* DAA (27): adjusts A to binary-coded decimal after an addition (N clear)
 * or a subtraction (N set), from N, H and C alone (Pan Docs, "CPU
 * Instruction Set", DAA; GBCTR, DAA). After an addition a digit is
 * corrected by 6 when it overflowed (H or C) or exceeds 9; after a
 * subtraction only when it borrowed (H or C). C is set when the high
 * digit was corrected; N is kept and H cleared. */
static void daa(gb_cpu *cpu, uint8_t opcode)
{
    unsigned a = cpu->a;
    unsigned f = cpu->f;
    unsigned adjust = 0;
    unsigned carry = f & FLAG_C;

    (void)opcode;
    if (f & FLAG_N) {
        if (f & FLAG_H)
            adjust |= 0x06u;
        if (f & FLAG_C)
            adjust |= 0x60u;
        a = (a - adjust) & 0xFFu;
    } else {
        if ((f & FLAG_H) || (a & 0xFu) > 9u)
            adjust |= 0x06u;
        if ((f & FLAG_C) || a > 0x99u) {
            adjust |= 0x60u;
            carry = FLAG_C;
        }
        a = (a + adjust) & 0xFFu;
    }
    cpu->a = (uint8_t)a;
    cpu->f = (uint8_t)((f & FLAG_N) | carry | (a == 0 ? FLAG_Z : 0u));
}

/* CPL (2F): A = ~A; N and H set. */
static void cpl(gb_cpu *cpu, uint8_t opcode)
{
    (void)opcode;
    cpu->a = (uint8_t)~cpu->a;
    cpu->f = (uint8_t)(cpu->f | FLAG_N | FLAG_H);
}

/* SCF (37) sets C, CCF (3F) complements it; both clear N and H. */
static void scf_ccf(gb_cpu *cpu, uint8_t opcode)
{
    unsigned c = (opcode & 0x08u) ? (cpu->f & FLAG_C) ^ FLAG_C : FLAG_C;

    cpu->f = (uint8_t)((cpu->f & FLAG_Z) | c);
}

/* --- Handlers: 16-bit ALU (Pan Docs, "CPU Instruction Set", "16-bit
 * arithmetic instructions"; GBCTR, "16-bit arithmetic instructions") ----- */

/* INC rr (00 pp0 011) and DEC rr (00 pp1 011): the IDU steps rr in one
 * internal M-cycle with rr on the address bus; no flag changes (GBCTR;
 * SameBoy inc_rr and dec_rr, cycle_oam_bug). */
static void inc_dec_rr(gb_cpu *cpu, uint8_t opcode)
{
    unsigned n = (opcode >> 4) & 3u;
    uint16_t value = get_rr(cpu, n, 0);

    gb_cpu_cycle_idu(cpu, value);
    value = (uint16_t)((opcode & 0x08u) ? value - 1u : value + 1u);
    set_rr(cpu, n, 0, value);
}

/* ADD HL,rr (00 pp1 001): one ALU-only M-cycle (the ALU adds the two
 * bytes in turn). Z is kept, N cleared, H is the carry out of bit 11 and
 * C the carry out of bit 15 (Pan Docs, "CPU Instruction Set", ADD HL,r16). */
static void add_hl_rr(gb_cpu *cpu, uint8_t opcode)
{
    unsigned hl = get_hl(cpu);
    unsigned rr = get_rr(cpu, (opcode >> 4) & 3u, 0);
    unsigned sum = hl + rr;

    gb_cpu_cycle_no_access(cpu);
    cpu->f = (uint8_t)((cpu->f & FLAG_Z)
                       | ((hl & 0xFFFu) + (rr & 0xFFFu) > 0xFFFu ? FLAG_H : 0u)
                       | (sum > 0xFFFFu ? FLAG_C : 0u));
    set_hl(cpu, (uint16_t)(sum & 0xFFFFu));
}

/* SP + e for ADD SP,e and LD HL,SP+e, e being the signed operand byte.
 * The flags come from adding the unsigned byte e to the low byte of SP:
 * H is the carry out of bit 3, C the carry out of bit 7, Z and N are
 * cleared (GBCTR, ADD SP,e and LD HL,SP+e; Pan Docs, "CPU Instruction
 * Set"). The sign extension is done in unsigned arithmetic. */
static uint16_t sp_plus_e(gb_cpu *cpu, unsigned e)
{
    unsigned sp = cpu->sp;
    unsigned offset = (e & 0x80u) ? e | 0xFF00u : e;

    cpu->f = (uint8_t)(((sp & 0xFu) + (e & 0xFu) > 0xFu ? FLAG_H : 0u)
                       | ((sp & 0xFFu) + e > 0xFFu ? FLAG_C : 0u));
    return (uint16_t)((sp + offset) & 0xFFFFu);
}

/* ADD SP,e (E8): the operand read, then two ALU-only M-cycles, in which
 * the ALU adds e to the low then the high byte of SP; 4 M-cycles
 * (GBCTR, ADD SP,e). */
static void add_sp_e(gb_cpu *cpu, uint8_t opcode)
{
    uint16_t value = sp_plus_e(cpu, read_pc(cpu));

    (void)opcode;
    gb_cpu_cycle_no_access(cpu);
    gb_cpu_cycle_no_access(cpu);
    cpu->sp = value;
}

/* LD HL,SP+e (F8): the operand read, then one ALU-only M-cycle; 3
 * M-cycles (GBCTR, LD HL,SP+e). */
static void ld_hl_sp_e(gb_cpu *cpu, uint8_t opcode)
{
    uint16_t value = sp_plus_e(cpu, read_pc(cpu));

    (void)opcode;
    gb_cpu_cycle_no_access(cpu);
    set_hl(cpu, value);
}

/* --- Handlers: jumps, calls and returns (Pan Docs, "CPU Instruction
 * Set", "Jumps and subroutine instructions"; GBCTR, "Control flow
 * instructions") ---------------------------------------------------------- */

/* The condition in bits 4-3 of a conditional jump, call or return: NZ Z
 * NC C. */
static int condition(const gb_cpu *cpu, uint8_t opcode)
{
    unsigned flag = (opcode & 0x10u) ? FLAG_C : FLAG_Z;
    int set = (cpu->f & flag) != 0;

    return (opcode & 0x08u) ? set : !set;
}

/* JP nn (C3) and JP cc,nn (11 0cc 010): both operand bytes are read even
 * when the condition is false (3 M-cycles); a taken jump adds one
 * ALU-only M-cycle in which PC is loaded (4 M-cycles). C3 has bit 0 set
 * and no condition. */
static void jp_nn(gb_cpu *cpu, uint8_t opcode)
{
    uint16_t addr = read_pc16(cpu);

    if ((opcode & 1u) || condition(cpu, opcode)) {
        gb_cpu_cycle_no_access(cpu);
        cpu->pc = addr;
    }
}

/* JP HL (E9): PC = HL, no extra M-cycle (GBCTR, JP HL). */
static void jp_hl(gb_cpu *cpu, uint8_t opcode)
{
    (void)opcode;
    cpu->pc = get_hl(cpu);
}

/* JR e (18) and JR cc,e (001 cc 000): the operand read (2 M-cycles); a
 * taken jump adds one M-cycle in which the IDU drives PC on the address
 * bus while PC + e is computed (SameBoy jr_r8, cycle_oam_bug(pc); GBCTR
 * draws PCH there, an unobservable difference, phase-2.md, D4). The sign
 * extension of e is done in unsigned arithmetic. */
static void jr_e(gb_cpu *cpu, uint8_t opcode)
{
    unsigned e = read_pc(cpu);

    if (opcode == 0x18u || condition(cpu, opcode)) {
        gb_cpu_cycle_idu(cpu, cpu->pc);
        cpu->pc =
            (uint16_t)((cpu->pc + ((e & 0x80u) ? e | 0xFF00u : e)) & 0xFFFFu);
    }
}

/* CALL nn (CD) and CALL cc,nn (11 0cc 100): both operand bytes are read
 * (3 M-cycles); a taken call pushes PC, the address of the next
 * instruction, and jumps (6 M-cycles). CD has bit 0 set and no
 * condition. */
static void call_nn(gb_cpu *cpu, uint8_t opcode)
{
    uint16_t addr = read_pc16(cpu);

    if ((opcode & 1u) || condition(cpu, opcode)) {
        push16(cpu, cpu->pc);
        cpu->pc = addr;
    }
}

/* RET (C9) and RETI (D9): the pop, then one ALU-only M-cycle in which PC
 * is loaded; 4 M-cycles. RETI sets IME at once, with no delay: unlike
 * EI, the next instruction can already be interrupted (SameBoy reti,
 * ime = true; GBCTR, RETI). Bit 4 tells them apart. */
static void ret(gb_cpu *cpu, uint8_t opcode)
{
    uint16_t addr = pop16(cpu);

    gb_cpu_cycle_no_access(cpu);
    cpu->pc = addr;
    if (opcode & 0x10u)
        cpu->ime = 1;
}

/* RET cc (11 0cc 000): one ALU-only M-cycle evaluates the condition (2
 * M-cycles); a taken return then pops and loads PC like RET (5 M-cycles;
 * GBCTR, RET cc; SameBoy ret_cc). */
static void ret_cc(gb_cpu *cpu, uint8_t opcode)
{
    gb_cpu_cycle_no_access(cpu);
    if (condition(cpu, opcode))
        ret(cpu, 0xC9u);
}

/* RST n (11 nnn 111): pushes PC and jumps to n * 8; 4 M-cycles. */
static void rst(gb_cpu *cpu, uint8_t opcode)
{
    push16(cpu, cpu->pc);
    cpu->pc = (uint16_t)(opcode & 0x38u);
}

/* --- Handlers: the CB prefix (Pan Docs, "CPU Instruction Set", "Bit
 * operations instructions" and "Bit shift instructions"; GBCTR, "CB
 * opcode table") ---------------------------------------------------------- */

/* The rotate, shift and swap operations of CB 00 ooo rrr, selected by
 * bits 5-3: RLC RRC RL RR SLA SRA SWAP SRL. C receives the bit shifted
 * out (0 for SWAP), Z is set from the result, N and H are cleared. */
static uint8_t shift_op(gb_cpu *cpu, unsigned op, unsigned value)
{
    unsigned carry_in = (cpu->f & FLAG_C) ? 1u : 0u;
    unsigned carry_out;
    unsigned result;

    switch (op) {
    case 0: /* RLC */
        carry_out = value >> 7;
        result = value << 1 | carry_out;
        break;
    case 1: /* RRC */
        carry_out = value & 1u;
        result = value >> 1 | carry_out << 7;
        break;
    case 2: /* RL */
        carry_out = value >> 7;
        result = value << 1 | carry_in;
        break;
    case 3: /* RR */
        carry_out = value & 1u;
        result = value >> 1 | carry_in << 7;
        break;
    case 4: /* SLA */
        carry_out = value >> 7;
        result = value << 1;
        break;
    case 5: /* SRA: bit 7 is kept */
        carry_out = value & 1u;
        result = value >> 1 | (value & 0x80u);
        break;
    case 6: /* SWAP */
        carry_out = 0;
        result = value << 4 | value >> 4;
        break;
    default: /* SRL */
        carry_out = value & 1u;
        result = value >> 1;
        break;
    }
    result &= 0xFFu;
    cpu->f = (uint8_t)((result == 0 ? FLAG_Z : 0u) | (carry_out ? FLAG_C : 0u));
    return (uint8_t)result;
}

/* The CB prefix (CB): the second opcode byte is read like an operand (one
 * read M-cycle) and selects the operation by its bit fields, oo bbb rrr:
 * 00 rotates, shifts and SWAP, 01 BIT b, 10 RES b, 11 SET b, on register
 * rrr. With (HL), BIT only reads (3 M-cycles) and the others read then
 * write (4 M-cycles) (GBCTR, CB opcode table; SameBoy cb_prefix). */
static void cb_prefix(gb_cpu *cpu, uint8_t opcode)
{
    unsigned cb = read_pc(cpu);
    unsigned n = cb & 7u;
    unsigned bit = (cb >> 3) & 7u;
    unsigned value = read_r(cpu, n);

    (void)opcode;
    switch (cb >> 6) {
    case 0:
        write_r(cpu, n, shift_op(cpu, bit, value));
        break;
    case 1: /* BIT: Z is the complement of the bit, N cleared, H set */
        cpu->f = (uint8_t)((cpu->f & FLAG_C) | FLAG_H
                           | ((value >> bit) & 1u ? 0u : FLAG_Z));
        break;
    case 2: /* RES */
        write_r(cpu, n, (uint8_t)(value & ~(1u << bit) & 0xFFu));
        break;
    default: /* SET */
        write_r(cpu, n, (uint8_t)(value | 1u << bit));
        break;
    }
}

/* --- Handlers: CPU control (Pan Docs, "CPU Instruction Set", "Interrupt-
 * related instructions" and "Miscellaneous instructions"; Pan Docs,
 * "Interrupts" and "halt"; phase-2.md, M5, M7, M8, M9) --------------------- */

/* The requests that are both enabled and raised (IE & IF, bits 4-0). The
 * owner answers without an M-cycle (phase-2.md, D3). */
static unsigned pending_interrupts(gb_cpu *cpu)
{
    return (unsigned)gb_cpu_interrupt_enable(cpu) & gb_cpu_interrupt_flags(cpu)
           & 0x1Fu;
}

/* DI (F3): IME cleared at once, with no delay (SameBoy di, "DI is NOT
 * delayed", sm83_cpu.c:1345-1350). A pending EI was already applied when
 * DI started (gb_cpu_run), so DI after EI leaves IME clear. */
static void di(gb_cpu *cpu, uint8_t opcode)
{
    (void)opcode;
    cpu->ime = 0;
}

/* EI (FB): IME is set once the next instruction has started, so that
 * instruction cannot be interrupted (Pan Docs, "Interrupts", EI). The
 * delay is ime_toggle, applied by gb_cpu_run() after its interrupt check.
 * With IME already set, or a toggle already owed, nothing changes, so
 * EI; EI does not restart the delay (SameBoy ei, sm83_cpu.c:1352-1358). */
static void ei(gb_cpu *cpu, uint8_t opcode)
{
    (void)opcode;
    if (!cpu->ime && !cpu->ime_toggle)
        cpu->ime_toggle = 1;
}

/* HALT (76): its fetch, 1 M-cycle; SameBoy's untimed read of [PC] on
 * entry is not emitted (phase-2.md, D6). With no request pending the CPU
 * halts. With one pending it does not: with IME set, PC goes back to the
 * HALT, so the interrupt dispatched next returns to it; with IME clear,
 * the HALT bug: the next opcode fetch does not increment PC (Pan Docs,
 * "halt"; SameBoy halt, sm83_cpu.c:1032-1055). */
static void halt(gb_cpu *cpu, uint8_t opcode)
{
    (void)opcode;
    cpu->just_halted = 1;
    /* IF is read through the owner (gb_cpu_interrupt_flags()) before
     * halted is set, so an owner that syncs on that read runs the HALT
     * fetch's clocks with the CPU still running, as SameBoy flushes them
     * before halting (halt, sm83_cpu.c:1034-1036). Keep this order. */
    if (!pending_interrupts(cpu))
        cpu->halted = 1;
    else if (cpu->ime)
        cpu->pc = (uint16_t)(cpu->pc - 1u);
    else
        cpu->halt_bug = 1;
}

/* STOP (10), DMG (phase-6.md, M5, D4; Pan Docs, "Using the STOP
 * Instruction"; SameBoy stop, sm83_cpu.c:385-452). The branch depends on
 * JOYP's lines (a selected one low) and on a request pending, both seen
 * after the fetch's clocks (flush_pending_cycles):
 *   - no line low: STOP mode, entered with the DIV reset, held 4 clocks
 *     more with IME clear (enter_stop_mode, :357-362; D11), before the
 *     second byte is read, so its M-cycle already runs frozen;
 *   - a line low: no STOP mode; leave_stop_mode's 4 clocks of OAM DMA
 *     (gb_cpu_woken()) after the second byte, then HALT mode as HALT
 *     leaves it, or nothing with a request pending (:441-452).
 * The second byte is read only with no request pending (2 bytes, else 1).
 * In the HALT branch the CPU is halted before that read: SameBoy flushes
 * its clocks halted, so they run no OAM DMA (GB_dma_run, memory.c:1882).
 * SameBoy's untimed read of [PC] on entry is not emitted (phase-5.md,
 * D3). A CGB with a speed switch armed and no line low enters STOP mode
 * the same way, DIV reset and second byte included, and leaves it at
 * once as a low line does, the owner starting the switch: into HALT
 * mode with no request pending, for the owner to end (:408-452;
 * gb_cpu_speed_switch(); phase-15.md, M8). */
static void stop(gb_cpu *cpu, uint8_t opcode)
{
    int line_low = gb_cpu_joypad_lines(cpu) != 0x0Fu;
    unsigned pending = pending_interrupts(cpu);

    (void)opcode;
    if (!line_low) {
        gb_cpu_div_reset(cpu, cpu->ime ? 0u : 4u);
        cpu->stopped = 1;
    } else if (!pending) {
        cpu->halted = 1;
        cpu->just_halted = 1;
    }
    if (!pending)
        (void)read_pc(cpu);
    if (!line_low && gb_cpu_speed_switch(cpu, !pending)) {
        cpu->stopped = 0;
        cpu->halted = cpu->just_halted = (uint8_t)(pending == 0u);
        line_low = 1;
    }
    if (line_low)
        gb_cpu_woken(cpu);
}

/* The illegal opcodes D3 DB DD E3 E4 EB EC ED F4 FC FD hang the CPU (Pan
 * Docs, "CPU Instruction Set"): after the fetch it is locked and no
 * interrupt wakes it (phase-2.md, D8; SameBoy ill clears IE instead,
 * sm83_cpu.c:346-351). */
static void illegal(gb_cpu *cpu, uint8_t opcode)
{
    (void)opcode;
    cpu->locked = 1;
}

/* Interrupt dispatch, 5 M-cycles in SameBoy's order (phase-2.md, D5;
 * SameBoy GB_cpu_run, sm83_cpu.c:1653-1700; Pan Docs, "Interrupts",
 * interrupt handling): the fetch of [PC] is aborted, the IDU puts PC + 1
 * on the bus while PC is decremented back, then SP for the push, PCH is
 * written at SP - 1 and PCL at SP - 2. IE is read after the PCH push, so
 * a PCH push onto IE ($FFFF) can redirect or cancel the dispatch (Mooneye
 * ie_push). The owner takes the request in the PCL push's M-cycle, from
 * IE and IF as it samples it there, and clears its IF bit inside that
 * M-cycle (gb_cpu_cycle_dispatch_push(); docs/research/phase-4.md, the
 * CPU/IF change): PC = $40 + 8 * bit, or $0000 with nothing left. IME is
 * cleared. */
static void dispatch(gb_cpu *cpu)
{
    unsigned taken;
    unsigned bit = 0;
    uint8_t enabled;

    (void)read_pc(cpu);
    gb_cpu_cycle_idu(cpu, cpu->pc);
    cpu->pc = (uint16_t)(cpu->pc - 1u);
    gb_cpu_cycle_idu(cpu, cpu->sp);
    cpu->sp = (uint16_t)(cpu->sp - 1u);
    gb_cpu_cycle_write(cpu, cpu->sp, (uint8_t)(cpu->pc >> 8));
    enabled = gb_cpu_interrupt_enable(cpu);
    cpu->sp = (uint16_t)(cpu->sp - 1u);
    taken = gb_cpu_cycle_dispatch_push(cpu, cpu->sp, (uint8_t)(cpu->pc & 0xFFu),
                                       enabled);
    if (taken) {
        while (!((taken >> bit) & 1u))
            bit++;
        cpu->pc = (uint16_t)(0x40u + 8u * bit);
    } else {
        cpu->pc = 0;
    }
    cpu->ime = 0;
}

/* --- Decoding ------------------------------------------------------------ */

#define I illegal

/* Laid out by hand as the opcode map: each block is one row of 16. */
/* clang-format off */
static opcode_handler *const opcodes[256] = {
    /* 0x00 */
    nop,       ld_rr_nn,  ld_drr_a, inc_dec_rr,
    inc_dec_r, inc_dec_r, ld_r_n,   rotate_a,
    ld_nn_sp,  add_hl_rr, ld_a_drr, inc_dec_rr,
    inc_dec_r, inc_dec_r, ld_r_n,   rotate_a,
    /* 0x10 */
    stop,      ld_rr_nn,  ld_drr_a, inc_dec_rr,
    inc_dec_r, inc_dec_r, ld_r_n,   rotate_a,
    jr_e,      add_hl_rr, ld_a_drr, inc_dec_rr,
    inc_dec_r, inc_dec_r, ld_r_n,   rotate_a,
    /* 0x20 */
    jr_e,      ld_rr_nn,  ld_drr_a, inc_dec_rr,
    inc_dec_r, inc_dec_r, ld_r_n,   daa,
    jr_e,      add_hl_rr, ld_a_drr, inc_dec_rr,
    inc_dec_r, inc_dec_r, ld_r_n,   cpl,
    /* 0x30 */
    jr_e,      ld_rr_nn,  ld_drr_a, inc_dec_rr,
    inc_dec_r, inc_dec_r, ld_r_n,   scf_ccf,
    jr_e,      add_hl_rr, ld_a_drr, inc_dec_rr,
    inc_dec_r, inc_dec_r, ld_r_n,   scf_ccf,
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
    ld_r_r, ld_r_r, ld_r_r, ld_r_r, ld_r_r, ld_r_r, halt,   ld_r_r,
    ld_r_r, ld_r_r, ld_r_r, ld_r_r, ld_r_r, ld_r_r, ld_r_r, ld_r_r,
    /* 0x80-0xBF: ALU A,r */
#define A4 alu_a_r, alu_a_r, alu_a_r, alu_a_r
#define A8 A4, A4
    A8, A8, A8, A8, A8, A8, A8, A8,
#undef A8
#undef A4
    /* 0xC0; I marks the illegal opcodes */
    ret_cc,   pop_rr,   jp_nn,   jp_nn, call_nn, push_rr, alu_a_n, rst,
    ret_cc,   ret,      jp_nn,   cb_prefix, call_nn, call_nn, alu_a_n, rst,
    /* 0xD0 */
    ret_cc,   pop_rr,   jp_nn,   I,     call_nn, push_rr, alu_a_n, rst,
    ret_cc,   ret,      jp_nn,   I,     call_nn, I,       alu_a_n, rst,
    /* 0xE0 */
    ldh_n,    pop_rr,   ldh_c,   I,     I,       push_rr, alu_a_n, rst,
    add_sp_e, jp_hl,    ld_nn_a, I,     I,       I,       alu_a_n, rst,
    /* 0xF0 */
    ldh_n,    pop_rr,   ldh_c,   di,    I,       push_rr, alu_a_n, rst,
    ld_hl_sp_e, ld_sp_hl, ld_nn_a, ei,  I,       I,       alu_a_n, rst,
};
/* clang-format on */

#undef I

/*
 * One step, in the order of SameBoy's GB_cpu_run() (sm83_cpu.c:1606-1719):
 *
 *   - Stopped: one M-cycle with no access, frozen; then, if a JOYP line is
 *     low, STOP mode ends, the OAM DMA gets its 4 clocks and 8 more
 *     clocks run before the next step (sm83_cpu.c:1608-1619; phase-6.md,
 *     M7), the DMA frozen through them (waking; D15: docboy's
 *     hardware-verified dma_stop_during_transfer_timing_round1/2, where
 *     SameBoy runs it). No interrupt is needed and IME plays no part.
 *   - The pending requests are sampled; a halted or locked CPU then spends
 *     its M-cycle with no access. A halted CPU after its first step
 *     samples them in the middle of that M-cycle instead, as SameBoy does
 *     on DMG (sm83_cpu.c:1625-1634; gb_cpu_cycle_halted()).
 *   - IME as it was before this step decides on dispatch; an EI owed from
 *     the previous instruction sets IME only after that (the EI delay).
 *   - Locked: nothing else. Halted with IME clear: a request wakes it, with
 *     no dispatch and no fetch in this step. IME set and a request: the
 *     interrupt is dispatched, waking a halted CPU first. Either way the
 *     owner hears of it first, the CPU still halted (gb_cpu_woken()).
 *   - Otherwise, unless halted, one instruction: the opcode fetch, reported
 *     to the owner (sm83_cpu.c:1708-1710), undoing its PC increment if
 *     HALT left the HALT bug (sm83_cpu.c:1711-1714), then its handler.
 */
void gb_cpu_run(gb_cpu *cpu)
{
    unsigned pending;
    unsigned effective_ime;
    uint8_t opcode;

    if (cpu->stopped) {
        gb_cpu_cycle_no_access(cpu);
        if (gb_cpu_joypad_lines(cpu) != 0x0Fu) {
            cpu->stopped = 0;
            gb_cpu_woken(cpu);
            cpu->waking = 1;
            gb_cpu_cycle_no_access(cpu);
            gb_cpu_cycle_no_access(cpu);
            cpu->waking = 0;
        }
        return;
    }
    if (cpu->halted && !cpu->just_halted) {
        pending = (unsigned)gb_cpu_interrupt_enable(cpu)
                  & gb_cpu_cycle_halted(cpu) & 0x1Fu;
    } else {
        pending = pending_interrupts(cpu);
        if (cpu->halted || cpu->locked)
            gb_cpu_cycle_no_access(cpu);
    }
    cpu->just_halted = 0;

    effective_ime = cpu->ime;
    if (cpu->ime_toggle) {
        cpu->ime = 1;
        cpu->ime_toggle = 0;
    }

    if (cpu->locked)
        return;
    if (pending && effective_ime) {
        gb_cpu_woken(cpu);
        cpu->halted = 0;
        dispatch(cpu);
    } else if (cpu->halted) {
        if (pending) {
            gb_cpu_woken(cpu);
            cpu->halted = 0;
        }
    } else {
        opcode = read_pc(cpu);
        gb_cpu_opcode_fetched(cpu, (uint16_t)(cpu->pc - 1u), opcode);
        if (cpu->halt_bug) {
            cpu->pc = (uint16_t)(cpu->pc - 1u);
            cpu->halt_bug = 0;
        }
        opcodes[opcode](cpu, opcode);
    }
}
