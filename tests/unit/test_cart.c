/*
 * The cartridge loader and the cartridges without a mapper chip
 * (docs/research/phase-7.md, M6, M8, D10, D23), tested on the cartridge
 * unit itself (src/core/core.h), as test_mbc1 does.
 *
 * The loader maps the header's type byte to a mapper and its RAM and
 * battery from Pan Docs' table ("The Cartridge Header", $0147) and
 * refuses every other type; it repairs no header (D10). The RAM size is
 * the header's ($0149), with no cap below the largest code, 128 KiB
 * (D5). ROM+RAM ($08, $09) wires its RAM straight to $A000-$BFFF, with
 * no gate (Pan Docs, "No MBC"; D23).
 */
#include "core.h"
#include "gbt.h"

#include <stdlib.h>
#include <string.h>

#define BANK 0x4000u

typedef struct bench {
    gb_cart cart;
    uint8_t *rom;
    size_t size;
} bench;

/* A 48-byte logo at base + $0104. SameBoy compares a header's logo with the
 * first header's (memcmp(rom + 0x104, ..., 0x30), mbc.c:169, :254), not
 * with Nintendo's, so any pattern stands in for it. */
static void put_logo(uint8_t *rom, uint32_t base)
{
    unsigned i;

    for (i = 0; i < 0x30u; i++)
        rom[base + 0x0104u + i] = (uint8_t)(0xCEu + i * 37u);
}

/* A ROM of size bytes with its bank number at the start of each bank, a
 * logo at the front header only, so that no board detection takes it for
 * an MMM01 or an MBC1M (D9), and the header bytes type ($0147) and ram
 * ($0149). Not loaded. */
static bench *bench_alloc(size_t size, uint8_t type, uint8_t ram)
{
    bench *b = calloc(1, sizeof *b);
    size_t i;

    if (b == NULL || (b->rom = malloc(size)) == NULL)
        abort();
    b->size = size;
    memset(b->rom, 0x00, size);
    for (i = 0; i < size / BANK; i++)
        b->rom[i * BANK] = (uint8_t)i;
    put_logo(b->rom, 0u);
    b->rom[0x0147] = type;
    b->rom[0x0149] = ram;
    return b;
}

static bench *bench_new(size_t size, uint8_t type, uint8_t ram)
{
    bench *b = bench_alloc(size, type, ram);

    if (gb_cart_load(&b->cart, b->rom, b->size) != GB_OK)
        abort();
    return b;
}

static void bench_free(bench *b)
{
    free(b->rom);
    free(b);
}

static void w(bench *b, uint16_t addr, uint8_t value)
{
    gb_cart_write(&b->cart, addr, value);
}

static uint8_t r(const bench *b, uint16_t addr)
{
    return gb_cart_read(&b->cart, addr);
}

/* --- The loader (D10) ----------------------------------------------------- */

/* The types this build runs: no MBC, MBC1, MBC2, ROM+RAM, MBC3 and MBC5,
 * each with or without RAM and battery, MBC3 with or without its clock,
 * MBC5 with or without a motor (Pan Docs, $0147; test_mbc3 checks the
 * MBC3 rows). Every other byte is refused as unsupported, with no fallback
 * to a nearby mapper. */
static int supported(unsigned type)
{
    return type <= 0x03u || type == 0x05u || type == 0x06u || type == 0x08u
           || type == 0x09u || (type >= 0x0Fu && type <= 0x13u)
           || (type >= 0x19u && type <= 0x1Eu);
}

static void test_loader_refuses_every_other_type(gbt_ctx *t)
{
    bench *b = bench_alloc(0x8000u, 0x00, 0x00);
    unsigned type;

    for (type = 0; type < 0x100u; type++) {
        gb_status want = supported(type) ? GB_OK : GB_ERR_UNSUPPORTED;

        b->rom[0x0147] = (uint8_t)type;
        if (!GBT_CHECK(t, gb_cart_load(&b->cart, b->rom, b->size) == want))
            break;
    }
    bench_free(b);
}

/* The battery comes from the type alone: $03, $06, $09, $1B and $1E (Pan
 * Docs, $0147; SameBoy GB_cart_defs). */
