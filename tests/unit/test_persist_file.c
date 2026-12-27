/*
 * The persistence files (include/gb/gb_persist.h; docs/research/phase-9.md,
 * D22; docs/research/persistence-layer.md): save names, reading a whole
 * file, and writing one atomically, through a temporary file renamed over
 * the old one.
 *
 * GB_PERSIST_TEST_DIR is a scratch folder CMake creates in the build tree,
 * with two folders in it: blocked.sav.tmp, so that the temporary file of
 * blocked.sav cannot be created, and dirtarget.sav, so that the rename
 * over it fails.
 */
#include "gbt.h"

#include <gb/gb_persist.h>

#include <stdio.h>
#include <string.h>

#ifndef GB_PERSIST_TEST_DIR
#error "GB_PERSIST_TEST_DIR must name the test's scratch folder"
#endif

#define PATH(name) GB_PERSIST_TEST_DIR "/" name

static int name_is(gbt_ctx *t, const char *rom, const char *dir,
                   const char *want)
{
    char out[256];

    return GBT_CHECK(t, gb_persist_sav_path(rom, dir, out, sizeof out)
                            == GB_PERSIST_OK)
           && GBT_CHECK(t, strcmp(out, want) == 0);
}

/* Beside the ROM, or in the saves folder, with the ROM's name and .sav
 * (D22; SameBoy's SDL frontend names it the same way). */
static void test_save_names(gbt_ctx *t)
{
    name_is(t, "roms/Tetris.gb", NULL, "roms/Tetris.sav");
    name_is(t, "Tetris.gb", NULL, "Tetris.sav");
    name_is(t, "roms/F-1 Race.v1.1.gb", NULL, "roms/F-1 Race.v1.1.sav");
    name_is(t, "roms.d/Tetris", NULL, "roms.d/Tetris.sav");
    name_is(t, "C:\\roms.d\\Tetris.gb", NULL, "C:\\roms.d\\Tetris.sav");
    name_is(t, "roms/Tetris.gb", "saves", "saves/Tetris.sav");
    name_is(t, "roms/Tetris.gb", "saves/", "saves/Tetris.sav");
    name_is(t, "C:\\roms\\Tetris.gb", "D:\\saves\\", "D:\\saves\\Tetris.sav");
    name_is(t, "roms/Tetris.gb", "", "Tetris.sav");
}

static void test_save_name_must_fit(gbt_ctx *t)
{
    char out[16];

    /* "roms/Tetris.sav" is 15 characters and its null. */
    GBT_CHECK(t, gb_persist_sav_path("roms/Tetris.gb", NULL, out, 16u)
                     == GB_PERSIST_OK);
    GBT_CHECK(t, gb_persist_sav_path("roms/Tetris.gb", NULL, out, 15u)
                     == GB_PERSIST_TOO_LARGE);
    GBT_CHECK(t, gb_persist_sav_path("roms/Tetris.gb", "savesss", out, 16u)
                     == GB_PERSIST_TOO_LARGE);
    GBT_CHECK(t, gb_persist_sav_path("roms/", NULL, out, sizeof out)
                     == GB_PERSIST_INVALID_ARGUMENT);
    GBT_CHECK(t, gb_persist_sav_path("roms/.gb", NULL, out, sizeof out)
                     == GB_PERSIST_INVALID_ARGUMENT);
    GBT_CHECK(t, gb_persist_sav_path(NULL, NULL, out, sizeof out)
                     == GB_PERSIST_INVALID_ARGUMENT);
    GBT_CHECK(t, gb_persist_sav_path("a.gb", NULL, NULL, 16u)
                     == GB_PERSIST_INVALID_ARGUMENT);
}

/* A slot's state file: the .sav's name and folder with SameBoy's .s0 to
 * .s9 (SDL/main.c, handle_pending_command(); docs/research/phase-11.md,
 * D6). */
