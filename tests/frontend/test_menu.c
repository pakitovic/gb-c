/*
 * Unit tests of the menu with no SDL (src/frontends/sdl3/loop/menu.h;
 * docs/research/phase-9.md, D7, D13): moving through pages as SameBoy's
 * SDL menu does (SDL/gui.c, run_gui()), values cycled into the settings
 * file's lines, what is reported to the host, and the lines of text.
 */
#include "gbt.h"
#include "loop/menu.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { ACT_RESUME = 1, ACT_LAYER = 2 };

static const char *const palette_values[] = {"grey", "dmg", "mgb", "gbl"};
static const char *const palette_names[] = {"Grey", "Lime", "Olive", "Teal"};

static const gbf_menu_item root_items[] = {
    {.kind = GBF_MENU_ACTION, .label = "Resume", .id = ACT_RESUME},
    {.kind = GBF_MENU_PAGE, .label = "Options", .page = 1},
    {.kind = GBF_MENU_PAGE, .label = "Recent ROMs", .page = 2},
    {.kind = GBF_MENU_ACTION, .label = "Background", .id = ACT_LAYER},
};

static const gbf_menu_item option_items[] = {
    {.kind = GBF_MENU_CHOICE,
     .label = "Palette",
     .key = "palette",
     .values = palette_values,
     .names = palette_names,
     .count = 4,
     .fallback = 1},
    {.kind = GBF_MENU_NUMBER,
     .label = "Volume",
     .key = "volume",
     .min = 0,
     .max = 100,
     .step = 5,
     .def = 100,
     .unit = "%"},
    {.kind = GBF_MENU_BINDING, .label = "A", .key = "key.a", .empty = "-"},
    {.kind = GBF_MENU_FOLDER,
     .label = "Saves",
     .key = "saves_dir",
     .empty = "Beside ROM"},
    {.kind = GBF_MENU_PAGE, .label = "Deeper", .page = 3},
};

static const gbf_menu_item recent_items[] = {
    {.kind = GBF_MENU_RECENT, .label = "", .id = 1},
    {.kind = GBF_MENU_RECENT, .label = "", .id = 2},
    {.kind = GBF_MENU_RECENT, .label = "", .id = 3},
};

static const gbf_menu_item deeper_items[] = {
    {.kind = GBF_MENU_ACTION, .label = "Nothing", .id = 9},
};

static const gbf_menu_page pages[] = {
    {"gb-c", root_items, 4},
    {"Options", option_items, 5},
    {"Recent ROMs", recent_items, 3},
    {"Deeper", deeper_items, 1},
};

static const char *host_value(void *user, unsigned id)
{
    (void)user;
    return id == ACT_LAYER ? "Shown" : NULL;
}

typedef struct fixture {
    gbf_settings settings;
    gbf_menu menu;
} fixture;

static fixture *new_fixture(const char *text, unsigned width, unsigned rows)
{
    fixture *f = malloc(sizeof *f);

    if (f == NULL)
        return NULL;
    (void)gbf_settings_parse(&f->settings, text, strlen(text));
    gbf_menu_init(&f->menu, pages, 4, &f->settings, host_value, NULL, width,
                  rows);
    gbf_menu_open(&f->menu);
    return f;
}

static gbf_menu_result in(fixture *f, gbf_menu_input input)
{
    return gbf_menu_input_event(&f->menu, input).result;
}

static int line_is(const fixture *f, unsigned row, const char *text)
{
    char out[GBF_MENU_LINE_SIZE];

    (void)gbf_menu_line(&f->menu, row, out);
    return strcmp(out, text) == 0;
}

static int selected_row(const fixture *f)
{
    char out[GBF_MENU_LINE_SIZE];
    unsigned row;

    for (row = 0; row < f->menu.rows; row++)
        if (gbf_menu_line(&f->menu, row, out))
            return (int)row;
    return -1;
}

/* The first page opens on its first item; up from the first goes to the
 * last and down from the last to the first, a wrap of gb-c's own:
 * SameBoy's selection stops at both ends (SDL/gui.c, run_gui();
 * maintainer's choice, 2026-12-10). */
static void test_selection_wraps_at_both_ends(gbt_ctx *t)
{
    fixture *f = new_fixture("", 20, 18);

    if (!GBT_CHECK(t, f != NULL))
        return;
    GBT_CHECK(t, f->menu.open);
    GBT_CHECK(t, selected_row(f) == 1);
    (void)in(f, GBF_MENU_UP);
    GBT_CHECK(t, selected_row(f) == 4);
    (void)in(f, GBF_MENU_DOWN);
    GBT_CHECK(t, selected_row(f) == 1);
    (void)in(f, GBF_MENU_DOWN);
    (void)in(f, GBF_MENU_DOWN);
    (void)in(f, GBF_MENU_DOWN);
    GBT_CHECK(t, selected_row(f) == 4);
    /* A held key's repeats stop at the ends, as SameBoy's: holding down
     * to reach the bottom does not run on to the top. */
    (void)in(f, GBF_MENU_DOWN_REPEAT);
    GBT_CHECK(t, selected_row(f) == 4);
    (void)in(f, GBF_MENU_UP_REPEAT);
    GBT_CHECK(t, selected_row(f) == 3);
    (void)in(f, GBF_MENU_UP_REPEAT);
    (void)in(f, GBF_MENU_UP_REPEAT);
    (void)in(f, GBF_MENU_UP_REPEAT);
    GBT_CHECK(t, selected_row(f) == 1);
    free(f);
}

/* Lines: the title, then each item, the label left and the value right,
 * '>' marking the selected one; a host value for an action. */
static void test_lines(gbt_ctx *t)
{
    fixture *f = new_fixture("", 20, 18);

    if (!GBT_CHECK(t, f != NULL))
        return;
    GBT_CHECK(t, line_is(f, 0, "gb-c"));
    GBT_CHECK(t, line_is(f, 1, ">Resume"));
    GBT_CHECK(t, line_is(f, 2, " Options          >"));
    GBT_CHECK(t, line_is(f, 4, " Background   Shown"));
    GBT_CHECK(t, line_is(f, 5, ""));
    GBT_CHECK(t, line_is(f, 17, ""));
    free(f);
}

/* Enter opens a page; Back returns to the item it came from; Back on the
 * first page closes the menu (SameBoy's Escape). */
