/*
 * sha256.c - the codecs' SHA-256 (include/gb/gb_persist.h), FIPS 180-4,
 * sections 4.1.2, 4.2.2, 5.1.1, 5.3.3 and 6.2, in one shot.
 *
 * The save-state envelope carries the ROM's SHA-256 (docs/research/
 * phase-11.md, D18). src/persist may not depend on tools/, so the bench's
 * SHA-256 (tools/common/sha256.c) is not reused; the tests check one
 * against the other. Words are built from bytes with shifts, never read
 * through a uint32_t pointer (AGENTS.md, rule 4), and all arithmetic is on
 * uint32_t masked to 32 bits, so nothing is promoted to a signed int.
 */
#include "gb/gb_persist.h"

#include <string.h>

static const uint32_t k[64] = {
    0x428a2f98u, 0x71374491u, 0xb5c0fbcfu, 0xe9b5dba5u, 0x3956c25bu,
    0x59f111f1u, 0x923f82a4u, 0xab1c5ed5u, 0xd807aa98u, 0x12835b01u,
    0x243185beu, 0x550c7dc3u, 0x72be5d74u, 0x80deb1feu, 0x9bdc06a7u,
    0xc19bf174u, 0xe49b69c1u, 0xefbe4786u, 0x0fc19dc6u, 0x240ca1ccu,
    0x2de92c6fu, 0x4a7484aau, 0x5cb0a9dcu, 0x76f988dau, 0x983e5152u,
    0xa831c66du, 0xb00327c8u, 0xbf597fc7u, 0xc6e00bf3u, 0xd5a79147u,
    0x06ca6351u, 0x14292967u, 0x27b70a85u, 0x2e1b2138u, 0x4d2c6dfcu,
    0x53380d13u, 0x650a7354u, 0x766a0abbu, 0x81c2c92eu, 0x92722c85u,
    0xa2bfe8a1u, 0xa81a664bu, 0xc24b8b70u, 0xc76c51a3u, 0xd192e819u,
    0xd6990624u, 0xf40e3585u, 0x106aa070u, 0x19a4c116u, 0x1e376c08u,
    0x2748774cu, 0x34b0bcb5u, 0x391c0cb3u, 0x4ed8aa4au, 0x5b9cca4fu,
    0x682e6ff3u, 0x748f82eeu, 0x78a5636fu, 0x84c87814u, 0x8cc70208u,
    0x90befffau, 0xa4506cebu, 0xbef9a3f7u, 0xc67178f2u};

/* 0u + x is unsigned int or wider, so the left shift cannot overflow. */
static uint32_t rotr(uint32_t x, unsigned n)
{
    return (uint32_t)(((0u + x) >> n) | ((0u + x) << (32u - n)));
}

static void compress(uint32_t h[8], const uint8_t block[64])
{
    uint32_t w[64];
    uint32_t v[8];
    unsigned i;

    for (i = 0; i < 16u; i++)
        w[i] = ((uint32_t)block[4u * i] << 24)
               | ((uint32_t)block[4u * i + 1u] << 16)
               | ((uint32_t)block[4u * i + 2u] << 8)
               | (uint32_t)block[4u * i + 3u];
    for (i = 16; i < 64u; i++) {
        uint32_t s0 =
            rotr(w[i - 15u], 7) ^ rotr(w[i - 15u], 18) ^ (w[i - 15u] >> 3);
        uint32_t s1 =
            rotr(w[i - 2u], 17) ^ rotr(w[i - 2u], 19) ^ (w[i - 2u] >> 10);
        w[i] = (w[i - 16u] + s0 + w[i - 7u] + s1) & 0xFFFFFFFFu;
    }
    memcpy(v, h, sizeof v);
    for (i = 0; i < 64u; i++) {
        uint32_t s1 = rotr(v[4], 6) ^ rotr(v[4], 11) ^ rotr(v[4], 25);
        uint32_t ch = (v[4] & v[5]) ^ (~v[4] & v[6]);
        uint32_t t1 = (v[7] + s1 + ch + k[i] + w[i]) & 0xFFFFFFFFu;
        uint32_t s0 = rotr(v[0], 2) ^ rotr(v[0], 13) ^ rotr(v[0], 22);
        uint32_t maj = (v[0] & v[1]) ^ (v[0] & v[2]) ^ (v[1] & v[2]);
        uint32_t t2 = (s0 + maj) & 0xFFFFFFFFu;

        memmove(v + 1, v, 7u * sizeof v[0]);
        v[4] = (v[4] + t1) & 0xFFFFFFFFu;
        v[0] = (t1 + t2) & 0xFFFFFFFFu;
    }
    for (i = 0; i < 8u; i++)
        h[i] = (h[i] + v[i]) & 0xFFFFFFFFu;
}

void gb_persist_sha256(const uint8_t *data, size_t size,
                       uint8_t digest[GB_PERSIST_SHA256_SIZE])
{
    uint32_t h[8] = {0x6a09e667u, 0xbb67ae85u, 0x3c6ef372u, 0xa54ff53au,
                     0x510e527fu, 0x9b05688cu, 0x1f83d9abu, 0x5be0cd19u};
    uint8_t block[64];
    uint64_t bits = (uint64_t)size * 8u;
    size_t left = size;
    size_t tail;
    unsigned i;

    for (; left >= 64u; left -= 64u, data += 64)
        compress(h, data);
    /* The tail, the 0x80 marker and zeros (5.1.1); the length takes the
     * last 8 bytes of this block, or of one more when it does not fit. */
    memset(block, 0, sizeof block);
    tail = left;
    if (tail > 0)
        memcpy(block, data, tail);
    block[tail] = 0x80;
    if (tail >= 56u) {
        compress(h, block);
        memset(block, 0, sizeof block);
    }
    for (i = 0; i < 8u; i++)
        block[63u - i] = (uint8_t)(bits >> (8u * i));
    compress(h, block);
    for (i = 0; i < 32u; i++)
        digest[i] = (uint8_t)(h[i / 4u] >> (24u - 8u * (i % 4u)));
}
