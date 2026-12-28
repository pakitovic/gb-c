/*
 * gb_persist.h - the persistence library: the bytes and files of saves,
 * outside the core and the frontends (docs/research/persistence-layer.md;
 * docs/research/phase-9.md, D3, D15, D22).
 *
 * Two levels, each with its own line budget (AGENTS.md):
 *
 *   - Codecs (src/persist/codec.c, src/persist/sha256.c): buffer to
 *     buffer, with no I/O, no clock and no malloc; the caller supplies the
 *     memory. They convert foreign save layouts to and from the core's .sav
 *     (include/gb/gb.h, gb_save_battery()), which is the only layout the
 *     core reads, and wrap a save state in its envelope (phase 11).
 *   - Files (src/persist/file.c): save names, reading a whole file and
 *     writing one atomically. Only for frontends with a file system.
 *
 * Neither level takes a gb_core_t or reads a clock: it handles bytes, and
 * when to save is the frontend's policy (D22). Paths are UTF-8.
 */
#ifndef GB_PERSIST_H
#define GB_PERSIST_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum gb_persist_status {
    GB_PERSIST_OK = 0,
    GB_PERSIST_INVALID_ARGUMENT, /* NULL pointer or wrong size */
    GB_PERSIST_NOT_FOUND,        /* the file does not exist */
    GB_PERSIST_TOO_LARGE,        /* the file or name does not fit */
    GB_PERSIST_IO_ERROR,         /* any other failure of the file system */
    GB_PERSIST_BAD_STATE,        /* not a state file, or another envelope
                                    version, or truncated */
    GB_PERSIST_WRONG_ROM         /* a state file taken with another ROM */
} gb_persist_status;

/* --- Codecs ----------------------------------------------------------------
 * mGBA's MBC2 RAM: the chip's 512 four-bit cells (Pan Docs, "MBC2") packed
 * two to a byte in 256 bytes, the even cell in the low nibble and the odd
 * one in the high nibble (mGBA src/gb/mbc/mbc.c, _GBMBC2() and
 * _GBMBC2Read(), sramSize 0x100 in src/gb/mbc.c). The core's .sav, as
 * BGB's, VBA-M's, Gambatte's and SameBoy's, keeps one cell per byte in 512
 * bytes (docs/research/phase-7.md, D1). */

#define GB_PERSIST_MBC2_CELLS       512u
#define GB_PERSIST_MBC2_PACKED_SIZE 256u

/* Nonzero when a .sav of sav_size bytes, for a cartridge whose
 * gb_battery_size() is battery_size, is in mGBA's packed layout: only an
 * MBC2's battery is 512 bytes, and a packed one is half that (D22). */
int gb_persist_mbc2_is_packed(size_t sav_size, size_t battery_size);

/* Unpacks the 256 bytes of packed into 512 cells, each as the CPU reads it
 * (upper nibble set, Pan Docs, "MBC2"; SameBoy and mGBA read cells with
 * | 0xF0). packed_size must be 256 and cells_size at least 512. */
gb_persist_status gb_persist_mbc2_unpack(const uint8_t *packed,
                                         size_t packed_size, uint8_t *cells,
                                         size_t cells_size);

/* Packs 512 cells into 256 bytes, keeping each cell's low nibble.
 * cells_size must be 512 and packed_size at least 256. */
gb_persist_status gb_persist_mbc2_pack(const uint8_t *cells, size_t cells_size,
                                       uint8_t *packed, size_t packed_size);

/* --- SHA-256 ---------------------------------------------------------------
 * FIPS 180-4, one shot. The codecs' own, since src/persist may not depend
 * on tools/ (docs/research/phase-11.md, D18). */

#define GB_PERSIST_SHA256_SIZE 32u

/* Writes the SHA-256 of the size bytes at data into digest. data may be
 * NULL when size is 0. */
void gb_persist_sha256(const uint8_t *data, size_t size,
                       uint8_t digest[GB_PERSIST_SHA256_SIZE]);