static void test_pages_and_back(gbt_ctx *t)
{
    fixture *f = new_fixture("", 20, 18);

    if (!GBT_CHECK(t, f != NULL))
        return;
    (void)in(f, GBF_MENU_DOWN);
    GBT_CHECK(t, in(f, GBF_MENU_ENTER) == GBF_MENU_NONE);
    GBT_CHECK(t, line_is(f, 0, "Options"));
    GBT_CHECK(t, selected_row(f) == 1);
    (void)in(f, GBF_MENU_DOWN);
    (void)in(f, GBF_MENU_DOWN);
    (void)in(f, GBF_MENU_DOWN);
    (void)in(f, GBF_MENU_DOWN);
    GBT_CHECK(t, in(f, GBF_MENU_ENTER) == GBF_MENU_NONE);
    GBT_CHECK(t, line_is(f, 0, "Deeper"));
    GBT_CHECK(t, in(f, GBF_MENU_BACK) == GBF_MENU_NONE);
    GBT_CHECK(t, line_is(f, 0, "Options"));
    GBT_CHECK(t, selected_row(f) == 5);
    GBT_CHECK(t, in(f, GBF_MENU_BACK) == GBF_MENU_NONE);
    GBT_CHECK(t, selected_row(f) == 2);
    GBT_CHECK(t, in(f, GBF_MENU_BACK) == GBF_MENU_CLOSED);
    GBT_CHECK(t, !f->menu.open);
    /* Opening again starts over on the first item. */
    gbf_menu_open(&f->menu);
    GBT_CHECK(t, line_is(f, 0, "gb-c"));
    GBT_CHECK(t, selected_row(f) == 1);
    free(f);
}

static void test_action_is_reported(gbt_ctx *t)
{
    fixture *f = new_fixture("", 20, 18);
    gbf_menu_event e;

    if (!GBT_CHECK(t, f != NULL))
        return;
    e = gbf_menu_input_event(&f->menu, GBF_MENU_ENTER);
    GBT_CHECK(t, e.result == GBF_MENU_DO);
    GBT_CHECK(t, e.id == ACT_RESUME);
    /* Left and right do nothing on an action. */
    GBT_CHECK(t, in(f, GBF_MENU_RIGHT) == GBF_MENU_NONE);
    free(f);
}

/* A choice cycles through its values both ways and wraps around, as
 * SameBoy's cycle_palette() and cycle_palette_backwards(); Enter steps
 * forward. Each change is written into the settings and reported. */
static void test_choice_cycles_and_wraps(gbt_ctx *t)
{
    fixture *f = new_fixture("palette = gbl\n", 20, 18);
    gbf_menu_event e;

    if (!GBT_CHECK(t, f != NULL))
        return;
    (void)in(f, GBF_MENU_DOWN);
    (void)in(f, GBF_MENU_ENTER);
    GBT_CHECK(t, line_is(f, 1, ">Palette       Teal"));
    e = gbf_menu_input_event(&f->menu, GBF_MENU_RIGHT);
    GBT_CHECK(t, e.result == GBF_MENU_CHANGED);
    GBT_CHECK(t, e.key != NULL && strcmp(e.key, "palette") == 0);
    GBT_CHECK(t,
              strcmp(gbf_settings_get(&f->settings, "palette"), "grey") == 0);
    GBT_CHECK(t, in(f, GBF_MENU_LEFT) == GBF_MENU_CHANGED);
    GBT_CHECK(t, strcmp(gbf_settings_get(&f->settings, "palette"), "gbl") == 0);
    GBT_CHECK(t, in(f, GBF_MENU_ENTER) == GBF_MENU_CHANGED);
    GBT_CHECK(t,
              strcmp(gbf_settings_get(&f->settings, "palette"), "grey") == 0);
    GBT_CHECK(t, line_is(f, 1, ">Palette       Grey"));
    free(f);
}

/* A value the file holds that the choice does not list shows its
 * fallback and cycles from it, as sdl/config.c reads it. */
static void test_choice_unknown_value_uses_fallback(gbt_ctx *t)
{
    fixture *f = new_fixture("palette = pink\n", 20, 18);

    if (!GBT_CHECK(t, f != NULL))
        return;
    (void)in(f, GBF_MENU_DOWN);
    (void)in(f, GBF_MENU_ENTER);
    GBT_CHECK(t, line_is(f, 1, ">Palette       Lime"));
    (void)in(f, GBF_MENU_RIGHT);
    GBT_CHECK(t, strcmp(gbf_settings_get(&f->settings, "palette"), "mgb") == 0);
    free(f);
}

/* A number moves by its step and stops at its ends (SameBoy's
 * increase_volume() and decrease_volume()); a step that changes nothing
 * reports nothing. A missing value shows its default. */
static void test_number_steps_and_stops(gbt_ctx *t)
{
    fixture *f = new_fixture("", 20, 18);

    if (!GBT_CHECK(t, f != NULL))
        return;
    (void)in(f, GBF_MENU_DOWN);
    (void)in(f, GBF_MENU_ENTER);
    (void)in(f, GBF_MENU_DOWN);
    GBT_CHECK(t, line_is(f, 2, ">Volume        100%"));
    GBT_CHECK(t, in(f, GBF_MENU_RIGHT) == GBF_MENU_NONE);
    GBT_CHECK(t, in(f, GBF_MENU_ENTER) == GBF_MENU_NONE);
    GBT_CHECK(t, in(f, GBF_MENU_LEFT) == GBF_MENU_CHANGED);
    GBT_CHECK(t,
              gbf_settings_get_int(&f->settings, "volume", -1, 0, 100) == 95);
    (void)gbf_settings_set_int(&f->settings, "volume", 3);
    GBT_CHECK(t, in(f, GBF_MENU_LEFT) == GBF_MENU_CHANGED);
    GBT_CHECK(t, gbf_settings_get_int(&f->settings, "volume", -1, 0, 100) == 0);
    GBT_CHECK(t, in(f, GBF_MENU_LEFT) == GBF_MENU_NONE);
    GBT_CHECK(t, line_is(f, 2, ">Volume          0%"));
    free(f);
}

/* Enter on a binding waits for the host's key; other inputs are ignored
 * meanwhile; binding writes it, cancelling keeps the old one; Clear
 * empties it. */
