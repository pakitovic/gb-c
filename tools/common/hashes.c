/*
 * hashes.c - the frame and audio hashes of the test benches (hashes.h;
 * docs/research/phase-9.md, D20).
 */
#include "hashes.h"

#include <stdio.h>
#include <string.h>

/* Pixels serialised per sha256_update() call. */
#define PIXEL_CHUNK 256u

void rt_hashes_init(rt_hashes *h)
{
    sha256_init(&h->frames);
    sha256_init(&h->audio);
    h->frame_count = 0;
    h->change_count = 0;
}

void rt_hashes_frame(rt_hashes *h, const uint16_t *pixels, size_t count)
{
    uint8_t bytes[2u * PIXEL_CHUNK];

    while (count > 0) {
        size_t n = count < PIXEL_CHUNK ? count : PIXEL_CHUNK;
        size_t i;
        for (i = 0; i < n; i++) {
            bytes[2u * i] = (uint8_t)(pixels[i] & 0xFFu);
            bytes[2u * i + 1u] = (uint8_t)(pixels[i] >> 8);
        }
        sha256_update(&h->frames, bytes, 2u * n);
        pixels += n;
        count -= n;
    }
    h->frame_count++;
}

void rt_hashes_audio(rt_hashes *h, uint64_t clock, uint8_t what, uint8_t value)
{
    uint8_t bytes[10];
    unsigned i;

    for (i = 0; i < 8u; i++)
        bytes[i] = (uint8_t)((clock >> (8u * i)) & 0xFFu);
    bytes[8] = what;
    bytes[9] = value;
    sha256_update(&h->audio, bytes, sizeof bytes);
    h->change_count++;
}

/* Finishes a copy of ctx, so the running digest goes on. */
static void digest_hex(const sha256_ctx *ctx, char hex[65])
{
    static const char digits[] = "0123456789abcdef";
    sha256_ctx copy = *ctx;
    uint8_t digest[SHA256_DIGEST_SIZE];
    unsigned i;

    sha256_final(&copy, digest);
    for (i = 0; i < SHA256_DIGEST_SIZE; i++) {
        hex[2u * i] = digits[digest[i] >> 4];
        hex[2u * i + 1u] = digits[digest[i] & 0x0Fu];
    }
    hex[64] = '\0';
}

void rt_hashes_format(const rt_hashes *h, char text[RT_HASHES_TEXT_SIZE])
{
    char frames_hex[65], audio_hex[65];

    digest_hex(&h->frames, frames_hex);
    digest_hex(&h->audio, audio_hex);
    (void)snprintf(text, RT_HASHES_TEXT_SIZE,
                   "frames-sha256: %s (%llu frames)\n"
                   "audio-sha256: %s (%llu changes)\n",
                   frames_hex, (unsigned long long)h->frame_count, audio_hex,
                   (unsigned long long)h->change_count);
}

void rt_hashes_print(const rt_hashes *h, const char *prefix)
{
    char text[RT_HASHES_TEXT_SIZE];
    const char *line = text;

    rt_hashes_format(h, text);
    while (*line != '\0') {
        const char *end = strchr(line, '\n');
        size_t length = end != NULL ? (size_t)(end - line) + 1u : strlen(line);

        printf("%s%.*s", prefix, (int)length, line);
        line += length;
    }
}