static void test_battery_follows_the_type(gbt_ctx *t)
{
    static const uint8_t types[] = {0x00, 0x01, 0x02, 0x03, 0x05, 0x06, 0x08,
                                    0x09, 0x19, 0x1A, 0x1B, 0x1C, 0x1D, 0x1E};
    bench *b = bench_alloc(0x8000u, 0x00, 0x02);
    size_t i;

    for (i = 0; i < sizeof types; i++) {
        b->rom[0x0147] = types[i];
        GBT_CHECK(t, gb_cart_load(&b->cart, b->rom, b->size) == GB_OK);
        GBT_CHECK(t, b->cart.battery
                         == (types[i] == 0x03 || types[i] == 0x06
                             || types[i] == 0x09 || types[i] == 0x1B
                             || types[i] == 0x1E));
    }
    bench_free(b);
}

/* A type with RAM takes the size at $0149: 0, 2, 8, 32, 128 and 64 KiB for
 * codes 0-5, nothing for an undefined code (Pan Docs; SameBoy ram_sizes,
 * mbc.c:223). Every code fits gb_cart (D5): MBC1 with code $04 keeps its
 * 128 KiB, as in SameBoy, though its two bank bits reach only 32 KiB. */
static void test_ram_size_comes_from_the_header(gbt_ctx *t)
{
    static const uint32_t sizes[7] = {0u,       0x800u,   0x2000u, 0x8000u,
                                      0x20000u, 0x10000u, 0u};
    bench *b = bench_alloc(0x8000u, 0x03, 0x00);
    unsigned code;

    for (code = 0; code < 7u; code++) {
        b->rom[0x0149] = (uint8_t)code;
        GBT_CHECK(t, gb_cart_load(&b->cart, b->rom, b->size) == GB_OK);
        GBT_CHECK(t, b->cart.ram_size == sizes[code]);
    }
    bench_free(b);
}

/* No RAM code, defined or not, gives more than gb_cart holds (D5). */
static void test_no_ram_size_exceeds_the_buffer(gbt_ctx *t)
{
    bench *b = bench_alloc(0x8000u, 0x03, 0x00);
    unsigned code;

    for (code = 0; code < 0x100u; code++) {
        b->rom[0x0149] = (uint8_t)code;
        GBT_CHECK(t, gb_cart_load(&b->cart, b->rom, b->size) == GB_OK);
        if (!GBT_CHECK(t, b->cart.ram_size <= sizeof b->cart.ram))
            break;
    }
    bench_free(b);
}

/* A refused ROM leaves the cartridge loaded before it as it was: its ROM,
 * its RAM and its mapper registers (gb.h, gb_load_rom()). */
static void test_refused_load_keeps_the_cartridge(gbt_ctx *t)
{
    bench *b = bench_new(0x10000u, 0x03, 0x02);
    bench *other = bench_alloc(0x8000u, 0x20, 0x00); /* MBC6: phase 21 */

    gb_cart_write(&b->cart, 0x0000u, 0x0A);
    gb_cart_write(&b->cart, 0x2000u, 0x03);
    gb_cart_write(&b->cart, 0xA000u, 0x42);
    GBT_CHECK(t, gb_cart_load(&b->cart, other->rom, other->size)
                     == GB_ERR_UNSUPPORTED);
    GBT_CHECK(t, gb_cart_load(&b->cart, other->rom, 0x14Fu) == GB_ERR_BAD_ROM);
    GBT_CHECK(t, b->cart.rom == b->rom);
    GBT_CHECK(t, r(b, 0x4000u) == 3u);
    GBT_CHECK(t, r(b, 0xA000u) == 0x42u);
    bench_free(b);
    bench_free(other);
}

/* --- Board detection (docs/research/phase-10.md, M7, D9) ------------------ */

#define MENU 0x8000u /* an MMM01's menu: the image's last 32 KiB */

/* A ROM of size bytes, zero but for a logo and the type and RAM code at the
 * front header. */
static uint8_t *image_new(size_t size, uint8_t type, uint8_t ram)
{
    uint8_t *rom = calloc(1, size);

    if (rom == NULL)
        abort();
    put_logo(rom, 0u);
    rom[0x0147] = type;
    rom[0x0149] = ram;
    return rom;
}

/* M161's menu title, TETRIS SET, at $0134 (M4), as ten bytes with no
 * terminator, as a header holds it. */
