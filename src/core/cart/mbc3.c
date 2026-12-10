/*
 * mbc3.c - the MBC3 mapper and its real-time clock
 * (docs/research/phase-7.md, M2-M4, D12, D14, D20, D21; Pan Docs, "MBC3"),
 * behind cart.c's dispatch (D11).
 *
 * Banking as SameBoy's write_mbc() (memory.c:858-870),
 * GB_update_mbc_mappings() (mbc.c:88-97) and read_mbc_ram() and
 * write_mbc_ram() (memory.c:414-452, :1286-1314), never as MBC30 (D10).
 * The clock counts emulated clocks, as SameBoy's GB_RTC_MODE_ACCURATE
 * (rtc_run(), timing.c:420-445), from the load (D14). Two departures from
 * SameBoy, both decided by the maintainer: a register keeps only its own
 * bits on a write, as docboy's (D21), and counts wrap at that width; and
 * any write to $6000-$7FFF latches, as SameBoy's (D20), which docboy's
 * rising edge of bit 0 does not follow.
 */
#include "mbc3.h"

#include "cart.h"

#include <string.h>

/* One second of the clock, in system clocks: the cartridge's 32.768 kHz
 * crystal against the 4.194304 MHz system clock (SameBoy
 * rtc_second_length = clock rate × 2 in its 8 MiHz units, timing.c:425;
 * docboy Specs::Frequencies::CPU). */
#define RTC_SECOND 4194304u

/* The registers in the order of their selectors $08-$0C (Pan Docs). */
#define RTC_S  0u
#define RTC_M  1u
#define RTC_H  2u
#define RTC_DL 3u
#define RTC_DH 4u

/* DH: bit 0 is the day counter's bit 8, bit 6 halts, bit 7 the carry. */
#define DH_DAY8  0x01u
#define DH_HALT  0x40u
#define DH_CARRY 0x80u

/* The bits each register holds: 6, 6, 5, 8 and DH's three (Pan Docs'
 * ranges; SameBoy's read masks, memory.c:417-420; docboy's write masks,
 * mbc3.tpp:116-130; D21). */
static const uint8_t rtc_bits[GB_RTC_REGS] = {0x3Fu, 0x3Fu, 0x1Fu, 0xFFu,
                                              0xC1u};

/* SameBoy zeroes the mapper registers on reset (its mbc section,
 * mbc.c:159): ROMB 0 maps bank 1. The clock, latched copy and sub-second
 * counter are kept, as SameBoy keeps its rtc section (gb.c:1713-1716):
 * they run on the cartridge's battery. gb_cart_load() starts them at 0
 * (D14; docboy mbc3_rtc_initial_values). */
void gb_mbc3_reset(gb_cart *cart)
{
    gb_mbc3 *m = &cart->regs.mbc3;

    m->ramg = 0u;
    m->romb = 0u;
    m->ramb = 0u;
    m->rtc_mapped = 0u;
}

/* $0000-$3FFF maps bank 0; $4000-$7FFF maps ROMB, where 0 counts as 1
 * (Pan Docs; SameBoy mbc.c:88-97). */
uint8_t gb_mbc3_read_rom(const gb_cart *cart, uint16_t addr)
{
    uint32_t bank = 0u;

    if (addr >= 0x4000u)
        bank = cart->regs.mbc3.romb != 0u ? cart->regs.mbc3.romb : 1u;
    return gb_cart_rom_byte(cart, bank * 0x4000u + (addr & 0x3FFFu));
}

/* Where an access to $A000-$BFFF lands in RAM, or -1 for nowhere. Four
 * banks: with a clock, banks 4-7 reach nothing; without one they alias
 * 0-3 (SameBoy memory.c:447-452, :1307-1313). A RAM smaller than the
 * banks wraps, as SameBoy masks with mbc_ram_size - 1. */
static int32_t ram_address(const gb_cart *cart, uint16_t addr)
{
    uint32_t bank = cart->regs.mbc3.ramb;

    if (cart->ram_size == 0u || (cart->rtc && bank > 3u))
        return -1;
    bank &= 3u;
    return (int32_t)((bank * 0x2000u + (addr & 0x1FFFu))
                     & (cart->ram_size - 1u));
}

/* Disabled RAM, absent RAM and the clock selectors that show nothing
 * drive nothing (SameBoy memory.c:400-433); the bus answers (bus.c).
 * Banks 4-7 of RAM with a clock read $FF (:449). */
int gb_mbc3_ram_drives(const gb_cart *cart)
{
    const gb_mbc3 *m = &cart->regs.mbc3;

    if (!m->ramg)
        return 0;
    if (cart->rtc && m->rtc_mapped)
        return m->ramb < GB_RTC_REGS;
    return cart->ram_size != 0u;
}