/* --- Save-state envelope -----------------------------------------------------
 * A state file is a 44-byte header followed by the core's state, exactly
 * as gb_save_state() wrote it (docs/research/phase-11.md, M8, D18). All
 * integers little-endian:
 *
 *   0   4  magic "GBSF"
 *   4   4  envelope version, 1
 *   8  32  SHA-256 of the whole ROM the state was taken with
 *   40  4  length of the core's state that follows
 *
 * The core's state carries its own magic, version and model, which
 * gb_load_state() checks (D17); the envelope adds the ROM, which the core
 * cannot tell apart from another with the same header (D15).
 *
 * A Super Game Boy's state has a second block right after the core's,
 * up to the end of the file: the state of the core's host, the Super
 * Game Boy library (gb_sgb_save_state(), gb/gb_sgb.h), which checks its
 * own version and length. The length at 40 stays the core's, and the
 * envelope's version does not change: only an SGB's file has the block,
 * and a reader that expects none refuses a file with one, as it always
 * refused bytes after the state (docs/research/phase-13.md, D15).
 *
 * A console with a Game Boy Printer on its port has the printer's state
 * (gb_printer_save_state(), gb/gb_printer.h) at the end of that same block,
 * after an SGB2's library or alone. A model's core and library tell how
 * long theirs are, so what is left is the printer's or nothing
 * (docs/research/phase-18.md, D8, "Step 4 as built"). */

#define GB_PERSIST_STATE_HEADER_SIZE 44u
#define GB_PERSIST_STATE_VERSION     1u

/* Writes the envelope's header for a state of state_size bytes taken with
 * the ROM whose SHA-256 is rom_sha256 into the first 44 bytes of out. The
 * caller saves the core's state right after it, at out + 44.
 * INVALID_ARGUMENT for NULL pointers, out_size below 44 or a state_size
 * that does not fit in 32 bits. */
gb_persist_status
gb_persist_state_header(const uint8_t rom_sha256[GB_PERSIST_SHA256_SIZE],
                        size_t state_size, uint8_t *out, size_t out_size);

/* Checks the state file of file_size bytes at file against the loaded ROM's
 * SHA-256 and, when it is good, points *state at the core's state inside
 * file and sets *state_size, for gb_load_state(). BAD_STATE when the file
 * is shorter than its header, has another magic or envelope version, or its
 * length is not the header's (truncated or with bytes after it);
 * WRONG_ROM when its ROM's SHA-256 differs; INVALID_ARGUMENT for NULL
 * pointers. The layout is checked before the ROM, so a file that is both
 * damaged and of another ROM is BAD_STATE. *state and *state_size are
 * written only on success.
 *
 * host and host_size are both NULL for a model with no host block, and
 * bytes after the core's state are then BAD_STATE. For an SGB model, or
 * with a printer on the port, they get the block after the core's state and its
 * length, which is 0 for a file with none: the load of what should be in it
 * refuses it (phase-13.md, D15). */
gb_persist_status
gb_persist_state_open(const uint8_t rom_sha256[GB_PERSIST_SHA256_SIZE],
                      const uint8_t *file, size_t file_size,
                      const uint8_t **state, size_t *state_size,
                      const uint8_t **host, size_t *host_size);

/* --- A session's state ------------------------------------------------------
 * The state of several consoles is one file: a header, the block of what
 * joins them and then each console's own state file, whole, with its
 * envelope above, its ROM and an SGB2's host block. All integers
 * little-endian:
 *
 *   0   4  magic "GBSL"
 *   4   4  session version: 1, two consoles joined by a cable
 *          (docs/research/phase-14.md, D9, "Step 4 as built"); 2, the four
 *          ports of a Four Player Adapter (docs/research/phase-17.md, D8)
 *   8   4  length of the block: gb_link_save_state()'s (gb/gb_link.h) or
 *          gb_dmg07_save_state()'s (gb/gb_dmg07.h)
 *   12  4  length of each console's state file, 2 or 4 times; 0 for an
 *          empty port of the adapter
 *
 * The block is its library's, which checks its own version and length;
 * each console's file is opened with gb_persist_state_open() against its
 * own ROM. A single console's file keeps its bytes: only a session's file
 * has this header, and neither reader takes the other's magic. */

#define GB_PERSIST_SESSION_HEADER_SIZE(consoles) (12u + 4u * (consoles))

/* Writes the header of a session of consoles, 2 or 4, for a block of
 * join_size bytes and state files of console_size[i] bytes into the first
 * GB_PERSIST_SESSION_HEADER_SIZE(consoles) bytes of out. The caller writes
 * them all right after it, in that order. INVALID_ARGUMENT for another
 * number of consoles, NULL pointers, an out_size below the header's or a
 * size that does not fit in 32 bits. */
