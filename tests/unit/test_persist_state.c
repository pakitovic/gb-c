/*
 * The save-state envelope and the codecs' SHA-256 (include/gb/gb_persist.h;
 * docs/research/phase-11.md, M8, D15, D18).
 *
 * SHA-256 against FIPS 180-4's examples (NIST, "Example Algorithm
 * Implementations", SHA256.pdf and SHA2_Additional.pdf: "abc", the 448-
 * and 896-bit messages, a million 'a') and, at every length around the
 * padding's block edges, against the bench's own implementation
 * (tools/common/sha256.c), written apart. The envelope: its layout, each
 * refusal, and a core's state through it and back into gb_load_state().
 */
#include "gbt.h"

#include <gb/gb.h>
#include <gb/gb_persist.h>
#include <sha256.h>

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define DIGEST GB_PERSIST_SHA256_SIZE
#define HEADER GB_PERSIST_STATE_HEADER_SIZE

static void hex(const uint8_t digest[DIGEST], char out[2u * DIGEST + 1u])
{
    unsigned i;

    for (i = 0; i < DIGEST; i++)
        (void)snprintf(out + 2u * i, 3, "%02x", digest[i]);
}

static int digest_is(const uint8_t *data, size_t size, const char *expected)
{
    uint8_t digest[DIGEST];
    char text[2u * DIGEST + 1u];

    gb_persist_sha256(data, size, digest);
    hex(digest, text);
    return strcmp(text, expected) == 0;
}

static void test_sha256_fips_examples(gbt_ctx *t)
{
    static uint8_t million[1000000];
    static const char m448[] =
        "abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq";
    static const char m896[] =
        "abcdefghbcdefghicdefghijdefghijkefghijklfghijklmghijklmn"
        "hijklmnoijklmnopjklmnopqklmnopqrlmnopqrsmnopqrstnopqrstu";

    GBT_CHECK(t, digest_is(NULL, 0,
                           "e3b0c44298fc1c149afbf4c8996fb924"
                           "27ae41e4649b934ca495991b7852b855"));
    GBT_CHECK(t, digest_is((const uint8_t *)"abc", 3,
                           "ba7816bf8f01cfea414140de5dae2223"
                           "b00361a396177a9cb410ff61f20015ad"));
    GBT_CHECK(t, digest_is((const uint8_t *)m448, sizeof m448 - 1u,
                           "248d6a61d20638b8e5c026930c3e6039"
                           "a33ce45964ff2167f6ecedd419db06c1"));
    GBT_CHECK(t, digest_is((const uint8_t *)m896, sizeof m896 - 1u,
                           "cf5b16a778af8380036ce59e7b049237"
                           "0b249b11e8f07a51afac45037afee9d1"));
    memset(million, 'a', sizeof million);
    GBT_CHECK(t, digest_is(million, sizeof million,
                           "cdc76e5c9914fb9281a1c7e284d73e67"
                           "f1809a48a497200e046d39ccc7112cd0"));
}

/* Every length from 0 to 300 crosses the padding's edges (55, 56, 63, 64
 * bytes in the last block, FIPS 180-4, 5.1.1) several times. */
static void test_sha256_matches_the_bench(gbt_ctx *t)
{
    uint8_t data[300];
    uint8_t ours[DIGEST];
    char text[2u * DIGEST + 1u];
    char bench[65];
    size_t i;

    for (i = 0; i < sizeof data; i++)
        data[i] = (uint8_t)(i * 167u + 13u);
    for (i = 0; i <= sizeof data; i++) {
        gb_persist_sha256(data, i, ours);
        hex(ours, text);
        sha256_hex(data, i, bench);
        GBT_CHECK(t, strcmp(text, bench) == 0);
    }
}

static void rom_digest(uint8_t digest[DIGEST], uint8_t seed)
{
    unsigned i;

    for (i = 0; i < DIGEST; i++)
        digest[i] = (uint8_t)(seed + i * 7u);
}

/* The layout in gb_persist.h, byte by byte. */
static void test_header_layout(gbt_ctx *t)
{
    uint8_t rom[DIGEST];
    uint8_t out[HEADER + 1u];

    rom_digest(rom, 0x40);
    memset(out, 0xEE, sizeof out);
    GBT_CHECK(t, gb_persist_state_header(rom, 0x00012345u, out, sizeof out)
                     == GB_PERSIST_OK);
    GBT_CHECK(t, memcmp(out, "GBSF", 4) == 0);
    GBT_CHECK(t, out[4] == 1 && out[5] == 0 && out[6] == 0 && out[7] == 0);
    GBT_CHECK(t, memcmp(out + 8, rom, DIGEST) == 0);
    GBT_CHECK(t, out[40] == 0x45 && out[41] == 0x23 && out[42] == 0x01
                     && out[43] == 0x00);
    GBT_CHECK(t, out[HEADER] == 0xEE);
}

