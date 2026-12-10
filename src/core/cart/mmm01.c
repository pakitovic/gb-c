/*
 * mmm01.c - the MMM01 mapper (docs/research/phase-10.md, M3, D11; Pan
 * Docs, "MMM01"), behind cart.c's dispatch. A multicart chip: an MBC1
 * whose extra register bits the menu sets while the cartridge is
 * unmapped, showing its last 32 KiB, then freezes by mapping the game.
 *
 * It follows SameBoy, the oracle of the gate's commercial MMM01 ROMs:
 * the registers as write_mbc() (memory.c:905-938), the banks as
 * GB_update_mbc_mappings() (mbc.c:106-139), the power-on state as
 * GB_reset_mbc() (mbc.c:270-278). Where docboy (mmm01.tpp) and Pan Docs
 * differ (M3's four differences), each line says so.
 */
#include "mmm01.h"

#include "cart.h"

#define BANK    0x4000u
#define RAMBANK 0x2000u
#define MENU    0x8000u /* the menu: the image's last 32 KiB */

/* A reset is a power cycle (D11): unmapped, every register 0 but the RAM
 * bank mask, all ones (SameBoy reset_internal() zeroes the mbc section,
 * gb.c:1715, then GB_reset_mbc() sets the mask, mbc.c:277). */
void gb_mmm01_reset(gb_cart *cart)
{
    gb_mmm01 *m = &cart->regs.mmm01;

    m->ramg = 0u;
    m->rom_bank_low = 0u;
    m->rom_bank_mid = 0u;
    m->rom_bank_high = 0u;
    m->rom_bank_mask = 0u;
    m->ram_bank_low = 0u;
    m->ram_bank_high = 0u;
    m->ram_bank_mask = 3u;
    m->mode = 0u;
    m->mode_locked = 0u;
    m->multiplex = 0u;
    m->locked = 0u;
}

/* A byte of the chip's ROM space. A menu dumped first sits at the file's
 * start, not its end: the chip's address a is the file's a + 32 KiB,
 * wrapped, where SameBoy rotates its copy instead (mbc.c:161-167); gb-c
 * maps the lent ROM by arithmetic (D9). */
static uint8_t rom_at(const gb_cart *cart, uint32_t addr)
{
    if (cart->menu_first)
        addr += MENU;
    return gb_cart_rom_byte(cart, addr);
}

/* Unmapped, $0000-$7FFF is the last 32 KiB: SameBoy's banks -2 and -1,
 * wrapped on the ROM size (mbc.c:135-138). Mapped, bank 0 takes ROM bank
 * low's bits under the mask and the high bits; $4000-$7FFF the whole
 * bank, plus 1 when it equals bank 0's (mbc.c:131-133; docboy and Pan
 * Docs set bit 0 from the bits outside the mask instead, M3, 2). With
 * multiplex, RAM bank low takes ROM bank mid's place, and in mode 1 bank 0
 * drops it (mbc.c:107-116). */
uint8_t gb_mmm01_read_rom(const gb_cart *cart, uint16_t addr)
{
    const gb_mmm01 *m = &cart->regs.mmm01;
    uint32_t mid = m->multiplex ? m->ram_bank_low : m->rom_bank_mid;
    uint32_t mid0 = m->multiplex && m->mode ? 0u : mid;
    uint32_t high = (uint32_t)m->rom_bank_high << 7;
    uint32_t bank0 = (m->rom_bank_low & (uint32_t)(m->rom_bank_mask << 1))
                     | mid0 << 5 | high;
    uint32_t bank = m->rom_bank_low | mid << 5 | high;

    if (!m->locked)
        return rom_at(cart, cart->rom_mask + 1u - MENU + addr);
    if (addr < 0x4000u)
        return rom_at(cart, bank0 * BANK + addr);
    if (bank == bank0)
        bank++;
    return rom_at(cart, bank * BANK + (addr & 0x3FFFu));
}

