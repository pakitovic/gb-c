/*
 * hub_file.h - a save-state slot of a session on the Four Player Adapter
 * (docs/research/phase-17.md, "Addendum: the SDL3 player with the
 * adapter", B7): the whole session's, as one file in memory, version 2 of
 * the session's file (gb_persist_session_open(), gb/gb_persist.h), the one
 * the headless mode writes. Every console runs the same ROM (B2).
 *
 * C17 under the core's rules, as the loop: the host has the memory and
 * reads and writes the files.
 */
#ifndef GBF_HUB_FILE_H
#define GBF_HUB_FILE_H

#include "hub.h"

#include "gb/gb_persist.h"

#ifdef __cplusplus
extern "C" {
#endif

/* The bytes of the session's file as it is now. */
size_t gbf_hub_file_size(const gbf_hub *h);

/* Writes it, those bytes, to file. Returns 0, or -1. */
int gbf_hub_file_save(const gbf_hub *h,
                      const uint8_t rom_sha256[GB_PERSIST_SHA256_SIZE],
                      uint8_t *file, size_t size);

typedef enum gbf_hub_file_status {
    GBF_HUB_FILE_OK,
    GBF_HUB_FILE_DAMAGED, /* or another version's */
    GBF_HUB_FILE_WRONG_ROM,
    GBF_HUB_FILE_WRONG_PORTS /* saved with consoles on other ports */
} gbf_hub_file_status;

/* What the envelopes of a file say, with nothing loaded. */
gbf_hub_file_status
gbf_hub_file_check(const gbf_hub *h,
                   const uint8_t rom_sha256[GB_PERSIST_SHA256_SIZE],
                   const uint8_t *file, size_t size);

/* Loads it into the running session. A refusal leaves the session as it
 * was, also one that comes when some consoles have loaded: back, of
 * gbf_hub_file_size() bytes, is where the running one is kept meanwhile. */
gbf_hub_file_status
gbf_hub_file_load(gbf_hub *h, const uint8_t rom_sha256[GB_PERSIST_SHA256_SIZE],
                  const uint8_t *file, size_t size, uint8_t *back,
                  size_t back_size);

#ifdef __cplusplus
}
#endif

#endif /* GBF_HUB_FILE_H */