static void test_header_refuses_arguments(gbt_ctx *t)
{
    uint8_t rom[DIGEST];
    uint8_t out[HEADER];

    rom_digest(rom, 1);
    GBT_CHECK(t, gb_persist_state_header(NULL, 10, out, sizeof out)
                     == GB_PERSIST_INVALID_ARGUMENT);
    GBT_CHECK(t, gb_persist_state_header(rom, 10, NULL, sizeof out)
                     == GB_PERSIST_INVALID_ARGUMENT);
    GBT_CHECK(t, gb_persist_state_header(rom, 10, out, HEADER - 1u)
                     == GB_PERSIST_INVALID_ARGUMENT);
#if SIZE_MAX > 0xFFFFFFFFu
    GBT_CHECK(t, gb_persist_state_header(rom, (size_t)0xFFFFFFFFu + 1u, out,
                                         sizeof out)
                     == GB_PERSIST_INVALID_ARGUMENT);
#endif
}

/* A file of a 20-byte state, its body 0..19. */
static void build_file(uint8_t file[HEADER + 20u], const uint8_t rom[DIGEST])
{
    size_t i;

    if (gb_persist_state_header(rom, 20, file, HEADER) != GB_PERSIST_OK)
        abort();
    for (i = 0; i < 20u; i++)
        file[HEADER + i] = (uint8_t)i;
}

static void test_open_finds_the_state(gbt_ctx *t)
{
    uint8_t rom[DIGEST];
    uint8_t file[HEADER + 20u];
    const uint8_t *state = NULL;
    size_t size = 0;

    rom_digest(rom, 9);
    build_file(file, rom);
    GBT_CHECK(t, gb_persist_state_open(rom, file, sizeof file, &state, &size,
                                       NULL, NULL)
                     == GB_PERSIST_OK);
    GBT_CHECK(t, state == file + HEADER);
    GBT_CHECK(t, size == 20u);
}

/* Each refusal leaves *state and *state_size as they were. */
static void expect_refused(gbt_ctx *t, const uint8_t rom[DIGEST],
                           const uint8_t *file, size_t size,
                           gb_persist_status expected)
{
    const uint8_t *state = file;
    size_t state_size = 12345u;

    GBT_CHECK(t, gb_persist_state_open(rom, file, size, &state, &state_size,
                                       NULL, NULL)
                     == expected);
    GBT_CHECK(t, state == file && state_size == 12345u);
}

static void test_open_refuses(gbt_ctx *t)
{
    uint8_t rom[DIGEST];
    uint8_t other[DIGEST];
    uint8_t file[HEADER + 21u];
    const uint8_t *state;
    size_t size;
    size_t i;

    rom_digest(rom, 9);
    build_file(file, rom);
    file[HEADER + 20u] = 0;

    /* Truncated anywhere, in the header or in the state: each copy on the
     * heap at its exact size, so a read past it is ASan's to report. */
    for (i = 0; i < HEADER + 20u; i++) {
        uint8_t *cut = malloc(i > 0 ? i : 1u);

        if (cut == NULL)
            abort();
        memcpy(cut, file, i);
        expect_refused(t, rom, cut, i, GB_PERSIST_BAD_STATE);
        free(cut);
    }
    /* A byte after the state. */
    expect_refused(t, rom, file, HEADER + 21u, GB_PERSIST_BAD_STATE);
    /* Each byte of the magic and of the version. */
    for (i = 0; i < 8u; i++) {
        file[i] ^= 0x01u;
        expect_refused(t, rom, file, HEADER + 20u, GB_PERSIST_BAD_STATE);
        file[i] ^= 0x01u;
    }
    /* Another ROM: each byte of the digest. */
    for (i = 0; i < DIGEST; i++) {
        memcpy(other, rom, DIGEST);
        other[i] ^= 0x80u;
        expect_refused(t, other, file, HEADER + 20u, GB_PERSIST_WRONG_ROM);
    }
    /* Both truncated and of another ROM: the layout is checked first
     * (gb_persist.h). */
    expect_refused(t, other, file, HEADER + 19u, GB_PERSIST_BAD_STATE);
    GBT_CHECK(t, gb_persist_state_open(NULL, file, HEADER + 20u, &state, &size,
                                       NULL, NULL)
                     == GB_PERSIST_INVALID_ARGUMENT);
    GBT_CHECK(t, gb_persist_state_open(rom, NULL, HEADER + 20u, &state, &size,
                                       NULL, NULL)
                     == GB_PERSIST_INVALID_ARGUMENT);
    GBT_CHECK(t, gb_persist_state_open(rom, file, HEADER + 20u, NULL, &size,
                                       NULL, NULL)
                     == GB_PERSIST_INVALID_ARGUMENT);
    GBT_CHECK(t, gb_persist_state_open(rom, file, HEADER + 20u, &state, NULL,
                                       NULL, NULL)
                     == GB_PERSIST_INVALID_ARGUMENT);
}