static void test_state_names(gbt_ctx *t)
{
    char out[32];

    GBT_CHECK(t,
              gb_persist_state_path("roms/Tetris.gb", NULL, 0, out, sizeof out)
                  == GB_PERSIST_OK);
    GBT_CHECK(t, strcmp(out, "roms/Tetris.s0") == 0);
    GBT_CHECK(
        t, gb_persist_state_path("roms/Tetris.gb", "saves/", 9, out, sizeof out)
               == GB_PERSIST_OK);
    GBT_CHECK(t, strcmp(out, "saves/Tetris.s9") == 0);
    /* "roms/Tetris.s0" is 14 characters and its null. */
    GBT_CHECK(t, gb_persist_state_path("roms/Tetris.gb", NULL, 3, out, 15u)
                     == GB_PERSIST_OK);
    GBT_CHECK(t, gb_persist_state_path("roms/Tetris.gb", NULL, 3, out, 14u)
                     == GB_PERSIST_TOO_LARGE);
    GBT_CHECK(t,
              gb_persist_state_path("roms/Tetris.gb", NULL, 10, out, sizeof out)
                  == GB_PERSIST_INVALID_ARGUMENT);
    GBT_CHECK(t, gb_persist_state_path("roms/", NULL, 0, out, sizeof out)
                     == GB_PERSIST_INVALID_ARGUMENT);
}

/* The files of the console that opens a ROM file another console is
 * already running: its game in mGBA's name for the save claimed second
 * (src/platform/qt/CoreController.cpp, updatePlayerSave(), ".sa%1"),
 * and its slots in that name with .s0 to .s9 added (docs/research/
 * phase-14.md, the addendum of D12, A8). */
static void test_second_console_names(gbt_ctx *t)
{
    char out[32];

    GBT_CHECK(t, gb_persist_second_state_path("roms/Tetris.gb", NULL, 0, out,
                                              sizeof out)
                     == GB_PERSIST_OK);
    GBT_CHECK(t, strcmp(out, "roms/Tetris.sa2.s0") == 0);
    GBT_CHECK(t, gb_persist_second_state_path("roms/Tetris.gb", "saves/", 9,
                                              out, sizeof out)
                     == GB_PERSIST_OK);
    GBT_CHECK(t, strcmp(out, "saves/Tetris.sa2.s9") == 0);
    /* "roms/Tetris.sa2.s3" is 18 characters and its null. */
    GBT_CHECK(t,
              gb_persist_second_state_path("roms/Tetris.gb", NULL, 3, out, 19u)
                  == GB_PERSIST_OK);
    GBT_CHECK(t,
              gb_persist_second_state_path("roms/Tetris.gb", NULL, 3, out, 18u)
                  == GB_PERSIST_TOO_LARGE);
    GBT_CHECK(t, gb_persist_second_state_path("roms/Tetris.gb", NULL, 10, out,
                                              sizeof out)
                     == GB_PERSIST_INVALID_ARGUMENT);
}

/* The save of each player of one ROM file, mGBA's names again: the first
 * keeps the .sav, the others .sa2 to .sa4 (docs/research/phase-17.md,
 * B6). */
static void test_player_names(gbt_ctx *t)
{
    static const char *const name[] = {"roms/Tetris.sav", "roms/Tetris.sa2",
                                       "roms/Tetris.sa3", "roms/Tetris.sa4"};
    char out[32];
    unsigned player;

    for (player = 1; player <= 4u; player++) {
        GBT_CHECK(t, gb_persist_player_sav_path("roms/Tetris.gb", NULL, player,
                                                out, sizeof out)
                         == GB_PERSIST_OK);
        GBT_CHECK(t, strcmp(out, name[player - 1u]) == 0);
    }
    GBT_CHECK(t, gb_persist_player_sav_path("roms/Tetris.gb", "saves", 3, out,
                                            sizeof out)
                     == GB_PERSIST_OK);
    GBT_CHECK(t, strcmp(out, "saves/Tetris.sa3") == 0);
    GBT_CHECK(t, gb_persist_player_sav_path("roms/Tetris.gb", NULL, 0, out,
                                            sizeof out)
                     == GB_PERSIST_INVALID_ARGUMENT);
    GBT_CHECK(t, gb_persist_player_sav_path("roms/Tetris.gb", NULL, 5, out,
                                            sizeof out)
                     == GB_PERSIST_INVALID_ARGUMENT);
    GBT_CHECK(t, gb_persist_player_sav_path("roms/", NULL, 2, out, sizeof out)
                     == GB_PERSIST_INVALID_ARGUMENT);
}

