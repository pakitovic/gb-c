/*
 * Unit tests of the player's .sav policy (src/frontends/sdl3/loop/
 * battery.h; docs/research/phase-9.md, D22, D23), on the real core with
 * small synthetic cartridges:
 *
 *   - no .sav is written until the cartridge RAM changes, then within
 *     GBF_BATTERY_PERIOD frames, and not again while it stays the same;
 *   - flush writes it whatever it holds, with the time it is given in the
 *     RTC footer, the only time the core sees (D23);
 *   - an existing .sav is loaded, mGBA's packed MBC2 one unpacked and
 *     written back in the core's layout, and one that cannot be read is
 *     never overwritten;
 *   - the RTC footer, which changes while the clock runs, is not compared.
 *
 * GB_BATTERY_TEST_DIR is a scratch folder CMake creates in the build tree.
 */
#include "gbt.h"
#include "loop/battery.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifndef GB_BATTERY_TEST_DIR
#error "GB_BATTERY_TEST_DIR must name the test's scratch folder"
#endif

#define DIR      GB_BATTERY_TEST_DIR
#define ROM_SIZE 0x8000u
#define RAM_8K   0x2000u

/* The comparison period the tests run with: GBF_BATTERY_PERIOD's 60
 * frames, a second, would cost minutes under QEMU and ASan in CI. */
#define PERIOD 4u

/* Enables the RAM (Pan Docs, "MBC1": $0A to $0000-$1FFF), waits for
 * button A (Pan Docs, "Joypad Input"), writes $42 to $A000, then loops. */
static const uint8_t write_on_a[] = {
    0x3E, 0x0A, 0xEA, 0x00, 0x00, /* ld a,$0A ; ld ($0000),a */
    0x3E, 0x10, 0xE0, 0x00,       /* ld a,$10 ; ldh (JOYP),a */
    0xF0, 0x00,                   /* wait: ldh a,(JOYP) */
    0xE6, 0x01,                   /* and $01 */
    0x20, 0xFA,                   /* jr nz,wait */
    0x3E, 0x42, 0xEA, 0x00, 0xA0, /* ld a,$42 ; ld ($A000),a */
    0x18, 0xFE,                   /* jr $ */
};

typedef struct fixture {
    void *memory;
    gb_core_t *gb;
    uint8_t *rom;
    gbf_battery *battery;
    uint64_t now;   /* what the clock hook returns */
    unsigned asked; /* times it was asked */
} fixture;

static uint64_t clock_hook(void *user)
{
    fixture *f = user;

    f->asked++;
    return f->now;
}

/* A cartridge of header type and RAM size code ram. */
static int fixture_new_at(fixture *f, uint8_t type, uint8_t ram,
                          uint16_t address)
{
    memset(f, 0, sizeof *f);
    f->memory = malloc(gb_core_size());
    f->rom = malloc(ROM_SIZE);
    f->battery = malloc(sizeof *f->battery);
    if (f->memory == NULL || f->rom == NULL || f->battery == NULL)
        return 0;
    memset(f->rom, 0x00, ROM_SIZE);
    memcpy(f->rom + 0x0100, write_on_a, sizeof write_on_a);
    f->rom[0x0100 + 18] = (uint8_t)(address & 0xFFu); /* ld (nn),a */
    f->rom[0x0100 + 19] = (uint8_t)(address >> 8);
    f->rom[0x0147] = type;
    f->rom[0x0149] = ram;
    if (gb_init(f->memory, gb_core_size(), GB_MODEL_DMG_B, &f->gb) != GB_OK
        || gb_load_rom(f->gb, f->rom, ROM_SIZE) != GB_OK)
        return 0;
    gb_reset(f->gb);
    return 1;
}

static int fixture_new(fixture *f, uint8_t type, uint8_t ram)
{
    return fixture_new_at(f, type, ram, 0xA000u);
}

static void fixture_free(fixture *f)
{
    free(f->memory);
    free(f->rom);
    free(f->battery);
}

static long file_size(const char *path)
{
    FILE *fp = fopen(path, "rb");
    long n;

    if (fp == NULL)
        return -1;
    (void)fseek(fp, 0, SEEK_END);
    n = ftell(fp);
    fclose(fp);
    return n;
}