/* With RAMB bit 3 set, an MBC3 with a clock shows a register: selectors
 * $08-$0C (banks 0-4 of the 3-bit RAMB) the latched S, M, H, DL and DH,
 * and $0D-$0F nothing (SameBoy memory.c:414-424). Where nothing drives the
 * bus it reads $FF here. */
uint8_t gb_mbc3_read_ram(const gb_cart *cart, uint16_t addr)
{
    const gb_mbc3 *m = &cart->regs.mbc3;
    int32_t at;

    if (!gb_mbc3_ram_drives(cart))
        return 0xFFu;
    if (cart->rtc && m->rtc_mapped)
        return m->latched[m->ramb];
    at = ram_address(cart, addr);
    return at < 0 ? 0xFFu : cart->ram[at];
}

/* A write to a register lands in the live clock, keeping its bits (D21);
 * one to S also clears the sub-second counter (SameBoy memory.c:1291-1293;
 * docboy mbc3.tpp:118). */
void gb_mbc3_write_ram(gb_cart *cart, uint16_t addr, uint8_t value)
{
    gb_mbc3 *m = &cart->regs.mbc3;
    int32_t at;

    if (!m->ramg)
        return;
    if (cart->rtc && m->rtc_mapped) {
        if (m->ramb >= GB_RTC_REGS)
            return;
        if (m->ramb == RTC_S)
            m->sub_second = 0u;
        m->live[m->ramb] = (uint8_t)(value & rtc_bits[m->ramb]);
        return;
    }
    at = ram_address(cart, addr);
    if (at >= 0)
        cart->ram[at] = value;
}

/* $0000-$1FFF RAMG, low nibble $A; $2000-$3FFF ROMB, 7 bits; $4000-$5FFF
 * RAMB, 3 bits and bit 3 for the clock; $6000-$7FFF latches the clock on
 * any write (SameBoy memory.c:858-870; D20). */
void gb_mbc3_write_reg(gb_cart *cart, uint16_t addr, uint8_t value)
{
    gb_mbc3 *m = &cart->regs.mbc3;

    switch (addr >> 13) {
    case 0u:
        m->ramg = (uint8_t)((value & 0x0Fu) == 0x0Au);
        break;
    case 1u:
        m->romb = (uint8_t)(value & 0x7Fu);
        break;
    case 2u:
        m->ramb = (uint8_t)(value & 0x07u);
        m->rtc_mapped = (uint8_t)((value >> 3) & 1u);
        break;
    default:
        memcpy(m->latched, m->live, sizeof m->latched);
        break;
    }
}

/* Adds one to a register and wraps it at its width (D21). Returns 1 when
 * the register reached `limit`, which it then leaves for 0 and carries. */
static int step(uint8_t *reg, uint8_t bits, uint8_t limit)
{
    *reg = (uint8_t)((*reg + 1u) & bits);
    if (*reg != limit)
        return 0;
    *reg = 0u;
    return 1;
}

/* One second: S rolls at 60 into M, M at 60 into H, H at 24 into the
 * 9-bit day counter, whose overflow sets the carry, which only the
 * program clears (Pan Docs; SameBoy GB_rtc_set_time, timing.c:388-417;
 * docboy tick_rtc). DL wraps at 256 by its own width. */
static void tick(uint8_t *r)
{
    if (!step(&r[RTC_S], rtc_bits[RTC_S], 60u)
        || !step(&r[RTC_M], rtc_bits[RTC_M], 60u)
        || !step(&r[RTC_H], rtc_bits[RTC_H], 24u))
        return;
    r[RTC_DL] = (uint8_t)(r[RTC_DL] + 1u);
    if (r[RTC_DL] != 0u)
        return;
    if (r[RTC_DH] & DH_DAY8)
        r[RTC_DH] = (uint8_t)(r[RTC_DH] | DH_CARRY);
    r[RTC_DH] = (uint8_t)(r[RTC_DH] ^ DH_DAY8);
}

/* While DH halts the clock nothing counts and the sub-second counter holds
 * (SameBoy gives the clocks back, timing.c:435-438; docboy on_tick). A
 * long stretch counts each of its seconds; the bus runs the clock lazily,
 * so a stretch is as long as the program left the cartridge alone. */
static void run(gb_mbc3 *m, uint64_t clocks)
{
    uint64_t total;
    uint64_t seconds;

    if (m->live[RTC_DH] & DH_HALT)
        return;
    total = m->sub_second + clocks;
    seconds = total / RTC_SECOND;
    m->sub_second = (uint32_t)(total % RTC_SECOND);
    while (seconds-- > 0u)
        tick(m->live);
}

void gb_mbc3_advance(gb_cart *cart, uint64_t clocks)
{
    run(&cart->regs.mbc3, clocks);
}