/* An SGB's file (docs/research/phase-13.md, D15): the bytes after the
 * core's state are its host's block, handed to the caller that asks for
 * it, whose length is 0 for a file with none; the core's state is still
 * the header's length. A file cut inside the core's state is refused
 * either way, and so is asking for half of the block's pair. */
static void test_open_host_block(gbt_ctx *t)
{
    uint8_t rom[DIGEST];
    uint8_t file[HEADER + 27u];
    const uint8_t *state = NULL, *host = NULL;
    size_t size = 0, host_size = 99u, i;

    rom_digest(rom, 9);
    build_file(file, rom);
    for (i = 0; i < 7u; i++)
        file[HEADER + 20u + i] = (uint8_t)(0x80u + i);
    GBT_CHECK(t, gb_persist_state_open(rom, file, sizeof file, &state, &size,
                                       &host, &host_size)
                     == GB_PERSIST_OK);
    GBT_CHECK(t, state == file + HEADER && size == 20u);
    GBT_CHECK(t, host == file + HEADER + 20u && host_size == 7u);
    GBT_CHECK(t, gb_persist_state_open(rom, file, sizeof file, &state, &size,
                                       NULL, NULL)
                     == GB_PERSIST_BAD_STATE);
    host_size = 99u;
    GBT_CHECK(t, gb_persist_state_open(rom, file, HEADER + 20u, &state, &size,
                                       &host, &host_size)
                     == GB_PERSIST_OK);
    GBT_CHECK(t, size == 20u && host_size == 0u);
    host_size = 99u;
    GBT_CHECK(t, gb_persist_state_open(rom, file, HEADER + 19u, &state, &size,
                                       &host, &host_size)
                     == GB_PERSIST_BAD_STATE);
    GBT_CHECK(t, host_size == 99u);
    GBT_CHECK(t, gb_persist_state_open(rom, file, sizeof file, &state, &size,
                                       &host, NULL)
                     == GB_PERSIST_INVALID_ARGUMENT);
    GBT_CHECK(t, gb_persist_state_open(rom, file, sizeof file, &state, &size,
                                       NULL, &host_size)
                     == GB_PERSIST_INVALID_ARGUMENT);
}

/* A core with rom loaded and reset, in memory first filled with fill. */
static void *core_with(gb_core_t **gb, const uint8_t *rom, size_t rom_size,
                       uint8_t fill)
{
    void *memory = malloc(gb_core_size());

    if (memory == NULL)
        abort();
    memset(memory, fill, gb_core_size());
    if (gb_init(memory, gb_core_size(), GB_MODEL_DMG_B, gb) != GB_OK
        || gb_load_rom(*gb, rom, rom_size) != GB_OK)
        abort();
    gb_reset(*gb);
    return memory;
}

/* The frontend's path (D18): the ROM's digest once per load, the state
 * saved after the header, the file opened against the same digest and
 * loaded into a second core, built in memory filled with $A5, which saves the
 * same bytes again; another ROM with the same header is refused before the core
 * sees the state. */
