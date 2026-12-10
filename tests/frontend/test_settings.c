/*
 * Unit tests of the settings file's lines (src/frontends/sdl3/loop/
 * settings.h; docs/research/phase-9.md, P8, D13): key = value lines,
 * comments and unknown keys kept, the typed getters' fallbacks and the
 * recent ROMs.
 */
#include "gbt.h"
#include "loop/settings.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static gbf_settings *new_settings(const char *text)
{
    gbf_settings *s = malloc(sizeof *s);

    if (s != NULL)
        (void)gbf_settings_parse(s, text, strlen(text));
    return s;
}

/* Every line not kept is counted, so the host can leave the file as it
 * is rather than lose them when it writes it back. */
static void test_dropped_lines_are_counted(gbt_ctx *t)
{
    static const char kept[] = "# c\na = 1\n\nb = 2\n";
    static const char bad[] = "a = 1\n = empty key\nno equals\na = 2\n";
    gbf_settings *s = malloc(sizeof *s);
    char *many;
    size_t i, n = (GBF_SETTINGS_LINES + 2u) * 8u;

    if (!GBT_CHECK(t, s != NULL))
        return;
    GBT_CHECK(t, gbf_settings_parse(s, kept, strlen(kept)) == 0u);
    GBT_CHECK(t, gbf_settings_parse(s, bad, strlen(bad)) == 3u);
    GBT_CHECK(t, s->count == 1u);
    GBT_CHECK(t, strcmp(gbf_settings_get(s, "a"), "1") == 0);
    many = malloc(n + 1u);
    if (GBT_CHECK(t, many != NULL)) {
        for (i = 0; i < GBF_SETTINGS_LINES + 2u; i++)
            (void)snprintf(many + i * 8u, 9, "k%04u=1\n", (unsigned)i);
        GBT_CHECK(t, gbf_settings_parse(s, many, n) == 2u);
        GBT_CHECK(t, s->count == GBF_SETTINGS_LINES);
    }
    free(many);
    free(s);
}

/* A value that would not read back the same is refused (a path with a
 * line break would split its line and the rest could read as a key). */
static void test_set_refuses_what_would_not_read_back(gbt_ctx *t)
{
    gbf_settings *s = new_settings("");

    if (!GBT_CHECK(t, s != NULL))
        return;
    GBT_CHECK(t, gbf_settings_set(s, "a", "x\nscale = 8") == -1);
    GBT_CHECK(t, gbf_settings_set(s, "a", "x\r") == -1);
    GBT_CHECK(t, gbf_settings_set(s, "a", " x") == -1);
    GBT_CHECK(t, gbf_settings_set(s, "a", "x ") == -1);
    GBT_CHECK(t, gbf_settings_set(s, "a=b", "x") == -1);
    GBT_CHECK(t, gbf_settings_set(s, "#a", "x") == -1);
    GBT_CHECK(t, gbf_settings_set(s, " a", "x") == -1);
    GBT_CHECK(t, gbf_settings_push_recent(s, "rom.gb ") == -1);
    GBT_CHECK(t, gbf_settings_set(s, "a", "x = y z") == 0);
    GBT_CHECK(t, gbf_settings_set(s, "b", "") == 0);
    GBT_CHECK(t, s->count == 2u);
    free(s);
}

static void test_lines_are_read_and_written_back(gbt_ctx *t)
{
    static const char text[] = "# gb-c\n"
                               "  scale =  3 \r\n"
                               "\n"
                               "future.option = kept as is\n"
                               "palette=dmg\n"
                               "no equals sign\n"
                               "scale = 5\n";
    gbf_settings *s = new_settings(text);
    char out[512];
    size_t n;

    if (!GBT_CHECK(t, s != NULL))
        return;
    GBT_CHECK(t, s->count == 5u);
    GBT_CHECK(t, strcmp(gbf_settings_get(s, "scale"), "3") == 0);
    GBT_CHECK(t, strcmp(gbf_settings_get(s, "palette"), "dmg") == 0);
    GBT_CHECK(t,
              strcmp(gbf_settings_get(s, "future.option"), "kept as is") == 0);
    GBT_CHECK(t, gbf_settings_get(s, "missing") == NULL);
    n = gbf_settings_format(s, out, sizeof out);
    GBT_CHECK(t, n > 0u);
    GBT_CHECK(t, strcmp(out, "# gb-c\n"
                             "scale = 3\n"
                             "\n"
                             "future.option = kept as is\n"
                             "palette = dmg\n")
                     == 0);
    /* No room: nothing. */
    GBT_CHECK(t, gbf_settings_format(s, out, 10) == 0u);
    free(s);
}