static void put_m161_title(uint8_t *rom)
{
    static const char title[] = "TETRIS SET";
    size_t i;

    for (i = 0; i + 1u < sizeof title; i++)
        rom[0x0134u + i] = (uint8_t)title[i];
}

static int detect(const uint8_t *rom, size_t size, gb_cart_board *board)
{
    memset(board, 0xA5, sizeof *board);
    return gb_cart_detect(rom, size, board);
}

/* The new types of the table (SameBoy GB_cart_defs, mbc.c:20-43): MMM01
 * $0B-$0D (RAM on $0C and $0D, battery on $0D), HuC3 $FE (RAM, battery,
 * clock) and HuC1 $FF (RAM, battery). $0A and $0E stay unknown. */
static void test_detect_the_new_types(gbt_ctx *t)
{
    static const struct {
        uint8_t type, mapper, ram, battery, rtc;
    } rows[] = {
        {0x0B, GB_MAPPER_MMM01, 0u, 0u, 0u},
        {0x0C, GB_MAPPER_MMM01, 1u, 0u, 0u},
        {0x0D, GB_MAPPER_MMM01, 1u, 1u, 0u},
        {0xFE, GB_MAPPER_HUC3, 1u, 1u, 1u},
        {0xFF, GB_MAPPER_HUC1, 1u, 1u, 0u},
    };
    uint8_t *rom = image_new(0x10000u, 0x00, 0x02);
    gb_cart_board board;
    size_t i;

    for (i = 0; i < GBT_COUNT(rows); i++) {
        rom[0x0147] = rows[i].type;
        GBT_CHECK(t, detect(rom, 0x10000u, &board));
        GBT_CHECK(t, board.mapper == rows[i].mapper);
        GBT_CHECK(t, board.ram_size == (rows[i].ram ? 0x2000u : 0u));
        GBT_CHECK(t, board.battery == rows[i].battery);
        GBT_CHECK(t, board.rtc == rows[i].rtc);
        GBT_CHECK(t, board.rumble == 0u && !board.mbc1m && !board.mbc30);
    }
    rom[0x0147] = 0x0A;
    GBT_CHECK(t, !detect(rom, 0x10000u, &board));
    rom[0x0147] = 0x0E;
    GBT_CHECK(t, !detect(rom, 0x10000u, &board));
    free(rom);
}

/* An MMM01 whose menu sits in the image's last 32 KiB, as on the chip,
 * carries the first header's logo and an MMM01 type there; the board's RAM
 * and battery come from that header (SameBoy mbc.c:168-172, :222-224).
 * One logo byte off, or a type one past $0D, and the front header rules. */
static void test_detect_mmm01_by_its_menu(gbt_ctx *t)
{
    uint8_t *rom = image_new(0x20000u, 0x01, 0x00);
    gb_cart_board board;

    put_logo(rom, 0x20000u - MENU);
    rom[0x20000u - MENU + 0x0147u] = 0x0D;
    rom[0x20000u - MENU + 0x0149u] = 0x02;
    GBT_CHECK(t, detect(rom, 0x20000u, &board));
    GBT_CHECK(t, board.mapper == GB_MAPPER_MMM01 && !board.menu_first);
    GBT_CHECK(t, board.battery == 1u && board.ram_size == 0x2000u);

    rom[0x20000u - MENU + 0x0133u] ^= 0x01u;
    GBT_CHECK(t, detect(rom, 0x20000u, &board));
    GBT_CHECK(t, board.mapper == GB_MAPPER_MBC1 && board.ram_size == 0u);
    rom[0x20000u - MENU + 0x0133u] ^= 0x01u;
    rom[0x20000u - MENU + 0x0147u] = 0x0E;
    GBT_CHECK(t, detect(rom, 0x20000u, &board));
    GBT_CHECK(t, board.mapper == GB_MAPPER_MBC1);
    free(rom);
}

/* Mani's 4 in 1 menus declare MBC3, $11: SameBoy takes them as MMM01,
 * type $0B (mbc.c:173-176), with no RAM whatever the menu's $0149 says, but
 * for its repair when the first game's $0149 is not 0 (mbc.c:192-198),
 * which gb-c leaves out (phase-7.md, D10). $12 is no such menu. Each Mani
 * dump also passes the MBC1M test (M7), so MMM01 comes first. */
