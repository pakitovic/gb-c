/*
 * Unit tests for sst_json, the SingleStepTests pull parser. The runner can
 * only be trusted if malformed input is reported as an error, never read as
 * a plausible value.
 */
#include "gbt.h"
#include "sst_json.h"

#include <string.h>

static void init(sst_json *j, const char *text)
{
    sst_json_init(j, text, strlen(text));
}

static int str_eq(const char *s, size_t len, const char *expected)
{
    return len == strlen(expected) && memcmp(s, expected, len) == 0;
}

static void test_reads_object_with_array(gbt_ctx *t)
{
    sst_json j;
    const char *s;
    size_t len, members = 0, items;
    uint32_t v, sum = 0;
    int saw_null = 0;

    init(&j, " {\"name\": \"cb 00\", \"ram\": [[1, 2], [65535, null]] } ");
    GBT_CHECK(t, sst_json_expect(&j, '{'));
    while (sst_json_more(&j, '}', &members)) {
        GBT_CHECK(t, sst_json_key(&j, &s, &len));
        if (str_eq(s, len, "name")) {
            GBT_CHECK(t, sst_json_string(&j, &s, &len));
            GBT_CHECK(t, str_eq(s, len, "cb 00"));
        } else if (str_eq(s, len, "ram")) {
            size_t pairs = 0;
            GBT_CHECK(t, sst_json_expect(&j, '['));
            while (sst_json_more(&j, ']', &pairs)) {
                items = 0;
                GBT_CHECK(t, sst_json_expect(&j, '['));
                while (sst_json_more(&j, ']', &items)) {
                    if (sst_json_null(&j)) {
                        saw_null = 1;
                    } else {
                        GBT_CHECK(t, sst_json_uint(&j, 65535u, &v));
                        sum += v;
                    }
                }
                GBT_CHECK(t, items == 2);
            }
            GBT_CHECK(t, pairs == 2);
        } else {
            GBT_CHECK(t, 0);
        }
    }
    GBT_CHECK(t, sst_json_ok(&j));
    GBT_CHECK(t, members == 2);
    GBT_CHECK(t, sum == 1u + 2u + 65535u);
    GBT_CHECK(t, saw_null);
    GBT_CHECK(t, sst_json_peek(&j) == 0);
}

static void test_empty_containers(gbt_ctx *t)
{
    sst_json j;
    size_t n = 0;

    init(&j, "[ ]");
    GBT_CHECK(t, sst_json_expect(&j, '['));
    GBT_CHECK(t, !sst_json_more(&j, ']', &n));
    GBT_CHECK(t, n == 0);
    GBT_CHECK(t, sst_json_ok(&j));
}

static void test_rejects_out_of_range_integer(gbt_ctx *t)
{
    sst_json j;
    uint32_t v = 7;

    init(&j, "256");
    GBT_CHECK(t, !sst_json_uint(&j, 255u, &v));
    GBT_CHECK(t, !sst_json_ok(&j));
    GBT_CHECK(t, v == 7);

    /* Larger than any uint32_t: must not wrap around. */
    init(&j, "4294967296");
    GBT_CHECK(t, !sst_json_uint(&j, UINT32_MAX, &v));
    GBT_CHECK(t, !sst_json_ok(&j));
}

static void test_rejects_non_integer_numbers(gbt_ctx *t)
{
    static const char *const bad[] = { "-1", "1.5", "1e3", "01", "", "x" };
    size_t i;

    for (i = 0; i < GBT_COUNT(bad); i++) {
        sst_json j;
        uint32_t v;
        init(&j, bad[i]);
        /* A number followed by '.', 'e' or a digit is not complete: the
         * parser must refuse it rather than stop early. */
        if (sst_json_uint(&j, UINT32_MAX, &v))
            GBT_CHECK(t, sst_json_expect(&j, ',') == 0);
        GBT_CHECK(t, !sst_json_ok(&j));
    }
}

static void test_missing_separator_is_an_error(gbt_ctx *t)
{
    sst_json j;
    size_t n = 0;
    uint32_t v;

    init(&j, "[1 2]");
    GBT_CHECK(t, sst_json_expect(&j, '['));
    GBT_CHECK(t, sst_json_more(&j, ']', &n));
    GBT_CHECK(t, sst_json_uint(&j, 9u, &v));
    GBT_CHECK(t, !sst_json_more(&j, ']', &n));
    GBT_CHECK(t, !sst_json_ok(&j));
}

static void test_unterminated_string_is_an_error(gbt_ctx *t)
{
    sst_json j;
    const char *s;
    size_t len;

    init(&j, "\"abc");
    GBT_CHECK(t, !sst_json_string(&j, &s, &len));
    GBT_CHECK(t, !sst_json_ok(&j));

    /* A backslash escapes the quote, so the string is still open. */
    init(&j, "\"abc\\\"");
    GBT_CHECK(t, !sst_json_string(&j, &s, &len));
    GBT_CHECK(t, !sst_json_ok(&j));
}

static void test_errors_are_sticky_and_located(gbt_ctx *t)
{
    sst_json j;
    unsigned long line, column;

    init(&j, "{\n  x");
    GBT_CHECK(t, sst_json_expect(&j, '{'));
    GBT_CHECK(t, !sst_json_expect(&j, '"'));
    GBT_CHECK(t, !sst_json_expect(&j, 'x')); /* sticky: x is there */
    GBT_CHECK(t, sst_json_peek(&j) == 0);
    sst_json_error_location(&j, &line, &column);
    GBT_CHECK(t, line == 2);
    GBT_CHECK(t, column == 3);
}

static void test_null_only_matches_null(gbt_ctx *t)
{
    sst_json j;

    /* Another value: not consumed and not an error. */
    init(&j, "12");
    GBT_CHECK(t, !sst_json_null(&j));
    GBT_CHECK(t, sst_json_ok(&j));

    init(&j, "nul");
    GBT_CHECK(t, !sst_json_null(&j));
    GBT_CHECK(t, !sst_json_ok(&j));

    init(&j, "nullx");
    GBT_CHECK(t, !sst_json_null(&j));
    GBT_CHECK(t, !sst_json_ok(&j));
}

int main(void)
{
    static const gbt_case cases[] = {
        { "reads_object_with_array", test_reads_object_with_array },
        { "empty_containers", test_empty_containers },
        { "rejects_out_of_range_integer", test_rejects_out_of_range_integer },
        { "rejects_non_integer_numbers", test_rejects_non_integer_numbers },
        { "missing_separator_is_an_error",
          test_missing_separator_is_an_error },
        { "unterminated_string_is_an_error",
          test_unterminated_string_is_an_error },
        { "errors_are_sticky_and_located",
          test_errors_are_sticky_and_located },
        { "null_only_matches_null", test_null_only_matches_null },
    };
    return gbt_run(cases, GBT_COUNT(cases));
}
