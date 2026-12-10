/*
 * mbc5.c - the MBC5 mapper (docs/research/phase-7.md, M5, M10, D13; GBCTR,
 * "MBC5 mapper chip"; Pan Docs, "MBC5"), behind cart.c's dispatch (D11).
 *
 * Four registers in $0000-$5FFF, as SameBoy's write_mbc()
 * (memory.c:872-886), GB_update_mbc_mappings() (mbc.c:98-101) and
 * read_mbc_ram(). On a type with a motor ($1C-$1E), RAMB's bit 3 drives
 * it and only bits 0-2 select RAM; the bus reports each change of the
 * line to the frontend (gb_cart_motor(), bus.c; D9, D16).
 */
#include "mbc5.h"

#include "cart.h"

/* ROMB powers on at 1, RAMG and RAMB at 0, so the motor is off (Pan Docs,
 * "MBC5"; SameBoy GB_reset_mbc(), mbc.c:278-282). */
void gb_mbc5_reset(gb_cart *cart)
{
    gb_mbc5 *m = &cart->regs.mbc5;

    m->ramg = 0u;
    m->romb = 1u;
    m->ramb = 0u;
    m->motor = 0u;
}

/* $0000-$3FFF maps bank 0; $4000-$7FFF maps ROMB's 9 bits, bank 0
 * included: MBC5 has no 0 -> 1 rule (GBCTR; Pan Docs; SameBoy
 * rom_bank_low | rom_bank_high << 8, mbc.c:100; gb.h:447-448). */
uint8_t gb_mbc5_read_rom(const gb_cart *cart, uint16_t addr)
{
    uint32_t bank = addr >= 0x4000u ? cart->regs.mbc5.romb : 0u;

    return gb_cart_rom_byte(cart, bank * 0x4000u + (addr & 0x3FFFu));
}

/* RAMB picks an 8 KiB bank. A RAM smaller than the banks reach wraps on
 * its size, as in SameBoy. */
static uint32_t ram_address(const gb_cart *cart, uint16_t addr)
{
    uint32_t bank = cart->regs.mbc5.ramb;

    return (bank * 0x2000u + (addr & 0x1FFFu)) & (cart->ram_size - 1u);
}

/* Disabled or absent RAM drives nothing (SameBoy memory.c:400-406,
 * 429-433); the bus answers (bus.c). */
int gb_mbc5_ram_drives(const gb_cart *cart)
{
    return cart->regs.mbc5.ramg && cart->ram_size != 0u;
}

uint8_t gb_mbc5_read_ram(const gb_cart *cart, uint16_t addr)
{
    if (!gb_mbc5_ram_drives(cart))
        return 0xFFu;
    return cart->ram[ram_address(cart, addr)];
}

void gb_mbc5_write_ram(gb_cart *cart, uint16_t addr, uint8_t value)
{
    if (cart->regs.mbc5.ramg && cart->ram_size != 0u)
        cart->ram[ram_address(cart, addr)] = value;
}

/* The register is chosen by A15-A12 (GBCTR; SameBoy addr & 0xF000):
 * RAMG at $0000-$1FFF, a full 8-bit compare with $0A (GBCTR, "upper bits
 * matter"; SameBoy value == 0x0A; not docboy's nibble compare, M5); ROMB's
 * low 8 bits at $2000-$2FFF and its bit 8 at $3000-$3FFF; RAMB's 4 bits
 * at $4000-$5FFF. $6000-$7FFF decodes nothing. */
void gb_mbc5_write_reg(gb_cart *cart, uint16_t addr, uint8_t value)
{
    gb_mbc5 *m = &cart->regs.mbc5;

    switch (addr & 0xF000u) {
    case 0x0000u:
    case 0x1000u:
        m->ramg = (uint8_t)(value == 0x0Au);
        break;
    case 0x2000u:
        m->romb = (uint16_t)((m->romb & 0x100u) | value);
        break;
    case 0x3000u:
        m->romb = (uint16_t)((m->romb & 0xFFu) | (value & 0x01u) << 8);
        break;
    case 0x4000u:
    case 0x5000u:
        /* With a motor, bit 3 drives it and is no bank bit: RAMB keeps
         * bits 0-2 and the line is held apart, as SameBoy's ram_bank and
         * rumble_strength (memory.c:877-884). */
        if (cart->rumble) {
            m->motor = (uint8_t)((value >> 3) & 1u);
            m->ramb = (uint8_t)(value & 0x07u);
        } else {
            m->ramb = (uint8_t)(value & 0x0Fu);
        }
        break;
    default:
        break;
    }
}