static void test_detect_mani_menus_as_mmm01(gbt_ctx *t)
{
    uint8_t *rom = image_new(0x80000u, 0x01, 0x00);
    gb_cart_board board;

    put_logo(rom, 0x40000u);
    put_logo(rom, 0x80000u - MENU);
    rom[0x80000u - MENU + 0x0147u] = 0x11;
    rom[0x80000u - MENU + 0x0149u] = 0x02;
    GBT_CHECK(t, detect(rom, 0x80000u, &board));
    GBT_CHECK(t, board.mapper == GB_MAPPER_MMM01);
    GBT_CHECK(t, board.ram_size == 0u && board.battery == 0u);
    GBT_CHECK(t, !board.mbc1m);

    rom[0x80000u - MENU + 0x0147u] = 0x12;
    GBT_CHECK(t, detect(rom, 0x80000u, &board));
    GBT_CHECK(t, board.mapper == GB_MAPPER_MBC1 && board.mbc1m);
    free(rom);
}

/* A front type $0B-$0D is an MMM01 whose menu was dumped first (SameBoy
 * rotates its copy, mbc.c:161-167): its own header gives the RAM, and the
 * board says where the menu is, for the mapper (D11). */
static void test_detect_mmm01_by_its_front_type(gbt_ctx *t)
{
    uint8_t *rom = image_new(0x20000u, 0x0C, 0x03);
    gb_cart_board board;

    put_logo(rom, 0x20000u - MENU);
    rom[0x20000u - MENU + 0x0147u] = 0x11;
    rom[0x20000u - MENU + 0x0149u] = 0x00;
    GBT_CHECK(t, detect(rom, 0x20000u, &board));
    GBT_CHECK(t, board.mapper == GB_MAPPER_MMM01 && board.menu_first);
    GBT_CHECK(t, board.ram_size == 0x8000u && board.battery == 0u);
    free(rom);
}

/* SameBoy looks for the menu in the last 32 KiB of its image, the file
 * rounded up to a power of two and padded with $FF (rounded_rom_size(),
 * gb.c; mbc.c:168): a 32 KiB ROM's "last 32 KiB" is its own header, and a
 * 96 KiB file's lie in the padding, so neither is an MMM01. */
static void test_mmm01_menu_is_in_the_rounded_image(gbt_ctx *t)
{
    uint8_t *small = image_new(0x8000u, 0x11, 0x00);
    uint8_t *odd = image_new(0x18000u, 0x01, 0x00);
    gb_cart_board board;

    GBT_CHECK(t, detect(small, 0x8000u, &board));
    GBT_CHECK(t, board.mapper == GB_MAPPER_MBC3);

    put_logo(odd, 0x18000u - MENU);
    odd[0x18000u - MENU + 0x0147u] = 0x0D;
    GBT_CHECK(t, detect(odd, 0x18000u, &board));
    GBT_CHECK(t, board.mapper == GB_MAPPER_MBC1);
    free(small);
    free(odd);
}

/* M161: the title TETRIS SET at $0134, whatever the type byte (docboy
 * is_m161(), cartridge/factory.cpp:185-189; Pan Docs, "M161"): no RAM, no
 * battery, no clock. One letter off and the type rules. */
static void test_detect_m161_by_its_title(gbt_ctx *t)
{
    uint8_t *rom = image_new(0x40000u, 0x10, 0x00);
    gb_cart_board board;

    put_m161_title(rom);
    GBT_CHECK(t, detect(rom, 0x40000u, &board));
    GBT_CHECK(t, board.mapper == GB_MAPPER_M161);
    GBT_CHECK(t, board.ram_size == 0u && board.battery == 0u);
    GBT_CHECK(t, board.rtc == 0u && board.rumble == 0u);
    rom[0x0147] = 0x20; /* MBC6, unknown to the table */
    GBT_CHECK(t, detect(rom, 0x40000u, &board));
    GBT_CHECK(t, board.mapper == GB_MAPPER_M161);

    /* An MMM01 wins over the title (M7; docboy checks is_mmm01() first,
     * factory.cpp:364-369), by its menu or by its front type. */
    put_logo(rom, 0x40000u - MENU);
    rom[0x40000u - MENU + 0x0147u] = 0x11;
    GBT_CHECK(t, detect(rom, 0x40000u, &board));
    GBT_CHECK(t, board.mapper == GB_MAPPER_MMM01);
    rom[0x40000u - MENU + 0x0147u] = 0x00;
    rom[0x0147] = 0x0B;
    GBT_CHECK(t, detect(rom, 0x40000u, &board));
    GBT_CHECK(t, board.mapper == GB_MAPPER_MMM01);

    rom[0x0147] = 0x10;
    rom[0x013D] = 'U';
    GBT_CHECK(t, detect(rom, 0x40000u, &board));
    GBT_CHECK(t, board.mapper == GB_MAPPER_MBC3 && board.rtc == 1u);
    free(rom);
}