/* --- The .sav footer (docs/research/phase-7.md, M9, D1, D15) -------------
 * BGB and VBA-M's 48 bytes, as SameBoy's rtc_save_t.vba64 (gb.c:808-812):
 * live S, M, H, DL, DH, then the latched ones, each the low byte of a
 * little-endian 32-bit word, then a little-endian 64-bit Unix time. */
#define FOOTER_LATCHED 20u
#define FOOTER_TIME    40u

/* 1997-01-01: SameBoy trusts no earlier footer, "there weren't any RTC
 * games that time" (gb.c:1059). */
#define EARLIEST_TIME UINT64_C(852076800)
#define DAY_SECONDS   UINT64_C(86400)

/* The clock `pending` clocks from now, as the lazy clock would show it
 * once run, written with unix_time (SameBoy gb.c:876-889). The cartridge
 * is left as it is: saving reads the core (gb.h). */
void gb_mbc3_save_footer(const gb_cart *cart, uint64_t pending,
                         uint8_t footer[GB_RTC_FOOTER], uint64_t unix_time)
{
    gb_mbc3 now = cart->regs.mbc3;
    unsigned i;

    run(&now, pending);
    memset(footer, 0, GB_RTC_FOOTER);
    for (i = 0; i < GB_RTC_REGS; i++) {
        footer[4u * i] = now.live[i];
        footer[FOOTER_LATCHED + 4u * i] = now.latched[i];
    }
    for (i = 0; i < 8u; i++)
        footer[FOOTER_TIME + i] = (uint8_t)(unix_time >> (8u * i));
}

/* Whole days step the 9-bit day counter alone, whose overflow sets the
 * carry (SameBoy GB_rtc_set_time(), timing.c:369-385). SameBoy steps them
 * one by one; their sum lands in the same place, so any elapsed time
 * loads in a bounded time (D15). */
static void add_days(uint8_t *r, uint64_t days)
{
    uint64_t day = (uint64_t)r[RTC_DL] | (uint64_t)(r[RTC_DH] & DH_DAY8) << 8;

    if (days >= 512u - day)
        r[RTC_DH] = (uint8_t)(r[RTC_DH] | DH_CARRY);
    day = (day + days % 512u) % 512u;
    r[RTC_DL] = (uint8_t)day;
    r[RTC_DH] = (uint8_t)((r[RTC_DH] & (0xFFu ^ DH_DAY8)) | (day >> 8));
}

/* Advances the live clock from `from` to `to`, as GB_rtc_set_time() does
 * (timing.c:345-417): nothing while halted; whole days while more than a
 * day is left (`last + 1 day < now`), then the rest second by second,
 * at most a day of them. */
static void set_time(gb_mbc3 *m, uint64_t from, uint64_t to)
{
    uint64_t elapsed = to - from;
    uint64_t days = elapsed > DAY_SECONDS ? (elapsed - 1u) / DAY_SECONDS : 0u;
    uint64_t seconds = elapsed - days * DAY_SECONDS;

    if (m->live[RTC_DH] & DH_HALT)
        return;
    add_days(m->live, days);
    while (seconds-- > 0u)
        tick(m->live);
}

/* Loading the clock (SameBoy GB_load_battery_from_buffer(),
 * gb.c:1013-1072). With the 48-byte footer both register sets are taken,
 * each keeping its register's bits (D21), and the live clock advances by
 * the time elapsed since the footer's. With no footer (NULL: none, or one
 * of another size, D1), the clock is kept; with a footer time after
 * unix_time or before 1997, nothing elapses; in both cases DH's carry is
 * set, SameBoy's hint that the clock was lost (gb.c:1066-1069, D15). The
 * sub-second counter goes on, as SameBoy's rtc_cycles. */
void gb_mbc3_load_footer(gb_cart *cart, const uint8_t *footer,
                         uint64_t unix_time)
{
    gb_mbc3 *m = &cart->regs.mbc3;
    uint64_t saved = 0u;
    unsigned i;

    if (footer != NULL) {
        for (i = 0; i < GB_RTC_REGS; i++) {
            m->live[i] = (uint8_t)(footer[4u * i] & rtc_bits[i]);
            m->latched[i] =
                (uint8_t)(footer[FOOTER_LATCHED + 4u * i] & rtc_bits[i]);
        }
        for (i = 8u; i-- > 0u;)
            saved = saved << 8 | footer[FOOTER_TIME + i];
        if (saved <= unix_time && saved >= EARLIEST_TIME) {
            set_time(m, saved, unix_time);
            return;
        }
    }
    m->live[RTC_DH] = (uint8_t)(m->live[RTC_DH] | DH_CARRY);
}