static int put_file(const char *path, const uint8_t *data, size_t size)
{
    FILE *fp = fopen(path, "wb");
    int ok;

    if (fp == NULL)
        return 0;
    ok = fwrite(data, 1, size, fp) == size;
    return fclose(fp) == 0 && ok;
}

/* Runs frames frames, each followed by the policy; returns the sum of
 * what gbf_battery_frame() returned. */
static int run(fixture *f, unsigned frames)
{
    int sum = 0;

    f->battery->period = PERIOD;
    while (frames-- > 0u) {
        (void)gb_run_frame(f->gb);
        sum += gbf_battery_frame(f->battery, f->gb, clock_hook, f);
    }
    return sum;
}

static void test_written_when_the_ram_changes(gbt_ctx *t)
{
    static const char sav[] = DIR "/change.sav";
    uint8_t byte = 0;
    FILE *fp;
    fixture f = {0};

    remove(sav);
    if (!GBT_CHECK(t, fixture_new(&f, 0x03, 0x02))) { /* MBC1+RAM+BATTERY */
        fixture_free(&f);
        return;
    }
    GBT_CHECK(t, gbf_battery_open(f.battery, f.gb, DIR "/change.gb", NULL, 1000)
                     == GB_PERSIST_OK);
    GBT_CHECK(t, f.battery->period == GBF_BATTERY_PERIOD);
    /* Nothing changed: nothing written, the clock never asked. */
    GBT_CHECK(t, run(&f, 2u * PERIOD) == 0);
    GBT_CHECK(t, file_size(sav) == -1);
    GBT_CHECK(t, f.asked == 0u);
    /* The ROM writes its RAM: written at the next comparison. */
    gb_set_joypad(f.gb, GB_BUTTON_A);
    GBT_CHECK(t, run(&f, PERIOD) == 1);
    GBT_CHECK(t, f.asked == 1u);
    GBT_CHECK(t, file_size(sav) == (long)RAM_8K);
    fp = fopen(sav, "rb");
    if (GBT_CHECK(t, fp != NULL)) {
        GBT_CHECK(t, fread(&byte, 1, 1, fp) == 1u);
        fclose(fp);
    }
    GBT_CHECK(t, byte == 0x42);
    /* Unchanged since: not written again. */
    remove(sav);
    GBT_CHECK(t, run(&f, 3u * PERIOD) == 0);
    GBT_CHECK(t, file_size(sav) == -1);
    /* Flush writes it whatever it holds. */
    GBT_CHECK(t, gbf_battery_flush(f.battery, f.gb, 2000) == 1);
    GBT_CHECK(t, file_size(sav) == (long)RAM_8K);
    /* Closed: nothing more. */
    gbf_battery_close(f.battery);
    remove(sav);
    GBT_CHECK(t, gbf_battery_flush(f.battery, f.gb, 3000) == 0);
    GBT_CHECK(t, file_size(sav) == -1);
    fixture_free(&f);
}

static void test_an_existing_sav_is_loaded(gbt_ctx *t)
{
    static const char sav[] = DIR "/existing.sav";
    static uint8_t data[RAM_8K], back[RAM_8K];
    fixture f = {0};

    memset(data, 0x5A, sizeof data);
    data[0] = 0x99;
    if (!GBT_CHECK(t, put_file(sav, data, sizeof data))
        || !GBT_CHECK(t, fixture_new(&f, 0x03, 0x02))) {
        fixture_free(&f);
        return;
    }
    GBT_CHECK(t,
              gbf_battery_open(f.battery, f.gb, DIR "/existing.gb", NULL, 1000)
                  == GB_PERSIST_OK);
    GBT_CHECK(t, gb_save_battery(f.gb, back, sizeof back, 0) == GB_OK);
    GBT_CHECK(t, memcmp(back, data, sizeof data) == 0);
    /* Loaded is as written: nothing to write. */
    GBT_CHECK(t, run(&f, PERIOD) == 0);
    fixture_free(&f);
}