/* The slots of a four-player session, which are no console's own
 * (docs/research/phase-17.md, B7). */
static void test_session_slot_names(gbt_ctx *t)
{
    char out[32];

    GBT_CHECK(t, gb_persist_session_state_path("roms/Tetris.gb", NULL, 0, out,
                                               sizeof out)
                     == GB_PERSIST_OK);
    GBT_CHECK(t, strcmp(out, "roms/Tetris.4p.s0") == 0);
    GBT_CHECK(t, gb_persist_session_state_path("roms/Tetris.gb", "saves", 9,
                                               out, sizeof out)
                     == GB_PERSIST_OK);
    GBT_CHECK(t, strcmp(out, "saves/Tetris.4p.s9") == 0);
    GBT_CHECK(t, gb_persist_session_state_path("roms/Tetris.gb", NULL, 10, out,
                                               sizeof out)
                     == GB_PERSIST_INVALID_ARGUMENT);
}

static void test_write_then_read(gbt_ctx *t)
{
    uint8_t data[1000];
    uint8_t back[2000];
    size_t size = 0;
    size_t i;

    for (i = 0; i < sizeof data; i++)
        data[i] = (uint8_t)(i * 7u);
    GBT_CHECK(t, gb_persist_write_file(PATH("game.sav"), data, sizeof data)
                     == GB_PERSIST_OK);
    GBT_CHECK(t,
              gb_persist_read_file(PATH("game.sav"), back, sizeof back, &size)
                  == GB_PERSIST_OK);
    GBT_CHECK(t, size == sizeof data);
    GBT_CHECK(t, memcmp(back, data, sizeof data) == 0);

    /* A file exactly as long as the buffer fits. */
    GBT_CHECK(t,
              gb_persist_read_file(PATH("game.sav"), back, sizeof data, &size)
                  == GB_PERSIST_OK);
    GBT_CHECK(t, size == sizeof data);
}

/* The new contents replace the old ones whole, even when shorter, and the
 * temporary file is gone. */
static void test_overwrite_replaces_and_leaves_no_temporary(gbt_ctx *t)
{
    static const uint8_t long_data[64] = {1, 2, 3};
    static const uint8_t short_data[3] = {9, 8, 7};
    uint8_t back[64];
    size_t size = 0;
    FILE *f;

    GBT_CHECK(
        t, gb_persist_write_file(PATH("over.sav"), long_data, sizeof long_data)
               == GB_PERSIST_OK);
    GBT_CHECK(t, gb_persist_write_file(PATH("over.sav"), short_data,
                                       sizeof short_data)
                     == GB_PERSIST_OK);
    GBT_CHECK(t,
              gb_persist_read_file(PATH("over.sav"), back, sizeof back, &size)
                  == GB_PERSIST_OK);
    GBT_CHECK(t, size == sizeof short_data);
    GBT_CHECK(t, memcmp(back, short_data, sizeof short_data) == 0);

    f = fopen(PATH("over.sav.tmp"), "rb");
    GBT_CHECK(t, f == NULL);
    if (f != NULL)
        (void)fclose(f);
}

static void test_empty_file(gbt_ctx *t)
{
    uint8_t back[4];
    size_t size = 99;

    GBT_CHECK(t, gb_persist_write_file(PATH("empty.sav"), NULL, 0u)
                     == GB_PERSIST_OK);
    GBT_CHECK(t,
              gb_persist_read_file(PATH("empty.sav"), back, sizeof back, &size)
                  == GB_PERSIST_OK);
    GBT_CHECK(t, size == 0u);
}

