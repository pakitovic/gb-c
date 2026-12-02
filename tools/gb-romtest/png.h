/*
 * png.h - minimal PNG decoder for gb-romtest's framebuffer references
 * (docs/research/phase-1.md, D1).
 *
 * Written for this tool instead of vendoring stb_image, as the
 * SingleStepTests runner has its own JSON parser: no third-party code to
 * keep warning-free under -std=c17 -pedantic -Werror on every CI target.
 * It lives under tools/, never in the core, so it may allocate.
 *
 * Supported: every PNG colour type (greyscale, RGB, palette, greyscale with
 * alpha, RGBA) at every bit depth the format allows (1, 2, 4, 8, 16), all
 * five row filters, and stored, fixed-Huffman and dynamic-Huffman deflate
 * blocks. Every chunk CRC and the zlib Adler-32 checksum are verified, so a
 * damaged reference is an error, never a different picture.
 *
 * Not supported, reported as an error: interlaced (Adam7) images. No
 * reference used by the test suites in docs/research/phase-1.md needs them.
 *
 * Ancillary chunks (gAMA, tRNS, text...) are skipped: the reference is
 * compared as the stored samples, and alpha is ignored (references are
 * opaque screenshots).
 */
#ifndef GB_ROMTEST_PNG_H
#define GB_ROMTEST_PNG_H

#include <stddef.h>
#include <stdint.h>

typedef struct png_image {
    uint32_t width;
    uint32_t height;
    /* width * height pixels, row-major, 4 bytes each: R, G, B, A. 16-bit
     * samples keep their most significant byte; lower bit depths are
     * scaled to 0-255 (greyscale) or looked up in the palette. */
    uint8_t *rgba;
} png_image;

/* Decodes the PNG file held in data. On success returns 1 and fills *out;
 * release it with png_free(). On failure returns 0, leaves *out empty and
 * writes a message into err (errlen bytes, always NUL-terminated). */
int png_decode(const uint8_t *data, size_t len, png_image *out, char *err,
               size_t errlen);

void png_free(png_image *image);

#endif /* GB_ROMTEST_PNG_H */