static void test_the_saves_folder(gbt_ctx *t)
{
    static const char sav[] = DIR "/saves/folder.sav";
    fixture f = {0};

    remove(sav);
    if (!GBT_CHECK(t, fixture_new(&f, 0x03, 0x02))) {
        fixture_free(&f);
        return;
    }
    GBT_CHECK(t, gbf_battery_open(f.battery, f.gb, "elsewhere/folder.gb",
                                  DIR "/saves", 1000)
                     == GB_PERSIST_OK);
    GBT_CHECK(t, gbf_battery_flush(f.battery, f.gb, 1000) == 1);
    GBT_CHECK(t, file_size(sav) == (long)RAM_8K);
    fixture_free(&f);
}

static void test_an_unreadable_sav_is_never_overwritten(gbt_ctx *t)
{
    static const char sav[] = DIR "/large.sav";
    size_t size = GBF_BATTERY_MAX + 1u;
    uint8_t *data = calloc(size, 1);
    fixture f = {0};

    if (!GBT_CHECK(t, data != NULL) || !GBT_CHECK(t, put_file(sav, data, size))
        || !GBT_CHECK(t, fixture_new(&f, 0x03, 0x02))) {
        free(data);
        fixture_free(&f);
        return;
    }
    GBT_CHECK(t, gbf_battery_open(f.battery, f.gb, DIR "/large.gb", NULL, 1000)
                     == GB_PERSIST_TOO_LARGE);
    gb_set_joypad(f.gb, GB_BUTTON_A);
    GBT_CHECK(t, run(&f, 2u * PERIOD) == 0);
    GBT_CHECK(t, gbf_battery_flush(f.battery, f.gb, 1000) == 0);
    GBT_CHECK(t, f.battery->path[0] == '\0');
    GBT_CHECK(t, file_size(sav) == (long)size);
    free(data);
    fixture_free(&f);
}

/* mGBA's 256 bytes for MBC2 (gb_persist.h): unpacked on load, written
 * back as the core's 512 cells. */
static void test_a_packed_mbc2_sav_is_converted(gbt_ctx *t)
{
    static const char sav[] = DIR "/mbc2.sav";
    uint8_t packed[GB_PERSIST_MBC2_PACKED_SIZE];
    uint8_t cells[GB_PERSIST_MBC2_CELLS];
    fixture f = {0};

    memset(packed, 0, sizeof packed);
    packed[0] = 0x21; /* cell 0 = 1, cell 1 = 2 */
    if (!GBT_CHECK(t, put_file(sav, packed, sizeof packed))
        || !GBT_CHECK(t, fixture_new(&f, 0x06, 0x00))) { /* MBC2+BATTERY */
        fixture_free(&f);
        return;
    }
    GBT_CHECK(t, gbf_battery_open(f.battery, f.gb, DIR "/mbc2.gb", NULL, 1000)
                     == GB_PERSIST_OK);
    GBT_CHECK(t, gb_save_battery(f.gb, cells, sizeof cells, 0) == GB_OK);
    GBT_CHECK(t, (cells[0] & 0x0Fu) == 0x01u && (cells[1] & 0x0Fu) == 0x02u);
    GBT_CHECK(t, gbf_battery_flush(f.battery, f.gb, 1000) == 1);
    GBT_CHECK(t, file_size(sav) == (long)GB_PERSIST_MBC2_CELLS);
    fixture_free(&f);
}

/* MBC3 with its clock: the footer changes as the clock runs, but only a
 * RAM change writes; a flush writes the time it is given. */