static void test_core_state_through_the_envelope(gbt_ctx *t)
{
    static uint8_t rom[0x8000];
    uint8_t digest[DIGEST];
    uint8_t changed[DIGEST];
    gb_core_t *gb = NULL;
    gb_core_t *fresh = NULL;
    void *memory;
    void *fresh_memory;
    uint8_t *file = NULL;
    uint8_t *again = NULL;
    const uint8_t *state = NULL;
    size_t size = 0;
    size_t opened = 0;

    memset(rom, 0x00, sizeof rom); /* NOPs, then the header's bytes */
    rom[0x0147] = 0x00;
    memory = core_with(&gb, rom, sizeof rom, 0x00);
    (void)gb_run_frame(gb);
    gb_persist_sha256(rom, sizeof rom, digest);

    size = gb_state_size(gb);
    file = malloc(HEADER + size);
    again = malloc(size);
    if (file == NULL || again == NULL)
        abort();
    GBT_CHECK(t, gb_persist_state_header(digest, size, file, HEADER + size)
                     == GB_PERSIST_OK);
    GBT_CHECK(t, gb_save_state(gb, file + HEADER, size) == GB_OK);

    fresh_memory = core_with(&fresh, rom, sizeof rom, 0xA5);
    GBT_CHECK(t, gb_persist_state_open(digest, file, HEADER + size, &state,
                                       &opened, NULL, NULL)
                     == GB_PERSIST_OK);
    GBT_CHECK(t, gb_load_state(fresh, state, opened) == GB_OK);
    GBT_CHECK(t, gb_save_state(fresh, again, size) == GB_OK);
    GBT_CHECK(t, memcmp(again, file + HEADER, size) == 0);

    rom[0x0200] = 0x01; /* the same header, another ROM */
    gb_persist_sha256(rom, sizeof rom, changed);
    GBT_CHECK(t, gb_persist_state_open(changed, file, HEADER + size, &state,
                                       &opened, NULL, NULL)
                     == GB_PERSIST_WRONG_ROM);

    free(again);
    free(file);
    free(fresh_memory);
    free(memory);
}

/* --- A linked session's file (docs/research/phase-14.md, D9) ---------------
 */

#define SESSION GB_PERSIST_SESSION_HEADER_SIZE(2u)

/* The layout in gb_persist.h, byte by byte. */
static void test_session_header_layout(gbt_ctx *t)
{
    static const size_t sizes[2] = {0x00012345u, 0x00ABCDEFu};
    uint8_t out[SESSION + 1u];

    memset(out, 0xEE, sizeof out);
    GBT_CHECK(t, gb_persist_session_header(2u, 7u, sizes, out, sizeof out)
                     == GB_PERSIST_OK);
    GBT_CHECK(t, memcmp(out, "GBSL", 4) == 0);
    GBT_CHECK(t, out[4] == 1 && out[5] == 0 && out[6] == 0 && out[7] == 0);
    GBT_CHECK(t, out[8] == 7 && out[9] == 0 && out[10] == 0 && out[11] == 0);
    GBT_CHECK(t, out[12] == 0x45 && out[13] == 0x23 && out[14] == 0x01
                     && out[15] == 0x00);
    GBT_CHECK(t, out[16] == 0xEF && out[17] == 0xCD && out[18] == 0xAB
                     && out[19] == 0x00);
    GBT_CHECK(t, out[SESSION] == 0xEE);
}

static void test_session_header_refuses_arguments(gbt_ctx *t)
{
    static const size_t sizes[2] = {10u, 20u};
    uint8_t out[SESSION];

    GBT_CHECK(t, gb_persist_session_header(2u, 7u, NULL, out, sizeof out)
                     == GB_PERSIST_INVALID_ARGUMENT);
    GBT_CHECK(t, gb_persist_session_header(2u, 7u, sizes, NULL, sizeof out)
                     == GB_PERSIST_INVALID_ARGUMENT);
    GBT_CHECK(t, gb_persist_session_header(2u, 7u, sizes, out, SESSION - 1u)
                     == GB_PERSIST_INVALID_ARGUMENT);
#if SIZE_MAX > 0xFFFFFFFFu
    {
        static const size_t first[2] = {(size_t)0xFFFFFFFFu + 1u, 20u};
        static const size_t second[2] = {10u, (size_t)0xFFFFFFFFu + 1u};
        uint8_t adapter[GB_PERSIST_SESSION_HEADER_SIZE(4u)];
        unsigned port;

        GBT_CHECK(t, gb_persist_session_header(2u, (size_t)0xFFFFFFFFu + 1u,
                                               sizes, out, sizeof out)
                         == GB_PERSIST_INVALID_ARGUMENT);
        GBT_CHECK(t, gb_persist_session_header(2u, 7u, first, out, sizeof out)
                         == GB_PERSIST_INVALID_ARGUMENT);
        GBT_CHECK(t, gb_persist_session_header(2u, 7u, second, out, sizeof out)
                         == GB_PERSIST_INVALID_ARGUMENT);
        for (port = 0; port < 4u; port++) {
            size_t four[4] = {10u, 0u, 20u, 30u};

            four[port] = (size_t)0xFFFFFFFFu + 1u;
            GBT_CHECK(t, gb_persist_session_header(4u, 7u, four, adapter,
                                                   sizeof adapter)
                             == GB_PERSIST_INVALID_ARGUMENT);
        }
    }
#endif
}

