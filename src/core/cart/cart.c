/*
 * cart.c - the cartridge: the header, the ROM, the RAM and the dispatch to
 * one file per mapper (docs/research/phase-7.md, D2, D11). The ROM is the
 * frontend's, lent and never copied (gb.h); cartridge RAM lives in the
 * core. A cartridge with no mapper, ROM only or ROM+RAM, is handled here
 * (Pan Docs, "No MBC"); MBC1 is mbc1.c, MBC2 mbc2.c, MBC3 mbc3.c and its
 * clock mbc3_rtc.c, MBC5 mbc5.c. The battery's .sav buffer is built and
 * read here (D15).
 */
#include "cart.h"

#include <string.h>

/* Header fields (Pan Docs, "The Cartridge Header"). */
#define HEADER_END     0x0150u
#define HEADER_TYPE    0x0147u
#define HEADER_RAMSIZE 0x0149u

/* SameBoy's rounded_rom_size() (gb.c): the bank count rounded up to a
 * power of two, at least 32 KiB. Done on a uint32_t: MBC5, the widest
 * mapper here, addresses at most 8 MiB. */
static uint32_t rom_mask_for(size_t size)
{
    uint32_t rounded = 0x8000u;

    while (rounded < size && rounded < 0x80000000u)
        rounded <<= 1;
    return rounded - 1u;
}

/* RAM size code at $0149: 0, 2, 8, 32, 128 and 64 KiB for codes 0-5, and
 * nothing for an undefined code (Pan Docs, "The Cartridge Header"; SameBoy
 * ram_sizes[], mbc.c:223). No cap below the largest code (D5): a mapper
 * whose bank bits reach less addresses part of it, as in SameBoy. */
#define RAM_2K   0x800u
#define RAM_8K   0x2000u
#define RAM_32K  0x8000u
#define RAM_64K  0x10000u
#define RAM_128K 0x20000u
#define MBC2_RAM 0x200u

_Static_assert(RAM_2K <= GB_CART_RAM_MAX && RAM_8K <= GB_CART_RAM_MAX
                   && RAM_32K <= GB_CART_RAM_MAX && RAM_64K <= GB_CART_RAM_MAX
                   && RAM_128K <= GB_CART_RAM_MAX,
               "gb_cart holds every RAM size a header declares (D5)");

static uint32_t ram_size_for(uint8_t code)
{
    static const uint32_t sizes[6] = {0u,      RAM_2K,   RAM_8K,
                                      RAM_32K, RAM_128K, RAM_64K};

    return code < 6u ? sizes[code] : 0u;
}

/* What the type byte at $0147 says (Pan Docs, "The Cartridge Header";
 * SameBoy GB_cart_defs, mbc.c). */
typedef struct cart_type {
    uint8_t mapper;  /* GB_MAPPER_* */
    uint8_t ram;     /* 1 when the type wires RAM */
    uint8_t battery; /* 1 when the type keeps it with a battery */
    uint8_t rumble;  /* 1 when the type has a motor */
    uint8_t rtc;     /* 1 when the type has MBC3's clock */
} cart_type;

/* The loader is strict (docs/research/phase-7.md, D10): a type maps to
 * its mapper or is refused, never to a nearby one, and none of SameBoy's
 * header repairs (mbc.c:189-206, M8) enters, since they read the ROM's
 * size or contents (AGENTS.md, rule 3). One row per type, as Pan Docs'
 * table: mapper, RAM, battery, motor, clock. */
static int decode_type(uint8_t type, cart_type *out)
{
    /* clang-format off */
    static const struct { uint8_t type; cart_type def; } types[] = {
        {0x00, {GB_MAPPER_NONE, 0u, 0u, 0u, 0u}}, /* ROM only */
        {0x01, {GB_MAPPER_MBC1, 0u, 0u, 0u, 0u}}, /* MBC1 */
        {0x02, {GB_MAPPER_MBC1, 1u, 0u, 0u, 0u}}, /* MBC1+RAM */
        {0x03, {GB_MAPPER_MBC1, 1u, 1u, 0u, 0u}}, /* MBC1+RAM+BATTERY */
        {0x05, {GB_MAPPER_MBC2, 1u, 0u, 0u, 0u}}, /* MBC2 */
        {0x06, {GB_MAPPER_MBC2, 1u, 1u, 0u, 0u}}, /* MBC2+BATTERY */
        {0x08, {GB_MAPPER_NONE, 1u, 0u, 0u, 0u}}, /* ROM+RAM */
        {0x09, {GB_MAPPER_NONE, 1u, 1u, 0u, 0u}}, /* ROM+RAM+BATTERY */
        {0x0F, {GB_MAPPER_MBC3, 0u, 1u, 0u, 1u}}, /* MBC3+TIMER+BATTERY */
        {0x10, {GB_MAPPER_MBC3, 1u, 1u, 0u, 1u}}, /* MBC3+TIMER+RAM+BATTERY */
        {0x11, {GB_MAPPER_MBC3, 0u, 0u, 0u, 0u}}, /* MBC3 */
        {0x12, {GB_MAPPER_MBC3, 1u, 0u, 0u, 0u}}, /* MBC3+RAM */
        {0x13, {GB_MAPPER_MBC3, 1u, 1u, 0u, 0u}}, /* MBC3+RAM+BATTERY */
        {0x19, {GB_MAPPER_MBC5, 0u, 0u, 0u, 0u}}, /* MBC5 */
        {0x1A, {GB_MAPPER_MBC5, 1u, 0u, 0u, 0u}}, /* MBC5+RAM */
        {0x1B, {GB_MAPPER_MBC5, 1u, 1u, 0u, 0u}}, /* MBC5+RAM+BATTERY */
        {0x1C, {GB_MAPPER_MBC5, 0u, 0u, 1u, 0u}}, /* MBC5+RUMBLE */
        {0x1D, {GB_MAPPER_MBC5, 1u, 0u, 1u, 0u}}, /* MBC5+RUMBLE+RAM */
        {0x1E, {GB_MAPPER_MBC5, 1u, 1u, 1u, 0u}}, /* MBC5+RUMBLE+RAM+BATTERY */
    };
    /* clang-format on */
    size_t i;

    for (i = 0; i < sizeof types / sizeof types[0]; i++) {
        if (types[i].type == type) {
            *out = types[i].def;
            return 1;
        }
    }
    return 0;
}

