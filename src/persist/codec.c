/*
 * codec.c - the persistence codecs (include/gb/gb_persist.h): foreign save
 * layouts to and from the core's .sav, buffer to buffer, with no I/O, no
 * clock and no malloc (docs/research/persistence-layer.md, decision 1).
 *
 * mGBA's MBC2 RAM: 512 four-bit cells packed two to a byte, the cell at
 * address a in byte a >> 1, shifted left by (a & 1) * 4, and read back as
 * (byte >> shift) | 0xF0 (mGBA src/gb/mbc/mbc.c, _GBMBC2() and
 * _GBMBC2Read(); sramSize 0x100 in src/gb/mbc.c). The core keeps one cell
 * per byte, as SameBoy (docs/research/phase-7.md, D1). gb-cycle writes its
 * MBC2 saves this way, so they load through here (phase-9.md, D22, D26).
 */
#include "gb/gb_persist.h"

_Static_assert(GB_PERSIST_MBC2_CELLS == 2u * GB_PERSIST_MBC2_PACKED_SIZE,
               "two MBC2 cells to a packed byte");

int gb_persist_mbc2_is_packed(size_t sav_size, size_t battery_size)
{
    return battery_size == GB_PERSIST_MBC2_CELLS
           && sav_size == GB_PERSIST_MBC2_PACKED_SIZE;
}

gb_persist_status gb_persist_mbc2_unpack(const uint8_t *packed,
                                         size_t packed_size, uint8_t *cells,
                                         size_t cells_size)
{
    size_t i;

    if (packed == NULL || cells == NULL
        || packed_size != GB_PERSIST_MBC2_PACKED_SIZE
        || cells_size < GB_PERSIST_MBC2_CELLS)
        return GB_PERSIST_INVALID_ARGUMENT;
    for (i = 0; i < GB_PERSIST_MBC2_PACKED_SIZE; i++) {
        cells[2u * i] = (uint8_t)(packed[i] | 0xF0u);
        cells[2u * i + 1u] = (uint8_t)((packed[i] >> 4) | 0xF0u);
    }
    return GB_PERSIST_OK;
}

gb_persist_status gb_persist_mbc2_pack(const uint8_t *cells, size_t cells_size,
                                       uint8_t *packed, size_t packed_size)
{
    size_t i;

    if (cells == NULL || packed == NULL || cells_size != GB_PERSIST_MBC2_CELLS
        || packed_size < GB_PERSIST_MBC2_PACKED_SIZE)
        return GB_PERSIST_INVALID_ARGUMENT;
    for (i = 0; i < GB_PERSIST_MBC2_PACKED_SIZE; i++)
        packed[i] = (uint8_t)((cells[2u * i] & 0x0Fu)
                              | ((cells[2u * i + 1u] & 0x0Fu) << 4));
    return GB_PERSIST_OK;
}
