/*
 * Unit tests for the benches' frame and audio hashes (tools/common/
 * hashes.c; docs/research/phase-9.md, D20). The expected digests were
 * computed apart from gb-c, with Python's hashlib over the bytes D20
 * spells out (struct.pack('<H') per pixel; '<Q', what, value per change).
 */
#include "gbt.h"
#include "hashes.h"

#include <stdio.h>
#include <string.h>

#define FRAME_PIXELS (160u * 144u)

static const char empty_hash[] =
    "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855";

/* Pixel i is i: both bytes of most pixels are non-zero, so a byte swapped
 * or dropped changes the digest. */
static uint16_t counting[FRAME_PIXELS];
static uint16_t zeros[FRAME_PIXELS];

static void fill_counting(void)
{
    size_t i;

    for (i = 0; i < FRAME_PIXELS; i++)
        counting[i] = (uint16_t)i;
}

static int text_is(const rt_hashes *h, const char *frames_hex,
                   unsigned long frames, const char *audio_hex,
                   unsigned long changes)
{
    char text[RT_HASHES_TEXT_SIZE];
    char expected[RT_HASHES_TEXT_SIZE];

    rt_hashes_format(h, text);
    (void)snprintf(expected, sizeof expected,
                   "frames-sha256: %s (%lu frames)\n"
                   "audio-sha256: %s (%lu changes)\n",
                   frames_hex, frames, audio_hex, changes);
    if (strcmp(text, expected) != 0) {
        printf("got:\n%sexpected:\n%s", text, expected);
        return 0;
    }
    return 1;
}

/* No frame and no change: the digest of nothing, twice. */
static void test_empty(gbt_ctx *t)
{
    rt_hashes h;

    rt_hashes_init(&h);
    GBT_CHECK(t, text_is(&h, empty_hash, 0, empty_hash, 0));
}

/* Each pixel as two bytes, low byte first. */
static void test_one_frame(gbt_ctx *t)
{
    rt_hashes h;

    fill_counting();
    rt_hashes_init(&h);
    rt_hashes_frame(&h, counting, FRAME_PIXELS);
    GBT_CHECK(t, text_is(&h,
                         "6b4cd75750747e51c41d6cf3ecde43c777e16c4dc110eb32"
                         "bb71f5fc6986bed9",
                         1, empty_hash, 0));
}

/* Frames are hashed in order: the same two frames swapped differ. */
static void test_frame_order(gbt_ctx *t)
{
    rt_hashes h;

    fill_counting();
    rt_hashes_init(&h);
    rt_hashes_frame(&h, counting, FRAME_PIXELS);
    rt_hashes_frame(&h, zeros, FRAME_PIXELS);
    GBT_CHECK(t, text_is(&h,
                         "6f6433fa96f7c000594456c6661be953da789dc1fb508a51"
                         "95bcdf9b72af6f57",
                         2, empty_hash, 0));

    rt_hashes_init(&h);
    rt_hashes_frame(&h, zeros, FRAME_PIXELS);
    rt_hashes_frame(&h, counting, FRAME_PIXELS);
    GBT_CHECK(t, text_is(&h,
                         "3d540795ba8467f50e166fcc3091af394822c5c2bfe6da6c"
                         "2a77eb712735b61d",
                         2, empty_hash, 0));
}

/* Each change as its clock in eight bytes, low byte first, then what and
 * value; the frames' digest is untouched. */
static void test_audio_changes(gbt_ctx *t)
{
    rt_hashes h;

    rt_hashes_init(&h);
    rt_hashes_audio(&h, UINT64_C(0x0102030405060708), 2u, 0x0Fu);
    rt_hashes_audio(&h, 1u, 6u, 0xAAu);
    GBT_CHECK(t, text_is(&h, empty_hash, 0,
                         "4c44b7404c816016b72790db76923dc9eeafc509cd874194"
                         "0b08b723bc813325",
                         2));
}

/* Formatting does not end the digests: a frame added after the first
 * text gives the same text as a run that formats only at the end. */
static void test_format_keeps_state(gbt_ctx *t)
{
    rt_hashes h;
    char text[RT_HASHES_TEXT_SIZE];

    fill_counting();
    rt_hashes_init(&h);
    rt_hashes_frame(&h, counting, FRAME_PIXELS);
    rt_hashes_format(&h, text);
    rt_hashes_frame(&h, zeros, FRAME_PIXELS);
    GBT_CHECK(t, text_is(&h,
                         "6f6433fa96f7c000594456c6661be953da789dc1fb508a51"
                         "95bcdf9b72af6f57",
                         2, empty_hash, 0));
}

int main(void)
{
    static const gbt_case cases[] = {
        {"empty", test_empty},
        {"one_frame", test_one_frame},
        {"frame_order", test_frame_order},
        {"audio_changes", test_audio_changes},
        {"format_keeps_state", test_format_keeps_state},
    };
    return gbt_run(cases, GBT_COUNT(cases));
}
