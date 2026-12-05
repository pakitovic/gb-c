/*
 * cart.c - the cartridge: ROM with no mapper and MBC1 (docs/research/
 * phase-3.md, M5; GBCTR, "MBC1 mapper chip"; Pan Docs, "MBC1"). The ROM
 * is the frontend's, lent and never copied (gb.h); cartridge RAM lives in
 * the core.
 *
 * MBC1 bank arithmetic follows SameBoy's GB_update_mbc_mappings()
 * (mbc.c:49-64, standard wiring) and GBCTR. MBC1M multicarts are phase
 * 20 (D7, moved by the phase 7 roadmap). Battery-backed RAM is not
 * persisted yet (phase 7).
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
    cart->ramg = 0u;
    cart->bank1 = 0u; /* reads as 1 (SameBoy zeroes it, mbc.c) */
    cart->bank2 = 0u;
    cart->mode = 0u;
}

/* A byte of the ROM at a physical address; $FF past its end. */
static uint8_t rom_byte(const gb_cart *cart, uint32_t addr)
{
    addr &= cart->rom_mask;
    return addr < cart->rom_size ? cart->rom[addr] : 0xFFu;
}

/* MBC1 (GBCTR; SameBoy mbc.c:49-64): $0000-$3FFF maps bank 0, or in
 * MODE 1 bank BANK2 << 5; $4000-$7FFF maps BANK2 << 5 | BANK1, where a
 * BANK1 of 0 counts as 1 (checked on its 5 bits); RAM maps bank 0, or in
 * MODE 1 bank BANK2. */
static uint32_t mbc1_rom_bank(const gb_cart *cart, uint16_t addr)
{
    uint32_t high = (uint32_t)cart->bank2 << 5;

    if (addr < 0x4000u)
        return cart->mode ? high : 0u;
    return high | (cart->bank1 != 0u ? cart->bank1 : 1u);
}

static uint32_t ram_address(const gb_cart *cart, uint16_t addr)
{
    uint32_t bank = cart->mode ? cart->bank2 : 0u;

    return ((addr & 0x1FFFu) + bank * 0x2000u) & (cart->ram_size - 1u);
}

/* RAM answers only when present and enabled; otherwise nothing drives the
 * external bus (GBCTR, "Undriven bus values"). SameBoy returns its
 * decaying data bus there (memory.c:400-406); no phase 3 test reads it, and
 * Mooneye bits_ramg expects $FF (phase-3.md, M2). */
static int ram_on(const gb_cart *cart)
{
    return cart->ram_size != 0u && cart->ramg;
}

uint8_t gb_cart_read(const gb_cart *cart, uint16_t addr)
{
    if (cart->rom == NULL)
        return 0xFFu;
    if (addr < 0x8000u) {
        if (cart->mapper == GB_MAPPER_NONE)
            return rom_byte(cart, addr);
        return rom_byte(cart,
                        mbc1_rom_bank(cart, addr) * 0x4000u + (addr & 0x3FFFu));
    }
    return ram_on(cart) ? cart->ram[ram_address(cart, addr)] : 0xFFu;
}

/* MBC1 registers are write-only and decoded from A15-A13 only (GBCTR):
 * RAMG, BANK1, BANK2 and MODE each fill an 8 KiB range. With no mapper
 * writes go nowhere (Pan Docs, "No MBC"). */
void gb_cart_write(gb_cart *cart, uint16_t addr, uint8_t value)
{
    if (cart->mapper == GB_MAPPER_NONE)
        return;
    if (addr >= 0x8000u) {
        if (ram_on(cart))
            cart->ram[ram_address(cart, addr)] = value;
        return;
    }
    switch (addr >> 13) {
    case 0: /* RAMG: $xA enables (GBCTR, SameBoy memory.c:846) */
        cart->ramg = (uint8_t)((value & 0x0Fu) == 0x0Au);
        break;
    case 1:
        cart->bank1 = (uint8_t)(value & 0x1Fu);
        break;
    case 2:
        cart->bank2 = (uint8_t)(value & 0x03u);
        break;
    default:
        cart->mode = (uint8_t)(value & 0x01u);
        break;
    }
}
