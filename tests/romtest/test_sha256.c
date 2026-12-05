/*
 * Unit tests for gb-romtest's SHA-256 (tools/gb-romtest/sha256.c), with the
 * test vectors of NIST's "SHA-256 examples" (FIPS 180-4 example
 * computations) and the boundaries of the padding block.
 */
#include "gbt.h"
#include "sha256.h"

#include <string.h>

static int hash_is(const char *text, const char *expected)
{
    char hex[65];
    sha256_hex((const uint8_t *)text, strlen(text), hex);
    return strcmp(hex, expected) == 0;
}

static void test_nist_vectors(gbt_ctx *t)
{
    /* 56 bytes: the length no longer fits the first block. */
    static const char long_text[] =
        "abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq";
    static const char empty_hash[] =
        "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855";
    static const char abc_hash[] =
        "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad";
    static const char long_hash[] =
        "248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1";

    GBT_CHECK(t, hash_is("", empty_hash));
    GBT_CHECK(t, hash_is("abc", abc_hash));
    GBT_CHECK(t, hash_is(long_text, long_hash));
}

/* One million 'a', fed in uneven pieces across block boundaries. */
static void test_million_a(gbt_ctx *t)
{
    static uint8_t chunk[997];
    uint8_t digest[SHA256_DIGEST_SIZE];
    static const uint8_t expected[SHA256_DIGEST_SIZE] = {
        0xcd, 0xc7, 0x6e, 0x5c, 0x99, 0x14, 0xfb, 0x92, 0x81, 0xa1, 0xc7,
        0xe2, 0x84, 0xd7, 0x3e, 0x67, 0xf1, 0x80, 0x9a, 0x48, 0xa4, 0x97,
        0x20, 0x0e, 0x04, 0x6d, 0x39, 0xcc, 0xc7, 0x11, 0x2c, 0xd0};
    sha256_ctx ctx;
    size_t left = 1000000u;

    memset(chunk, 'a', sizeof chunk);
    sha256_init(&ctx);
    while (left > 0) {
        size_t n = left < sizeof chunk ? left : sizeof chunk;
        sha256_update(&ctx, chunk, n);
        left -= n;
    }
    sha256_final(&ctx, digest);
    GBT_CHECK(t, memcmp(digest, expected, sizeof digest) == 0);
}

int main(void)
{
    static const gbt_case cases[] = {
        {"nist_vectors", test_nist_vectors},
        {"million_a", test_million_a},
    };
    return gbt_run(cases, GBT_COUNT(cases));
}
