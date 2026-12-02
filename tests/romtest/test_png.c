/*
 * Unit tests for the PNG decoder of gb-romtest (tools/gb-romtest/png.c)
 * and for the reference path of the framebuffer detector: a reference PNG
 * decoded, mapped to shades with its declared palette, and compared with a
 * framebuffer equal to it and one pixel off (docs/ROADMAP.md, phase 1
 * gate).
 *
 * The fixtures in data/ were written by data/make_fixtures.py; the pixel
 * patterns are recomputed here.
 */
#include "detect.h"
#include "gbt.h"
#include "png.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define W 13u
#define H 11u

static uint8_t *read_fixture(const char *name, size_t *len)
{
    char path[512];
    FILE *f;
    uint8_t *buf;
    long size;

    snprintf(path, sizeof path, "%s/%s", GB_ROMTEST_DATA_DIR, name);
    f = fopen(path, "rb");
    if (f == NULL) {
        fprintf(stderr, "cannot open %s\n", path);
        return NULL;
    }
    /* Fixtures are a few kilobytes: one read into a fixed buffer. */
    buf = malloc(65536);
    size = buf != NULL ? (long)fread(buf, 1, 65536, f) : -1;
    fclose(f);
    if (size <= 0) {
        free(buf);
        return NULL;
    }
    *len = (size_t)size;
    return buf;
}

/* Same patterns as data/make_fixtures.py. */
static unsigned sample(unsigned x, unsigned y, unsigned c, unsigned depth)
{
    if (depth == 16u)
        return (x * 1031u + y * 4099u + c * 257u + x * y * 31u) & 0xFFFFu;
    return (x * 7u + y * 13u + c * 5u + x * y) % (1u << depth);
}

static uint8_t to8(unsigned v, unsigned depth)
{
    if (depth == 16u)
        return (uint8_t)(v >> 8);
    return (uint8_t)(v * 255u / ((1u << depth) - 1u));
}

static void expected_pixel(unsigned type, unsigned depth, unsigned x,
                           unsigned y, uint8_t px[4])
{
    switch (type) {
    case 0:
        px[0] = px[1] = px[2] = to8(sample(x, y, 0, depth), depth);
        px[3] = 255;
        break;
    case 2:
        px[0] = to8(sample(x, y, 0, depth), depth);
        px[1] = to8(sample(x, y, 1, depth), depth);
        px[2] = to8(sample(x, y, 2, depth), depth);
        px[3] = 255;
        break;
    case 3: {
        unsigned i = sample(x, y, 0, depth);
        px[0] = (uint8_t)((i * 37u) & 255u);
        px[1] = (uint8_t)((i * 71u) & 255u);
        px[2] = (uint8_t)((i * 113u) & 255u);
        px[3] = 255;
        break;
    }
    case 4:
        px[0] = px[1] = px[2] = to8(sample(x, y, 0, depth), depth);
        px[3] = to8(sample(x, y, 1, depth), depth);
        break;
    default:
        px[0] = to8(sample(x, y, 0, depth), depth);
        px[1] = to8(sample(x, y, 1, depth), depth);
        px[2] = to8(sample(x, y, 2, depth), depth);
        px[3] = to8(sample(x, y, 3, depth), depth);
        break;
    }
}

static void check_fixture(gbt_ctx *t, const char *name, unsigned type,
                          unsigned depth)
{
    png_image img;
    char err[160];
    size_t len = 0;
    uint8_t *data = read_fixture(name, &len);
    unsigned x, y, wrong = 0;

    if (!GBT_CHECK(t, data != NULL))
        return;
    if (!GBT_CHECK(t, png_decode(data, len, &img, err, sizeof err))) {
        fprintf(stderr, "%s: %s\n", name, err);
        free(data);
        return;
    }
    GBT_CHECK(t, img.width == W && img.height == H);
    for (y = 0; y < H; y++) {
        for (x = 0; x < W; x++) {
            uint8_t px[4];
            expected_pixel(type, depth, x, y, px);
            if (memcmp(px, img.rgba + 4u * (y * W + x), 4) != 0)
                wrong++;
        }
    }
    if (!GBT_CHECK(t, wrong == 0))
        fprintf(stderr, "%s: %u pixels differ\n", name, wrong);
    png_free(&img);
    free(data);
}

/* Every colour type at every bit depth, every row filter (row y uses
 * filter y % 5), fixed-Huffman blocks and two IDAT chunks. */
static void test_decodes_every_colour_type_and_depth(gbt_ctx *t)
{
    static const struct { const char *name; unsigned type, depth; } cases[] = {
        { "type0-depth1.png", 0, 1 },  { "type0-depth2.png", 0, 2 },
        { "type0-depth4.png", 0, 4 },  { "type0-depth8.png", 0, 8 },
        { "type0-depth16.png", 0, 16 }, { "type2-depth8.png", 2, 8 },
        { "type2-depth16.png", 2, 16 }, { "type3-depth1.png", 3, 1 },
        { "type3-depth2.png", 3, 2 },  { "type3-depth4.png", 3, 4 },
        { "type3-depth8.png", 3, 8 },  { "type4-depth8.png", 4, 8 },
        { "type4-depth16.png", 4, 16 }, { "type6-depth8.png", 6, 8 },
        { "type6-depth16.png", 6, 16 },
    };
    size_t i;

    for (i = 0; i < sizeof cases / sizeof cases[0]; i++)
        check_fixture(t, cases[i].name, cases[i].type, cases[i].depth);
}

static void test_decodes_stored_blocks(gbt_ctx *t)
{
    check_fixture(t, "type0-depth8-stored.png", 0, 8);
}

