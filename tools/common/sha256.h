/*
 * sha256.h - SHA-256 (FIPS 180-4) for the test benches.
 *
 * Local assets (commercial ROMs, demos) are verified by SHA-256 when a test
 * runs, not only when CMake configures, because they may be added or
 * replaced after configuring (AGENTS.md, rule 10). Downloaded assets are
 * hashed by CMake (cmake/GbFetch.cmake); gb-romtest checks them again when
 * a test gives their hash.
 *
 * Byte-oriented and endianness-independent (AGENTS.md, rule 4): words are
 * assembled from bytes with shifts, never read through a uint32_t pointer.
 */
#ifndef GB_BENCH_SHA256_H
#define GB_BENCH_SHA256_H

#include <stddef.h>
#include <stdint.h>

#define SHA256_DIGEST_SIZE 32u

typedef struct sha256_ctx {
    uint32_t state[8];
    uint64_t length; /* bytes hashed so far */
    uint8_t block[64];
    size_t used; /* bytes waiting in block */
} sha256_ctx;

void sha256_init(sha256_ctx *ctx);
void sha256_update(sha256_ctx *ctx, const uint8_t *data, size_t len);
void sha256_final(sha256_ctx *ctx, uint8_t digest[SHA256_DIGEST_SIZE]);

/* Hashes data and writes the digest as 64 lowercase hex digits plus a
 * terminating NUL into hex. */
void sha256_hex(const uint8_t *data, size_t len, char hex[65]);

#endif /* GB_BENCH_SHA256_H */