static void test_set_replaces_in_place_or_appends(gbt_ctx *t)
{
    gbf_settings *s = new_settings("a = 1\nb = 2\n");
    char out[128];

    if (!GBT_CHECK(t, s != NULL))
        return;
    GBT_CHECK(t, gbf_settings_set(s, "a", "9") == 0);
    GBT_CHECK(t, gbf_settings_set_int(s, "c", -4) == 0);
    (void)gbf_settings_format(s, out, sizeof out);
    GBT_CHECK(t, strcmp(out, "a = 9\nb = 2\nc = -4\n") == 0);
    gbf_settings_remove(s, "b");
    (void)gbf_settings_format(s, out, sizeof out);
    GBT_CHECK(t, strcmp(out, "a = 9\nc = -4\n") == 0);
    GBT_CHECK(t, gbf_settings_set(s, "", "x") == -1);
    free(s);
}

static void test_integers_fall_back(gbt_ctx *t)
{
    gbf_settings *s = new_settings("n = 7\nneg = -3\nbad = 7x\nbig = "
                                   "99999999999999999999999\nempty =\n");

    if (!GBT_CHECK(t, s != NULL))
        return;
    GBT_CHECK(t, gbf_settings_get_int(s, "n", 1, 0, 10) == 7);
    GBT_CHECK(t, gbf_settings_get_int(s, "n", 1, 0, 6) == 1);
    GBT_CHECK(t, gbf_settings_get_int(s, "neg", 1, -5, 5) == -3);
    GBT_CHECK(t, gbf_settings_get_int(s, "bad", 1, 0, 100) == 1);
    GBT_CHECK(t, gbf_settings_get_int(s, "big", 1, 0, 100) == 1);
    GBT_CHECK(t, gbf_settings_get_int(s, "empty", 2, 0, 100) == 2);
    GBT_CHECK(t, gbf_settings_get_int(s, "none", 3, 0, 100) == 3);
    free(s);
}

static void test_recent_roms_newest_first(gbt_ctx *t)
{
    gbf_settings *s = new_settings("");
    char path[32];
    unsigned i;

    if (!GBT_CHECK(t, s != NULL))
        return;
    GBT_CHECK(t, gbf_settings_recent(s, 1) == NULL);
    /* Twenty are kept (maintainer's choice, 2026-12-10). */
    for (i = 0; i < 22u; i++) {
        snprintf(path, sizeof path, "rom%u.gb", i);
        GBT_CHECK(t, gbf_settings_push_recent(s, path) == 0);
    }
    GBT_CHECK(t, strcmp(gbf_settings_recent(s, 1), "rom21.gb") == 0);
    GBT_CHECK(t, strcmp(gbf_settings_recent(s, 20), "rom2.gb") == 0);
    GBT_CHECK(t, gbf_settings_recent(s, 21) == NULL);
    /* Opening one again moves it to the top, once. */
    GBT_CHECK(t, gbf_settings_push_recent(s, "rom5.gb") == 0);
    GBT_CHECK(t, strcmp(gbf_settings_recent(s, 1), "rom5.gb") == 0);
    GBT_CHECK(t, strcmp(gbf_settings_recent(s, 2), "rom21.gb") == 0);
    GBT_CHECK(t, strcmp(gbf_settings_recent(s, 18), "rom4.gb") == 0);
    GBT_CHECK(t, strcmp(gbf_settings_recent(s, 20), "rom2.gb") == 0);
    free(s);
}

int main(void)
{
    static const gbt_case cases[] = {
        {"lines are read and written back",
         test_lines_are_read_and_written_back},
        {"set replaces in place or appends",
         test_set_replaces_in_place_or_appends},
        {"integers fall back", test_integers_fall_back},
        {"recent ROMs newest first", test_recent_roms_newest_first},
        {"dropped lines are counted", test_dropped_lines_are_counted},
        {"set refuses what would not read back",
         test_set_refuses_what_would_not_read_back},
    };
    return gbt_run(cases, GBT_COUNT(cases));
}
