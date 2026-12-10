/*
 * huc3.c - the HuC3 mapper (docs/research/phase-10.md, M6, D13, D18, D19,
 * D21; Pan Docs, "HuC3"). Its microcontroller's mailbox and memory follow
 * Pan Docs and docboy (huc3.tpp; D18); the rest follows SameBoy
 * (memory.c:361-377, :947-955; mbc.c:144-147; the footer, gb.c:864-876).
 * The clock runs on emulated time (D19), which SameBoy's accurate mode
 * does not (M6). The infrared LED and the tone are left out (D2, D21).
 */
#include "huc3.h"

#include "cart.h"

/* One second, as MBC3's clock (mbc3_rtc.c; D19). */
#define SECOND      4194304u
#define DAY_MINUTES 1440u
#define DAY_BITS    0x0FFFu /* Pan Docs' $13-$15, docboy keep_bits<12> */

/* $0000-$1FFF selects what $A000-$BFFF shows (Pan Docs, "HuC3"). */
#define MODE_RAM_RO 0x0u
#define MODE_RAM    0xAu
#define MODE_CMD    0xBu
#define MODE_RESULT 0xCu
#define MODE_SEM    0xDu
#define MODE_IR     0xEu

/* The alarm, where SameBoy's huc3_write() keeps it (memory.c:1027-1105)
 * and its footer saves it: minutes, days, on in bit 0 (D18). */
#define ALARM_MINUTES 0x58u
#define ALARM_DAYS    0x5Bu
#define ALARM_ON      0x5Fu

/* The chip's registers at power-on: ROMB 1 maps bank 1 (SameBoy
 * GB_reset_mbc(), mbc.c:291; docboy reset()), mode 0 shows RAM read-only.
 * The microcontroller keeps its memory, address, result and clock, which
 * run on the cartridge's coin cell (D19); SameBoy clears them as a side
 * effect of its layout (M6). gb_cart_load() starts them at 0. */
void gb_huc3_reset(gb_cart *cart)
{
    gb_huc3 *h = &cart->regs.huc3;

    h->mode = MODE_RAM_RO;
    h->romb = 1u;
    h->ramb = 0u;
    h->command = 0u;
    h->argument = 0u;
}

/* $0000-$3FFF maps bank 0, $4000-$7FFF ROMB, bank 0 included (Pan Docs). */
uint8_t gb_huc3_read_rom(const gb_cart *cart, uint16_t addr)
{
    uint32_t bank = addr >= 0x4000u ? cart->regs.huc3.romb : 0u;

    return gb_cart_rom_byte(cart, bank * 0x4000u + (addr & 0x3FFFu));
}

static uint32_t ram_address(const gb_cart *cart, uint16_t addr)
{
    return ((uint32_t)cart->regs.huc3.ramb * 0x2000u + (addr & 0x1FFFu))
           & (cart->ram_size - 1u);
}

/* In a RAM mode with no RAM nothing drives the bus (SameBoy
 * memory.c:427-430); every other mode drives a value. */
int gb_huc3_ram_drives(const gb_cart *cart)
{
    uint8_t mode = cart->regs.huc3.mode;

    return (mode != MODE_RAM_RO && mode != MODE_RAM) || cart->ram_size != 0u;
}

/* RAM in modes 0 and $A, with no enable; $C the last command and result,
 * D7 high (docboy: $80 | command << 4 | result); $D 1, always ready; $E
 * $C0, no light (docboy, as HuC1's); any other mode 1 (SameBoy
 * memory.c:373). */
uint8_t gb_huc3_read_ram(const gb_cart *cart, uint16_t addr)
{
    const gb_huc3 *h = &cart->regs.huc3;

    switch (h->mode) {
    case MODE_RAM_RO:
    case MODE_RAM:
        return cart->ram_size != 0u ? cart->ram[ram_address(cart, addr)]
                                    : 0xFFu;
    case MODE_RESULT:
        return (uint8_t)(0x80u | h->command << 4 | h->result);
    case MODE_IR:
        return 0xC0u;
    default:
        return 0x01u;
    }
}

