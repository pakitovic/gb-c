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

/* A ROM of size bytes with its bank number at the start of each bank and
 * the header bytes type ($0147) and ram ($0149). Not loaded. */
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