static void test_binding_capture(gbt_ctx *t)
{
    fixture *f = new_fixture("key.a = X\n", 20, 18);
    gbf_menu_event e;

    if (!GBT_CHECK(t, f != NULL))
        return;
    (void)in(f, GBF_MENU_DOWN);
    (void)in(f, GBF_MENU_ENTER);
    (void)in(f, GBF_MENU_DOWN);
    (void)in(f, GBF_MENU_DOWN);
    GBT_CHECK(t, line_is(f, 3, ">A                X"));
    e = gbf_menu_input_event(&f->menu, GBF_MENU_ENTER);
    GBT_CHECK(t, e.result == GBF_MENU_CAPTURE);
    GBT_CHECK(t, e.key != NULL && strcmp(e.key, "key.a") == 0);
    GBT_CHECK(t, line_is(f, 3, ">A              ..."));
    GBT_CHECK(t, in(f, GBF_MENU_BACK) == GBF_MENU_NONE);
    GBT_CHECK(t, f->menu.open);
    GBT_CHECK(t, f->menu.capturing != NULL);
    gbf_menu_cancel(&f->menu);
    GBT_CHECK(t, strcmp(gbf_settings_get(&f->settings, "key.a"), "X") == 0);
    (void)in(f, GBF_MENU_ENTER);
    e = gbf_menu_bind(&f->menu, "Mod+K");
    GBT_CHECK(t, e.result == GBF_MENU_CHANGED);
    GBT_CHECK(t, e.key != NULL && strcmp(e.key, "key.a") == 0);
    GBT_CHECK(t, f->menu.capturing == NULL);
    GBT_CHECK(t, strcmp(gbf_settings_get(&f->settings, "key.a"), "Mod+K") == 0);
    GBT_CHECK(t, in(f, GBF_MENU_CLEAR) == GBF_MENU_CHANGED);
    GBT_CHECK(t, strcmp(gbf_settings_get(&f->settings, "key.a"), "") == 0);
    GBT_CHECK(t, line_is(f, 3, ">A                -"));
    /* Binding with no capture under way changes nothing. */
    GBT_CHECK(t, gbf_menu_bind(&f->menu, "Y").result == GBF_MENU_NONE);
    GBT_CHECK(t, strcmp(gbf_settings_get(&f->settings, "key.a"), "") == 0);
    free(f);
}

/* Enter on a folder asks the host; the folder chosen is written; Clear
 * empties it. A long path keeps its end. */
static void test_folder(gbt_ctx *t)
{
    fixture *f = new_fixture("", 20, 18);
    gbf_menu_event e;

    if (!GBT_CHECK(t, f != NULL))
        return;
    (void)in(f, GBF_MENU_DOWN);
    (void)in(f, GBF_MENU_ENTER);
    (void)in(f, GBF_MENU_DOWN);
    (void)in(f, GBF_MENU_DOWN);
    (void)in(f, GBF_MENU_DOWN);
    GBT_CHECK(t, line_is(f, 4, ">Saves   Beside ROM"));
    e = gbf_menu_input_event(&f->menu, GBF_MENU_ENTER);
    GBT_CHECK(t, e.result == GBF_MENU_ASK_FOLDER);
    GBT_CHECK(t, e.key != NULL && strcmp(e.key, "saves_dir") == 0);
    e = gbf_menu_set_folder(&f->menu, "saves_dir", "/home/me/games/saves");
    GBT_CHECK(t, e.result == GBF_MENU_CHANGED);
    /* Selected, a value too long scrolls from its start (test_marquee_
     * value); not selected, it keeps its end after "...". */
    GBT_CHECK(t, line_is(f, 4, ">Saves  /home/me/ga"));
    (void)in(f, GBF_MENU_UP);
    GBT_CHECK(t, line_is(f, 4, " Saves  ...es/saves"));
    (void)in(f, GBF_MENU_DOWN);
    GBT_CHECK(t, in(f, GBF_MENU_CLEAR) == GBF_MENU_CHANGED);
    GBT_CHECK(t, strcmp(gbf_settings_get(&f->settings, "saves_dir"), "") == 0);
    /* A folder that the file cannot hold changes nothing. */
    GBT_CHECK(t, gbf_menu_set_folder(&f->menu, "saves_dir", "a\nb").result
                     == GBF_MENU_NONE);
    free(f);
}

/* The recent ROMs show their file names, newest first; the ones the file
 * lacks are not shown; Enter opens the path. */
static void test_recent(gbt_ctx *t)
{
    fixture *f = new_fixture("recent.1 = /roms/zelda.gb\n"
                             "recent.2 = C:\\roms\\tetris.gb\n",
                             20, 18);
    gbf_menu_event e;

    if (!GBT_CHECK(t, f != NULL))
        return;
    (void)in(f, GBF_MENU_DOWN);
    (void)in(f, GBF_MENU_DOWN);
    (void)in(f, GBF_MENU_ENTER);
    GBT_CHECK(t, line_is(f, 1, ">zelda.gb"));
    GBT_CHECK(t, line_is(f, 2, " tetris.gb"));
    GBT_CHECK(t, line_is(f, 3, ""));
    /* Wrapping skips the hidden third: up from the first is tetris. */
    (void)in(f, GBF_MENU_UP);
    GBT_CHECK(t, selected_row(f) == 2);
    (void)in(f, GBF_MENU_DOWN);
    GBT_CHECK(t, selected_row(f) == 1);
    (void)in(f, GBF_MENU_DOWN);
    GBT_CHECK(t, selected_row(f) == 2);
    e = gbf_menu_input_event(&f->menu, GBF_MENU_ENTER);
    GBT_CHECK(t, e.result == GBF_MENU_OPEN);
    GBT_CHECK(t, e.path != NULL && strcmp(e.path, "C:\\roms\\tetris.gb") == 0);
    free(f);
}

/* Row shows name from offset, in the 18 columns a 20-column line has for
 * it, marked selected on row 1. */
static int shows_from(const fixture *f, unsigned row, const char *name,
                      unsigned offset)
{
    char want[GBF_MENU_WIDTH + 2];

    (void)snprintf(want, sizeof want, "%c%.18s", row == 1u ? '>' : ' ',
                   name + offset);
    return line_is(f, row, want);
}

/* A selected name too long for its line scrolls through, as a marquee:
 * it holds at its start, moves one column every step, holds at its end
 * and starts again; the other lines keep their start, and any input
 * takes the selected one back to its start (menu.h). */
