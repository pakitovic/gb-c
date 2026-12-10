/*
 * The persistence codecs (include/gb/gb_persist.h; docs/research/phase-9.md,
 * D22; docs/research/persistence-layer.md): mGBA's packed MBC2 RAM both
 * ways, and its detection against the core's gb_battery_size().
 *
 * The layout is mGBA's (src/gb/mbc/mbc.c, _GBMBC2(): the cell at address
 * a goes to byte a >> 1, shifted by (a & 1) * 4; _GBMBC2Read() reads it
 * back with | 0xF0). The core's 512-byte layout is SameBoy's
 * (docs/research/phase-7.md, D1).
 */
#include "gbt.h"

#include <gb/gb.h>
#include <gb/gb_persist.h>

#include <stdlib.h>
#include <string.h>

#define CELLS  GB_PERSIST_MBC2_CELLS
#define PACKED GB_PERSIST_MBC2_PACKED_SIZE

/* 2026-12-06 00:00:00 UTC, as tests/unit/test_battery.c. */
#define UNIX_TIME UINT64_C(1796515200)

/* mGBA's write: the even cell in the low nibble, the odd one in the high
 * nibble. */
static void test_pack_puts_the_even_cell_low(gbt_ctx *t)
{
    uint8_t cells[CELLS];
    uint8_t packed[PACKED];

    memset(cells, 0, sizeof cells);
    cells[0] = 0x0A;
    cells[1] = 0x05;
    cells[510] = 0x03;
    cells[511] = 0x0C;
    GBT_CHECK(t,
              gb_persist_mbc2_pack(cells, sizeof cells, packed, sizeof packed)
                  == GB_PERSIST_OK);
    GBT_CHECK(t, packed[0] == 0x5A);
    GBT_CHECK(t, packed[1] == 0x00);
    GBT_CHECK(t, packed[255] == 0xC3);
}

/* Only the low nibble is a cell (Pan Docs, "MBC2"): the core keeps the
 * whole byte a game writes (src/core/cart/mbc2.c, as SameBoy), and its
 * upper nibble is dropped. */
static void test_pack_drops_the_upper_nibble(gbt_ctx *t)
{
    uint8_t cells[CELLS];
    uint8_t packed[PACKED];

    memset(cells, 0xF0, sizeof cells);
    cells[2] = 0x7E;
    cells[3] = 0xA1;
    GBT_CHECK(t,
              gb_persist_mbc2_pack(cells, sizeof cells, packed, sizeof packed)
                  == GB_PERSIST_OK);
    GBT_CHECK(t, packed[0] == 0x00);
    GBT_CHECK(t, packed[1] == 0x1E);
}

/* mGBA's read: (byte >> shift) | 0xF0. */
static void test_unpack_gives_each_cell_as_read(gbt_ctx *t)
{
    uint8_t packed[PACKED];
    uint8_t cells[CELLS];

    memset(packed, 0, sizeof packed);
    packed[0] = 0x5A;
    packed[255] = 0xC3;
    GBT_CHECK(t,
              gb_persist_mbc2_unpack(packed, sizeof packed, cells, sizeof cells)
                  == GB_PERSIST_OK);
    GBT_CHECK(t, cells[0] == 0xFA);
    GBT_CHECK(t, cells[1] == 0xF5);
    GBT_CHECK(t, cells[2] == 0xF0);
    GBT_CHECK(t, cells[510] == 0xF3);
    GBT_CHECK(t, cells[511] == 0xFC);
}

/* Both ways: every packed byte survives unpacking and packing again, and
 * every cell value survives packing and unpacking as the CPU reads it. */
static void test_round_trips(gbt_ctx *t)
{
    uint8_t packed[PACKED];
    uint8_t cells[CELLS];
    uint8_t again[PACKED];
    uint8_t cells_again[CELLS];
    size_t i;

    for (i = 0; i < PACKED; i++)
        packed[i] = (uint8_t)i;
    GBT_CHECK(t,
              gb_persist_mbc2_unpack(packed, sizeof packed, cells, sizeof cells)
                  == GB_PERSIST_OK);
    GBT_CHECK(t, gb_persist_mbc2_pack(cells, sizeof cells, again, sizeof again)
                     == GB_PERSIST_OK);
    GBT_CHECK(t, memcmp(packed, again, sizeof packed) == 0);

    for (i = 0; i < CELLS; i++)
        cells[i] = (uint8_t)(i * 37u);
    GBT_CHECK(t, gb_persist_mbc2_pack(cells, sizeof cells, again, sizeof again)
                     == GB_PERSIST_OK);
    GBT_CHECK(t, gb_persist_mbc2_unpack(again, sizeof again, cells_again,
                                        sizeof cells_again)
                     == GB_PERSIST_OK);
    for (i = 0; i < CELLS; i++)
        GBT_CHECK(t, cells_again[i] == (uint8_t)(cells[i] | 0xF0u));
}