/* No .sav yet is the first run of every game: told apart from an error. */
static void test_missing_file_is_not_found(gbt_ctx *t)
{
    uint8_t back[4];
    size_t size = 0;

    GBT_CHECK(t, gb_persist_read_file(PATH("never-written.sav"), back,
                                      sizeof back, &size)
                     == GB_PERSIST_NOT_FOUND);
}

static void test_longer_file_is_too_large(gbt_ctx *t)
{
    static const uint8_t data[8] = {1, 2, 3, 4, 5, 6, 7, 8};
    uint8_t back[5];
    size_t size = 0;

    GBT_CHECK(t, gb_persist_write_file(PATH("long.sav"), data, sizeof data)
                     == GB_PERSIST_OK);
    GBT_CHECK(t,
              gb_persist_read_file(PATH("long.sav"), back, sizeof back, &size)
                  == GB_PERSIST_TOO_LARGE);
    GBT_CHECK(t, memcmp(back, data, sizeof back) == 0);
}

/* A write that cannot finish leaves the old save as it was: here its
 * temporary file cannot be created, since a folder has its name. */
static void test_failed_write_keeps_the_old_save(gbt_ctx *t)
{
    static const uint8_t old_data[4] = {0xDE, 0xAD, 0xBE, 0xEF};
    static const uint8_t new_data[2] = {0x12, 0x34};
    uint8_t back[8];
    size_t size = 0;
    FILE *f = fopen(PATH("blocked.sav"), "wb");

    if (!GBT_CHECK(t, f != NULL))
        return;
    GBT_CHECK(t, fwrite(old_data, 1, sizeof old_data, f) == sizeof old_data);
    GBT_CHECK(t, fclose(f) == 0);

    GBT_CHECK(
        t, gb_persist_write_file(PATH("blocked.sav"), new_data, sizeof new_data)
               == GB_PERSIST_IO_ERROR);
    GBT_CHECK(
        t, gb_persist_read_file(PATH("blocked.sav"), back, sizeof back, &size)
               == GB_PERSIST_OK);
    GBT_CHECK(t, size == sizeof old_data);
    GBT_CHECK(t, memcmp(back, old_data, sizeof old_data) == 0);
}

#ifndef _WIN32
/* The write is a rename, not a copy over the target: a reader that opened
 * the old save before still reads the old contents, from the old file. A
 * copy in place would show it the new ones, and a crash in the middle of
 * one leaves a truncated save. POSIX only: Windows refuses to replace a
 * file that is open. */
static void test_write_renames_over_the_target(gbt_ctx *t)
{
    static const uint8_t old_data[4] = {1, 2, 3, 4};
    static const uint8_t new_data[4] = {5, 6, 7, 8};
    uint8_t back[4] = {0};
    FILE *before;

    GBT_CHECK(
        t, gb_persist_write_file(PATH("renamed.sav"), old_data, sizeof old_data)
               == GB_PERSIST_OK);
    before = fopen(PATH("renamed.sav"), "rb");
    if (!GBT_CHECK(t, before != NULL))
        return;
    GBT_CHECK(
        t, gb_persist_write_file(PATH("renamed.sav"), new_data, sizeof new_data)
               == GB_PERSIST_OK);
    GBT_CHECK(t, fread(back, 1, sizeof back, before) == sizeof back);
    GBT_CHECK(t, memcmp(back, old_data, sizeof back) == 0);
    GBT_CHECK(t, fclose(before) == 0);
}

/* Only a missing file is NOT_FOUND: a save that exists but cannot be read
 * must not pass for a first run, or the frontend would later write a blank
 * one over it. Here a file stands where a folder should be (ENOTDIR on
 * POSIX). */
static void test_unreadable_file_is_not_not_found(gbt_ctx *t)
{
    static const uint8_t data[1] = {1};
    uint8_t back[4];
    size_t size = 0;

    GBT_CHECK(t, gb_persist_write_file(PATH("plain.sav"), data, sizeof data)
                     == GB_PERSIST_OK);
    GBT_CHECK(t, gb_persist_read_file(PATH("plain.sav/inner.sav"), back,
                                      sizeof back, &size)
                     == GB_PERSIST_IO_ERROR);
}
#endif

