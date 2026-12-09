/*
 * gb_persist.h - the persistence library: the bytes and files of saves,
 * outside the core and the frontends (docs/research/persistence-layer.md;
 * docs/research/phase-9.md, D3, D15, D22).
 *
 * Two levels, each with its own line budget (AGENTS.md):
 *
 *   - Codecs (src/persist/codec.c): buffer to buffer, with no I/O, no clock
 *     and no malloc; the caller supplies the memory. They convert foreign
 *     save layouts to and from the core's .sav (include/gb/gb.h,
 *     gb_save_battery()), which is the only layout the core reads.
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
    GB_PERSIST_IO_ERROR          /* any other failure of the file system */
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
