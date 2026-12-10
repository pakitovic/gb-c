/*
 * mbc1.c - the MBC1 mapper (docs/research/phase-3.md, M5; GBCTR, "MBC1
 * mapper chip"; Pan Docs, "MBC1"), behind cart.c's dispatch
 * (docs/research/phase-7.md, D11).
 *
 * Bank arithmetic follows SameBoy's GB_update_mbc_mappings() (mbc.c:49-79)
 * and GBCTR, for the standard wiring and for MBC1M multicarts
 * (docs/research/phase-10.md, M1, D10), which the loader tells apart
 * (board.c).
 */
#include "mbc1.h"

#include "cart.h"

void gb_mbc1_reset(gb_cart *cart)
{
    gb_mbc1 *m = &cart->regs.mbc1;

    m->ramg = 0u;
    m->bank1 = 0u; /* reads as 1 (SameBoy zeroes it, mbc.c) */
    m->bank2 = 0u;
    m->mode = 0u;
}

/* $0000-$3FFF maps bank 0, or in MODE 1 bank BANK2 << 5; $4000-$7FFF maps
 * BANK2 << 5 | BANK1, where a BANK1 of 0 counts as 1 (checked on its 5
 * bits). An MBC1M wires only BANK1's low 4 bits to the ROM and BANK2 to
 * lines 18-19, so its shift is 4; the zero check still sees all 5 bits,
 * so BANK1 $10 maps each game's bank 0 (Pan Docs, "MBC1M"; GBCTR, "MBC1
 * multicarts"; SameBoy mbc.c:65-79). */
uint8_t gb_mbc1_read_rom(const gb_cart *cart, uint16_t addr)
{
    const gb_mbc1 *m = &cart->regs.mbc1;
    unsigned shift = cart->mbc1m ? 4u : 5u;
    uint32_t bank = (uint32_t)m->bank2 << shift;

    if (addr < 0x4000u)
        bank = m->mode ? bank : 0u;
    else if (m->bank1 == 0u)
        bank |= 1u;
    else
        bank |= m->bank1 & ((1u << shift) - 1u);
    return gb_cart_rom_byte(cart, bank * 0x4000u + (addr & 0x3FFFu));
}

/* RAM maps bank 0, or in MODE 1 bank BANK2, wrapped on the RAM size. An
 * MBC1M maps bank 0 in both modes, as SameBoy's (mbc.c:68-74); docboy
 * banks it as a plain MBC1, and no MBC1M cartridge has more than 8 KiB of
 * RAM to tell them apart (phase-10.md, M1, D10). */
static uint32_t ram_address(const gb_cart *cart, uint16_t addr)
{
    const gb_mbc1 *m = &cart->regs.mbc1;
    uint32_t bank = m->mode && !cart->mbc1m ? m->bank2 : 0u;

    return ((addr & 0x1FFFu) + bank * 0x2000u) & (cart->ram_size - 1u);
}

/* RAM answers only when present and enabled; otherwise nothing drives the
 * external bus (GBCTR, "Undriven bus values"), and the bus returns its
 * last value (bus.c; SameBoy memory.c:400-406, 429-433; phase-8.md,
 * step 8, reopening phase-7.md's D24). */
int gb_mbc1_ram_drives(const gb_cart *cart)
{
    return cart->ram_size != 0u && cart->regs.mbc1.ramg;
}

uint8_t gb_mbc1_read_ram(const gb_cart *cart, uint16_t addr)
{
    return gb_mbc1_ram_drives(cart) ? cart->ram[ram_address(cart, addr)]
                                    : 0xFFu;
}

void gb_mbc1_write_ram(gb_cart *cart, uint16_t addr, uint8_t value)
{
    if (gb_mbc1_ram_drives(cart))
        cart->ram[ram_address(cart, addr)] = value;
}

/* The registers are write-only and decoded from A15-A13 only (GBCTR):
 * RAMG, BANK1, BANK2 and MODE each fill an 8 KiB range. */
void gb_mbc1_write_reg(gb_cart *cart, uint16_t addr, uint8_t value)
{
    gb_mbc1 *m = &cart->regs.mbc1;

    switch (addr >> 13) {
    case 0: /* RAMG: $xA enables (GBCTR, SameBoy memory.c:846) */
        m->ramg = (uint8_t)((value & 0x0Fu) == 0x0Au);
        break;
    case 1:
        m->bank1 = (uint8_t)(value & 0x1Fu);
        break;
    case 2:
        m->bank2 = (uint8_t)(value & 0x03u);
        break;
    default:
        m->mode = (uint8_t)(value & 0x01u);
        break;
    }
}