static void test_marquee(gbt_ctx *t)
{
    static const char name[] = "Legend of Zelda, The - Link's Awakening.gb";
    const unsigned last = (unsigned)strlen(name) - 18u;
    fixture *f = new_fixture("recent.1 = /roms/Legend of Zelda, The - "
                             "Link's Awakening.gb\n"
                             "recent.2 = /roms/Legend of Zelda, The - "
                             "Link's Awakening.gb\n"
                             "recent.3 = /roms/tetris.gb\n",
                             20, 18);

    if (!GBT_CHECK(t, f != NULL))
        return;
    (void)in(f, GBF_MENU_DOWN);
    (void)in(f, GBF_MENU_DOWN);
    (void)in(f, GBF_MENU_ENTER);
    GBT_CHECK(t, shows_from(f, 1, name, 0));
    gbf_menu_advance(&f->menu, GBF_MENU_MARQUEE_HOLD_MS - 1u);
    GBT_CHECK(t, shows_from(f, 1, name, 0));
    gbf_menu_advance(&f->menu, 1u);
    GBT_CHECK(t, shows_from(f, 1, name, 1));
    GBT_CHECK(t, shows_from(f, 2, name, 0));
    gbf_menu_advance(&f->menu, GBF_MENU_MARQUEE_STEP_MS);
    GBT_CHECK(t, shows_from(f, 1, name, 2));
    gbf_menu_advance(&f->menu, (last - 2u) * GBF_MENU_MARQUEE_STEP_MS);
    GBT_CHECK(t, shows_from(f, 1, name, last));
    gbf_menu_advance(&f->menu, GBF_MENU_MARQUEE_HOLD_MS - 1u);
    GBT_CHECK(t, shows_from(f, 1, name, last));
    gbf_menu_advance(&f->menu, 1u);
    GBT_CHECK(t, shows_from(f, 1, name, 0));
    gbf_menu_advance(&f->menu, GBF_MENU_MARQUEE_HOLD_MS);
    GBT_CHECK(t, shows_from(f, 1, name, 1));
    (void)in(f, GBF_MENU_DOWN);
    GBT_CHECK(t, line_is(f, 1, " Legend of Zelda, T"));
    GBT_CHECK(t, line_is(f, 2, ">Legend of Zelda, T"));
    (void)in(f, GBF_MENU_DOWN);
    gbf_menu_advance(&f->menu, 60000u);
    GBT_CHECK(t, line_is(f, 3, ">tetris.gb"));
    free(f);
}

/* Opening the menu takes the marquee back to its start, as any input
 * does (menu.h): a first page whose first item is a long name shows it
 * from its start again, with no input after the opening. */
static const gbf_menu_item recent_first_items[] = {
    {.kind = GBF_MENU_RECENT, .label = "", .id = 1},
};

static const gbf_menu_page recent_first_pages[] = {
    {"Recent ROMs", recent_first_items, 1}};

static void test_marquee_restarts_on_opening(gbt_ctx *t)
{
    static const char name[] = "Legend of Zelda, The - Link's Awakening.gb";
    static const char text[] = "recent.1 = /roms/Legend of Zelda, The - "
                               "Link's Awakening.gb\n";
    fixture *f = malloc(sizeof *f);

    if (!GBT_CHECK(t, f != NULL))
        return;
    (void)gbf_settings_parse(&f->settings, text, strlen(text));
    gbf_menu_init(&f->menu, recent_first_pages, 1, &f->settings, NULL, NULL, 20,
                  18);
    gbf_menu_open(&f->menu);
    gbf_menu_advance(&f->menu,
                     GBF_MENU_MARQUEE_HOLD_MS + 3u * GBF_MENU_MARQUEE_STEP_MS);
    GBT_CHECK(t, shows_from(f, 1, name, 4));
    gbf_menu_close(&f->menu);
    gbf_menu_open(&f->menu);
    GBT_CHECK(t, shows_from(f, 1, name, 0));
    gbf_menu_advance(&f->menu, GBF_MENU_MARQUEE_HOLD_MS);
    GBT_CHECK(t, shows_from(f, 1, name, 1));
    free(f);
}

/* On the selected line only what does not fit scrolls: a value too long
 * for the room after its label scrolls and its label stays; a label too
 * long to leave room for its value is cut, not scrolled; the lines not
 * selected keep a long value's end after "..." (menu.h). */
static const gbf_menu_item long_items[] = {
    {.kind = GBF_MENU_FOLDER, .label = "Saves", .key = "saves_dir"},
    {.kind = GBF_MENU_FOLDER,
     .label = "A label far too long",
     .key = "boot_rom_dir"},
};

static const gbf_menu_page long_pages[] = {{"Long", long_items, 2}};

static void test_marquee_value(gbt_ctx *t)
{
    static const char text[] = "saves_dir = /home/me/games/saves\n"
                               "boot_rom_dir = /home/me/bootrom\n";
    fixture *f = malloc(sizeof *f);

    if (!GBT_CHECK(t, f != NULL))
        return;
    (void)gbf_settings_parse(&f->settings, text, strlen(text));
    gbf_menu_init(&f->menu, long_pages, 1, &f->settings, NULL, NULL, 20, 18);
    gbf_menu_open(&f->menu);
    GBT_CHECK(t, line_is(f, 1, ">Saves  /home/me/ga"));
    GBT_CHECK(t, line_is(f, 2, " A label far too lo"));
    gbf_menu_advance(&f->menu, GBF_MENU_MARQUEE_HOLD_MS);
    GBT_CHECK(t, line_is(f, 1, ">Saves  home/me/gam"));
    gbf_menu_advance(&f->menu, 8u * GBF_MENU_MARQUEE_STEP_MS);
    GBT_CHECK(t, line_is(f, 1, ">Saves  games/saves"));
    gbf_menu_advance(&f->menu, GBF_MENU_MARQUEE_HOLD_MS - 1u);
    GBT_CHECK(t, line_is(f, 1, ">Saves  games/saves"));
    gbf_menu_advance(&f->menu, 1u);
    GBT_CHECK(t, line_is(f, 1, ">Saves  /home/me/ga"));
    (void)in(f, GBF_MENU_DOWN);
    GBT_CHECK(t, line_is(f, 1, " Saves  ...es/saves"));
    GBT_CHECK(t, line_is(f, 2, ">A label far too lo"));
    gbf_menu_advance(&f->menu,
                     GBF_MENU_MARQUEE_HOLD_MS + 4u * GBF_MENU_MARQUEE_STEP_MS);
    GBT_CHECK(t, line_is(f, 1, " Saves  ...es/saves"));
    GBT_CHECK(t, line_is(f, 2, ">A label far too lo"));
    free(f);
}

/* The marquee and the cuts count code points, not bytes, as SDL draws
 * one glyph per UTF-8 code point (SDL_RenderDebugText(), SDL_StepUTF8()):
 * a two-byte character ("\xC3\xA9", e acute) takes one column, a line
 * never starts or ends in the middle of it, and every step moves one
 * glyph (menu.h). */
