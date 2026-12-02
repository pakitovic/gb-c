/*
 * cart.c - the cartridge: ROM with no mapper (docs/research/phase-3.md,
 * M5). The ROM is the frontend's, lent and never copied (gb.h).
 */
#include "core.h"

#include <string.h>

/* Header fields (Pan Docs, "The Cartridge Header"). */
#define HEADER_END     0x0150u
#define HEADER_TYPE    0x0147u
#define HEADER_RAMSIZE 0x0149u

/* SameBoy's rounded_rom_size() (gb.c): the bank count rounded up to a
 * power of two, at least 32 KiB. Done on a uint32_t: MBC1 addresses at
 * most 2 MiB, and larger ROMs are capped there by the mapper anyway. */
static uint32_t rom_mask_for(size_t size)
{
    uint32_t rounded = 0x8000u;

    while (rounded < size && rounded < 0x80000000u)
        rounded <<= 1;
    return rounded - 1u;
}

gb_status gb_cart_load(gb_cart *cart, const uint8_t *rom, size_t size)
{
    if (rom == NULL)
        return GB_ERR_INVALID_ARGUMENT;
    if (size < HEADER_END)
        return GB_ERR_BAD_ROM;
    switch (rom[HEADER_TYPE]) {
    case 0x00: /* ROM only */
        cart->mapper = GB_MAPPER_NONE;
        break;
    default:
        return GB_ERR_UNSUPPORTED;
    }
    cart->rom = rom;
    cart->rom_size = size;
    cart->rom_mask = rom_mask_for(size);
    cart->ram_size = 0u;
    memset(cart->ram, 0xFF, sizeof cart->ram);
    gb_cart_reset(cart);
    return GB_OK;
}

void gb_cart_reset(gb_cart *cart)
{
    cart->ramg = 0u;
    cart->bank1 = 1u;
    cart->bank2 = 0u;
    cart->mode = 0u;
}

/* A byte of the ROM at a physical address; $FF past its end. */
static uint8_t rom_byte(const gb_cart *cart, uint32_t addr)
{
    addr &= cart->rom_mask;
    return addr < cart->rom_size ? cart->rom[addr] : 0xFFu;
}

uint8_t gb_cart_read(const gb_cart *cart, uint16_t addr)
{
    if (cart->rom == NULL)
        return 0xFFu;
    if (addr < 0x8000u)
        return rom_byte(cart, addr);
    /* No cartridge RAM: nothing drives the external bus (GBCTR,
     * "Undriven bus values"). */
    return 0xFFu;
}

void gb_cart_write(gb_cart *cart, uint16_t addr, uint8_t value)
{
    (void)cart;
    (void)addr;
    (void)value; /* no mapper: writes go nowhere (Pan Docs, "No MBC") */
}