/* MBC1M: an MBC1 type, an image of at least $44000 bytes and the first
 * header's logo at $40104, the second game's header (SameBoy mbc.c:253-
 * 258). A file one header past 256 KiB rounds to 512 KiB and qualifies.
 * One logo byte off, or an MBC5, and it is not. */
static void test_detect_mbc1m_by_its_second_logo(gbt_ctx *t)
{
    static const uint8_t types[] = {0x01, 0x02, 0x03};
    uint8_t *rom = image_new(0x100000u, 0x01, 0x00);
    gb_cart_board board;
    size_t i;

    put_logo(rom, 0x40000u);
    for (i = 0; i < sizeof types; i++) {
        rom[0x0147] = types[i];
        GBT_CHECK(t, detect(rom, 0x100000u, &board));
        GBT_CHECK(t, board.mapper == GB_MAPPER_MBC1 && board.mbc1m);
    }
    GBT_CHECK(t, detect(rom, 0x40150u, &board));
    GBT_CHECK(t, board.mbc1m);

    rom[0x40133] ^= 0x01u;
    GBT_CHECK(t, detect(rom, 0x100000u, &board));
    GBT_CHECK(t, board.mapper == GB_MAPPER_MBC1 && !board.mbc1m);
    rom[0x40133] ^= 0x01u;
    rom[0x0147] = 0x19;
    GBT_CHECK(t, detect(rom, 0x100000u, &board));
    GBT_CHECK(t, board.mapper == GB_MAPPER_MBC5 && !board.mbc1m);
    free(rom);
}

/* MBC30: an MBC3 type with an image over 2 MiB or RAM over 32 KiB
 * (SameBoy mbc.c:260-265). The RAM is the table's, with no repair: an
 * MBC3 type without RAM has none, whatever $0149 says (phase-7.md, D10). */
static void test_detect_mbc30_by_its_size(gbt_ctx *t)
{
    uint8_t *rom = image_new(0x400000u, 0x13, 0x03);
    gb_cart_board board;

    GBT_CHECK(t, detect(rom, 0x200000u, &board));
    GBT_CHECK(t, board.mapper == GB_MAPPER_MBC3 && !board.mbc30);
    GBT_CHECK(t, detect(rom, 0x200001u, &board));
    GBT_CHECK(t, board.mbc30);
    GBT_CHECK(t, detect(rom, 0x400000u, &board));
    GBT_CHECK(t, board.mbc30);

    rom[0x0149] = 0x05; /* 64 KiB */
    GBT_CHECK(t, detect(rom, 0x200000u, &board));
    GBT_CHECK(t, board.mbc30);
    rom[0x0149] = 0x04; /* 128 KiB */
    GBT_CHECK(t, detect(rom, 0x200000u, &board));
    GBT_CHECK(t, board.mbc30);
    rom[0x0147] = 0x11;
    GBT_CHECK(t, detect(rom, 0x200000u, &board));
    GBT_CHECK(t, board.ram_size == 0u && !board.mbc30);
    rom[0x0147] = 0x1B;
    GBT_CHECK(t, detect(rom, 0x400000u, &board));
    GBT_CHECK(t, board.mapper == GB_MAPPER_MBC5 && !board.mbc30);
    free(rom);
}

/* Until its step lands (D15) a detected board is refused, and the
 * cartridge loaded before stays as it was. */