/* A session of a 3-byte cable block and files of 5 and 9 bytes, the body
 * 0..16. */
#define SESSION_FILE (SESSION + 3u + 5u + 9u)
static void build_session(uint8_t file[SESSION_FILE])
{
    static const size_t sizes[2] = {5u, 9u};
    size_t i;

    if (gb_persist_session_header(2u, 3u, sizes, file, SESSION)
        != GB_PERSIST_OK)
        abort();
    for (i = SESSION; i < SESSION_FILE; i++)
        file[i] = (uint8_t)(i - SESSION);
}

static void test_session_open_finds_the_three(gbt_ctx *t)
{
    uint8_t file[SESSION_FILE];
    const uint8_t *cable = NULL, *console[2] = {NULL, NULL};
    size_t cable_size = 0, console_size[2] = {0, 0};

    build_session(file);
    GBT_CHECK(t, gb_persist_session_open(2u, file, sizeof file, &cable,
                                         &cable_size, console, console_size)
                     == GB_PERSIST_OK);
    GBT_CHECK(t, cable == file + SESSION && cable_size == 3u);
    GBT_CHECK(t, console[0] == file + SESSION + 3u && console_size[0] == 5u);
    GBT_CHECK(t, console[1] == file + SESSION + 8u && console_size[1] == 9u);
}

/* Each refusal leaves the outputs as they were. */
static void session_refused(gbt_ctx *t, const uint8_t *file, size_t size)
{
    const uint8_t *cable = file, *console[2];
    size_t cable_size = 12345u, console_size[2] = {23456u, 34567u};

    console[0] = console[1] = file;
    GBT_CHECK(t, gb_persist_session_open(2u, file, size, &cable, &cable_size,
                                         console, console_size)
                     == GB_PERSIST_BAD_STATE);
    GBT_CHECK(t, cable == file && cable_size == 12345u);
    GBT_CHECK(t, console[0] == file && console[1] == file);
    GBT_CHECK(t, console_size[0] == 23456u && console_size[1] == 34567u);
}

static void test_session_open_refuses(gbt_ctx *t)
{
    uint8_t rom[DIGEST];
    uint8_t file[SESSION_FILE + 1u];
    uint8_t single[HEADER + 20u];
    const uint8_t *state = NULL, *console[2];
    size_t size = 0, console_size[2];
    unsigned field;

    build_session(file);
    file[SESSION_FILE] = 0;
    session_refused(t, file, SESSION - 1u);      /* shorter than a header */
    session_refused(t, file, SESSION_FILE - 1u); /* truncated */
    session_refused(t, file, SESSION_FILE + 1u); /* bytes after it */
    file[0] = 'X';
    session_refused(t, file, SESSION_FILE); /* another magic */
    build_session(file);
    file[4] = 2;
    session_refused(t, file, SESSION_FILE); /* the adapter's version */
    /* Each length a byte too long or too short, and one that would wrap
     * a 32-bit sum round to the file's size. */
    for (field = 0; field < 3u; field++) {
        build_session(file);
        file[8u + 4u * field]++;
        session_refused(t, file, SESSION_FILE);
        file[8u + 4u * field] -= 2u;
        session_refused(t, file, SESSION_FILE);
        build_session(file);
        file[8u + 4u * field + 3u] = 0xFFu;
        file[8u + 4u * ((field + 1u) % 3u) + 3u] = 0x01u;
        session_refused(t, file, SESSION_FILE);
    }
    GBT_CHECK(t, gb_persist_session_open(2u, NULL, SESSION_FILE, &state, &size,
                                         console, console_size)
                     == GB_PERSIST_INVALID_ARGUMENT);
    GBT_CHECK(t, gb_persist_session_open(2u, file, SESSION_FILE, NULL, &size,
                                         console, console_size)
                     == GB_PERSIST_INVALID_ARGUMENT);
    GBT_CHECK(t, gb_persist_session_open(2u, file, SESSION_FILE, &state, NULL,
                                         console, console_size)
                     == GB_PERSIST_INVALID_ARGUMENT);
    GBT_CHECK(t, gb_persist_session_open(2u, file, SESSION_FILE, &state, &size,
                                         NULL, console_size)
                     == GB_PERSIST_INVALID_ARGUMENT);
    GBT_CHECK(t, gb_persist_session_open(2u, file, SESSION_FILE, &state, &size,
                                         console, NULL)
                     == GB_PERSIST_INVALID_ARGUMENT);

    /* Neither reader takes the other's file: a single console's state is
     * no session, and a session is no single console's state. */
    rom_digest(rom, 9);
    build_file(single, rom);
    session_refused(t, single, sizeof single);
    build_session(file);
    expect_refused(t, rom, file, SESSION_FILE, GB_PERSIST_BAD_STATE);
}