/* Adds whole minutes, carrying into the days, which keep 12 bits (docboy
 * tick_rtc()). A minute set past 1,439 by $61 carries on its next count. */
static void add_minutes(gb_huc3 *h, uint64_t minutes)
{
    uint32_t total = h->minutes + (uint32_t)(minutes % DAY_MINUTES);
    uint64_t days = minutes / DAY_MINUTES + total / DAY_MINUTES;

    h->minutes = (uint16_t)(total % DAY_MINUTES);
    h->days = (uint16_t)((h->days + days) & DAY_BITS);
}

static void run(gb_huc3 *h, uint64_t clocks)
{
    uint64_t total = h->sub_second + clocks;
    uint64_t seconds = h->second + total / SECOND;

    h->sub_second = (uint32_t)(total % SECOND);
    h->second = (uint8_t)(seconds % 60u);
    if (seconds >= 60u)
        add_minutes(h, seconds / 60u);
}

void gb_huc3_advance(gb_cart *cart, uint64_t clocks)
{
    run(&cart->regs.huc3, clocks);
}

/* n nibbles of the memory from at up, least significant first. */
static uint32_t nibbles(const gb_huc3 *h, unsigned at, unsigned n)
{
    uint32_t value = 0u;

    while (n-- > 0u)
        value = value << 4 | h->memory[at + n];
    return value;
}

static void put_nibbles(gb_huc3 *h, unsigned at, unsigned n, uint32_t value)
{
    unsigned i;

    for (i = 0; i < n; i++)
        h->memory[at + i] = (uint8_t)((value >> (4u * i)) & 0x0Fu);
}

/* $6x, the extended commands (Pan Docs; docboy execute_rtc_command()):
 * $60 copies the time to $00-$05, $61 copies it back, $62 answers 1, the
 * status games wait for. $6E, the tone, plays nothing (D21). */
static void extended(gb_huc3 *h)
{
    switch (h->argument) {
    case 0x0u:
        put_nibbles(h, 0u, 3u, h->minutes);
        put_nibbles(h, 3u, 3u, h->days);
        break;
    case 0x1u:
        h->minutes = (uint16_t)nibbles(h, 0u, 3u);
        h->days = (uint16_t)nibbles(h, 3u, 3u);
        break;
    case 0x2u:
        h->result = 1u;
        break;
    default:
        break;
    }
}

/* Runs the mailbox's command (docboy execute_rtc_command()): $0 and $1
 * read, $2 and $3 write the argument, the odd ones stepping the address,
 * which wraps at 256; $4 and $5 set its low and high nibble. Pan Docs
 * lists $1, $3-$6; docboy's $0 and $2 follow their neighbours, as
 * SameBoy's $2 does (memory.c:1044). */
static void execute(gb_huc3 *h)
{
    switch (h->command) {
    case 0x0u:
    case 0x1u:
        h->result = h->memory[h->address];
        break;
    case 0x2u:
    case 0x3u:
        h->memory[h->address] = h->argument;
        break;
    case 0x4u:
        h->address = (uint8_t)((h->address & 0xF0u) | h->argument);
        return;
    case 0x5u:
        h->address = (uint8_t)((h->address & 0x0Fu) | h->argument << 4);
        return;
    case 0x6u:
        extended(h);
        return;
    default:
        return;
    }
    if (h->command & 1u)
        h->address = (uint8_t)(h->address + 1u);
}

/* $A writes RAM; $B stores the command and argument, D7 not connected;
 * $D with bit 0 clear runs it (Pan Docs; docboy write_ram()). Mode 0 is
 * read-only, and $E's LED goes nowhere (D2). */
void gb_huc3_write_ram(gb_cart *cart, uint16_t addr, uint8_t value)
{
    gb_huc3 *h = &cart->regs.huc3;

    switch (h->mode) {
    case MODE_RAM:
        if (cart->ram_size != 0u)
            cart->ram[ram_address(cart, addr)] = value;
        break;
    case MODE_CMD:
        h->command = (uint8_t)((value >> 4) & 0x07u);
        h->argument = (uint8_t)(value & 0x0Fu);
        break;
    case MODE_SEM:
        if (!(value & 1u))
            execute(h);
        break;
    default:
        break;
    }
}