static void test_loader_refuses_boards_not_built(gbt_ctx *t)
{
    bench *b = bench_new(0x10000u, 0x03, 0x02);
    uint8_t *mmm01 = image_new(0x10000u, 0x0D, 0x02);
    uint8_t *m161 = image_new(0x40000u, 0x10, 0x00);
    uint8_t *huc1 = image_new(0x10000u, 0xFF, 0x02);
    uint8_t *huc3 = image_new(0x10000u, 0xFE, 0x02);
    uint8_t *mbc1m = image_new(0x100000u, 0x01, 0x00);
    uint8_t *mbc30 = image_new(0x400000u, 0x13, 0x03);

    put_m161_title(m161);
    put_logo(mbc1m, 0x40000u);
    w(b, 0x0000u, 0x0A);
    w(b, 0x2000u, 0x03);
    w(b, 0xA000u, 0x42);
    GBT_CHECK(t, gb_cart_load(&b->cart, mmm01, 0x10000u) == GB_ERR_UNSUPPORTED);
    GBT_CHECK(t, gb_cart_load(&b->cart, m161, 0x40000u) == GB_ERR_UNSUPPORTED);
    GBT_CHECK(t, gb_cart_load(&b->cart, huc1, 0x10000u) == GB_ERR_UNSUPPORTED);
    GBT_CHECK(t, gb_cart_load(&b->cart, huc3, 0x10000u) == GB_ERR_UNSUPPORTED);
    GBT_CHECK(t,
              gb_cart_load(&b->cart, mbc1m, 0x100000u) == GB_ERR_UNSUPPORTED);
    GBT_CHECK(t,
              gb_cart_load(&b->cart, mbc30, 0x400000u) == GB_ERR_UNSUPPORTED);
    GBT_CHECK(t, b->cart.rom == b->rom);
    GBT_CHECK(t, r(b, 0x4000u) == 3u);
    GBT_CHECK(t, r(b, 0xA000u) == 0x42u);
    bench_free(b);
    free(mmm01);
    free(m161);
    free(huc1);
    free(huc3);
    free(mbc1m);
    free(mbc30);
}

/* --- Reset ---------------------------------------------------------------- */

/* gb_reset() puts every mapper's registers back to power-on, as SameBoy's
 * GB_reset() calls GB_reset_mbc() (mbc.c), and keeps the RAM. One case per
 * mapper: MBC1 and MBC2 map banks 0 and 1 again with their RAM disabled. */
static void test_reset_restores_the_mapper_registers(gbt_ctx *t)
{
    bench *b = bench_new(0x80000u, 0x03, 0x03);
    bench *mbc2 = bench_new(0x40000u, 0x06, 0x00);

    w(b, 0x0000u, 0x0A);
    w(b, 0xA000u, 0x42);
    w(b, 0x2000u, 0x05);
    w(b, 0x4000u, 0x01);
    w(b, 0x6000u, 0x01);
    gb_cart_reset(&b->cart);
    GBT_CHECK(t, r(b, 0x0000u) == 0u);
    GBT_CHECK(t, r(b, 0x4000u) == 1u);
    GBT_CHECK(t, r(b, 0xA000u) == 0xFFu);
    w(b, 0x0000u, 0x0A);
    GBT_CHECK(t, r(b, 0xA000u) == 0x42u);
    bench_free(b);

    w(mbc2, 0x0000u, 0x0A);
    w(mbc2, 0xA000u, 0x06);
    w(mbc2, 0x0100u, 0x05);
    gb_cart_reset(&mbc2->cart);
    GBT_CHECK(t, r(mbc2, 0x4000u) == 1u);
    GBT_CHECK(t, r(mbc2, 0xA000u) == 0xFFu);
    w(mbc2, 0x0000u, 0x0A);
    GBT_CHECK(t, r(mbc2, 0xA000u) == 0xF6u);
    bench_free(mbc2);
}

/* No header is repaired (D10, against SameBoy mbc.c:189-206): a type
 * without RAM keeps none whatever $0149 says, and a type $00 ROM over
 * 32 KiB stays without a mapper, where SameBoy would make it an MBC3. */
static void test_loader_repairs_no_header(gbt_ctx *t)
{
    bench *mbc1 = bench_new(0x10000u, 0x01, 0x03);
    bench *none = bench_new(0x10000u, 0x00, 0x00);

    GBT_CHECK(t, mbc1->cart.ram_size == 0u);
    w(mbc1, 0x0000u, 0x0A);
    w(mbc1, 0xA000u, 0x12);
    GBT_CHECK(t, r(mbc1, 0xA000u) == 0xFFu);

    w(none, 0x2000u, 0x02);
    GBT_CHECK(t, r(none, 0x4000u) == 1u);
    bench_free(mbc1);
    bench_free(none);
}