gb_persist_status gb_persist_session_header(unsigned consoles, size_t join_size,
                                            const size_t *console_size,
                                            uint8_t *out, size_t out_size);

/* Checks the session file of file_size bytes at file and, when it is a
 * good one of consoles, 2 or 4, points *join at the block and console[i]
 * at each console's state file inside it, with their lengths. BAD_STATE
 * when the file is shorter than its header, has another magic or another
 * kind's version, or its length is not the header's plus those it names;
 * INVALID_ARGUMENT for another number of consoles or NULL pointers. The
 * outputs are written only on success. */
gb_persist_status gb_persist_session_open(unsigned consoles,
                                          const uint8_t *file, size_t file_size,
                                          const uint8_t **join,
                                          size_t *join_size,
                                          const uint8_t **console,
                                          size_t *console_size);

/* --- Files ---------------------------------------------------------------- */

/* Writes into out the save name of the ROM at rom_path: its file name with
 * the extension (from the last '.' after the last '/' or '\') replaced by
 * ".sav", or ".sav" appended when it has none; inside dir when dir is not
 * NULL, else beside the ROM (D22). INVALID_ARGUMENT when the name before
 * the extension is empty; TOO_LARGE when the result does not fit in
 * out_size bytes with its terminating null. out must not overlap rom_path
 * or dir. */
gb_persist_status gb_persist_sav_path(const char *rom_path, const char *dir,
                                      char *out, size_t out_size);

/* Writes into out the name of save-state slot (0 to 9) of the ROM at
 * rom_path: as gb_persist_sav_path(), with ".s0" to ".s9" in place of
 * ".sav", as SameBoy's SDL frontend names its slots (SDL/main.c,
 * handle_pending_command(); docs/research/phase-11.md, D6).
 * INVALID_ARGUMENT for a slot above 9, else as gb_persist_sav_path(). */
gb_persist_status gb_persist_state_path(const char *rom_path, const char *dir,
                                        unsigned slot, char *out,
                                        size_t out_size);

/* The save name of each player, 1 to 4, when several consoles run one ROM
 * file, so no two write the same: the first's is ".sav", and the others'
 * ".sa2" to ".sa4", as mGBA names the save of the player that claims a file
 * after another (src/platform/qt/CoreController.cpp, updatePlayerSave(),
 * ".sa%1"; docs/research/phase-14.md, the addendum of D12, A8;
 * phase-17.md, B6). INVALID_ARGUMENT for another player, else as
 * gb_persist_sav_path(). */
gb_persist_status gb_persist_player_sav_path(const char *rom_path,
                                             const char *dir, unsigned player,
                                             char *out, size_t out_size);

/* The slots, as gb_persist_state_path(), of the second of two linked
 * consoles on one ROM file, ".sa2.s0" to ".sa2.s9" (A8), and of a session
 * on the Four Player Adapter, one file for all its consoles, ".4p.s0" to
 * ".4p.s9" (phase-17.md, B7). */
gb_persist_status gb_persist_second_state_path(const char *rom_path,
                                               const char *dir, unsigned slot,
                                               char *out, size_t out_size);
gb_persist_status gb_persist_session_state_path(const char *rom_path,
                                                const char *dir, unsigned slot,
                                                char *out, size_t out_size);

/* Reads the whole file at path into buffer and its length into *size.
 * NOT_FOUND when there is no such file; TOO_LARGE when it is longer than
 * capacity, with buffer holding its first capacity bytes. */
gb_persist_status gb_persist_read_file(const char *path, uint8_t *buffer,
                                       size_t capacity, size_t *size);

/* Writes size bytes of data to path atomically: into path + ".tmp",
 * flushed to the disk, then renamed over path, so path holds the old
 * contents or the new ones, never a part of them. On failure path is left
 * as it was and the temporary file is removed. data may be NULL when size
 * is 0. The new file takes the default permissions, a symbolic link at
 * path is replaced by a plain file, and two processes must not write the
 * same path at once (src/persist/file.c). */
gb_persist_status gb_persist_write_file(const char *path, const uint8_t *data,
                                        size_t size);

#ifdef __cplusplus
}
#endif

#endif /* GB_PERSIST_H */
