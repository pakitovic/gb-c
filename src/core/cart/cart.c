/*
 * cart.c - the cartridge: the header, the ROM, the RAM and the dispatch to
 * one file per mapper (docs/research/phase-7.md, D2, D11). The ROM is the
 * frontend's, lent and never copied (gb.h); cartridge RAM lives in the
 * core. A cartridge with no mapper, ROM only or ROM+RAM, is handled here
 * (Pan Docs, "No MBC"); MBC1 is mbc1.c, MBC2 mbc2.c, MBC3 mbc3.c and its
 * clock mbc3_rtc.c, MBC5 mbc5.c, MMM01 mmm01.c, M161 m161.c, HuC1 huc1.c
 * and HuC3 huc3.c. The battery's .sav buffer is built and read here
 * (D15). The board is read off the ROM by board.c.
 */
#include "cart.h"

#include <string.h>

/* Header fields (Pan Docs, "The Cartridge Header"). */
#define HEADER_END 0x0150u

gb_status gb_cart_load(gb_cart *cart, const uint8_t *rom, size_t size)
{
    gb_cart_board board;

    if (rom == NULL)
        return GB_ERR_INVALID_ARGUMENT;
    if (size < HEADER_END)
        return GB_ERR_BAD_ROM;
    if (!gb_cart_detect(rom, size, &board))
        return GB_ERR_UNSUPPORTED;
    cart->rom = rom;
    cart->rom_size = size;
    cart->rom_mask = board.rom_mask;
    cart->mapper = board.mapper;
    cart->battery = board.battery;
    cart->rumble = board.rumble;
    cart->rtc = board.rtc;
    cart->mbc1m = board.mbc1m;
    cart->mbc30 = board.mbc30;
    cart->menu_first = board.menu_first;
    cart->ram_size = board.ram_size;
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
    case GB_MAPPER_MMM01:
        gb_mmm01_reset(cart);
        break;
    case GB_MAPPER_M161:
        gb_m161_reset(cart);
        break;
    case GB_MAPPER_HUC1:
        gb_huc1_reset(cart);
        break;
    case GB_MAPPER_HUC3:
        gb_huc3_reset(cart);
        break;
    default:
        break;
    }
}

void gb_cart_advance(gb_cart *cart, uint64_t clocks, uint32_t second)
{
    if (cart->mapper == GB_MAPPER_MBC3 && cart->rtc)
        gb_mbc3_advance(cart, clocks, second);
    else if (cart->mapper == GB_MAPPER_HUC3)
        gb_huc3_advance(cart, clocks, second);
}

/* The clock's footer after the RAM: MBC3's 48 bytes, the HuC3's 17
 * (SameBoy GB_save_battery_size(), gb.c:827-844; phase-10.md, D13). */
static size_t footer_size(const gb_cart *cart)
{
    if (!cart->rtc)
        return 0u;
    return cart->mapper == GB_MAPPER_HUC3 ? GB_HUC3_FOOTER : GB_RTC_FOOTER;
}

/* What the battery keeps: the RAM and the clock's footer; nothing without
 * a battery, or with a battery and neither (SameBoy gb.c:827-844; D1). */
size_t gb_cart_battery_size(const gb_cart *cart)
{
    if (cart->rom == NULL || !cart->battery)
        return 0u;
    return cart->ram_size + footer_size(cart);
}

/* The RAM as it is, then the footer (SameBoy GB_save_battery_to_buffer(),
 * gb.c:846-890). A buffer shorter than the size is refused, as SameBoy's
 * EIO; with nothing to keep, nothing is written. */
gb_status gb_cart_save_battery(const gb_cart *cart, uint64_t pending,
                               uint32_t second, uint8_t *buffer, size_t size,
                               uint64_t unix_time)
{
    size_t need = gb_cart_battery_size(cart);

    if (need == 0u)
        return GB_OK;
    if (buffer == NULL || size < need)
        return GB_ERR_INVALID_ARGUMENT;
    memcpy(buffer, cart->ram, cart->ram_size);
    if (cart->mapper == GB_MAPPER_HUC3)
        gb_huc3_save_footer(cart, pending, second, buffer + cart->ram_size,
                            unix_time);
    else if (cart->rtc)
        gb_mbc3_save_footer(cart, pending, second, buffer + cart->ram_size,
                            unix_time);
    return GB_OK;
}

/* SameBoy's GB_load_battery_from_buffer() (gb.c:970-1075): as much RAM as
 * the buffer holds, whatever the type says, then for MBC3's clock the
 * footer when exactly 48 bytes follow the RAM, the only footer D1 reads,
 * and for the HuC3's when at least its 17 do (gb.c:995-998). */
gb_status gb_cart_load_battery(gb_cart *cart, const uint8_t *buffer,
                               size_t size, uint64_t unix_time)
{
    if (buffer == NULL && size != 0u)
        return GB_ERR_INVALID_ARGUMENT;
    if (size != 0u)
        memcpy(cart->ram, buffer,
               size < cart->ram_size ? size : cart->ram_size);
    if (cart->mapper == GB_MAPPER_HUC3)
        gb_huc3_load_footer(cart,
                            size >= cart->ram_size + GB_HUC3_FOOTER
                                ? buffer + cart->ram_size
                                : NULL,
                            unix_time);
    else if (cart->rtc)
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
    case GB_MAPPER_MMM01:
        return addr < 0x8000u ? gb_mmm01_read_rom(cart, addr)
                              : gb_mmm01_read_ram(cart, addr);
    case GB_MAPPER_M161: /* no RAM (Pan Docs, "M161") */
        return addr < 0x8000u ? gb_m161_read_rom(cart, addr) : 0xFFu;
    case GB_MAPPER_HUC1:
        return addr < 0x8000u ? gb_huc1_read_rom(cart, addr)
                              : gb_huc1_read_ram(cart, addr);
    case GB_MAPPER_HUC3:
        return addr < 0x8000u ? gb_huc3_read_rom(cart, addr)
                              : gb_huc3_read_ram(cart, addr);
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
    case GB_MAPPER_MMM01:
        return gb_mmm01_ram_drives(cart);
    case GB_MAPPER_M161:
        return 0;
    case GB_MAPPER_HUC1:
        return gb_huc1_ram_drives(cart);
    case GB_MAPPER_HUC3:
        return gb_huc3_ram_drives(cart);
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
    case GB_MAPPER_MMM01:
        if (addr < 0x8000u)
            gb_mmm01_write_reg(cart, addr, value);
        else
            gb_mmm01_write_ram(cart, addr, value);
        break;
    case GB_MAPPER_M161:
        if (addr < 0x8000u)
            gb_m161_write_reg(cart, value);
        break;
    case GB_MAPPER_HUC1:
        if (addr < 0x8000u)
            gb_huc1_write_reg(cart, addr, value);
        else
            gb_huc1_write_ram(cart, addr, value);
        break;
    case GB_MAPPER_HUC3:
        if (addr < 0x8000u)
            gb_huc3_write_reg(cart, addr, value);
        else
            gb_huc3_write_ram(cart, addr, value);
        break;
    default:
        if (addr >= 0x8000u && cart->ram_size != 0u)
            cart->ram[ram_address(cart, addr)] = value;
        break;
    }
}