/* $0000-$1FFF the mode, low nibble; $2000-$3FFF ROMB, 7 bits;
 * $4000-$5FFF RAMB, 4 bits; $6000-$7FFF nothing (SameBoy memory.c:947-955,
 * gb.h:493-496; Pan Docs). */
void gb_huc3_write_reg(gb_cart *cart, uint16_t addr, uint8_t value)
{
    gb_huc3 *h = &cart->regs.huc3;

    switch (addr >> 13) {
    case 0u:
        h->mode = (uint8_t)(value & 0x0Fu);
        break;
    case 1u:
        h->romb = (uint8_t)(value & 0x7Fu);
        break;
    case 2u:
        h->ramb = (uint8_t)(value & 0x0Fu);
        break;
    default:
        break;
    }
}

static void put_le(uint8_t *p, unsigned n, uint64_t value)
{
    unsigned i;

    for (i = 0; i < n; i++)
        p[i] = (uint8_t)(value >> (8u * i));
}

static uint64_t get_le(const uint8_t *p, unsigned n)
{
    uint64_t value = 0u;

    while (n-- > 0u)
        value = value << 8 | p[n];
    return value;
}

/* SameBoy's 17 bytes, little-endian: the time of the last minute counted
 * (unix_time less the seconds into the minute, D19), minutes, days, the
 * alarm's minutes and days, and its flag; the clock run `pending` clocks
 * on, as the lazy clock would show it, the cartridge left as it is. */
void gb_huc3_save_footer(const gb_cart *cart, uint64_t pending,
                         uint8_t footer[GB_HUC3_FOOTER], uint64_t unix_time)
{
    gb_huc3 now = cart->regs.huc3;

    run(&now, pending);
    put_le(footer, 8u, unix_time >= now.second ? unix_time - now.second : 0u);
    put_le(footer + 8, 2u, now.minutes);
    put_le(footer + 10, 2u, now.days);
    put_le(footer + 12, 2u, nibbles(&now, ALARM_MINUTES, 3u));
    put_le(footer + 14, 2u, nibbles(&now, ALARM_DAYS, 4u));
    footer[16] = (uint8_t)(now.memory[ALARM_ON] & 1u);
}

/* SameBoy's load (gb.c:995-1011): the footer's clock and alarm. With no
 * footer, or a time after unix_time, the clock is lost (gb.c:1067-1076):
 * days $FFFF, minutes $FFF, the alarm off, SameBoy's hint to the game.
 * Otherwise the whole minutes since the footer's time are added, the rest
 * kept as seconds into the minute (D19; SameBoy's sync-to-host branch,
 * timing.c:347-357). */
void gb_huc3_load_footer(gb_cart *cart, const uint8_t *footer,
                         uint64_t unix_time)
{
    gb_huc3 *h = &cart->regs.huc3;
    uint64_t saved = footer != NULL ? get_le(footer, 8u) : 0u;

    if (footer == NULL || saved > unix_time) {
        h->days = 0xFFFFu;
        h->minutes = 0x0FFFu;
        h->second = 0u;
        h->memory[ALARM_ON] &= 0x0Eu;
        return;
    }
    h->minutes = (uint16_t)get_le(footer + 8, 2u);
    h->days = (uint16_t)get_le(footer + 10, 2u);
    put_nibbles(h, ALARM_MINUTES, 3u, (uint32_t)get_le(footer + 12, 2u));
    put_nibbles(h, ALARM_DAYS, 4u, (uint32_t)get_le(footer + 14, 2u));
    h->memory[ALARM_ON] =
        (uint8_t)((h->memory[ALARM_ON] & 0x0Eu) | (footer[16] & 1u));
    if (unix_time - saved >= 60u)
        add_minutes(h, (unix_time - saved) / 60u);
    h->second = (uint8_t)((unix_time - saved) % 60u);
}