static const gbf_menu_item utf8_items[] = {
    {.kind = GBF_MENU_RECENT, .label = "", .id = 1},
    {.kind = GBF_MENU_RECENT, .label = "", .id = 2},
    {.kind = GBF_MENU_FOLDER, .label = "Saves", .key = "saves_dir"},
    {.kind = GBF_MENU_RECENT, .label = "", .id = 3},
};

static const gbf_menu_page utf8_pages[] = {{"Recent ROMs", utf8_items, 4}};

static void test_marquee_utf8(gbt_ctx *t)
{
    static const char text[] =
        "recent.1 = /roms/Pok\xC3\xA9mon Pinball (Europe) (Rumble).gb\n"
        "recent.2 = /roms/Pok\xC3\xA9mon Pinball (Europe) (Rumble).gb\n"
        "saves_dir = /juegos/Pok\xC3\xA9mon/saves\n";
    fixture *f = malloc(sizeof *f);

    if (!GBT_CHECK(t, f != NULL))
        return;
    (void)gbf_settings_parse(&f->settings, text, strlen(text));
    gbf_menu_init(&f->menu, utf8_pages, 1, &f->settings, NULL, NULL, 20, 18);
    gbf_menu_open(&f->menu);
    GBT_CHECK(t, line_is(f, 1, ">Pok\xC3\xA9mon Pinball (E"));
    GBT_CHECK(t, line_is(f, 2, " Pok\xC3\xA9mon Pinball (E"));
    gbf_menu_advance(&f->menu,
                     GBF_MENU_MARQUEE_HOLD_MS + 2u * GBF_MENU_MARQUEE_STEP_MS);
    GBT_CHECK(t, line_is(f, 1, ">\xC3\xA9mon Pinball (Euro"));
    gbf_menu_advance(&f->menu, GBF_MENU_MARQUEE_STEP_MS);
    GBT_CHECK(t, line_is(f, 1, ">mon Pinball (Europ"));
    /* 36 code points in 18 columns: the end shows at the 18th step and
     * holds there. */
    gbf_menu_advance(&f->menu, 14u * GBF_MENU_MARQUEE_STEP_MS);
    GBT_CHECK(t, line_is(f, 1, ">urope) (Rumble).gb"));
    gbf_menu_advance(&f->menu, GBF_MENU_MARQUEE_HOLD_MS - 1u);
    GBT_CHECK(t, line_is(f, 1, ">urope) (Rumble).gb"));
    gbf_menu_advance(&f->menu, 1u);
    GBT_CHECK(t, line_is(f, 1, ">Pok\xC3\xA9mon Pinball (E"));
    /* A value: 21 code points in the 11 columns after "Saves". */
    GBT_CHECK(t, line_is(f, 3, " Saves  ...on/saves"));
    (void)in(f, GBF_MENU_DOWN);
    (void)in(f, GBF_MENU_DOWN);
    GBT_CHECK(t, line_is(f, 3, ">Saves  /juegos/Pok"));
    gbf_menu_advance(&f->menu,
                     GBF_MENU_MARQUEE_HOLD_MS + 8u * GBF_MENU_MARQUEE_STEP_MS);
    GBT_CHECK(t, line_is(f, 3, ">Saves  ok\xC3\xA9mon/save"));
    gbf_menu_advance(&f->menu, GBF_MENU_MARQUEE_STEP_MS);
    GBT_CHECK(t, line_is(f, 3, ">Saves  k\xC3\xA9mon/saves"));
    gbf_menu_advance(&f->menu, GBF_MENU_MARQUEE_HOLD_MS - 1u);
    GBT_CHECK(t, line_is(f, 3, ">Saves  k\xC3\xA9mon/saves"));
    free(f);
}

/* Malformed UTF-8 takes a column per byte, as SDL_StepUTF8() gives
 * U+FFFD for each: a lead byte claims only the continuation bytes its
 * value announces, so a column never holds more than 4 bytes and a
 * line stays within GBF_MENU_LINE_SIZE (under ASan, an unbounded run of
 * continuation bytes overflowed it). */
static void test_malformed_utf8(gbt_ctx *t)
{
    char text[600];
    char want[GBF_MENU_LINE_SIZE];
    size_t at;
    fixture *f = malloc(sizeof *f);

    if (!GBT_CHECK(t, f != NULL))
        return;
    at = (size_t)snprintf(text, sizeof text, "recent.1 = /roms/A\xC3");
    memset(text + at, 0x80, 400);
    at += 400;
    (void)snprintf(text + at, sizeof text - at,
                   "B.gb\nrecent.2 = /roms/\x80Zelda.gb\n"
                   "recent.3 = /roms/\xC0\x80\xE0\x80\x80\xED\xA0\x80"
                   "abcdefghijk.gb\n");
    (void)gbf_settings_parse(&f->settings, text, strlen(text));
    gbf_menu_init(&f->menu, utf8_pages, 1, &f->settings, NULL, NULL, 20, 18);
    gbf_menu_open(&f->menu);
    /* "A", then U+00C0 (\xC3\x80), then one column per stray \x80. */
    at = (size_t)snprintf(want, sizeof want, ">A\xC3\x80");
    memset(want + at, 0x80, 16);
    want[at + 16u] = '\0';
    GBT_CHECK(t, line_is(f, 1, want));
    GBT_CHECK(t, line_is(f, 2, " \x80Zelda.gb"));
    /* Overlong forms (C0 80, E0 80 80) and a surrogate (ED A0 80) take a
     * column per byte, as SDL draws U+FFFD for each: 22 columns, cut at
     * 18, where counting them as 3 code points would show all 17. */
    GBT_CHECK(t, line_is(f, 4,
                         " \xC0\x80\xE0\x80\x80\xED\xA0\x80"
                         "abcdefghij"));
    free(f);
}

/* A page with nothing to show says so and Enter does nothing. */
static void test_empty_page(gbt_ctx *t)
{
    fixture *f = new_fixture("", 20, 18);

    if (!GBT_CHECK(t, f != NULL))
        return;
    (void)in(f, GBF_MENU_DOWN);
    (void)in(f, GBF_MENU_DOWN);
    (void)in(f, GBF_MENU_ENTER);
    GBT_CHECK(t, line_is(f, 1, " (empty)"));
    GBT_CHECK(t, selected_row(f) == -1);
    GBT_CHECK(t, in(f, GBF_MENU_ENTER) == GBF_MENU_NONE);
    GBT_CHECK(t, in(f, GBF_MENU_DOWN) == GBF_MENU_NONE);
    GBT_CHECK(t, in(f, GBF_MENU_BACK) == GBF_MENU_NONE);
    GBT_CHECK(t, line_is(f, 0, "gb-c"));
    free(f);
}