/* A damaged file is an error, never another picture. */
static void test_rejects_damaged_files(gbt_ctx *t)
{
    png_image img;
    char err[160];
    size_t len = 0, i;
    uint8_t *data = read_fixture("type2-depth8.png", &len);

    if (!GBT_CHECK(t, data != NULL))
        return;

    /* Any single flipped bit is caught by a CRC, the zlib checksum or a
     * format check: try one in every byte. */
    for (i = 0; i < len; i++) {
        data[i] ^= 0x10u;
        if (!GBT_CHECK(t, !png_decode(data, len, &img, err, sizeof err)))
            fprintf(stderr, "flipped bit in byte %lu not detected\n",
                    (unsigned long)i);
        GBT_CHECK(t, img.rgba == NULL);
        data[i] ^= 0x10u;
    }
    /* Truncated anywhere. */
    for (i = 0; i < len; i++)
        GBT_CHECK(t, !png_decode(data, i, &img, err, sizeof err));
    GBT_CHECK(t, png_decode(data, len, &img, err, sizeof err));
    png_free(&img);
    free(data);
}

/* Interlacing is reported, not misread. Byte 28 is IHDR's interlace
 * method; the chunk CRC is recomputed so only that field is wrong. */
static void test_rejects_interlaced(gbt_ctx *t)
{
    png_image img;
    char err[160];
    size_t len = 0;
    uint8_t *data = read_fixture("type0-depth8.png", &len);
    uint32_t crc = 0xFFFFFFFFu;
    unsigned i, b;

    if (!GBT_CHECK(t, data != NULL))
        return;
    data[28] = 1;
    for (i = 12; i < 29u; i++) { /* type and data of IHDR */
        crc ^= data[i];
        for (b = 0; b < 8u; b++)
            crc = (crc >> 1) ^ (0xEDB88320u & (0u - (crc & 1u)));
    }
    crc ^= 0xFFFFFFFFu;
    data[29] = (uint8_t)(crc >> 24);
    data[30] = (uint8_t)(crc >> 16);
    data[31] = (uint8_t)(crc >> 8);
    data[32] = (uint8_t)crc;
    GBT_CHECK(t, !png_decode(data, len, &img, err, sizeof err));
    GBT_CHECK(t, strstr(err, "interlaced") != NULL);
    free(data);
}

/* --- The framebuffer detector on a real reference file ------------------- */

static const uint32_t greens[4] = { 0xE0F8D0u, 0x88C070u, 0x346856u,
                                    0x081820u };

static uint8_t shades[GB_SCREEN_WIDTH * GB_SCREEN_HEIGHT];
static gb_pixel framebuffer[GB_SCREEN_WIDTH * GB_SCREEN_HEIGHT];

/* reference-greens.png: shade(x, y) = (x / 8 + y / 8) % 4, dynamic
 * Huffman. Mapped with its palette, it gives exactly that pattern; a
 * framebuffer holding it passes, and one pixel off fails. */
static void test_reference_equal_and_one_pixel_off(gbt_ctx *t)
{
    png_image img;
    char err[160];
    size_t len = 0, i, wrong = 0;
    uint8_t *data = read_fixture("reference-greens.png", &len);
    rt_framebuffer_diff diff;

    if (!GBT_CHECK(t, data != NULL))
        return;
    if (!GBT_CHECK(t, png_decode(data, len, &img, err, sizeof err))) {
        fprintf(stderr, "%s\n", err);
        free(data);
        return;
    }
    GBT_CHECK(t, rt_reference_to_shades(img.rgba, img.width, img.height,
                                        greens, shades, err, sizeof err));
    for (i = 0; i < (size_t)GB_SCREEN_WIDTH * GB_SCREEN_HEIGHT; i++) {
        unsigned x = (unsigned)(i % GB_SCREEN_WIDTH);
        unsigned y = (unsigned)(i / GB_SCREEN_WIDTH);
        framebuffer[i] = (gb_pixel)((x / 8u + y / 8u) % 4u);
        if (shades[i] != framebuffer[i])
            wrong++;
    }
    GBT_CHECK(t, wrong == 0);
    GBT_CHECK(t, rt_framebuffer_verdict(framebuffer, shades, NULL) == RT_PASS);

    /* One pixel, at the far corner, one shade off. */
    i = (size_t)GB_SCREEN_WIDTH * GB_SCREEN_HEIGHT - 1u;
    framebuffer[i] = (gb_pixel)((framebuffer[i] + 1u) % 4u);
    GBT_CHECK(t, rt_framebuffer_verdict(framebuffer, shades, &diff)
                     == RT_FAIL);
    GBT_CHECK(t, diff.mismatches == 1);
    GBT_CHECK(t, diff.x == GB_SCREEN_WIDTH - 1u
                     && diff.y == GB_SCREEN_HEIGHT - 1u);

    /* A palette that does not describe the reference is a configuration
     * error, not a fail. */
    {
        static const uint32_t dark[4] = { 0x000000u, 0x101010u, 0x202020u,
                                          0x303030u };
        GBT_CHECK(t, !rt_reference_to_shades(img.rgba, img.width,
                                             img.height, dark, shades, err,
                                             sizeof err));
    }
    png_free(&img);
    free(data);
}

int main(void)
{
    static const gbt_case cases[] = {
        { "decodes_every_colour_type_and_depth",
          test_decodes_every_colour_type_and_depth },
        { "decodes_stored_blocks", test_decodes_stored_blocks },
        { "rejects_damaged_files", test_rejects_damaged_files },
        { "rejects_interlaced", test_rejects_interlaced },
        { "reference_equal_and_one_pixel_off",
          test_reference_equal_and_one_pixel_off },
    };
    return gbt_run(cases, GBT_COUNT(cases));
}
