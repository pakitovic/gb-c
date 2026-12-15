/*
 * battery.c - the .sav policy (battery.h; docs/research/phase-9.md, D22,
 * D23).
 */
#include "battery.h"

#include <stdio.h>
#include <string.h>

void gbf_battery_close(gbf_battery *b)
{
    b->path[0] = '\0';
    b->size = 0;
    b->ram = 0;
    b->period = GBF_BATTERY_PERIOD;
    b->frames = 0;
    b->from_state = 0;
}

/* The RAM before an RTC footer: RAM sizes are powers of two (battery.h). */
static size_t ram_bytes(size_t size)
{
    if ((size & (size - 1u)) == 0u || size < GBF_BATTERY_RTC)
        return size;
    return size - GBF_BATTERY_RTC;
}

static gb_persist_status open_as(gbf_battery *b, gb_core_t *gb,
                                 const char *rom_path, const char *saves_dir,
                                 uint64_t unix_time, int second)
{
    size_t size = gb_battery_size(gb), read = 0;
    gb_persist_status s;

    gbf_battery_close(b);
    if (size == 0u)
        return GB_PERSIST_OK;
    if (size > GBF_BATTERY_MAX)
        return GB_PERSIST_TOO_LARGE;
    s = second
            ? gb_persist_second_sav_path(rom_path, saves_dir, b->path,
                                         sizeof b->path)
            : gb_persist_sav_path(rom_path, saves_dir, b->path, sizeof b->path);
    if (s != GB_PERSIST_OK) {
        b->path[0] = '\0';
        return s;
    }
    s = gb_persist_read_file(b->path, b->current, sizeof b->current, &read);
    if (s == GB_PERSIST_OK) {
        if (gb_persist_mbc2_is_packed(read, size)) {
            /* mGBA's layout: unpacked, then written in the core's. */
            s = gb_persist_mbc2_unpack(b->current, read, b->written,
                                       sizeof b->written);
            memcpy(b->current, b->written, GB_PERSIST_MBC2_CELLS);
            read = GB_PERSIST_MBC2_CELLS;
        }
        if (s == GB_PERSIST_OK
            && gb_load_battery(gb, b->current, read, unix_time) != GB_OK)
            s = GB_PERSIST_INVALID_ARGUMENT;
    } else if (s == GB_PERSIST_NOT_FOUND) {
        s = GB_PERSIST_OK; /* a first run: written when there is something */
    }
    if (s != GB_PERSIST_OK) {
        gbf_battery_close(b); /* never overwrite what could not be read */
        return s;
    }
    b->size = size;
    b->ram = ram_bytes(size);
    (void)gb_save_battery(gb, b->written, size, unix_time);
    return GB_PERSIST_OK;
}

gb_persist_status gbf_battery_open(gbf_battery *b, gb_core_t *gb,
                                   const char *rom_path, const char *saves_dir,
                                   uint64_t unix_time)
{
    return open_as(b, gb, rom_path, saves_dir, unix_time, 0);
}

gb_persist_status gbf_battery_open_second(gbf_battery *b, gb_core_t *gb,
                                          const char *rom_path,
                                          const char *saves_dir,
                                          uint64_t unix_time)
{
    return open_as(b, gb, rom_path, saves_dir, unix_time, 1);
}

int gbf_battery_is_second(const char *rom_path, const char *peer_rom_path,
                          const char *saves_dir, int peer_second)
{
    char own[GBF_BATTERY_PATH], other[GBF_BATTERY_PATH];

    if (peer_second || peer_rom_path == NULL || peer_rom_path[0] == '\0')
        return 0;
    if (gb_persist_sav_path(rom_path, saves_dir, own, sizeof own)
            != GB_PERSIST_OK
        || gb_persist_sav_path(peer_rom_path, saves_dir, other, sizeof other)
               != GB_PERSIST_OK)
        return 0;
    return strcmp(own, other) == 0;
}

static int write_now(gbf_battery *b, const gb_core_t *gb, uint64_t unix_time)
{
    (void)gb_save_battery(gb, b->current, b->size, unix_time);
    if (gb_persist_write_file(b->path, b->current, b->size) != GB_PERSIST_OK)
        return -1;
    memcpy(b->written, b->current, b->size);
    return 1;
}

int gbf_battery_frame(gbf_battery *b, const gb_core_t *gb, gbf_battery_now now,
                      void *user)
{
    if (b->size == 0u || ++b->frames < b->period)
        return 0;
    b->frames = 0;
    /* The time only matters to the footer, which is not compared. */
    (void)gb_save_battery(gb, b->current, b->size, 0);
    if (memcmp(b->current, b->written, b->ram) == 0)
        return 0;
    return write_now(b, gb, now(user));
}

int gbf_battery_flush(gbf_battery *b, const gb_core_t *gb, uint64_t unix_time)
{
    if (b->size == 0u)
        return 0;
    b->frames = 0;
    return write_now(b, gb, unix_time);
}

int gbf_battery_backup(gbf_battery *b, const gb_core_t *gb, uint64_t unix_time)
{
    char path[GBF_BATTERY_PATH + 4];

    if (b->size == 0u)
        return 0;
    (void)gb_save_battery(gb, b->current, b->size, unix_time);
    if (b->from_state && memcmp(b->current, b->state_ram, b->ram) == 0)
        return 0;
    (void)snprintf(path, sizeof path, "%s.bak", b->path);
    return gb_persist_write_file(path, b->current, b->size) == GB_PERSIST_OK
               ? 1
               : -1;
}

void gbf_battery_state_loaded(gbf_battery *b, const gb_core_t *gb)
{
    if (b->size == 0u)
        return;
    (void)gb_save_battery(gb, b->current, b->size, 0);
    memcpy(b->state_ram, b->current, b->ram);
    b->from_state = 1;
}
