/*
 * battery.h - when the player loads and writes the .sav (docs/research/
 * phase-9.md, P7, D22, D23).
 *
 * The core keeps the cartridge RAM and the MBC3's clock and hands them over
 * as a .sav buffer (include/gb/gb.h, gb_save_battery()); this module is the
 * frontend's policy, with the files of the persistence library
 * (include/gb/gb_persist.h):
 *
 *   - open: right after the ROM is loaded and the core reset, the .sav
 *     beside the ROM (or in the saves folder) is read and passed to
 *     gb_load_battery() with the Unix time of that moment. mGBA's packed
 *     MBC2 layout is recognised by its size and unpacked first. A file that
 *     cannot be read whole is neither loaded nor ever overwritten, so a
 *     save the player does not understand is not lost;
 *   - every GBF_BATTERY_PERIOD frames the cartridge RAM is compared with
 *     the copy last written, and the .sav written atomically when they
 *     differ (D22). Only the RAM is compared, not the RTC footer, which
 *     changes every second while the clock runs. SameBoy instead keeps a
 *     dirty flag, set by RAM writes and by the RTC latch (Core/memory.c:
 *     867-868) but not by writes to the RTC registers, and saves once the
 *     flag has stayed clear for a check of 15 frames, after a burst of
 *     writes (SDL/main.c:773-783). gb-c's core has no such flag
 *     (persistence note, decision 2), so this departs from SameBoy on
 *     purpose: it writes every GBF_BATTERY_PERIOD frames while the RAM
 *     keeps changing, and a latch or an RTC write alone waits for the
 *     next flush. Nothing is lost: every flush writes the whole .sav;
 *   - flush: on exit, before another ROM and before a reset, the .sav is
 *     written with the Unix time of that moment, as SameBoy writes it on
 *     those events;
 *   - saves are always written in the core's layout.
 *
 * The host's clock is read only through the now() hook, and only when a
 * .sav is written, so the running core never sees host time (D23). A
 * rewind restores the cartridge RAM with the rest of the core; the next
 * comparison then writes the restored RAM, as SameBoy's battery follows
 * its rewind.
 *
 * The .sav layout (include/gb/gb.h): the RAM, then for MBC3 with RTC a
 * 48-byte footer. Cartridge RAM sizes are powers of two (Pan Docs, "The
 * Cartridge Header", $0149; MBC2's 512 cells), so a size that is not one
 * carries the footer.
 */
#ifndef GBF_BATTERY_H
#define GBF_BATTERY_H

#include "gb/gb.h"
#include "gb/gb_persist.h"

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define GBF_BATTERY_PERIOD 60u /* frames between comparisons (D22) */
#define GBF_BATTERY_RTC    48u /* bytes of the RTC footer */
#define GBF_BATTERY_MAX    (0x20000u + GBF_BATTERY_RTC) /* 128 KiB + RTC */
#define GBF_BATTERY_PATH   1024u /* bytes of a .sav path, with its NUL */

/* Unix time, seconds since 1970-01-01 UTC. */
typedef uint64_t (*gbf_battery_now)(void *user);

/* Private: of known size so that the host allocates it. */
typedef struct gbf_battery {
    char path[GBF_BATTERY_PATH];      /* "" when nothing is kept or written */
    size_t size;                      /* gb_battery_size() */
    size_t ram;                       /* the bytes compared: the RAM */
    unsigned period;                  /* frames between comparisons */
    unsigned frames;                  /* since the last comparison */
    uint8_t written[GBF_BATTERY_MAX]; /* as last written or loaded */
    uint8_t current[GBF_BATTERY_MAX];
    int from_state;                     /* state_ram holds the RAM ... */
    uint8_t state_ram[GBF_BATTERY_MAX]; /* ... the last state loaded brought */
} gbf_battery;

/* Closes any .sav and opens the one of the ROM at rom_path (inside
 * saves_dir when not NULL), for the cartridge gb holds, loading it into
 * the core with unix_time. Returns GB_PERSIST_OK when the cartridge keeps
 * nothing, when there is no .sav yet or when it was loaded; any other
 * status when it could not be read, and then it is never written. */
gb_persist_status gbf_battery_open(gbf_battery *b, gb_core_t *gb,
                                   const char *rom_path, const char *saves_dir,
                                   uint64_t unix_time);
/* The same for player, 1 to 4, of several consoles that run one ROM file:
 * the first has the .sav, and each of the others the .sa2, .sa3 or .sa4
 * beside it, and none reads or writes another's
 * (gb_persist_player_sav_path(); docs/research/phase-14.md, the addendum of
 * D12, A8; phase-17.md, B6). */
gb_persist_status gbf_battery_open_player(gbf_battery *b, gb_core_t *gb,
                                          const char *rom_path,
                                          const char *saves_dir,
                                          unsigned player, uint64_t unix_time);

/* Whether the console that opens rom_path takes the second files (the
 * .sa2 and its slots) beside a console that runs peer_rom_path (NULL or
 * "" for none): when the two games would be one .sav file, by the text
 * of the paths gb_persist_sav_path() builds with saves_dir, and the
 * other console is not on the second files itself (peer_second), so the
 * two never hold the same file (A8). */
int gbf_battery_is_second(const char *rom_path, const char *peer_rom_path,
                          const char *saves_dir, int peer_second);

/* The player whose save a console has (gbf_battery_open_player()), with
 * second set when it opened the file the other linked console ran, which
 * lasts after the cable is unplugged: 2 then, else 1. On the adapter it is
 * its port's, 0 the first (docs/research/phase-17.md, B6); 0 for a console
 * with the second's save on port 0, whose save is another's: it may not go
 * there. */
unsigned gbf_battery_player(int adapter, unsigned port, int second);

/* After every frame: compares every period frames (GBF_BATTERY_PERIOD
 * from gbf_battery_open(); tests shorten it to save emulated time) and writes
 * when the RAM changed. Returns 1 written, 0 nothing to do, -1 the write
 * failed (it is tried again at the next comparison). */
int gbf_battery_frame(gbf_battery *b, const gb_core_t *gb, gbf_battery_now now,
                      void *user);

/* Writes the .sav now with unix_time, changed or not. Returns 1 written, 0
 * nothing kept, -1 the write failed. */
int gbf_battery_flush(gbf_battery *b, const gb_core_t *gb, uint64_t unix_time);

/* Writes the .sav as the core holds it now, with unix_time, to the .sav's
 * path with ".bak" added, before a save state replaces the cartridge RAM
 * (the maintainer's choice, 2026-12-11): the .sav then follows the state
 * (sdl/slots.c), and the copy keeps the game's latest save, even one not
 * written yet. Nothing is copied while the RAM is still the one the last
 * state loaded brought (gbf_battery_state_loaded()), so a second load in
 * a row keeps the copy of the game's own save rather than overwriting it
 * with the first state's RAM (review of PR #166, B1). The .sav and the
 * policy are left alone. Returns 1 written, 0 nothing to copy, -1 the
 * write failed. */
int gbf_battery_backup(gbf_battery *b, const gb_core_t *gb, uint64_t unix_time);

/* A save state was loaded into gb: remembers the RAM it brought, for
 * gbf_battery_backup(). */
void gbf_battery_state_loaded(gbf_battery *b, const gb_core_t *gb);

/* Forgets the .sav: nothing more is written until the next open. */
void gbf_battery_close(gbf_battery *b);

#ifdef __cplusplus
}
#endif

#endif /* GBF_BATTERY_H */
