/*
 * cart.c - the cartridge: the header, the ROM, the RAM and the dispatch to
 * one file per mapper (docs/research/phase-7.md, D2, D11). The ROM is the
 * frontend's, lent and never copied (gb.h); cartridge RAM lives in the
 * core. A ROM with no mapper is handled here (Pan Docs, "No MBC"); MBC1
 * is mbc1.c. Battery-backed RAM is not persisted yet (phase 7, D15).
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

/* RAM size code at $0149 (Pan Docs, "The Cartridge Header"; SameBoy's
 * ram_sizes[], mbc.c). MBC1 reaches 4 banks of 8 KiB, so the 64 and
 * 128 KiB codes are capped there: the rest could never be addressed. */
static uint32_t ram_size_for(uint8_t code)
{
    static const uint32_t sizes[6] = {0u,      0x800u,   0x2000u,
                                      0x8000u, 0x20000u, 0x10000u};
    uint32_t size = code < 6u ? sizes[code] : 0u;

    return size < GB_CART_RAM_MAX ? size : GB_CART_RAM_MAX;
}

gb_status gb_cart_load(gb_cart *cart, const uint8_t *rom, size_t size)
{
    int has_ram;

    if (rom == NULL)
        return GB_ERR_INVALID_ARGUMENT;
    if (size < HEADER_END)
        return GB_ERR_BAD_ROM;
    has_ram = 0;
    switch (rom[HEADER_TYPE]) {
    case 0x00: /* ROM only */
        cart->mapper = GB_MAPPER_NONE;
        break;
    case 0x01: /* MBC1 */
        cart->mapper = GB_MAPPER_MBC1;
        break;
    case 0x02: /* MBC1+RAM */
    case 0x03: /* MBC1+RAM+BATTERY */
        cart->mapper = GB_MAPPER_MBC1;
        has_ram = 1;
        break;
    default:
        return GB_ERR_UNSUPPORTED;
    }
    cart->rom = rom;
    cart->rom_size = size;
    cart->rom_mask = rom_mask_for(size);
    cart->ram_size = has_ram ? ram_size_for(rom[HEADER_RAMSIZE]) : 0u;
    memset(cart->ram, 0xFF, sizeof cart->ram);
    gb_cart_reset(cart);
    return GB_OK;
}

void gb_cart_reset(gb_cart *cart)
{
    switch (cart->mapper) {
    case GB_MAPPER_MBC1:
        gb_mbc1_reset(cart);
        break;
    default:
        break;
    }
}

uint8_t gb_cart_rom_byte(const gb_cart *cart, uint32_t addr)
{
    addr &= cart->rom_mask;
    return addr < cart->rom_size ? cart->rom[addr] : 0xFFu;
}

uint8_t gb_cart_read(const gb_cart *cart, uint16_t addr)
{
    if (cart->rom == NULL)
        return 0xFFu;
    switch (cart->mapper) {
    case GB_MAPPER_MBC1:
        return addr < 0x8000u ? gb_mbc1_read_rom(cart, addr)
                              : gb_mbc1_read_ram(cart, addr);
    default:
        return addr < 0x8000u ? gb_cart_rom_byte(cart, addr) : 0xFFu;
    }
}

/* With no mapper, writes go nowhere (Pan Docs, "No MBC"). */
void gb_cart_write(gb_cart *cart, uint16_t addr, uint8_t value)
{
    switch (cart->mapper) {
    case GB_MAPPER_MBC1:
        if (addr < 0x8000u)
            gb_mbc1_write_reg(cart, addr, value);
        else
            gb_mbc1_write_ram(cart, addr, value);
        break;
    default:
        break;
    }
}