/* With fewer rows than items the page scrolls to keep the selection in
 * view, both ways. */
static void test_scrolls(gbt_ctx *t)
{
    fixture *f = new_fixture("", 20, 3);

    if (!GBT_CHECK(t, f != NULL))
        return;
    GBT_CHECK(t, line_is(f, 1, ">Resume"));
    GBT_CHECK(t, line_is(f, 2, " Options          >"));
    (void)in(f, GBF_MENU_DOWN);
    (void)in(f, GBF_MENU_DOWN);
    GBT_CHECK(t, line_is(f, 1, " Options          >"));
    GBT_CHECK(t, line_is(f, 2, ">Recent ROMs      >"));
    (void)in(f, GBF_MENU_DOWN);
    GBT_CHECK(t, line_is(f, 2, ">Background   Shown"));
    (void)in(f, GBF_MENU_UP);
    (void)in(f, GBF_MENU_UP);
    (void)in(f, GBF_MENU_UP);
    GBT_CHECK(t, line_is(f, 1, ">Resume"));
    /* A wrap scrolls too: up from the first shows the last. */
    (void)in(f, GBF_MENU_UP);
    GBT_CHECK(t, line_is(f, 2, ">Background   Shown"));
    (void)in(f, GBF_MENU_DOWN);
    GBT_CHECK(t, line_is(f, 1, ">Resume"));
    free(f);
}

/* Inputs to a closed menu do nothing. */
static void test_closed_menu_ignores_input(gbt_ctx *t)
{
    fixture *f = new_fixture("", 20, 18);

    if (!GBT_CHECK(t, f != NULL))
        return;
    gbf_menu_close(&f->menu);
    GBT_CHECK(t, in(f, GBF_MENU_ENTER) == GBF_MENU_NONE);
    GBT_CHECK(t, !f->menu.open);
    free(f);
}

/* Pages that open themselves stop opening at GBF_MENU_DEPTH, and Back
 * still walks back to the first page and closes. */
static void test_depth_is_bounded(gbt_ctx *t)
{
    static const gbf_menu_item loop_items[] = {
        {.kind = GBF_MENU_PAGE, .label = "Again", .page = 0},
    };
    static const gbf_menu_page loop_pages[] = {{"Loop", loop_items, 1}};
    gbf_settings *s = malloc(sizeof *s);
    gbf_menu m;
    unsigned i;

    if (!GBT_CHECK(t, s != NULL))
        return;
    gbf_settings_init(s);
    gbf_menu_init(&m, loop_pages, 1, s, NULL, NULL, 20, 18);
    gbf_menu_open(&m);
    for (i = 0; i < 2u * GBF_MENU_DEPTH; i++)
        (void)gbf_menu_input_event(&m, GBF_MENU_ENTER);
    GBT_CHECK(t, m.depth == GBF_MENU_DEPTH - 1u);
    for (i = 0; i + 1u < GBF_MENU_DEPTH; i++)
        GBT_CHECK(t, gbf_menu_input_event(&m, GBF_MENU_BACK).result
                         == GBF_MENU_NONE);
    GBT_CHECK(t, gbf_menu_input_event(&m, GBF_MENU_BACK).result
                     == GBF_MENU_CLOSED);
    free(s);
}

/* The width is kept between 4 and GBF_MENU_WIDTH columns and the rows at
 * 2 or more, so a line never overruns its buffer; a choice with no
 * values shows nothing and changes nothing. */
static void test_sizes_are_bounded(gbt_ctx *t)
{
    static const gbf_menu_item items[] = {
        {.kind = GBF_MENU_CHOICE, .label = "Empty", .key = "x", .count = 0},
    };
    static const gbf_menu_page one[] = {{"A title longer than forty "
                                         "columns, to be cut",
                                         items, 1}};
    gbf_settings *s = malloc(sizeof *s);
    gbf_menu m;
    char out[GBF_MENU_LINE_SIZE];

    if (!GBT_CHECK(t, s != NULL))
        return;
    gbf_settings_init(s);
    gbf_menu_init(&m, one, 1, s, NULL, NULL, 1, 0);
    GBT_CHECK(t, m.width == 4u && m.rows == 2u);
    gbf_menu_open(&m);
    (void)gbf_menu_line(&m, 0, out);
    GBT_CHECK(t, strcmp(out, "A t") == 0);
    (void)gbf_menu_line(&m, 1, out);
    GBT_CHECK(t, strcmp(out, ">Em") == 0);
    gbf_menu_init(&m, one, 1, s, NULL, NULL, 200, 18);
    GBT_CHECK(t, m.width == GBF_MENU_WIDTH);
    gbf_menu_open(&m);
    (void)gbf_menu_line(&m, 0, out);
    GBT_CHECK(t, strlen(out) == GBF_MENU_WIDTH - 1u);
    (void)gbf_menu_line(&m, 1, out);
    GBT_CHECK(t, strcmp(out, ">Empty") == 0);
    GBT_CHECK(t,
              gbf_menu_input_event(&m, GBF_MENU_RIGHT).result == GBF_MENU_NONE);
    GBT_CHECK(t, gbf_settings_get(s, "x") == NULL);
    free(s);
}

/* A gamepad button in the menu, as SameBoy's (SDL/gui.c:2531-2539): the
 * button bound to the Game Boy's A enters, those bound to B and to the
 * menu action go back, and no other button does either, whatever its
 * position. Buttons are numbers here, as SDL's; -1 is unbound. */
enum {
    SOUTH = 0,
    EAST = 1,
    WEST = 2,
    NORTH = 3,
    BACK = 4,
    GUIDE = 5,
    START = 6
};