static void test_the_rtc_footer_is_not_compared(gbt_ctx *t)
{
    static const char sav[] = DIR "/rtc.sav";
    uint8_t footer[GBF_BATTERY_RTC] = {0};
    uint64_t when = 0x0123456789ull, stored = 0;
    unsigned i;
    FILE *fp;
    fixture f = {0};

    remove(sav);
    /* MBC3+TIMER+RAM+BATTERY; its RAM gate is MBC1's (Pan Docs, "MBC3"). */
    if (!GBT_CHECK(t, fixture_new(&f, 0x10, 0x02))) {
        fixture_free(&f);
        return;
    }
    GBT_CHECK(t, gbf_battery_open(f.battery, f.gb, DIR "/rtc.gb", NULL, 1000)
                     == GB_PERSIST_OK);
    GBT_CHECK(t, f.battery->size == RAM_8K + GBF_BATTERY_RTC);
    /* Over a second of emulated time, so that the RTC's seconds and the
     * footer change. */
    GBT_CHECK(t, run(&f, 70u) == 0);
    GBT_CHECK(t, file_size(sav) == -1);
    GBT_CHECK(t, gbf_battery_flush(f.battery, f.gb, when) == 1);
    fp = fopen(sav, "rb");
    if (GBT_CHECK(t, fp != NULL)) {
        GBT_CHECK(t, fseek(fp, (long)RAM_8K, SEEK_SET) == 0);
        GBT_CHECK(t, fread(footer, 1, sizeof footer, fp) == sizeof footer);
        fclose(fp);
    }
    /* The footer ends with the time, 8 bytes low first (gb.h). */
    for (i = 0; i < 8u; i++)
        stored |= (uint64_t)footer[GBF_BATTERY_RTC - 8u + i] << (8u * i);
    GBT_CHECK(t, stored == when);
    gb_set_joypad(f.gb, GB_BUTTON_A);
    GBT_CHECK(t, run(&f, PERIOD) == 1);
    fixture_free(&f);
}

/* A write to the RAM's last byte is seen, with an RTC footer after it or
 * not: the whole RAM is compared. */
static void test_the_last_ram_byte_counts(gbt_ctx *t)
{
    static const uint8_t types[] = {0x03, 0x10}; /* MBC1, MBC3 with RTC */
    unsigned k;

    for (k = 0; k < 2u; k++) {
        static const char sav[] = DIR "/last.sav";
        fixture f = {0};

        remove(sav);
        if (!GBT_CHECK(t, fixture_new_at(&f, types[k], 0x02, 0xBFFFu))) {
            fixture_free(&f);
            return;
        }
        GBT_CHECK(t,
                  gbf_battery_open(f.battery, f.gb, DIR "/last.gb", NULL, 1000)
                      == GB_PERSIST_OK);
        GBT_CHECK(t, run(&f, PERIOD) == 0);
        gb_set_joypad(f.gb, GB_BUTTON_A);
        GBT_CHECK(t, run(&f, PERIOD) == 1);
        fixture_free(&f);
    }
}

/* Before a state is loaded the player copies the RAM the core holds to
 * .sav.bak (the maintainer's choice, 2026-12-11), the game's latest save
 * even when the policy has not written it yet; the .sav and its policy
 * are left alone. */
static void test_backup_before_a_state(gbt_ctx *t)
{
    static const char sav[] = DIR "/backup.sav";
    static const char bak[] = DIR "/backup.sav.bak";
    uint8_t byte = 0;
    FILE *fp;
    fixture f = {0};

    remove(sav);
    remove(bak);
    if (!GBT_CHECK(t, fixture_new(&f, 0x03, 0x02))) {
        fixture_free(&f);
        return;
    }
    GBT_CHECK(t, gbf_battery_open(f.battery, f.gb, DIR "/backup.gb", NULL, 1000)
                     == GB_PERSIST_OK);
    gb_set_joypad(f.gb, GB_BUTTON_A);
    (void)run(&f, 1u); /* the ROM writes $42, not compared yet */
    GBT_CHECK(t, gbf_battery_backup(f.battery, f.gb, 2000) == 1);
    GBT_CHECK(t, file_size(sav) == -1);
    GBT_CHECK(t, file_size(bak) == (long)RAM_8K);
    fp = fopen(bak, "rb");
    if (GBT_CHECK(t, fp != NULL)) {
        GBT_CHECK(t, fread(&byte, 1, 1, fp) == 1u);
        fclose(fp);
    }
    GBT_CHECK(t, byte == 0x42);
    /* The policy still sees the change and writes the .sav. */
    GBT_CHECK(t, run(&f, PERIOD) == 1);
    GBT_CHECK(t, file_size(sav) == (long)RAM_8K);
    /* Nothing kept: no copy. */
    gbf_battery_close(f.battery);
    remove(bak);
    GBT_CHECK(t, gbf_battery_backup(f.battery, f.gb, 3000) == 0);
    GBT_CHECK(t, file_size(bak) == -1);
    fixture_free(&f);
}

