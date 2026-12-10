/*
 * m161.c - M161, the latch of Mani's 4 in 1 (docs/research/phase-10.md,
 * M4, D4, D12; Pan Docs, "M161", from tauwasser's schematic), behind
 * cart.c's dispatch. SameBoy has no M161; this follows docboy
 * (cartridge/m161/m161.tpp), which is exactly Pan Docs' latch.
 *
 * A 74HC161A wired as a latch: its outputs drive ROM A15-A17, so one bank
 * fills the whole of $0000-$7FFF. The first write latches data bits 0-2,
 * and the fourth input, tied high, then keeps the latch closed until
 * power-off. No RAM: $A000-$BFFF is cart.c's, with nothing to drive it.
 */
#include "m161.h"

#include "cart.h"

#define M161_BANK 0x8000u

/* Bank 0, the menu, at power-on, and the latch open (Pan Docs; docboy
 * reset(), m161.tpp:156-159). A reset is a power cycle for the cartridge
 * (D12). */
void gb_m161_reset(gb_cart *cart)
{
    cart->regs.m161.bank = 0u;
    cart->regs.m161.locked = 0u;
}

/* The bank wraps on the ROM's size, as every board's (docboy
 * mask_by_pow2). */
uint8_t gb_m161_read_rom(const gb_cart *cart, uint16_t addr)
{
    return gb_cart_rom_byte(cart, cart->regs.m161.bank * M161_BANK
                                      + (addr & (M161_BANK - 1u)));
}

/* Any write to $0000-$7FFF clocks the latch while it is open, a write
 * that selects bank 0 included (docboy write_rom(), m161.tpp). */
void gb_m161_write_reg(gb_cart *cart, uint8_t value)
{
    gb_m161 *m = &cart->regs.m161;

    if (m->locked)
        return;
    m->bank = (uint8_t)(value & 0x07u);
    m->locked = 1u;
}