static void test_pad_buttons_follow_the_bindings(gbt_ctx *t)
{
    gbf_menu_pad xbox = {SOUTH, EAST, GUIDE, -1};
    gbf_menu_pad nintendo = {EAST, SOUTH, GUIDE, -1};
    gbf_menu_pad no_menu = {NORTH, WEST, -1, -1};
    gbf_menu_pad none = {-1, -1, -1, -1};
    gbf_menu_pad shared = {NORTH, NORTH, NORTH, NORTH};
    gbf_menu_input in = GBF_MENU_UP;

    /* The default layout: south enters, east and the menu go back. */
    GBT_CHECK(t,
              gbf_menu_pad_button(&xbox, SOUTH, &in) && in == GBF_MENU_ENTER);
    GBT_CHECK(t, gbf_menu_pad_button(&xbox, EAST, &in) && in == GBF_MENU_BACK);
    GBT_CHECK(t, gbf_menu_pad_button(&xbox, GUIDE, &in) && in == GBF_MENU_BACK);
    /* A and B swapped: the bindings decide, not the positions. */
    GBT_CHECK(t, gbf_menu_pad_button(&nintendo, EAST, &in)
                     && in == GBF_MENU_ENTER);
    GBT_CHECK(t, gbf_menu_pad_button(&nintendo, SOUTH, &in)
                     && in == GBF_MENU_BACK);
    /* Start does nothing in the menu, as in SameBoy's. */
    GBT_CHECK(t, !gbf_menu_pad_button(&xbox, START, &in));
    /* South and east do nothing when bound to neither A nor B. */
    GBT_CHECK(t, gbf_menu_pad_button(&no_menu, NORTH, &in)
                     && in == GBF_MENU_ENTER);
    GBT_CHECK(t,
              gbf_menu_pad_button(&no_menu, WEST, &in) && in == GBF_MENU_BACK);
    GBT_CHECK(t, !gbf_menu_pad_button(&no_menu, SOUTH, &in));
    GBT_CHECK(t, !gbf_menu_pad_button(&no_menu, EAST, &in));
    /* Nothing bound: no button acts, and an unbound -1 never matches. */
    GBT_CHECK(t, !gbf_menu_pad_button(&none, SOUTH, &in));
    GBT_CHECK(t, !gbf_menu_pad_button(&none, -1, &in));
    GBT_CHECK(t, !gbf_menu_pad_button(&xbox, BACK, &in));
    /* One button bound to A, B and the menu: A comes first. */
    GBT_CHECK(t,
              gbf_menu_pad_button(&shared, NORTH, &in) && in == GBF_MENU_ENTER);
}

/* The button bound to the Game Boy's Select clears a binding or a folder,
 * as Backspace does on the keyboard, so a gamepad alone can empty one
 * (maintainer's request, 2026-12-11). A, B and the menu come first. */
static void test_pad_select_clears(gbt_ctx *t)
{
    gbf_menu_pad xbox = {SOUTH, EAST, GUIDE, BACK};
    gbf_menu_pad on_a = {SOUTH, EAST, GUIDE, SOUTH};
    gbf_menu_pad on_b = {SOUTH, EAST, GUIDE, EAST};
    gbf_menu_input in = GBF_MENU_UP;

    GBT_CHECK(t, gbf_menu_pad_button(&xbox, BACK, &in) && in == GBF_MENU_CLEAR);
    GBT_CHECK(t, !gbf_menu_pad_button(&xbox, START, &in));
    GBT_CHECK(t,
              gbf_menu_pad_button(&on_a, SOUTH, &in) && in == GBF_MENU_ENTER);
    GBT_CHECK(t, gbf_menu_pad_button(&on_b, EAST, &in) && in == GBF_MENU_BACK);
}

static void test_selected_key(gbt_ctx *t)
{
    fixture *f = new_fixture("", 20, 18);

    if (!GBT_CHECK(t, f != NULL))
        return;
    GBT_CHECK(t, gbf_menu_selected_key(&f->menu) == NULL); /* a page */
    (void)in(f, GBF_MENU_DOWN);
    (void)in(f, GBF_MENU_ENTER);
    (void)in(f, GBF_MENU_DOWN);
    (void)in(f, GBF_MENU_DOWN);
    GBT_CHECK(t, gbf_menu_selected_key(&f->menu) != NULL
                     && strcmp(gbf_menu_selected_key(&f->menu), "key.a") == 0);
    gbf_menu_close(&f->menu);
    GBT_CHECK(t, gbf_menu_selected_key(&f->menu) == NULL);
    free(f);
}

/* SameBoy's thresholds (SDL/main.c, JOYSTICK_HIGH 0x4000, JOYSTICK_LOW
 * 0x3000), each edge one step off. */
static void test_pad_trigger_hysteresis(gbt_ctx *t)
{
    unsigned char pressed = 0;

    GBT_CHECK(t, !gbf_pad_trigger(&pressed, 0x4000) && !pressed);
    GBT_CHECK(t, gbf_pad_trigger(&pressed, 0x4001) && pressed);
    GBT_CHECK(t, !gbf_pad_trigger(&pressed, 32767) && pressed);
    GBT_CHECK(t, !gbf_pad_trigger(&pressed, 0x3000) && pressed);
    GBT_CHECK(t, gbf_pad_trigger(&pressed, 0x2FFF) && !pressed);
    GBT_CHECK(t, !gbf_pad_trigger(&pressed, 0x3800) && !pressed);
    GBT_CHECK(t, !gbf_pad_trigger(&pressed, 0) && !pressed);
}

/* The players' setting (docs/research/phase-14.md, the addendum of D12,
 * A7). Devices: 0 the keyboard, 1 to 4 the gamepads. */
static const uint8_t all_auto[GBF_PLAYERS] = {
    GBF_CONTROL_AUTO, GBF_CONTROL_AUTO, GBF_CONTROL_AUTO, GBF_CONTROL_AUTO};

/* Auto with no cable is phase 13's rule: a gamepad past the first plays
 * as its own controller only while the SGB game reads that many (D23). */
static void test_auto_alone_is_the_sgb_rule(gbt_ctx *t)
{
    unsigned pad;

    GBT_CHECK(t, gbf_player_of(all_auto, 0, 0, 0, 4) == 0u);
    for (pad = 0; pad < 4u; pad++) {
        GBT_CHECK(t, gbf_player_of(all_auto, pad + 1u, 0, 0, 1) == 0u);
        GBT_CHECK(t, gbf_player_of(all_auto, pad + 1u, 0, 0, 2)
                         == (pad < 2u ? pad : 0u));
        GBT_CHECK(t, gbf_player_of(all_auto, pad + 1u, 0, 0, 4) == pad);
    }
    GBT_CHECK(t, gbf_player_of(all_auto, 4, 0, 0, 0) == 0u);
    /* The focus means nothing with one console. */
    GBT_CHECK(t, gbf_player_of(all_auto, 0, 0, 1, 1) == 0u);
}

/* Auto with the cable: the keyboard and the first gamepad play the
 * focused console; the second gamepad always console 2, also when an
 * SGB2's game reads several controllers (the maintainer's decision,
 * 2026-12-15); the third and fourth follow the focus. */