gb_status gb_cart_load(gb_cart *cart, const uint8_t *rom, size_t size)
{
    cart_type type;

    if (rom == NULL)
        return GB_ERR_INVALID_ARGUMENT;
    if (size < HEADER_END)
        return GB_ERR_BAD_ROM;
    if (!decode_type(rom[HEADER_TYPE], &type))
        return GB_ERR_UNSUPPORTED;
    cart->rom = rom;
    cart->rom_size = size;
    cart->rom_mask = rom_mask_for(size);
    cart->mapper = type.mapper;
    cart->battery = type.battery;
    cart->rumble = type.rumble;
    cart->rtc = type.rtc;
    cart->ram_size = type.ram ? ram_size_for(rom[HEADER_RAMSIZE]) : 0u;
    /* MBC2's RAM is the chip's own 512 cells, whatever $0149 says (Pan
     * Docs, "MBC2"; SameBoy mbc.c:211-212). */
    if (type.mapper == GB_MAPPER_MBC2)
        cart->ram_size = MBC2_RAM;
    memset(cart->ram, 0xFF, sizeof cart->ram);
    /* A new cartridge's registers and clock start at 0 (D14); a reset
     * later keeps the clock (gb_cart_reset()). */
    memset(&cart->regs, 0, sizeof cart->regs);
    gb_cart_reset(cart);
    return GB_OK;
}

void gb_cart_reset(gb_cart *cart)
{
    switch (cart->mapper) {
    case GB_MAPPER_MBC1:
        gb_mbc1_reset(cart);
        break;
    case GB_MAPPER_MBC2:
        gb_mbc2_reset(cart);
        break;
    case GB_MAPPER_MBC3:
        gb_mbc3_reset(cart);
        break;
    case GB_MAPPER_MBC5:
        gb_mbc5_reset(cart);
        break;
    default:
        break;
    }
}

void gb_cart_advance(gb_cart *cart, uint64_t clocks)
{
    if (cart->mapper == GB_MAPPER_MBC3 && cart->rtc)
        gb_mbc3_advance(cart, clocks);
}

/* What the battery keeps: the RAM, and MBC3's clock in a 48-byte footer;
 * nothing without a battery, or with a battery and neither (SameBoy
 * GB_save_battery_size(), gb.c:827-844; D1). */
size_t gb_cart_battery_size(const gb_cart *cart)
{
    if (cart->rom == NULL || !cart->battery)
        return 0u;
    return cart->ram_size + (cart->rtc ? GB_RTC_FOOTER : 0u);
}

/* The RAM as it is, then the footer (SameBoy GB_save_battery_to_buffer(),
 * gb.c:846-890). A buffer shorter than the size is refused, as SameBoy's
 * EIO; with nothing to keep, nothing is written. */
gb_status gb_cart_save_battery(const gb_cart *cart, uint64_t pending,
                               uint8_t *buffer, size_t size, uint64_t unix_time)
{
    size_t need = gb_cart_battery_size(cart);

    if (need == 0u)
        return GB_OK;
    if (buffer == NULL || size < need)
        return GB_ERR_INVALID_ARGUMENT;
    memcpy(buffer, cart->ram, cart->ram_size);
    if (cart->rtc)
        gb_mbc3_save_footer(cart, pending, buffer + cart->ram_size, unix_time);
    return GB_OK;
}

/* SameBoy's GB_load_battery_from_buffer() (gb.c:970-1075): as much RAM as
 * the buffer holds, whatever the type says, then for MBC3's clock the
 * footer when exactly 48 bytes follow the RAM, the only footer D1 reads. */
