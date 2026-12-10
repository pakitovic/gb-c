/*
 * mbc3.c - the MBC3 mapper (docs/research/phase-7.md, M2-M4, D12, D14,
 * D20, D21; Pan Docs, "MBC3"), behind cart.c's dispatch (D11). Its
 * real-time clock is mbc3_rtc.c (docs/research/phase-10.md, D16).
 *
 * Banking as SameBoy's write_mbc() (memory.c:858-870),
 * GB_update_mbc_mappings() (mbc.c:88-97) and read_mbc_ram() and
 * write_mbc_ram() (memory.c:414-452, :1286-1314), for the MBC3 and for
 * the MBC30, which the loader tells apart (board.c;
 * docs/research/phase-10.md, M2, D10).
 * Any write to $6000-$7FFF latches the clock, as SameBoy's (D20), which
 * docboy's rising edge of bit 0 does not follow: a departure decided by
 * the maintainer.
 */
#include "mbc3.h"

#include "cart.h"
#include "mbc3_rtc.h"

#include <string.h>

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

/* $0000-$3FFF maps bank 0; $4000-$7FFF maps ROMB, 7 bits on an MBC3 and
 * 8 on an MBC30, where 0 counts as 1 (Pan Docs; SameBoy keeps 8 bits and
 * masks them to 7 unless is_mbc30, mbc.c:88-97). */
uint8_t gb_mbc3_read_rom(const gb_cart *cart, uint16_t addr)
{
    uint32_t bank = 0u;

    if (addr >= 0x4000u) {
        bank = cart->regs.mbc3.romb & (cart->mbc30 ? 0xFFu : 0x7Fu);
        bank = bank != 0u ? bank : 1u;
    }
    return gb_cart_rom_byte(cart, bank * 0x4000u + (addr & 0x3FFFu));
}

/* Where an access to $A000-$BFFF lands in RAM, or -1 for nowhere. An
 * MBC3 has four banks: with a clock, banks 4-7 reach nothing; without one
 * they alias 0-3. An MBC30 has eight (SameBoy memory.c:447-452,
 * :1305-1313, both cases skipped when is_mbc30). A RAM smaller than the
 * banks wraps, as SameBoy masks with mbc_ram_size - 1. */
static int32_t ram_address(const gb_cart *cart, uint16_t addr)
{
    uint32_t bank = cart->regs.mbc3.ramb;

    if (cart->ram_size == 0u)
        return -1;
    if (!cart->mbc30) {
        if (cart->rtc && bank > 3u)
            return -1;
        bank &= 3u;
    }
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

/* With RAMB bit 3 set, a write lands in the selected clock register
 * (mbc3_rtc.c). */
void gb_mbc3_write_ram(gb_cart *cart, uint16_t addr, uint8_t value)
{
    gb_mbc3 *m = &cart->regs.mbc3;
    int32_t at;

    if (!m->ramg)
        return;
    if (cart->rtc && m->rtc_mapped) {
        gb_mbc3_rtc_write(m, value);
        return;
    }
    at = ram_address(cart, addr);
    if (at >= 0)
        cart->ram[at] = value;
}

/* $0000-$1FFF RAMG, low nibble $A; $2000-$3FFF ROMB, 8 bits, of which an
 * MBC3 maps 7 (gb_mbc3_read_rom()); $4000-$5FFF RAMB, 3 bits and bit 3 for
 * the clock; $6000-$7FFF latches the clock on any write (SameBoy
 * memory.c:858-870; D20). */
void gb_mbc3_write_reg(gb_cart *cart, uint16_t addr, uint8_t value)
{
    gb_mbc3 *m = &cart->regs.mbc3;

    switch (addr >> 13) {
    case 0u:
        m->ramg = (uint8_t)((value & 0x0Fu) == 0x0Au);
        break;
    case 1u:
        m->romb = value;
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