static int first_byte(const char *path, uint8_t *byte)
{
    FILE *fp = fopen(path, "rb");
    int ok;

    if (fp == NULL)
        return 0;
    ok = fread(byte, 1, 1, fp) == 1u;
    fclose(fp);
    return ok;
}

/* Two loads in a row (review of PR #166, B1): the second finds the RAM the
 * first state brought and keeps the copy of the game's own save; once the
 * game writes its RAM again, the next load copies that. */
static void test_backup_kept_across_two_loads(gbt_ctx *t)
{
    static const char sav[] = DIR "/twice.sav";
    static const char bak[] = DIR "/twice.sav.bak";
    uint8_t *state = NULL, byte = 0;
    size_t size;
    fixture f = {0};

    remove(sav);
    remove(bak);
    if (!GBT_CHECK(t, fixture_new(&f, 0x03, 0x02))) {
        fixture_free(&f);
        return;
    }
    GBT_CHECK(t, gbf_battery_open(f.battery, f.gb, DIR "/twice.gb", NULL, 1000)
                     == GB_PERSIST_OK);
    (void)run(&f, 1u);
    size = gb_state_size(f.gb);
    state = malloc(size);
    if (!GBT_CHECK(t, state != NULL)
        || !GBT_CHECK(t, gb_save_state(f.gb, state, size) == GB_OK)) {
        free(state);
        fixture_free(&f);
        return;
    }
    gb_set_joypad(f.gb, GB_BUTTON_A);
    (void)run(&f, 1u); /* the game's save: $42 */
    /* First load: the game's save is copied. */
    GBT_CHECK(t, gbf_battery_backup(f.battery, f.gb, 2000) == 1);
    GBT_CHECK(t, gb_load_state(f.gb, state, size) == GB_OK);
    gbf_battery_state_loaded(f.battery, f.gb);
    /* Second load at once: the RAM is the state's, the copy stays. */
    GBT_CHECK(t, gbf_battery_backup(f.battery, f.gb, 3000) == 0);
    GBT_CHECK(t, first_byte(bak, &byte) && byte == 0x42);
    GBT_CHECK(t, gb_load_state(f.gb, state, size) == GB_OK);
    gbf_battery_state_loaded(f.battery, f.gb);
    /* The game writes again: the next load copies it. */
    remove(bak);
    gb_set_joypad(f.gb, 0);
    (void)run(&f, 1u);
    gb_set_joypad(f.gb, GB_BUTTON_A);
    (void)run(&f, 1u);
    GBT_CHECK(t, gbf_battery_backup(f.battery, f.gb, 4000) == 1);
    GBT_CHECK(t, first_byte(bak, &byte) && byte == 0x42);
    free(state);
    fixture_free(&f);
}

/* The copy carries the time it is given in the RTC footer, as the .sav
 * does, and a copy that cannot be written reports it (review of PR #166,
 * S1). */
static void test_backup_time_and_failure(gbt_ctx *t)
{
    static const char sav[] = DIR "/rtcbak.sav";
    static const char bak[] = DIR "/rtcbak.sav.bak";
    uint8_t footer[GBF_BATTERY_RTC] = {0};
    uint64_t when = 0x0123456789ull, stored = 0;
    unsigned i;
    FILE *fp;
    fixture f = {0};

    remove(sav);
    remove(bak);
    if (!GBT_CHECK(t, fixture_new(&f, 0x10, 0x02))) { /* MBC3 with RTC */
        fixture_free(&f);
        return;
    }
    GBT_CHECK(t, gbf_battery_open(f.battery, f.gb, DIR "/rtcbak.gb", NULL, 1000)
                     == GB_PERSIST_OK);
    GBT_CHECK(t, gbf_battery_backup(f.battery, f.gb, when) == 1);
    fp = fopen(bak, "rb");
    if (GBT_CHECK(t, fp != NULL)) {
        GBT_CHECK(t, fseek(fp, (long)RAM_8K, SEEK_SET) == 0);
        GBT_CHECK(t, fread(footer, 1, sizeof footer, fp) == sizeof footer);
        fclose(fp);
    }
    for (i = 0; i < 8u; i++)
        stored |= (uint64_t)footer[GBF_BATTERY_RTC - 8u + i] << (8u * i);
    GBT_CHECK(t, stored == when);
    /* A saves folder that does not exist: the .sav is not there yet, so
     * it opens, but its copy cannot be written. */
    GBT_CHECK(t, gbf_battery_open(f.battery, f.gb, DIR "/rtcbak.gb",
                                  DIR "/no-such-folder", 1000)
                     == GB_PERSIST_OK);
    GBT_CHECK(t, gbf_battery_backup(f.battery, f.gb, when) == -1);
    fixture_free(&f);
}

