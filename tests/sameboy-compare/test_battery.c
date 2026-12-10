/*
 * Unit tests for the .sav comparison of tools/sameboy-compare
 * (tools/sameboy-compare/battery.c; docs/research/phase-7.md, D22).
 * Synthetic buffers, no SameBoy: equal buffers are the same, one byte off
 * is reported at its offset, a different size is reported as such, and
 * the footer's Unix time is skipped only when the cartridge has an RTC.
 */
#include "battery.h"
#include "gbt.h"

#include <string.h>

#define RAM_SIZE 0x2000u
#define SAV_SIZE (RAM_SIZE + GBSC_RTC_FOOTER)

static uint8_t left[SAV_SIZE], right[SAV_SIZE];

static void fill(void)
{
    size_t i;

    for (i = 0; i < SAV_SIZE; i++)
        left[i] = (uint8_t)(i * 7u + 3u);
    memcpy(right, left, sizeof right);
}

/* MBC3 with RTC: $0F and $10 (Pan Docs, "The Cartridge Header"); $11-$13
 * are MBC3 without one. HuC3, $FE, has its own footer. */
static void test_rtc_types(gbt_ctx *t)
{
    GBT_CHECK(t, gbsc_cart_footer(0x0Fu) == GBSC_FOOTER_MBC3);
    GBT_CHECK(t, gbsc_cart_footer(0x10u) == GBSC_FOOTER_MBC3);
    GBT_CHECK(t, gbsc_cart_footer(0x11u) == GBSC_FOOTER_NONE);
    GBT_CHECK(t, gbsc_cart_footer(0x13u) == GBSC_FOOTER_NONE);
    GBT_CHECK(t, gbsc_cart_footer(0x03u) == GBSC_FOOTER_NONE);
    GBT_CHECK(t, gbsc_cart_footer(0x1Bu) == GBSC_FOOTER_NONE);
    GBT_CHECK(t, gbsc_cart_footer(0xFEu) == GBSC_FOOTER_HUC3);
}

static void test_equal_buffers_are_the_same(gbt_ctx *t)
{
    gbsc_battery_diff d;

    fill();
    d = gbsc_battery_compare(left, SAV_SIZE, right, SAV_SIZE, GBSC_FOOTER_MBC3);
    GBT_CHECK(t, d.status == GBSC_BATTERY_SAME);
    d = gbsc_battery_compare(left, RAM_SIZE, right, RAM_SIZE, GBSC_FOOTER_NONE);
    GBT_CHECK(t, d.status == GBSC_BATTERY_SAME);
}

static void test_a_byte_off_is_reported_at_its_offset(gbt_ctx *t)
{
    static const size_t offsets[] = {0u, 1u, RAM_SIZE - 1u, RAM_SIZE,
                                     SAV_SIZE - GBSC_RTC_FOOTER_TIME - 1u};
    size_t i;

    for (i = 0; i < sizeof offsets / sizeof offsets[0]; i++) {
        gbsc_battery_diff d;

        fill();
        right[offsets[i]] ^= 0x10u;
        d = gbsc_battery_compare(left, SAV_SIZE, right, SAV_SIZE,
                                 GBSC_FOOTER_MBC3);
        GBT_CHECK(t, d.status == GBSC_BATTERY_BYTE);
        GBT_CHECK(t, d.offset == offsets[i]);
        GBT_CHECK(t, d.left == left[offsets[i]]);
        GBT_CHECK(t, d.right == right[offsets[i]]);
    }
}

static void test_sizes_must_match(gbt_ctx *t)
{
    gbsc_battery_diff d;

    fill();
    d = gbsc_battery_compare(left, SAV_SIZE, right, RAM_SIZE, GBSC_FOOTER_MBC3);
    GBT_CHECK(t, d.status == GBSC_BATTERY_SIZE);
    d = gbsc_battery_compare(left, 0u, right, RAM_SIZE, GBSC_FOOTER_NONE);
    GBT_CHECK(t, d.status == GBSC_BATTERY_SIZE);
}

/* The footer's last 8 bytes are skipped with an RTC, and only then: a
 * cartridge without one has no footer, so its last bytes are RAM. */
static void test_footer_time_is_skipped_only_with_an_rtc(gbt_ctx *t)
{
    gbsc_battery_diff d;
    size_t i;

    for (i = SAV_SIZE - GBSC_RTC_FOOTER_TIME; i < SAV_SIZE; i++) {
        fill();
        right[i] ^= 0xFFu;
        d = gbsc_battery_compare(left, SAV_SIZE, right, SAV_SIZE,
                                 GBSC_FOOTER_MBC3);
        GBT_CHECK(t, d.status == GBSC_BATTERY_SAME);
        d = gbsc_battery_compare(left, SAV_SIZE, right, SAV_SIZE,
                                 GBSC_FOOTER_NONE);
        GBT_CHECK(t, d.status == GBSC_BATTERY_BYTE && d.offset == i);
    }
}

/* MBC3+TIMER+BATTERY without RAM ($0F, as rtc3test): the .sav is the
 * 48-byte footer alone, and its time is still skipped. */