/* The adapter's four ports (docs/research/phase-17.md, D8): the same
 * header with version 2 and four lengths, the third port empty. */
static void test_adapter_session(gbt_ctx *t)
{
    static const size_t sizes[4] = {5u, 0x0102u, 0u, 2u};
    static const uint8_t header[28] = {'G', 'B', 'S', 'L', 2, 0, 0, 0, 3, 0,
                                       0,   0,   5,   0,   0, 0, 2, 1, 0, 0,
                                       0,   0,   0,   0,   2, 0, 0, 0};
    static uint8_t file[28u + 3u + 5u + 0x0102u + 2u];
    const uint8_t *join = NULL, *console[4] = {NULL, NULL, NULL, NULL};
    size_t join_size = 0, console_size[4] = {9u, 9u, 9u, 9u};
    unsigned i;

    GBT_CHECK(t, gb_persist_session_header(4u, 3u, sizes, file, 27u)
                     == GB_PERSIST_INVALID_ARGUMENT);
    GBT_CHECK(t, gb_persist_session_header(4u, 3u, sizes, file, 28u)
                     == GB_PERSIST_OK);
    GBT_CHECK(t, memcmp(file, header, sizeof header) == 0);
    GBT_CHECK(t, gb_persist_session_open(4u, file, sizeof file, &join,
                                         &join_size, console, console_size)
                     == GB_PERSIST_OK);
    GBT_CHECK(t, join == file + 28 && join_size == 3u);
    GBT_CHECK(t, console[0] == file + 31 && console[1] == file + 36);
    GBT_CHECK(t, console[3] == file + 36 + 0x0102);
    for (i = 0; i < 4u; i++)
        GBT_CHECK(t, console_size[i] == sizes[i]);
    GBT_CHECK(t, gb_persist_session_open(4u, file, sizeof file - 1u, &join,
                                         &join_size, console, console_size)
                     == GB_PERSIST_BAD_STATE);
    GBT_CHECK(t, gb_persist_session_open(4u, file, 27u, &join, &join_size,
                                         console, console_size)
                     == GB_PERSIST_BAD_STATE);
    /* Neither kind's reader takes the other's file, and there is no
     * other kind. */
    session_refused(t, file, sizeof file);
    build_session(file);
    GBT_CHECK(t, gb_persist_session_open(4u, file, SESSION_FILE, &join,
                                         &join_size, console, console_size)
                     == GB_PERSIST_BAD_STATE);
    for (i = 0; i < 6u; i++) {
        if (i == 2u || i == 4u)
            continue;
        GBT_CHECK(t, gb_persist_session_header(i, 3u, sizes, file, sizeof file)
                         == GB_PERSIST_INVALID_ARGUMENT);
        GBT_CHECK(t, gb_persist_session_open(i, file, sizeof file, &join,
                                             &join_size, console, console_size)
                         == GB_PERSIST_INVALID_ARGUMENT);
    }
}

int main(void)
{
    static const gbt_case cases[] = {
        {"SHA-256 FIPS examples", test_sha256_fips_examples},
        {"SHA-256 matches the bench", test_sha256_matches_the_bench},
        {"header layout", test_header_layout},
        {"header refuses arguments", test_header_refuses_arguments},
        {"open finds the state", test_open_finds_the_state},
        {"open refuses", test_open_refuses},
        {"open host block", test_open_host_block},
        {"core state through the envelope",
         test_core_state_through_the_envelope},
        {"session header layout", test_session_header_layout},
        {"session header refuses arguments",
         test_session_header_refuses_arguments},
        {"session open finds the three", test_session_open_finds_the_three},
        {"session open refuses", test_session_open_refuses},
        {"adapter session", test_adapter_session},
    };

    return gbt_run(cases, GBT_COUNT(cases));
}