static void test_auto_linked_follows_the_focus(gbt_ctx *t)
{
    unsigned focus, players;

    for (focus = 0; focus < 2u; focus++) {
        for (players = 1; players <= 4u; players *= 2u) {
            GBT_CHECK(t,
                      gbf_player_of(all_auto, 0, 1, focus, players) == focus);
            GBT_CHECK(t,
                      gbf_player_of(all_auto, 1, 1, focus, players) == focus);
            GBT_CHECK(t, gbf_player_of(all_auto, 2, 1, focus, players) == 1u);
            GBT_CHECK(t,
                      gbf_player_of(all_auto, 3, 1, focus, players) == focus);
            GBT_CHECK(t,
                      gbf_player_of(all_auto, 4, 1, focus, players) == focus);
        }
    }
}

/* Auto with the Four Player Adapter: gamepad N plays player N whichever
 * console is active, the keyboard the active one, and a named device its
 * player (the maintainer's decision, 2026-12-27; docs/research/
 * phase-17.md, B3). Each player has a console, at its first controller. */
static void test_auto_on_the_adapter_is_a_gamepad_each(gbt_ctx *t)
{
    static const uint8_t named[GBF_PLAYERS] = {
        GBF_CONTROL_AUTO, GBF_CONTROL_PAD1 + 3, GBF_CONTROL_KEYBOARD,
        GBF_CONTROL_AUTO};
    unsigned active, pad;

    for (active = 0; active < 4u; active++) {
        GBT_CHECK(t, gbf_player_of(all_auto, 0, GBF_JOIN_ADAPTER, active, 1)
                         == active);
        for (pad = 0; pad < 4u; pad++)
            GBT_CHECK(t, gbf_player_of(all_auto, pad + 1u, GBF_JOIN_ADAPTER,
                                       active, 4)
                             == pad);
        GBT_CHECK(t,
                  gbf_player_of(named, 0, GBF_JOIN_ADAPTER, active, 1) == 2u);
        GBT_CHECK(t,
                  gbf_player_of(named, 4, GBF_JOIN_ADAPTER, active, 1) == 1u);
        GBT_CHECK(t,
                  gbf_player_of(named, 2, GBF_JOIN_ADAPTER, active, 1) == 1u);
        GBT_CHECK(t, gbf_player_console(active, GBF_JOIN_ADAPTER, 1) == active);
        GBT_CHECK(t, gbf_player_controller(active, GBF_JOIN_ADAPTER) == 0u);
    }
}

/* A device named for a player plays it whatever the focus and the
 * game, and no longer plays by Auto; the others still do. Named for two
 * players, it plays the first. */
static void test_a_named_device_plays_its_player(gbt_ctx *t)
{
    uint8_t control[GBF_PLAYERS] = {GBF_CONTROL_AUTO, GBF_CONTROL_KEYBOARD,
                                    GBF_CONTROL_AUTO, GBF_CONTROL_PAD1 + 1};

    GBT_CHECK(t, gbf_player_of(control, 0, 1, 0, 1) == 1u);
    GBT_CHECK(t, gbf_player_of(control, 0, 0, 0, 1) == 1u);
    GBT_CHECK(t, gbf_player_of(control, 2, 1, 0, 1) == 3u);
    GBT_CHECK(t, gbf_player_of(control, 1, 1, 0, 1) == 0u);
    GBT_CHECK(t, gbf_player_of(control, 1, 1, 1, 1) == 1u);
    control[0] = GBF_CONTROL_KEYBOARD;
    GBT_CHECK(t, gbf_player_of(control, 0, 1, 1, 1) == 0u);
}

/* Where a player sits: alone, at the controller of its number; with
 * the cable, players 1 and 2 at the two consoles, and 3 and 4 at the
 * second and third controllers of the console that is an SGB2. */
static void test_player_seats(gbt_ctx *t)
{
    unsigned p;

    for (p = 0; p < GBF_PLAYERS; p++) {
        GBT_CHECK(t, gbf_player_console(p, 0, 1) == 0u);
        GBT_CHECK(t, gbf_player_controller(p, 0) == p);
    }
    GBT_CHECK(t, gbf_player_console(0, 1, 1) == 0u);
    GBT_CHECK(t, gbf_player_console(1, 1, 0) == 1u);
    GBT_CHECK(t, gbf_player_console(2, 1, 0) == 0u);
    GBT_CHECK(t, gbf_player_console(3, 1, 1) == 1u);
    GBT_CHECK(t, gbf_player_controller(0, 1) == 0u);
    GBT_CHECK(t, gbf_player_controller(1, 1) == 0u);
    GBT_CHECK(t, gbf_player_controller(2, 1) == 1u);
    GBT_CHECK(t, gbf_player_controller(3, 1) == 2u);
}

int main(void)
{
    static const gbt_case cases[] = {
        {"selection wraps at both ends", test_selection_wraps_at_both_ends},
        {"lines", test_lines},
        {"pages and back", test_pages_and_back},
        {"action is reported", test_action_is_reported},
        {"choice cycles and wraps", test_choice_cycles_and_wraps},
        {"choice unknown value uses fallback",
         test_choice_unknown_value_uses_fallback},
        {"number steps and stops", test_number_steps_and_stops},
        {"binding capture", test_binding_capture},
        {"folder", test_folder},
        {"recent", test_recent},
        {"marquee", test_marquee},
        {"marquee restarts on opening", test_marquee_restarts_on_opening},
        {"marquee value", test_marquee_value},
        {"marquee utf8", test_marquee_utf8},
        {"malformed utf8", test_malformed_utf8},
        {"empty page", test_empty_page},
        {"scrolls", test_scrolls},
        {"closed menu ignores input", test_closed_menu_ignores_input},
        {"depth is bounded", test_depth_is_bounded},
        {"sizes are bounded", test_sizes_are_bounded},
        {"pad buttons follow the bindings",
         test_pad_buttons_follow_the_bindings},
        {"pad select clears", test_pad_select_clears},
        {"selected key", test_selected_key},
        {"pad trigger hysteresis", test_pad_trigger_hysteresis},
        {"auto alone is the SGB's rule (phase 13, D23)",
         test_auto_alone_is_the_sgb_rule},
        {"auto linked follows the focus", test_auto_linked_follows_the_focus},
        {"Auto on the adapter is a gamepad each",
         test_auto_on_the_adapter_is_a_gamepad_each},
        {"a named device plays its player",
         test_a_named_device_plays_its_player},
        {"player seats", test_player_seats},
    };
    return gbt_run(cases, GBT_COUNT(cases));
}