/* --- ROM+RAM (D23) -------------------------------------------------------- */

/* The RAM answers at once, with nothing to enable it, across the whole of
 * $A000-$BFFF (Pan Docs, "No MBC": a discrete decoder; docboy
 * nombc.tpp:27-44). Power-on RAM reads $FF, as SameBoy fills it. */
static void test_rom_ram_needs_no_enable(gbt_ctx *t)
{
    bench *b = bench_new(0x8000u, 0x08, 0x02);

    GBT_CHECK(t, r(b, 0xA000u) == 0xFFu);
    w(b, 0xA000u, 0x12);
    w(b, 0xBFFFu, 0x34);
    GBT_CHECK(t, r(b, 0xA000u) == 0x12u);
    GBT_CHECK(t, r(b, 0xBFFFu) == 0x34u);
    bench_free(b);
}

/* Nothing decodes $0000-$7FFF: a write that would disable an MBC's RAM or
 * switch its ROM bank changes nothing, and the ROM stays where it is. */
static void test_rom_ram_ignores_register_writes(gbt_ctx *t)
{
    bench *b = bench_new(0x8000u, 0x09, 0x02);

    w(b, 0xA000u, 0x56);
    w(b, 0x0000u, 0x00);
    w(b, 0x2000u, 0x00);
    w(b, 0x4000u, 0x01);
    w(b, 0x6000u, 0x01);
    GBT_CHECK(t, r(b, 0xA000u) == 0x56u);
    GBT_CHECK(t, r(b, 0x0000u) == 0u);
    GBT_CHECK(t, r(b, 0x4000u) == 1u);
    bench_free(b);
}

/* A RAM smaller than the 8 KiB window wraps (SameBoy masks with
 * mbc_ram_size - 1, M8); a ROM+RAM type whose header gives no RAM reads
 * $FF and keeps nothing. */
static void test_rom_ram_wraps_and_absent_ram_reads_ff(gbt_ctx *t)
{
    bench *small = bench_new(0x8000u, 0x08, 0x01);
    bench *none = bench_new(0x8000u, 0x08, 0x00);

    w(small, 0xA001u, 0x78);
    GBT_CHECK(t, r(small, 0xA801u) == 0x78u);
    w(none, 0xA000u, 0x00);
    GBT_CHECK(t, r(none, 0xA000u) == 0xFFu);
    bench_free(small);
    bench_free(none);
}

int main(void)
{
    static const gbt_case cases[] = {
        {"loader refuses every other type",
         test_loader_refuses_every_other_type},
        {"battery follows the type", test_battery_follows_the_type},
        {"RAM size comes from the header", test_ram_size_comes_from_the_header},
        {"no RAM size exceeds the buffer", test_no_ram_size_exceeds_the_buffer},
        {"refused load keeps the cartridge",
         test_refused_load_keeps_the_cartridge},
        {"detect the new types", test_detect_the_new_types},
        {"detect MMM01 by its menu", test_detect_mmm01_by_its_menu},
        {"detect Mani menus as MMM01", test_detect_mani_menus_as_mmm01},
        {"detect MMM01 by its front type", test_detect_mmm01_by_its_front_type},
        {"MMM01 menu is in the rounded image",
         test_mmm01_menu_is_in_the_rounded_image},
        {"detect M161 by its title", test_detect_m161_by_its_title},
        {"detect MBC1M by its second logo",
         test_detect_mbc1m_by_its_second_logo},
        {"detect MBC30 by its size", test_detect_mbc30_by_its_size},
        {"loader refuses boards not built",
         test_loader_refuses_boards_not_built},
        {"reset restores the mapper registers",
         test_reset_restores_the_mapper_registers},
        {"loader repairs no header", test_loader_repairs_no_header},
        {"ROM+RAM needs no enable", test_rom_ram_needs_no_enable},
        {"ROM+RAM ignores register writes",
         test_rom_ram_ignores_register_writes},
        {"ROM+RAM wraps and absent RAM reads $FF",
         test_rom_ram_wraps_and_absent_ram_reads_ff},
    };
    return gbt_run(cases, GBT_COUNT(cases));
}