/* A rename that fails, here over a folder, removes the temporary file. */
static void test_failed_rename_leaves_no_temporary(gbt_ctx *t)
{
    static const uint8_t data[2] = {1, 2};
    FILE *f;

    GBT_CHECK(t, gb_persist_write_file(PATH("dirtarget.sav"), data, sizeof data)
                     == GB_PERSIST_IO_ERROR);
    f = fopen(PATH("dirtarget.sav.tmp"), "rb");
    GBT_CHECK(t, f == NULL);
    if (f != NULL)
        (void)fclose(f);
}

/* Paths are UTF-8 (src/persist/file.c widens them on Windows): "e" with an
 * acute accent, escaped so that the source's character set does not
 * matter. */
static void test_utf8_name(gbt_ctx *t)
{
    static const uint8_t data[3] = {0xE9, 0x00, 0x42};
    uint8_t back[8];
    size_t size = 0;

    GBT_CHECK(
        t, gb_persist_write_file(PATH("Pok\xC3\xA9mon.sav"), data, sizeof data)
               == GB_PERSIST_OK);
    GBT_CHECK(t, gb_persist_read_file(PATH("Pok\xC3\xA9mon.sav"), back,
                                      sizeof back, &size)
                     == GB_PERSIST_OK);
    GBT_CHECK(t, size == sizeof data);
    GBT_CHECK(t, memcmp(back, data, sizeof data) == 0);
}

static void test_missing_folder_fails(gbt_ctx *t)
{
    static const uint8_t data[1] = {1};

    GBT_CHECK(t, gb_persist_write_file(PATH("no-such-folder/a.sav"), data,
                                       sizeof data)
                     == GB_PERSIST_IO_ERROR);
}

static void test_null_is_refused(gbt_ctx *t)
{
    uint8_t back[4] = {0};
    size_t size = 0;

    GBT_CHECK(t, gb_persist_write_file(NULL, back, sizeof back)
                     == GB_PERSIST_INVALID_ARGUMENT);
    GBT_CHECK(t, gb_persist_write_file(PATH("x.sav"), NULL, 1u)
                     == GB_PERSIST_INVALID_ARGUMENT);
    GBT_CHECK(t, gb_persist_read_file(NULL, back, sizeof back, &size)
                     == GB_PERSIST_INVALID_ARGUMENT);
    GBT_CHECK(t, gb_persist_read_file(PATH("game.sav"), NULL, 4u, &size)
                     == GB_PERSIST_INVALID_ARGUMENT);
    GBT_CHECK(t, gb_persist_read_file(PATH("game.sav"), back, sizeof back, NULL)
                     == GB_PERSIST_INVALID_ARGUMENT);
}

int main(void)
{
    static const gbt_case cases[] = {
        {"save names", test_save_names},
        {"save name must fit", test_save_name_must_fit},
        {"state names", test_state_names},
        {"second console names", test_second_console_names},
        {"player names", test_player_names},
        {"session slot names", test_session_slot_names},
        {"write then read", test_write_then_read},
        {"overwrite replaces and leaves no temporary",
         test_overwrite_replaces_and_leaves_no_temporary},
        {"empty file", test_empty_file},
        {"missing file is not found", test_missing_file_is_not_found},
        {"longer file is too large", test_longer_file_is_too_large},
        {"failed write keeps the old save",
         test_failed_write_keeps_the_old_save},
#ifndef _WIN32
        {"write renames over the target", test_write_renames_over_the_target},
        {"unreadable file is not NOT_FOUND",
         test_unreadable_file_is_not_not_found},
#endif
        {"failed rename leaves no temporary",
         test_failed_rename_leaves_no_temporary},
        {"UTF-8 name", test_utf8_name},
        {"missing folder fails", test_missing_folder_fails},
        {"NULL is refused", test_null_is_refused},
    };

    return gbt_run(cases, GBT_COUNT(cases));
}
