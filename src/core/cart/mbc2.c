/*
 * mbc2.c - the MBC2 mapper (docs/research/phase-7.md, M1, D12; GBCTR, "MBC2
 * mapper chip"; Pan Docs, "MBC2"), behind cart.c's dispatch (D11).
 *
 * Two registers inside $0000-$3FFF and 512 four-bit cells of RAM inside
 * the chip, as SameBoy's write_mbc() (memory.c:852-856),
 * GB_update_mbc_mappings() (mbc.c:82-87) and read_mbc_ram()
 * (memory.c:452-455).
 */
#include "mbc2.h"

#include "cart.h"

void gb_mbc2_reset(gb_cart *cart)
{
    gb_mbc2 *m = &cart->regs.mbc2;

    m->ramg = 0u;
    /* ROMB powers on at 0, as SameBoy's memset in GB_reset() (gb.c:1716)
     * leaves mbc2.rom_bank; 0 maps bank 1 (gb_mbc2_read_rom()). */
    m->romb = 0u;
}

/* $0000-$3FFF maps bank 0; $4000-$7FFF maps ROMB, where 0 counts as 1
 * (GBCTR; SameBoy mbc.c:82-87). */
uint8_t gb_mbc2_read_rom(const gb_cart *cart, uint16_t addr)
{
    uint32_t bank = 0u;

    if (addr >= 0x4000u)
        bank = cart->regs.mbc2.romb != 0u ? cart->regs.mbc2.romb : 1u;
    return gb_cart_rom_byte(cart, bank * 0x4000u + (addr & 0x3FFFu));
}

/* A0-A8 address the 512 cells, so they repeat over $A000-$BFFF (GBCTR).
 * cart.c gives an MBC2 a ram_size of 512 whatever the header says. */
static uint32_t ram_address(uint16_t addr)
{
    return addr & 0x01FFu;
}

/* Disabled RAM drives nothing (SameBoy memory.c:400-406; the bus answers,
 * bus.c). The built-in RAM is always there. */
int gb_mbc2_ram_drives(const gb_cart *cart)
{
    return cart->regs.mbc2.ramg != 0u;
}

/* Disabled, it reads $FF here and the bus answers (bus.c). A cell has
 * 4 bits; the upper nibble is undriven and reads 1 (GBCTR, "usually 1";
 * SameBoy and docboy value | $F0). */
uint8_t gb_mbc2_read_ram(const gb_cart *cart, uint16_t addr)
{
    if (!cart->regs.mbc2.ramg)
        return 0xFFu;
    return (uint8_t)(cart->ram[ram_address(addr)] | 0xF0u);
}

/* The whole byte is kept, as SameBoy's write_mbc_ram() keeps it, so the
 * .sav holds what SameBoy's holds (D12); only the read masks. */
void gb_mbc2_write_ram(gb_cart *cart, uint16_t addr, uint8_t value)
{
    if (cart->regs.mbc2.ramg)
        cart->ram[ram_address(addr)] = value;
}

/* Address bit 8 picks the register inside $0000-$3FFF: RAMG with A8 = 0,
 * ROMB with A8 = 1. Writes to $4000-$7FFF reach neither (GBCTR; SameBoy
 * addr & 0x4100, memory.c:853-856). Both keep 4 bits. */
void gb_mbc2_write_reg(gb_cart *cart, uint16_t addr, uint8_t value)
{
    gb_mbc2 *m = &cart->regs.mbc2;

    if (addr & 0x4000u)
        return;
    if (addr & 0x0100u)
        m->romb = (uint8_t)(value & 0x0Fu);
    else
        m->ramg = (uint8_t)((value & 0x0Fu) == 0x0Au);
}