gb_status gb_cart_load_battery(gb_cart *cart, const uint8_t *buffer,
                               size_t size, uint64_t unix_time)
{
    if (buffer == NULL && size != 0u)
        return GB_ERR_INVALID_ARGUMENT;
    if (size != 0u)
        memcpy(cart->ram, buffer,
               size < cart->ram_size ? size : cart->ram_size);
    if (cart->rtc)
        gb_mbc3_load_footer(cart,
                            size == cart->ram_size + GB_RTC_FOOTER
                                ? buffer + cart->ram_size
                                : NULL,
                            unix_time);
    return GB_OK;
}

/* Only MBC5 types $1C-$1E carry a motor (Pan Docs, "MBC5"; M10). */
uint8_t gb_cart_motor(const gb_cart *cart)
{
    return cart->mapper == GB_MAPPER_MBC5 ? cart->regs.mbc5.motor : 0u;
}

uint8_t gb_cart_rom_byte(const gb_cart *cart, uint32_t addr)
{
    addr &= cart->rom_mask;
    return addr < cart->rom_size ? cart->rom[addr] : 0xFFu;
}

/* With no mapper, RAM is ROM+RAM's ($08, $09): a discrete decoder wires
 * it to $A000-$BFFF with no gate, always on (Pan Docs, "No MBC"; docboy
 * nombc.tpp:27-44). SameBoy never enables it (memory.c:843); gb-c does
 * not follow it (docs/research/phase-7.md, M6, D23). A RAM smaller than
 * the window wraps, as SameBoy masks with mbc_ram_size - 1. Type $00 has
 * no RAM, whatever $0149 says (D10). */
static uint32_t ram_address(const gb_cart *cart, uint16_t addr)
{
    return (addr & 0x1FFFu) & (cart->ram_size - 1u);
}

uint8_t gb_cart_read(const gb_cart *cart, uint16_t addr)
{
    if (cart->rom == NULL)
        return 0xFFu;
    switch (cart->mapper) {
    case GB_MAPPER_MBC1:
        return addr < 0x8000u ? gb_mbc1_read_rom(cart, addr)
                              : gb_mbc1_read_ram(cart, addr);
    case GB_MAPPER_MBC2:
        return addr < 0x8000u ? gb_mbc2_read_rom(cart, addr)
                              : gb_mbc2_read_ram(cart, addr);
    case GB_MAPPER_MBC3:
        return addr < 0x8000u ? gb_mbc3_read_rom(cart, addr)
                              : gb_mbc3_read_ram(cart, addr);
    case GB_MAPPER_MBC5:
        return addr < 0x8000u ? gb_mbc5_read_rom(cart, addr)
                              : gb_mbc5_read_ram(cart, addr);
    default:
        if (addr < 0x8000u)
            return gb_cart_rom_byte(cart, addr);
        return cart->ram_size != 0u ? cart->ram[ram_address(cart, addr)]
                                    : 0xFFu;
    }
}

int gb_cart_drives(const gb_cart *cart, uint16_t addr)
{
    if (cart->rom == NULL)
        return 0;
    if (addr < 0x8000u)
        return 1;
    switch (cart->mapper) {
    case GB_MAPPER_MBC1:
        return gb_mbc1_ram_drives(cart);
    case GB_MAPPER_MBC2:
        return gb_mbc2_ram_drives(cart);
    case GB_MAPPER_MBC3:
        return gb_mbc3_ram_drives(cart);
    case GB_MAPPER_MBC5:
        return gb_mbc5_ram_drives(cart);
    default:
        return cart->ram_size != 0u;
    }
}

/* With no mapper, writes to $0000-$7FFF go nowhere (Pan Docs, "No MBC"). */
void gb_cart_write(gb_cart *cart, uint16_t addr, uint8_t value)
{
    switch (cart->mapper) {
    case GB_MAPPER_MBC1:
        if (addr < 0x8000u)
            gb_mbc1_write_reg(cart, addr, value);
        else
            gb_mbc1_write_ram(cart, addr, value);
        break;
    case GB_MAPPER_MBC2:
        if (addr < 0x8000u)
            gb_mbc2_write_reg(cart, addr, value);
        else
            gb_mbc2_write_ram(cart, addr, value);
        break;
    case GB_MAPPER_MBC3:
        if (addr < 0x8000u)
            gb_mbc3_write_reg(cart, addr, value);
        else
            gb_mbc3_write_ram(cart, addr, value);
        break;
    case GB_MAPPER_MBC5:
        if (addr < 0x8000u)
            gb_mbc5_write_reg(cart, addr, value);
        else
            gb_mbc5_write_ram(cart, addr, value);
        break;
    default:
        if (addr >= 0x8000u && cart->ram_size != 0u)
            cart->ram[ram_address(cart, addr)] = value;
        break;
    }
}