/* The RAM bank: RAM bank low and high, or with multiplex ROM bank mid
 * and RAM bank high; both of SameBoy's mode branches are the same, so
 * mode 0 does not mask it (mbc.c:117-128; docboy and Pan Docs mask it by
 * the RAM mask, M3, 3). SameBoy maps it only once locked: unmapped, the
 * bank is the power-on 0. Wrapped on the RAM size. */
static uint32_t ram_address(const gb_cart *cart, uint16_t addr)
{
    const gb_mmm01 *m = &cart->regs.mmm01;
    uint32_t low = m->multiplex ? m->rom_bank_mid : m->ram_bank_low;
    uint32_t bank = m->locked ? low | (uint32_t)m->ram_bank_high << 2 : 0u;

    return ((addr & 0x1FFFu) + bank * RAMBANK) & (cart->ram_size - 1u);
}

/* RAM answers when present and enabled, locked or not; otherwise nothing
 * drives the external bus (read_mbc_ram(), memory.c:400-406, :429-433). */
int gb_mmm01_ram_drives(const gb_cart *cart)
{
    return cart->ram_size != 0u && cart->regs.mmm01.ramg;
}

uint8_t gb_mmm01_read_ram(const gb_cart *cart, uint16_t addr)
{
    return gb_mmm01_ram_drives(cart) ? cart->ram[ram_address(cart, addr)]
                                     : 0xFFu;
}

void gb_mmm01_write_ram(gb_cart *cart, uint16_t addr, uint8_t value)
{
    if (gb_mmm01_ram_drives(cart))
        cart->ram[ram_address(cart, addr)] = value;
}

/* SameBoy's write_mbc() (memory.c:905-938), decoded on A14-A13: each
 * register keeps its always-writable bits, and its others until the lock
 * (Pan Docs, "MMM01"). */
void gb_mmm01_write_reg(gb_cart *cart, uint16_t addr, uint8_t value)
{
    gb_mmm01 *m = &cart->regs.mmm01;

    switch (addr >> 13) {
    case 0: /* $xA enables RAM; bits 5-4 the RAM mask, 6 the lock */
        m->ramg = (uint8_t)((value & 0x0Fu) == 0x0Au);
        if (!m->locked) {
            m->ram_bank_mask = (uint8_t)((value >> 4) & 0x03u);
            m->locked = (uint8_t)((value >> 6) & 0x01u);
        }
        break;
    case 1: /* bits 6-5 ROM bank mid; ROM bank low but its masked bits */
        if (!m->locked)
            m->rom_bank_mid = (uint8_t)((value >> 5) & 0x03u);
        m->rom_bank_low = (uint8_t)(((m->rom_bank_low & (m->rom_bank_mask << 1))
                                     | (value & ~(m->rom_bank_mask << 1)))
                                    & 0x1Fu);
        break;
    case 2: /* RAM bank low: the bits the mask leaves free are forced to 1,
             * as SameBoy's value | ~mask (memory.c:922); docboy and Pan
             * Docs keep the masked bits instead (M3, 1) */
        m->ram_bank_low = (uint8_t)((value | ~m->ram_bank_mask) & 0x03u);
        if (!m->locked) {
            m->ram_bank_high = (uint8_t)((value >> 2) & 0x03u);
            m->rom_bank_high = (uint8_t)((value >> 4) & 0x03u);
            m->mode_locked = (uint8_t)((value >> 6) & 0x01u);
        }
        break;
    default: /* bit 0 the mode, unless frozen; 5-2 the ROM mask, 6 mux */
        if (!m->mode_locked)
            m->mode = (uint8_t)(value & 0x01u);
        if (!m->locked) {
            m->rom_bank_mask = (uint8_t)((value >> 2) & 0x0Fu);
            m->multiplex = (uint8_t)((value >> 6) & 0x01u);
        }
        break;
    }
}
