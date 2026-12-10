/*
 * huc1.c - the HuC1 mapper (docs/research/phase-10.md, M5, M8, D12; Pan
 * Docs, "HuC1"), behind cart.c's dispatch, as SameBoy's write_mbc()
 * (memory.c:940-945), GB_update_mbc_mappings() (mbc.c:140-143),
 * read_mbc_ram() (memory.c:400-411) and write_mbc_ram() (:1270-1282).
 * docboy (huc1.tpp) differs where M5's table says; SameBoy is followed
 * (D4, D12).
 *
 * No RAM enable: $0000-$1FFF switches $A000-$BFFF between the RAM and the
 * cartridge's infrared port. With no peer (phase 20) the receiver reads
 * dark and the LED goes nowhere (M8).
 */
#include "huc1.h"

#include "cart.h"

/* The receiver's byte with no light: bit 0 is the input (Pan Docs). It
 * reads dark whatever the LED does, as docboy's 0xC0; SameBoy's receiver
 * also sees the cartridge's own LED (ir_run(), timing.c:142-193), an echo
 * left for phase 20 (docs/research/phase-10.md, M8, D22). */
#define IR_DARK 0xC0u

/* RAM mode, and $4000-$7FFF on bank 1 (SameBoy's reset zeroes the
 * registers and GB_reset_mbc() maps bank 1, mbc.c:291; docboy reset(),
 * huc1.tpp:175-180). SameBoy keeps that mapping only until its next
 * write to the cartridge, which maps bank_low, 0 (memory.c:1014), a cache
 * of its own; gb-c holds 1 in the register, as docboy (D23). They part
 * only if a game writes $0000-$1FFF or $4000-$7FFF before its first ROM
 * bank. */
void gb_huc1_reset(gb_cart *cart)
{
    gb_huc1 *m = &cart->regs.huc1;

    m->romb = 1u;
    m->ramb = 0u;
    m->ir = 0u;
}

/* $0000-$3FFF maps bank 0; $4000-$7FFF maps ROMB, bank 0 included: no
 * 0 -> 1 rule (SameBoy mbc_rom_bank = bank_low; docboy has one, M5). */
uint8_t gb_huc1_read_rom(const gb_cart *cart, uint16_t addr)
{
    uint32_t bank = addr >= 0x4000u ? cart->regs.huc1.romb : 0u;

    return gb_cart_rom_byte(cart, bank * 0x4000u + (addr & 0x3FFFu));
}

/* RAMB picks an 8 KiB bank, wrapped on the RAM's size (SameBoy
 * & (mbc_ram_size - 1)). */
static uint32_t ram_address(const gb_cart *cart, uint16_t addr)
{
    uint32_t bank = cart->regs.huc1.ramb;

    return (bank * 0x2000u + (addr & 0x1FFFu)) & (cart->ram_size - 1u);
}

/* The infrared port always answers; the RAM when there is some (SameBoy
 * reads the port before it looks for RAM, memory.c:409-411, and with no
 * RAM returns the bus, :435-438). */
int gb_huc1_ram_drives(const gb_cart *cart)
{
    return cart->regs.huc1.ir || cart->ram_size != 0u;
}

uint8_t gb_huc1_read_ram(const gb_cart *cart, uint16_t addr)
{
    if (cart->regs.huc1.ir)
        return IR_DARK;
    if (cart->ram_size == 0u)
        return 0xFFu;
    return cart->ram[ram_address(cart, addr)];
}

/* In IR mode a write's bit 0 drives the LED, which nothing sees yet (D22):
 * the RAM is left alone (SameBoy memory.c:1274-1282; docboy ignores it). */
void gb_huc1_write_ram(gb_cart *cart, uint16_t addr, uint8_t value)
{
    if (!cart->regs.huc1.ir && cart->ram_size != 0u)
        cart->ram[ram_address(cart, addr)] = value;
}

/* The register is chosen by A15-A13 (SameBoy addr & 0xF000): the mode at
 * $0000-$1FFF, IR on a low nibble of $E and RAM on anything else; ROMB's
 * 6 bits at $2000-$3FFF; RAMB's 3 bits at $4000-$5FFF (SameBoy's
 * bitfields bank_low:6, bank_high:3; docboy keeps 2, M5). $6000-$7FFF
 * decodes nothing (Pan Docs). */
void gb_huc1_write_reg(gb_cart *cart, uint16_t addr, uint8_t value)
{
    gb_huc1 *m = &cart->regs.huc1;

    switch (addr & 0xE000u) {
    case 0x0000u:
        m->ir = (uint8_t)((value & 0x0Fu) == 0x0Eu);
        break;
    case 0x2000u:
        m->romb = (uint8_t)(value & 0x3Fu);
        break;
    case 0x4000u:
        m->ramb = (uint8_t)(value & 0x07u);
        break;
    default:
        break;
    }
}
