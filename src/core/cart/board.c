/*
 * board.c - which board a ROM image is for (docs/research/phase-10.md, M7,
 * D9): the loader's table of header types and the rules that tell the
 * boards no header declares. It reads the image once, when it is loaded,
 * under the scoped exception to AGENTS.md's rule 3, and nothing here runs
 * while the core does. cart.c loads the board it returns.
 */
#include "board.h"

#include "cart.h"

#include <string.h>

/* Header fields (Pan Docs, "The Cartridge Header"). */
#define HEADER_LOGO    0x0104u
#define HEADER_TITLE   0x0134u
#define HEADER_TYPE    0x0147u
#define HEADER_RAMSIZE 0x0149u
#define LOGO_SIZE      0x30u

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
    uint8_t rtc;     /* 1 when the type has a clock: MBC3, HuC3 */
} cart_type;

/* The loader is strict (docs/research/phase-7.md, D10): a type maps to
 * its mapper or is refused, never to a nearby one, and none of SameBoy's
 * header repairs (mbc.c:189-206, M8) enters, since they read the ROM's
 * size or contents (AGENTS.md, rule 3). One row per type, as Pan Docs'
 * table and SameBoy's GB_cart_defs (mbc.c:20-43): mapper, RAM, battery,
 * motor, clock. */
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
        {0x0B, {GB_MAPPER_MMM01, 0u, 0u, 0u, 0u}}, /* MMM01 */
        {0x0C, {GB_MAPPER_MMM01, 1u, 0u, 0u, 0u}}, /* MMM01+RAM */
        {0x0D, {GB_MAPPER_MMM01, 1u, 1u, 0u, 0u}}, /* MMM01+RAM+BATTERY */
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
        {0xFE, {GB_MAPPER_HUC3, 1u, 1u, 0u, 1u}}, /* HuC3 */
        {0xFF, {GB_MAPPER_HUC1, 1u, 1u, 0u, 0u}}, /* HuC1+RAM+BATTERY */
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

#define MENU_SIZE   0x8000u   /* an MMM01's menu: the last 32 KiB */
#define MBC1M_GAME  0x40000u  /* an MBC1M's second game */
#define MBC1M_MIN   0x44000u  /* SameBoy's least MBC1M image */
#define MBC30_ROM   0x200000u /* an MBC3 addresses at most 2 MiB */
#define M161_TITLE  "TETRIS SET"
#define M161_LENGTH 10u

static int is_mmm01_type(uint8_t type)
{
    return type >= 0x0Bu && type <= 0x0Du;
}

/* A byte of SameBoy's image of the ROM: the file rounded up to a power of
 * two and padded with $FF (rounded_rom_size(), GB_load_rom(), gb.c), the
 * image its detection reads (mbc.c:168, :254, :261). */
static uint8_t image_byte(const uint8_t *rom, size_t size, uint32_t addr)
{
    return addr < size ? rom[addr] : 0xFFu;
}

/* Whether the header at base carries the first header's 48-byte logo, as
 * SameBoy compares them (memcmp(rom + 0x104, ..., 0x30), mbc.c:169, :254),
 * not against Nintendo's. */
static int logo_repeats(const uint8_t *rom, size_t size, uint32_t base)
{
    uint32_t i;

    for (i = 0; i < LOGO_SIZE; i++) {
        if (image_byte(rom, size, base + HEADER_LOGO + i)
            != rom[HEADER_LOGO + i])
            return 0;
    }
    return 1;
}

/* The board, read once from the image under the scoped exception to rule
 * 3 (AGENTS.md; docs/research/phase-10.md, M7, D9), in M7's order:
 *
 * 1. MMM01. A front type $0B-$0D is a menu dumped first; otherwise, in an
 *    image over 32 KiB, a last 32 KiB holding the first header's logo and
 *    type $0B-$0D, or $11, Mani's 4 in 1 menus, taken as $0B (SameBoy
 *    GB_configure_cart(), mbc.c:161-178). The menu's header gives the RAM
 *    (mbc.c:222-224). It comes first: Mani's dumps pass the MBC1M test.
 * 2. M161: the title TETRIS SET, whatever the type byte (docboy
 *    is_m161(), cartridge/factory.cpp:185-189), the one title this
 *    exception allows (D3); SameBoy has no M161.
 * 3. The type byte, then MBC1M for an MBC1 type in an image of at least
 *    $44000 bytes with the first logo at $40104 (mbc.c:253-258), and
 *    MBC30 for an MBC3 type in an image over 2 MiB or with RAM over
 *    32 KiB (mbc.c:260-265). Neither is told by the header (Pan Docs,
 *    "MBC1", "MBC3"). */
int gb_cart_detect(const uint8_t *rom, size_t size, gb_cart_board *board)
{
    uint32_t image = rom_mask_for(size) + 1u;
    uint32_t header = 0u; /* the header that describes the board */
    uint8_t type = rom[HEADER_TYPE];
    cart_type def;

    if (!is_mmm01_type(type) && image > MENU_SIZE) {
        uint32_t menu = image - MENU_SIZE;
        uint8_t menu_type = image_byte(rom, size, menu + HEADER_TYPE);

        if (logo_repeats(rom, size, menu)
            && (is_mmm01_type(menu_type) || menu_type == 0x11u)) {
            header = menu;
            type = menu_type == 0x11u ? 0x0Bu : menu_type;
        }
    }
    memset(board, 0, sizeof *board);
    board->rom_mask = image - 1u;
    if (!is_mmm01_type(type)
        && memcmp(rom + HEADER_TITLE, M161_TITLE, M161_LENGTH) == 0) {
        board->mapper = GB_MAPPER_M161;
        return 1;
    }
    if (!decode_type(type, &def))
        return 0;
    board->mapper = def.mapper;
    board->battery = def.battery;
    board->rumble = def.rumble;
    board->rtc = def.rtc;
    board->ram_size =
        def.ram ? ram_size_for(image_byte(rom, size, header + HEADER_RAMSIZE))
                : 0u;
    /* MBC2's RAM is the chip's own 512 cells, whatever $0149 says (Pan
     * Docs, "MBC2"; SameBoy mbc.c:211-212). */
    if (def.mapper == GB_MAPPER_MBC2)
        board->ram_size = MBC2_RAM;
    board->mbc1m = def.mapper == GB_MAPPER_MBC1 && image >= MBC1M_MIN
                   && logo_repeats(rom, size, MBC1M_GAME);
    board->mbc30 = def.mapper == GB_MAPPER_MBC3
                   && (image > MBC30_ROM || board->ram_size > RAM_32K);
    return 1;
}