static void test_footer_alone(gbt_ctx *t)
{
    gbsc_battery_diff d;
    uint8_t *a = left + RAM_SIZE, *b = right + RAM_SIZE;

    fill();
    b[GBSC_RTC_FOOTER - 1u] ^= 0x01u;
    d = gbsc_battery_compare(a, GBSC_RTC_FOOTER, b, GBSC_RTC_FOOTER,
                             GBSC_FOOTER_MBC3);
    GBT_CHECK(t, d.status == GBSC_BATTERY_SAME);
    b[0] ^= 0x01u;
    d = gbsc_battery_compare(a, GBSC_RTC_FOOTER, b, GBSC_RTC_FOOTER,
                             GBSC_FOOTER_MBC3);
    GBT_CHECK(t, d.status == GBSC_BATTERY_BYTE && d.offset == 0u);
}

/* D21's widths, in both the live and the latched set; the RAM and the
 * time are left alone. */
static void test_rtc_mask(gbt_ctx *t)
{
    static const uint8_t width[5] = {0x3F, 0x3F, 0x1F, 0xFF, 0xC1};
    uint8_t *footer = left + RAM_SIZE;
    unsigned set, reg;

    fill();
    memset(footer, 0xFF, 40u);
    gbsc_battery_mask_rtc(left, SAV_SIZE);
    for (set = 0; set < 2u; set++) {
        for (reg = 0; reg < 5u; reg++) {
            const uint8_t *word = footer + set * 20u + reg * 4u;
            GBT_CHECK(t, word[0] == width[reg]);
            GBT_CHECK(t, word[1] == 0u && word[2] == 0u && word[3] == 0u);
        }
    }
    GBT_CHECK(t, memcmp(left, right, RAM_SIZE) == 0);
    GBT_CHECK(t, memcmp(left + SAV_SIZE - 8u, right + SAV_SIZE - 8u, 8u) == 0);
}

/* The time is a little-endian 64-bit word (SameBoy, rtc_save_t, vba64). */
static void test_footer_time_is_little_endian(gbt_ctx *t)
{
    static const uint8_t expected[8] = {0x80, 0xA5, 0x14, 0x6B,
                                        0x00, 0x00, 0x00, 0x00};

    fill();
    gbsc_battery_set_time(left, SAV_SIZE, GBSC_FOOTER_MBC3,
                          UINT64_C(1796515200));
    GBT_CHECK(t, memcmp(left + SAV_SIZE - 8u, expected, 8u) == 0);
    GBT_CHECK(t, gbsc_battery_time(left, SAV_SIZE, GBSC_FOOTER_MBC3)
                     == UINT64_C(1796515200));
    GBT_CHECK(t, left[SAV_SIZE - 9u] == right[SAV_SIZE - 9u]);
    gbsc_battery_set_time(left, SAV_SIZE, GBSC_FOOTER_MBC3,
                          UINT64_C(0x0102030405060708));
    GBT_CHECK(t, left[SAV_SIZE - 8u] == 0x08u && left[SAV_SIZE - 1u] == 0x01u);
}

/* HuC3's footer: 17 bytes, the time its first 8 (SameBoy
 * GB_huc3_rtc_time_t, gb.h:89-95). Only those are skipped. */
static void test_huc3_footer_time_is_first(gbt_ctx *t)
{
    const size_t size = RAM_SIZE + GBSC_HUC3_FOOTER;
    gbsc_battery_diff d;
    size_t i;

    fill();
    gbsc_battery_set_time(left, size, GBSC_FOOTER_HUC3, UINT64_C(1796515200));
    GBT_CHECK(t, left[RAM_SIZE] == 0x80u && left[RAM_SIZE + 7u] == 0u);
    GBT_CHECK(t, gbsc_battery_time(left, size, GBSC_FOOTER_HUC3)
                     == UINT64_C(1796515200));
    d = gbsc_battery_compare(left, size, right, size, GBSC_FOOTER_HUC3);
    GBT_CHECK(t, d.status == GBSC_BATTERY_SAME);
    for (i = 0; i < size; i++) {
        if (i >= RAM_SIZE && i < RAM_SIZE + 8u)
            continue;
        memcpy(left, right, size);
        left[i] ^= 0x10u;
        d = gbsc_battery_compare(left, size, right, size, GBSC_FOOTER_HUC3);
        if (!GBT_CHECK(t, d.status == GBSC_BATTERY_BYTE && d.offset == i))
            break;
    }
}

/* The HuC3 clock mask clears the footer's minutes and days, bytes 8 to
 * 11, alone: the alarm after them is still compared. */
static void test_huc3_clock_mask(gbt_ctx *t)
{
    const size_t size = RAM_SIZE + GBSC_HUC3_FOOTER;
    size_t i;

    fill();
    gbsc_battery_mask_huc3_clock(left, size);
    for (i = 0; i < size; i++) {
        int clock = i >= RAM_SIZE + 8u && i <= RAM_SIZE + 11u;

        if (!GBT_CHECK(t, clock ? left[i] == 0u : left[i] == right[i]))
            break;
    }
}

int main(void)
{
    static const gbt_case cases[] = {
        {"RTC types", test_rtc_types},
        {"equal buffers are the same", test_equal_buffers_are_the_same},
        {"a byte off is reported at its offset",
         test_a_byte_off_is_reported_at_its_offset},
        {"sizes must match", test_sizes_must_match},
        {"footer time is skipped only with an RTC",
         test_footer_time_is_skipped_only_with_an_rtc},
        {"footer alone", test_footer_alone},
        {"HuC3 footer time is first", test_huc3_footer_time_is_first},
        {"HuC3 clock mask", test_huc3_clock_mask},
        {"RTC mask", test_rtc_mask},
        {"footer time is little-endian", test_footer_time_is_little_endian},
    };
    return gbt_run(cases, GBT_COUNT(cases));
}
