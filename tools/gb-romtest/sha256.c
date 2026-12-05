/*
 * sha256.c - SHA-256 as specified by FIPS 180-4, sections 4.1.2, 4.2.2,
 * 5.1.1, 5.3.3 and 6.2.
 */
#include "sha256.h"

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

/* All arithmetic is on uint32_t, masked where int could be wider than 32
 * bits, so no value is promoted to a signed type (AGENTS.md, rule 3). */
static uint32_t rotr(uint32_t x, unsigned n)
{
    /* 0u + x is unsigned int or wider, never a signed int, so the left
     * shift cannot overflow whatever width int has. It stays in 32 bits:
     * a uint64_t shift is a library call on 32-bit ARM, and under QEMU
     * with ASan and UBSan's shift check each one cost about a millisecond. */
    return (uint32_t)(((0u + x) >> n) | ((0u + x) << (32u - n)));
}

static void compress(uint32_t state[8], const uint8_t block[64])
{
    uint32_t w[64];
    uint32_t a, b, c, d, e, f, g, h;
    unsigned i;

    for (i = 0; i < 16u; i++) {
        w[i] = ((uint32_t)block[4u * i] << 24)
               | ((uint32_t)block[4u * i + 1u] << 16)
               | ((uint32_t)block[4u * i + 2u] << 8)
               | (uint32_t)block[4u * i + 3u];
    }
    for (i = 16; i < 64u; i++) {
        uint32_t s0 =
            rotr(w[i - 15u], 7) ^ rotr(w[i - 15u], 18) ^ (w[i - 15u] >> 3);
        uint32_t s1 =
            rotr(w[i - 2u], 17) ^ rotr(w[i - 2u], 19) ^ (w[i - 2u] >> 10);
        w[i] = (w[i - 16u] + s0 + w[i - 7u] + s1) & 0xFFFFFFFFu;
    }

    a = state[0];
    b = state[1];
    c = state[2];
    d = state[3];
    e = state[4];
    f = state[5];
    g = state[6];
    h = state[7];
    for (i = 0; i < 64u; i++) {
        uint32_t s1 = rotr(e, 6) ^ rotr(e, 11) ^ rotr(e, 25);
        uint32_t ch = (e & f) ^ (~e & g);
        uint32_t t1 = (h + s1 + ch + k[i] + w[i]) & 0xFFFFFFFFu;
        uint32_t s0 = rotr(a, 2) ^ rotr(a, 13) ^ rotr(a, 22);
        uint32_t maj = (a & b) ^ (a & c) ^ (b & c);
        uint32_t t2 = (s0 + maj) & 0xFFFFFFFFu;
        h = g;
        g = f;
        f = e;
        e = (d + t1) & 0xFFFFFFFFu;
        d = c;
        c = b;
        b = a;
        a = (t1 + t2) & 0xFFFFFFFFu;
    }
    state[0] = (state[0] + a) & 0xFFFFFFFFu;
    state[1] = (state[1] + b) & 0xFFFFFFFFu;
    state[2] = (state[2] + c) & 0xFFFFFFFFu;
    state[3] = (state[3] + d) & 0xFFFFFFFFu;
    state[4] = (state[4] + e) & 0xFFFFFFFFu;
    state[5] = (state[5] + f) & 0xFFFFFFFFu;
    state[6] = (state[6] + g) & 0xFFFFFFFFu;
    state[7] = (state[7] + h) & 0xFFFFFFFFu;
}

void sha256_init(sha256_ctx *ctx)
{
    static const uint32_t h0[8] = {0x6a09e667u, 0xbb67ae85u, 0x3c6ef372u,
                                   0xa54ff53au, 0x510e527fu, 0x9b05688cu,
                                   0x1f83d9abu, 0x5be0cd19u};
    memcpy(ctx->state, h0, sizeof h0);
    ctx->length = 0;
    ctx->used = 0;
}

void sha256_update(sha256_ctx *ctx, const uint8_t *data, size_t len)
{
    ctx->length += len;
    while (len > 0) {
        size_t n = 64u - ctx->used;
        if (n > len)
            n = len;
        memcpy(ctx->block + ctx->used, data, n);
        ctx->used += n;
        data += n;
        len -= n;
        if (ctx->used == 64u) {
            compress(ctx->state, ctx->block);
            ctx->used = 0;
        }
    }
}

void sha256_final(sha256_ctx *ctx, uint8_t digest[SHA256_DIGEST_SIZE])
{
    uint64_t bits = ctx->length * 8u;
    unsigned i;

    /* Padding: a 1 bit, zeros, then the message length in bits as a
     * big-endian 64-bit number ending a block (FIPS 180-4, 5.1.1). */
    ctx->block[ctx->used++] = 0x80u;
    if (ctx->used > 56u) {
        memset(ctx->block + ctx->used, 0, 64u - ctx->used);
        compress(ctx->state, ctx->block);
        ctx->used = 0;
    }
    memset(ctx->block + ctx->used, 0, 56u - ctx->used);
    for (i = 0; i < 8u; i++)
        ctx->block[56u + i] = (uint8_t)(bits >> (56u - 8u * i));
    compress(ctx->state, ctx->block);

    for (i = 0; i < 8u; i++) {
        digest[4u * i] = (uint8_t)(ctx->state[i] >> 24);
        digest[4u * i + 1u] = (uint8_t)(ctx->state[i] >> 16);
        digest[4u * i + 2u] = (uint8_t)(ctx->state[i] >> 8);
        digest[4u * i + 3u] = (uint8_t)ctx->state[i];
    }
}

void sha256_hex(const uint8_t *data, size_t len, char hex[65])
{
    static const char digits[] = "0123456789abcdef";
    uint8_t digest[SHA256_DIGEST_SIZE];
    sha256_ctx ctx;
    unsigned i;

    sha256_init(&ctx);
    sha256_update(&ctx, data, len);
    sha256_final(&ctx, digest);
    for (i = 0; i < SHA256_DIGEST_SIZE; i++) {
        hex[2u * i] = digits[digest[i] >> 4];
        hex[2u * i + 1u] = digits[digest[i] & 0x0Fu];
    }
    hex[64] = '\0';
}