/* The console that opens a ROM file another console is running keeps
 * its game in the .sa2 beside it and never reads or writes the .sav
 * (docs/research/phase-14.md, the addendum of D12, A8). */
static void test_a_second_console_keeps_its_own_sav(gbt_ctx *t)
{
    static const char sav[] = DIR "/shared.sav", sa2[] = DIR "/shared.sa2";
    static uint8_t first[RAM_8K], back[RAM_8K];
    fixture f = {0};

    memset(first, 0x5A, sizeof first);
    remove(sa2);
    if (!GBT_CHECK(t, put_file(sav, first, sizeof first))
        || !GBT_CHECK(t, fixture_new(&f, 0x03, 0x02))) {
        fixture_free(&f);
        return;
    }
    GBT_CHECK(t, gbf_battery_open_player(f.battery, f.gb, DIR "/shared.gb",
                                         NULL, 2, 1000)
                     == GB_PERSIST_OK);
    /* The first console's .sav is not this one's game. */
    GBT_CHECK(t, gb_save_battery(f.gb, back, sizeof back, 0) == GB_OK);
    GBT_CHECK(t, back[1] != 0x5A);
    gb_set_joypad(f.gb, GB_BUTTON_A);
    GBT_CHECK(t, run(&f, PERIOD) == 1);
    GBT_CHECK(t, file_size(sa2) == (long)RAM_8K);
    GBT_CHECK(t, gbf_battery_flush(f.battery, f.gb, 2000) == 1);
    {
        FILE *fp = fopen(sav, "rb");

        if (GBT_CHECK(t, fp != NULL)) {
            GBT_CHECK(t, fread(back, 1, sizeof back, fp) == sizeof back);
            fclose(fp);
        }
    }
    GBT_CHECK(t, memcmp(back, first, sizeof first) == 0);
    /* Opened again as the second console, its own game comes back. */
    GBT_CHECK(t, gbf_battery_open_player(f.battery, f.gb, DIR "/shared.gb",
                                         NULL, 2, 3000)
                     == GB_PERSIST_OK);
    GBT_CHECK(t, gb_save_battery(f.gb, back, sizeof back, 0) == GB_OK);
    GBT_CHECK(t, back[0] == 0x42);
    fixture_free(&f);
}

/* Each player of one ROM file has a file of its own, by its number, and
 * the first the .sav (docs/research/phase-17.md, B6). */
static void test_each_player_keeps_its_own_file(gbt_ctx *t)
{
    static const char *const name[] = {DIR "/four.sav", DIR "/four.sa2",
                                       DIR "/four.sa3", DIR "/four.sa4"};
    static uint8_t back[RAM_8K];
    fixture f = {0};
    unsigned player;

    if (!GBT_CHECK(t, fixture_new(&f, 0x03, 0x02))) {
        fixture_free(&f);
        return;
    }
    for (player = 1; player <= 4u; player++) {
        uint8_t data[RAM_8K];

        memset(data, (int)(0x10u * player), sizeof data);
        GBT_CHECK(t, put_file(name[player - 1u], data, sizeof data));
    }
    for (player = 1; player <= 4u; player++) {
        GBT_CHECK(t, gbf_battery_open_player(f.battery, f.gb, DIR "/four.gb",
                                             NULL, player, 1000)
                         == GB_PERSIST_OK);
        GBT_CHECK(t, gb_save_battery(f.gb, back, sizeof back, 0) == GB_OK);
        GBT_CHECK(t, back[1] == 0x10u * player);
    }
    /* No file is anyone else's: a fifth player keeps nothing. */
    GBT_CHECK(t, gbf_battery_open_player(f.battery, f.gb, DIR "/four.gb", NULL,
                                         5, 1000)
                     == GB_PERSIST_INVALID_ARGUMENT);
    GBT_CHECK(t, gbf_battery_flush(f.battery, f.gb, 2000) == 0);
    fixture_free(&f);
}

