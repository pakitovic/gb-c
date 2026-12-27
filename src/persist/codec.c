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
 *
 * The save-state envelope (phase-11.md, M8, D18): a 44-byte header before
 * the core's state, little-endian as the state itself (M3), which names the
 * ROM by its SHA-256. The core checks its own magic, version, model and
 * length; the envelope refuses a file of another ROM before the core sees
 * it, since the core cannot tell two ROMs with one header apart (D15).
 *
 * A session's state (phase-14.md, D9; phase-17.md, D8): a header that
 * names the lengths of what follows, the cable's or the adapter's block
 * and each console's state file.
 */
#include "gb/gb_persist.h"

#include <string.h>

static const uint8_t state_magic[4] = {'G', 'B', 'S', 'F'};
static const uint8_t session_magic[4] = {'G', 'B', 'S', 'L'};

/* Magic, version, the block's length and each console's. */
_Static_assert(GB_PERSIST_SESSION_HEADER_SIZE(2u) == 8u + 4u * (1u + 2u),
               "the header of phase 14's sessions");

_Static_assert(GB_PERSIST_STATE_HEADER_SIZE == 8u + GB_PERSIST_SHA256_SIZE + 4u,
               "magic, version, ROM digest, state length");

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

static void put_u32(uint8_t *p, uint32_t v)
{
    unsigned i;

    for (i = 0; i < 4u; i++)
        p[i] = (uint8_t)(v >> (8u * i));
}

static uint32_t get_u32(const uint8_t *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16)
           | ((uint32_t)p[3] << 24);
}

gb_persist_status
gb_persist_state_header(const uint8_t rom_sha256[GB_PERSIST_SHA256_SIZE],
                        size_t state_size, uint8_t *out, size_t out_size)
{
    if (rom_sha256 == NULL || out == NULL
        || out_size < GB_PERSIST_STATE_HEADER_SIZE
        || (uint32_t)state_size != state_size) /* fits the length field */
        return GB_PERSIST_INVALID_ARGUMENT;
    memcpy(out, state_magic, sizeof state_magic);
    put_u32(out + 4, GB_PERSIST_STATE_VERSION);
    memcpy(out + 8, rom_sha256, GB_PERSIST_SHA256_SIZE);
    put_u32(out + 8 + GB_PERSIST_SHA256_SIZE, (uint32_t)state_size);
    return GB_PERSIST_OK;
}

gb_persist_status
gb_persist_state_open(const uint8_t rom_sha256[GB_PERSIST_SHA256_SIZE],
                      const uint8_t *file, size_t file_size,
                      const uint8_t **state, size_t *state_size,
                      const uint8_t **host, size_t *host_size)
{
    size_t body;
    uint32_t length;

    if (rom_sha256 == NULL || file == NULL || state == NULL
        || state_size == NULL || (host == NULL) != (host_size == NULL))
        return GB_PERSIST_INVALID_ARGUMENT;
    if (file_size < GB_PERSIST_STATE_HEADER_SIZE
        || memcmp(file, state_magic, sizeof state_magic) != 0
        || get_u32(file + 4) != GB_PERSIST_STATE_VERSION)
        return GB_PERSIST_BAD_STATE;
    body = file_size - GB_PERSIST_STATE_HEADER_SIZE;
    length = get_u32(file + 8 + GB_PERSIST_SHA256_SIZE);
    /* Bytes after the core's state are an SGB host's block (phase-13.md,
     * D15), for the caller that asks for it. */
    if ((uint64_t)body < length || (host == NULL && (uint64_t)body != length))
        return GB_PERSIST_BAD_STATE;
    if (memcmp(file + 8, rom_sha256, GB_PERSIST_SHA256_SIZE) != 0)
        return GB_PERSIST_WRONG_ROM;
    *state = file + GB_PERSIST_STATE_HEADER_SIZE;
    *state_size = (size_t)length;
    if (host != NULL) {
        *host = *state + length;
        *host_size = body - (size_t)length;
    }
    return GB_PERSIST_OK;
}

/* The session's version, which says its kind; 0 when there is none. */
static uint32_t session_version(unsigned consoles)
{
    return consoles == 2u ? 1u : consoles == 4u ? 2u : 0u;
}

gb_persist_status gb_persist_session_header(unsigned consoles, size_t join_size,
                                            const size_t *console_size,
                                            uint8_t *out, size_t out_size)
{
    unsigned i;

    if (session_version(consoles) == 0u || console_size == NULL || out == NULL
        || out_size < GB_PERSIST_SESSION_HEADER_SIZE(consoles)
        || (uint32_t)join_size != join_size)
        return GB_PERSIST_INVALID_ARGUMENT;
    for (i = 0; i < consoles; i++)
        if ((uint32_t)console_size[i] != console_size[i])
            return GB_PERSIST_INVALID_ARGUMENT;
    memcpy(out, session_magic, sizeof session_magic);
    put_u32(out + 4, session_version(consoles));
    put_u32(out + 8, (uint32_t)join_size);
    for (i = 0; i < consoles; i++)
        put_u32(out + 12u + 4u * i, (uint32_t)console_size[i]);
    return GB_PERSIST_OK;
}

gb_persist_status gb_persist_session_open(unsigned consoles,
                                          const uint8_t *file, size_t file_size,
                                          const uint8_t **join,
                                          size_t *join_size,
                                          const uint8_t **console,
                                          size_t *console_size)
{
    uint64_t total = GB_PERSIST_SESSION_HEADER_SIZE((uint64_t)consoles);
    const uint8_t *part;
    unsigned i;

    if (session_version(consoles) == 0u || file == NULL || join == NULL
        || join_size == NULL || console == NULL || console_size == NULL)
        return GB_PERSIST_INVALID_ARGUMENT;
    if (file_size < total
        || memcmp(file, session_magic, sizeof session_magic) != 0
        || get_u32(file + 4) != session_version(consoles))
        return GB_PERSIST_BAD_STATE;
    part = file + (size_t)total;
    for (i = 0; i <= consoles; i++)
        total += get_u32(file + 8u + 4u * i);
    if (total != (uint64_t)file_size)
        return GB_PERSIST_BAD_STATE;
    *join = part;
    *join_size = (size_t)get_u32(file + 8);
    part += *join_size;
    for (i = 0; i < consoles; i++) {
        console[i] = part;
        console_size[i] = (size_t)get_u32(file + 12u + 4u * i);
        part += console_size[i];
    }
    return GB_PERSIST_OK;
}