static void test_sizes_and_null_are_refused(gbt_ctx *t)
{
    uint8_t packed[PACKED + 1u];
    uint8_t cells[CELLS + 1u];

    memset(packed, 0, sizeof packed);
    memset(cells, 0, sizeof cells);
    GBT_CHECK(t, gb_persist_mbc2_unpack(packed, PACKED - 1u, cells, CELLS)
                     == GB_PERSIST_INVALID_ARGUMENT);
    GBT_CHECK(t, gb_persist_mbc2_unpack(packed, PACKED + 1u, cells, CELLS)
                     == GB_PERSIST_INVALID_ARGUMENT);
    GBT_CHECK(t, gb_persist_mbc2_unpack(packed, PACKED, cells, CELLS - 1u)
                     == GB_PERSIST_INVALID_ARGUMENT);
    GBT_CHECK(t, gb_persist_mbc2_unpack(packed, PACKED, cells, CELLS + 1u)
                     == GB_PERSIST_OK);
    GBT_CHECK(t, gb_persist_mbc2_unpack(NULL, PACKED, cells, CELLS)
                     == GB_PERSIST_INVALID_ARGUMENT);
    GBT_CHECK(t, gb_persist_mbc2_unpack(packed, PACKED, NULL, CELLS)
                     == GB_PERSIST_INVALID_ARGUMENT);

    GBT_CHECK(t, gb_persist_mbc2_pack(cells, CELLS - 1u, packed, PACKED)
                     == GB_PERSIST_INVALID_ARGUMENT);
    GBT_CHECK(t, gb_persist_mbc2_pack(cells, CELLS + 1u, packed, PACKED)
                     == GB_PERSIST_INVALID_ARGUMENT);
    GBT_CHECK(t, gb_persist_mbc2_pack(cells, CELLS, packed, PACKED - 1u)
                     == GB_PERSIST_INVALID_ARGUMENT);
    GBT_CHECK(t, gb_persist_mbc2_pack(cells, CELLS, packed, PACKED + 1u)
                     == GB_PERSIST_OK);
    GBT_CHECK(t, gb_persist_mbc2_pack(NULL, CELLS, packed, PACKED)
                     == GB_PERSIST_INVALID_ARGUMENT);
    GBT_CHECK(t, gb_persist_mbc2_pack(cells, CELLS, NULL, PACKED)
                     == GB_PERSIST_INVALID_ARGUMENT);
}

/* Detection by size alone (D22). */
static void test_packed_is_half_an_mbc2_battery(gbt_ctx *t)
{
    GBT_CHECK(t, gb_persist_mbc2_is_packed(256u, 512u));
    GBT_CHECK(t, !gb_persist_mbc2_is_packed(512u, 512u));
    GBT_CHECK(t, !gb_persist_mbc2_is_packed(0u, 512u));
    GBT_CHECK(t, !gb_persist_mbc2_is_packed(256u, 0u));
    GBT_CHECK(t, !gb_persist_mbc2_is_packed(256u, 0x800u));
    GBT_CHECK(t, !gb_persist_mbc2_is_packed(256u, 48u));
}

/* A core with an MBC2+BATTERY cartridge (Pan Docs, "The Cartridge Header",
 * $0147 = $06), halted at $0100 as tests/unit/test_battery.c builds it. */
static void *core_with_mbc2(gb_core_t **gb, uint8_t *rom, size_t rom_size)
{
    void *memory = malloc(gb_core_size());

    memset(rom, 0x76, rom_size);
    memset(rom + 0x0104, 0x00, 0x4C);
    rom[0x0147] = 0x06;
    if (memory == NULL
        || gb_init(memory, gb_core_size(), GB_MODEL_DMG_B, gb) != GB_OK
        || gb_load_rom(*gb, rom, rom_size) != GB_OK)
        abort();
    gb_reset(*gb);
    return memory;
}

/* The frontend's path (D22): a packed .sav is recognised against the
 * core's own battery size, unpacked and loaded; the core saves it back in
 * its 512-byte layout, which packs to the same 256 bytes. */
static void test_core_loads_an_unpacked_save(gbt_ctx *t)
{
    static uint8_t rom[0x8000];
    uint8_t packed[PACKED];
    uint8_t cells[CELLS];
    uint8_t saved[CELLS];
    uint8_t again[PACKED];
    gb_core_t *gb = NULL;
    void *memory = core_with_mbc2(&gb, rom, sizeof rom);
    size_t i;

    for (i = 0; i < PACKED; i++)
        packed[i] = (uint8_t)(i ^ 0xA5u);
    GBT_CHECK(t, gb_battery_size(gb) == CELLS);
    GBT_CHECK(t, gb_persist_mbc2_is_packed(sizeof packed, gb_battery_size(gb)));
    GBT_CHECK(t,
              gb_persist_mbc2_unpack(packed, sizeof packed, cells, sizeof cells)
                  == GB_PERSIST_OK);
    GBT_CHECK(t, gb_load_battery(gb, cells, sizeof cells, UNIX_TIME) == GB_OK);
    GBT_CHECK(t, gb_save_battery(gb, saved, sizeof saved, UNIX_TIME) == GB_OK);
    GBT_CHECK(t, memcmp(saved, cells, sizeof cells) == 0);
    GBT_CHECK(t, gb_persist_mbc2_pack(saved, sizeof saved, again, sizeof again)
                     == GB_PERSIST_OK);
    GBT_CHECK(t, memcmp(again, packed, sizeof packed) == 0);
    free(memory);
}

int main(void)
{
    static const gbt_case cases[] = {
        {"pack puts the even cell low", test_pack_puts_the_even_cell_low},
        {"pack drops the upper nibble", test_pack_drops_the_upper_nibble},
        {"unpack gives each cell as read", test_unpack_gives_each_cell_as_read},
        {"round trips", test_round_trips},
        {"sizes and NULL are refused", test_sizes_and_null_are_refused},
        {"packed is half an MBC2 battery", test_packed_is_half_an_mbc2_battery},
        {"core loads an unpacked save", test_core_loads_an_unpacked_save},
    };

    return gbt_run(cases, GBT_COUNT(cases));
}