/* Which console takes the .sa2: the one whose game would be the file
 * the other already holds, and never both (A8; review of PR #247, B1,
 * S2). */
static void test_only_one_console_takes_the_second_files(gbt_ctx *t)
{
    /* Alone, or beside another game: the usual files. */
    GBT_CHECK(t, !gbf_battery_is_second("a/game.gb", NULL, NULL, 0));
    GBT_CHECK(t, !gbf_battery_is_second("a/game.gb", "", NULL, 0));
    GBT_CHECK(t, !gbf_battery_is_second("a/game.gb", "a/other.gb", NULL, 0));
    /* The file the other runs on its .sav. */
    GBT_CHECK(t, gbf_battery_is_second("a/game.gb", "a/game.gb", NULL, 0));
    /* The other already took the .sa2 (this one opens the ROM again, or
     * the cable is plugged back): the .sav is free, and two consoles on
     * the .sa2 would overwrite each other. */
    GBT_CHECK(t, !gbf_battery_is_second("a/game.gb", "a/game.gb", NULL, 1));
    /* The files compared are the .sav files: two folders with a ROM of
     * the same name share one in the saves folder, and none beside the
     * ROMs. */
    GBT_CHECK(t, !gbf_battery_is_second("a/game.gb", "b/game.gb", NULL, 0));
    GBT_CHECK(t, gbf_battery_is_second("a/game.gb", "b/game.gb", "s", 0));
    GBT_CHECK(t, gbf_battery_is_second("a/game.gb", "b/game.gbc", "s", 0));
    GBT_CHECK(t, !gbf_battery_is_second("a/game.gb", "b/game.gb", "s", 1));
}

/* The .sa2 a console took on the cable lasts after it, and port 2 of the
 * adapter has the same one: that console may not go into port 1 with it
 * (docs/research/phase-17.md, B6; review of PR #366, B1). */
static void test_a_port_has_its_own_save(gbt_ctx *t)
{
    unsigned port;

    GBT_CHECK(t, gbf_battery_player(0, 0, 0) == 1u);
    GBT_CHECK(t, gbf_battery_player(0, 0, 1) == 2u);
    GBT_CHECK(t, gbf_battery_player(0, 1, 0) == 1u);
    GBT_CHECK(t, gbf_battery_player(0, 1, 1) == 2u);
    for (port = 0; port < 4u; port++)
        GBT_CHECK(t, gbf_battery_player(1, port, 0) == port + 1u);
    GBT_CHECK(t, gbf_battery_player(1, 0, 1) == 0u);
}

int main(void)
{
    static const gbt_case cases[] = {
        {"written when the RAM changes", test_written_when_the_ram_changes},
        {"an existing .sav is loaded", test_an_existing_sav_is_loaded},
        {"the saves folder", test_the_saves_folder},
        {"an unreadable .sav is never overwritten",
         test_an_unreadable_sav_is_never_overwritten},
        {"a packed MBC2 .sav is converted",
         test_a_packed_mbc2_sav_is_converted},
        {"the RTC footer is not compared", test_the_rtc_footer_is_not_compared},
        {"the last RAM byte counts", test_the_last_ram_byte_counts},
        {"backup before a state", test_backup_before_a_state},
        {"backup kept across two loads", test_backup_kept_across_two_loads},
        {"backup time and failure", test_backup_time_and_failure},
        {"a second console keeps its own .sav",
         test_a_second_console_keeps_its_own_sav},
        {"each player keeps its own file", test_each_player_keeps_its_own_file},
        {"only one console takes the second files",
         test_only_one_console_takes_the_second_files},
        {"a port has its own save", test_a_port_has_its_own_save},
    };
    return gbt_run(cases, GBT_COUNT(cases));
}
