/*
 * menu.c - the menu drawn over the picture (app.h; docs/research/
 * phase-9.md, D7, D13, D30).
 *
 * Its pages and items are the tables below; moving through them and
 * changing options is the loop's menu with no SDL (../loop/menu.h),
 * which writes the settings file's lines; config.c reads them back and
 * applies them. The pages follow SameBoy's SDL menu (SDL/gui.c): its
 * paused menu's Resume, Open ROM, Options and Quit (gui.c:928-939), and
 * options split into video, sound, emulation, keyboard and gamepad
 * pages. A page of recent ROMs, one of the debug switches and the Reset
 * item are gb-c's (D13, D2): SameBoy resets only with its Mod+R hotkey
 * (gui.c:89). Reset stands just above Quit, away from what is chosen
 * often, so it is not pressed by mistake (the maintainer's choice).
 *
 * Opening it (Escape, always, as SameBoy's, or the menu key or button)
 * pauses the
 * loop, lets go of every key and button held and writes the .sav, as a
 * pause does (SDL/main.c:590-595); closing it resumes, unless the player
 * was paused before and closed it with Back or Escape: Resume and Reset
 * lift that pause too.
 *
 * Input, as SameBoy's run_gui(): the arrows, Return and Escape, and the
 * keys bound to the Game Boy's buttons (the D-pad moves, A and Start
 * enter, B goes back), unless a modifier is held, and never in place of
 * the arrows, Return or Escape; on a gamepad the D-pad and the left stick
 * move, the button bound to A enters and those bound to B and to the
 * menu go back, whatever their position (SDL/gui.c:2531-2539; Start does
 * nothing there, as in SameBoy). The menu's own key goes back too. Backspace
 * and Delete clear a binding or a folder, and so does the gamepad button
 * bound to Select (gb-c's: a gamepad has no Delete key), but for the
 * gamepad's own A, B and menu bindings, which only the keyboard clears.
 *
 * A binding waits for the next key (with its modifiers) or gamepad
 * button, a trigger pressed past its threshold counting as a button;
 * Escape cancels the wait, so Escape itself cannot be bound.
 *
 * Drawing (D30): SDL's 8x8 debug font in the picture's 160x144 logical
 * space, 20 columns and 18 lines, over the picture darkened; the title
 * on a grey band and the selected line in reverse. A selected name too
 * long for its line scrolls (loop/menu.h, the marquee), timed by
 * SDL_GetTicks() between drawings.
 */
#include "app.h"

#include <string.h>

#define TEXT_PX   SDL_DEBUG_TEXT_FONT_CHARACTER_SIZE
#define MENU_COLS (GB_SCREEN_WIDTH / TEXT_PX)
#define MENU_ROWS (GB_SCREEN_HEIGHT / TEXT_PX)

#define STICK_HIGH 0x4000

enum {
    DO_RESUME,
    DO_OPEN,
    DO_RESET,
    DO_QUIT,
    DO_LINK,
    DO_PORT, /* port 2, to DO_PORT + 2 */
    DO_FULLSCREEN = DO_PORT + 3,
    DO_LAYER_BG,
    DO_LAYER_WINDOW,
    DO_LAYER_OBJ,
    DO_PRINTER,
    DO_PAPER_WINDOW,
    DO_CH1,                            /* to DO_CH1 + 3 */
    DO_SAVE_STATE = DO_CH1 + 4,        /* to DO_SAVE_STATE + 9 */
    DO_LOAD_STATE = DO_SAVE_STATE + 10 /* to DO_LOAD_STATE + 9 */
};

enum {
    PAGE_ROOT,
    PAGE_RECENT,
    PAGE_OPTIONS,
    PAGE_VIDEO,
    PAGE_SOUND,
    PAGE_EMULATION,
    PAGE_KEYBOARD,
    PAGE_GAMEPAD,
    PAGE_PLAYERS,
    PAGE_DEBUG,
    PAGE_SAVE_STATE,
    PAGE_LOAD_STATE,
    PAGE_FOUR,
    PAGE_PRINTER,
    PAGE_COUNT
};

/* --- The pages ------------------------------------------------------------ */

#define ACTION(text, what)                                                     \
    {.kind = GBF_MENU_ACTION, .label = (text), .id = (what)}
#define PAGE(text, which)                                                      \
    {.kind = GBF_MENU_PAGE, .label = (text), .page = (which)}
#define CHOICE(text, k, v, n, f)                                               \
    {.kind = GBF_MENU_CHOICE,                                                  \
     .label = (text),                                                          \
     .key = (k),                                                               \
     .values = (v),                                                            \
     .names = (n),                                                             \
     .count = (unsigned)SDL_arraysize(v),                                      \
     .fallback = (f)}
#define BINDING(text, k)                                                       \
    {.kind = GBF_MENU_BINDING, .label = (text), .key = (k), .empty = "-"}
#define RECENT(n) {.kind = GBF_MENU_RECENT, .label = "", .id = (n)}

static const char *const off_on_values[] = {"0", "1"};
static const char *const off_on_names[] = {"Off", "On"};
static const char *const on_off_names[] = {"On", "Off"};
/* SameBoy's border modes (GB_BORDER_NEVER, _SGB, _ALWAYS). */
static const char *const border_values[] = {"off", "sgb", "always"};
static const char *const border_names[] = {"Never", "SGB only", "Always"};
static const char *const palette_values[] = {"grey", "dmg", "mgb", "gbl"};
/* SameBoy's names, shortened (SDL/gui.c, current_palette()). */
static const char *const palette_names[] = {"Grey", "Lime", "Olive", "Teal"};
/* In gbf_colour_mode order; each name fits the ten columns "Colour"
 * leaves (loop/menu.h). */
static const char *const colour_values[] = {
    "off", "curves", "balanced", "accurate", "boost", "reduced", "low"};
static const char *const colour_names[] = {
    "Off", "Curves", "Balanced", "Accurate", "Boost", "Reduced", "Low"};
_Static_assert(SDL_arraysize(colour_values) == GBF_COLOUR_MODES
                   && SDL_arraysize(colour_names) == GBF_COLOUR_MODES,
               "a row for every mode of the colour correction");
static const char *const fast_values[] = {"2", "4", "0"};
static const char *const fast_names[] = {"x2", "x4", "None"};
/* SameBoy's lengths (SDL/gui.c, rewind_strings). */
static const char *const rewind_values[] = {"0",   "10",  "30", "60",
                                            "120", "300", "600"};
static const char *const rewind_names[] = {"Off",   "10 s",  "30 s",  "1 min",
                                           "2 min", "5 min", "10 min"};
/* Decimal megabytes of 1,000,000 bytes (main.c), so 1 GB is 1000. Each
 * name fits the six columns "Rewind mem" leaves on a 20-column line
 * (loop/menu.h). */
static const char *const megabyte_values[] = {"64", "128", "256", "512",
                                              "1000"};
static const char *const megabyte_names[] = {"64 MB", "128 MB", "256 MB",
                                             "512 MB", "1 GB"};
static const char *const fast_mode_values[] = {"hold", "toggle"};
static const char *const fast_mode_names[] = {"Hold", "Toggle"};
static const char *const printer_speed_values[] = {"real", "fast"};
static const char *const printer_speed_names[] = {"Real", "Fast"};
static const char *const direction_values[] = {"dpad", "stick", "both"};
static const char *const direction_names[] = {"D-pad", "Stick", "Both"};
static const char *const hud_values[] = {"bottom-left", "bottom-right",
                                         "top-left", "top-right", "off"};
_Static_assert(SDL_arraysize(hud_values) == GBS_HUD_OFF + 1u,
               "hud_values follows the GBS_HUD_* bits (config.c)");
/* Each fits the ten columns "HUD" leaves (loop/menu.h). */
static const char *const hud_names[] = {"Bottom L", "Bottom R", "Top L",
                                        "Top R", "Off"};
static const char *const rumble_values[] = {"off", "weak", "strong"};
static const char *const rumble_names[] = {"Off", "Weak", "Strong"};

static const gbf_menu_item root_items[] = {
    ACTION("Resume", DO_RESUME),         ACTION("Open ROM", DO_OPEN),
    PAGE("Recent ROMs", PAGE_RECENT),    PAGE("Save state", PAGE_SAVE_STATE),
    PAGE("Load state", PAGE_LOAD_STATE), ACTION("Link cable", DO_LINK),
    PAGE("4 players", PAGE_FOUR),        PAGE("Printer", PAGE_PRINTER),
    PAGE("Options", PAGE_OPTIONS),       PAGE("Debug", PAGE_DEBUG),
    ACTION("Reset", DO_RESET),           ACTION("Quit", DO_QUIT),
};

/* The consoles on a Four Player Adapter beside the first, on port 1
 * (four.c; docs/research/phase-17.md, B2). */
static const gbf_menu_item four_items[] = {
    ACTION("Port 2", DO_PORT),
    ACTION("Port 3", DO_PORT + 1),
    ACTION("Port 4", DO_PORT + 2),
};

/* The Game Boy Printer (printer.c; docs/research/phase-18.md, C4). */
static const gbf_menu_item printer_items[] = {
    ACTION("Plugged", DO_PRINTER),
    ACTION("Paper window", DO_PAPER_WINDOW),
    CHOICE("Speed", "printer_speed", printer_speed_values, printer_speed_names,
           0),
};

/* The ten slots (slots.c; docs/research/phase-11.md, D6). */
static const gbf_menu_item save_state_items[] = {
    ACTION("Slot 0", DO_SAVE_STATE),     ACTION("Slot 1", DO_SAVE_STATE + 1),
    ACTION("Slot 2", DO_SAVE_STATE + 2), ACTION("Slot 3", DO_SAVE_STATE + 3),
    ACTION("Slot 4", DO_SAVE_STATE + 4), ACTION("Slot 5", DO_SAVE_STATE + 5),
    ACTION("Slot 6", DO_SAVE_STATE + 6), ACTION("Slot 7", DO_SAVE_STATE + 7),
    ACTION("Slot 8", DO_SAVE_STATE + 8), ACTION("Slot 9", DO_SAVE_STATE + 9),
};

static const gbf_menu_item load_state_items[] = {
    ACTION("Slot 0", DO_LOAD_STATE),     ACTION("Slot 1", DO_LOAD_STATE + 1),
    ACTION("Slot 2", DO_LOAD_STATE + 2), ACTION("Slot 3", DO_LOAD_STATE + 3),
    ACTION("Slot 4", DO_LOAD_STATE + 4), ACTION("Slot 5", DO_LOAD_STATE + 5),
    ACTION("Slot 6", DO_LOAD_STATE + 6), ACTION("Slot 7", DO_LOAD_STATE + 7),
    ACTION("Slot 8", DO_LOAD_STATE + 8), ACTION("Slot 9", DO_LOAD_STATE + 9),
};

static const gbf_menu_item recent_items[] = {
    RECENT(1),  RECENT(2),  RECENT(3),  RECENT(4),  RECENT(5),
    RECENT(6),  RECENT(7),  RECENT(8),  RECENT(9),  RECENT(10),
    RECENT(11), RECENT(12), RECENT(13), RECENT(14), RECENT(15),
    RECENT(16), RECENT(17), RECENT(18), RECENT(19), RECENT(20),
};

static const gbf_menu_item options_items[] = {
    PAGE("Video", PAGE_VIDEO),         PAGE("Sound", PAGE_SOUND),
    PAGE("Emulation", PAGE_EMULATION), PAGE("Keyboard", PAGE_KEYBOARD),
    PAGE("Gamepad", PAGE_GAMEPAD),     PAGE("Players", PAGE_PLAYERS),
};

/* What plays each player: a linked console, or a controller of a Super
 * Game Boy game that reads several (../loop/menu.h;
 * docs/research/phase-14.md, the addendum of D12, A7). */
static const char *const control_values[] = {"auto", "keyboard", "pad1",
                                             "pad2", "pad3",     "pad4"};
static const char *const control_names[] = {
    "Auto", "Keyboard", "Gamepad 1", "Gamepad 2", "Gamepad 3", "Gamepad 4"};
_Static_assert(SDL_arraysize(control_values)
                       == (size_t)GBF_CONTROL_PAD1 + GBS_MAX_PADS
                   && SDL_arraysize(control_names)
                          == SDL_arraysize(control_values),
               "a row for every control a player can have");
static const gbf_menu_item players_items[] = {
    CHOICE("Player 1", "player.1", control_values, control_names, 0),
    CHOICE("Player 2", "player.2", control_values, control_names, 0),
    CHOICE("Player 3", "player.3", control_values, control_names, 0),
    CHOICE("Player 4", "player.4", control_values, control_names, 0),
};

static const gbf_menu_item video_items[] = {
    {.kind = GBF_MENU_NUMBER,
     .label = "Scale",
     .key = "scale",
     .min = 1,
     .max = 8,
     .step = 1,
     .def = 2,
     .unit = "x"},
    CHOICE("Palette", "palette", palette_values, palette_names, 1),
    CHOICE("Blending", "blending", off_on_values, off_on_names, 1),
    CHOICE("Colour", "colour_correction", colour_values, colour_names,
           GBF_COLOUR_BALANCED),
    /* A Super Game Boy's border, and the one borrowed for the other
     * models (docs/research/phase-13.md, D23, D25). */
    CHOICE("Border", "border", border_values, border_names, 1),
    CHOICE("HUD", "hud", hud_values, hud_names, 0),
    ACTION("Fullscreen", DO_FULLSCREEN),
};

static const gbf_menu_item sound_items[] = {
    {.kind = GBF_MENU_NUMBER,
     .label = "Volume",
     .key = "volume",
     .min = 0,
     .max = 100,
     .step = 5,
     .def = 100,
     .unit = "%"},
    CHOICE("Sound", "mute", off_on_values, on_off_names, 0),
};

static const gbf_menu_item emulation_items[] = {
    /* The model of the next reset or ROM (loop/model.h; docs/research/
     * phase-12.md, D23). */
    CHOICE("Model", "model", gbf_model_values, gbf_model_labels, 0),
    CHOICE("Boot ROM", "skip_boot_rom", off_on_values, on_off_names, 0),
    {.kind = GBF_MENU_FOLDER,
     .label = "Boot dir",
     .key = "boot_rom_dir",
     .empty = "None"},
    {.kind = GBF_MENU_FOLDER,
     .label = "Saves",
     .key = "saves_dir",
     .empty = "Beside ROM"},
    CHOICE("Rewind", "rewind_seconds", rewind_values, rewind_names, 4),
    CHOICE("Rewind mem", "rewind_megabytes", megabyte_values, megabyte_names,
           2),
    CHOICE("Turbo cap", "fast_forward", fast_values, fast_names, 2),
    CHOICE("Turbo mode", "fast_forward_mode", fast_mode_values, fast_mode_names,
           0),
};

/* One per action, in gbs_action order (app.h); the labels are short so
 * that a binding fits beside them. */
static const gbf_menu_item keyboard_items[] = {
    BINDING("Right", "key.right"),
    BINDING("Left", "key.left"),
    BINDING("Up", "key.up"),
    BINDING("Down", "key.down"),
    BINDING("A", "key.a"),
    BINDING("B", "key.b"),
    BINDING("Select", "key.select"),
    BINDING("Start", "key.start"),
    BINDING("Fast fwd", "key.fast_forward"),
    BINDING("Rewind", "key.rewind"),
    BINDING("Pause", "key.pause"),
    BINDING("Reset", "key.reset"),
    BINDING("Open", "key.open"),
    BINDING("Fullscr", "key.fullscreen"),
    BINDING("Shot", "key.screenshot"),
    BINDING("Mute", "key.mute"),
    BINDING("BG", "key.layer_bg"),
    BINDING("Window", "key.layer_window"),
    BINDING("Objects", "key.layer_obj"),
    BINDING("Ch 1", "key.ch1"),
    BINDING("Ch 2", "key.ch2"),
    BINDING("Ch 3", "key.ch3"),
    BINDING("Ch 4", "key.ch4"),
    BINDING("Save 0", "key.save_state_0"),
    BINDING("Save 1", "key.save_state_1"),
    BINDING("Save 2", "key.save_state_2"),
    BINDING("Save 3", "key.save_state_3"),
    BINDING("Save 4", "key.save_state_4"),
    BINDING("Save 5", "key.save_state_5"),
    BINDING("Save 6", "key.save_state_6"),
    BINDING("Save 7", "key.save_state_7"),
    BINDING("Save 8", "key.save_state_8"),
    BINDING("Save 9", "key.save_state_9"),
    BINDING("Load 0", "key.load_state_0"),
    BINDING("Load 1", "key.load_state_1"),
    BINDING("Load 2", "key.load_state_2"),
    BINDING("Load 3", "key.load_state_3"),
    BINDING("Load 4", "key.load_state_4"),
    BINDING("Load 5", "key.load_state_5"),
    BINDING("Load 6", "key.load_state_6"),
    BINDING("Load 7", "key.load_state_7"),
    BINDING("Load 8", "key.load_state_8"),
    BINDING("Load 9", "key.load_state_9"),
    BINDING("Quit", "key.quit"),
    BINDING("Menu", "key.menu"),
    BINDING("Next pl", "key.next_player"),
    BINDING("Enlarge", "key.enlarge"),
};

static const gbf_menu_item gamepad_items[] = {
    CHOICE("Directions", "pad.directions", direction_values, direction_names,
           2),
    CHOICE("Rumble", "rumble", rumble_values, rumble_names, 2),
    BINDING("Right", "pad.right"),
    BINDING("Left", "pad.left"),
    BINDING("Up", "pad.up"),
    BINDING("Down", "pad.down"),
    BINDING("A", "pad.a"),
    BINDING("B", "pad.b"),
    BINDING("Select", "pad.select"),
    BINDING("Start", "pad.start"),
    BINDING("Fast fwd", "pad.fast_forward"),
    BINDING("Rewind", "pad.rewind"),
    BINDING("Pause", "pad.pause"),
    BINDING("Reset", "pad.reset"),
    BINDING("Open", "pad.open"),
    BINDING("Fullscr", "pad.fullscreen"),
    BINDING("Shot", "pad.screenshot"),
    BINDING("Mute", "pad.mute"),
    BINDING("BG", "pad.layer_bg"),
    BINDING("Window", "pad.layer_window"),
    BINDING("Objects", "pad.layer_obj"),
    BINDING("Ch 1", "pad.ch1"),
    BINDING("Ch 2", "pad.ch2"),
    BINDING("Ch 3", "pad.ch3"),
    BINDING("Ch 4", "pad.ch4"),
    BINDING("Save 0", "pad.save_state_0"),
    BINDING("Save 1", "pad.save_state_1"),
    BINDING("Save 2", "pad.save_state_2"),
    BINDING("Save 3", "pad.save_state_3"),
    BINDING("Save 4", "pad.save_state_4"),
    BINDING("Save 5", "pad.save_state_5"),
    BINDING("Save 6", "pad.save_state_6"),
    BINDING("Save 7", "pad.save_state_7"),
    BINDING("Save 8", "pad.save_state_8"),
    BINDING("Save 9", "pad.save_state_9"),
    BINDING("Load 0", "pad.load_state_0"),
    BINDING("Load 1", "pad.load_state_1"),
    BINDING("Load 2", "pad.load_state_2"),
    BINDING("Load 3", "pad.load_state_3"),
    BINDING("Load 4", "pad.load_state_4"),
    BINDING("Load 5", "pad.load_state_5"),
    BINDING("Load 6", "pad.load_state_6"),
    BINDING("Load 7", "pad.load_state_7"),
    BINDING("Load 8", "pad.load_state_8"),
    BINDING("Load 9", "pad.load_state_9"),
    BINDING("Quit", "pad.quit"),
    BINDING("Menu", "pad.menu"),
    BINDING("Next pl", "pad.next_player"),
    BINDING("Enlarge", "pad.enlarge"),
};

static const gbf_menu_item debug_items[] = {
    ACTION("Background", DO_LAYER_BG), ACTION("Window", DO_LAYER_WINDOW),
    ACTION("Objects", DO_LAYER_OBJ),   ACTION("Channel 1", DO_CH1),
    ACTION("Channel 2", DO_CH1 + 1),   ACTION("Channel 3", DO_CH1 + 2),
    ACTION("Channel 4", DO_CH1 + 3),
};

#define PAGE_OF(title, items) {(title), (items), (unsigned)SDL_arraysize(items)}

static const gbf_menu_page pages[PAGE_COUNT] = {
    PAGE_OF("gb-c", root_items),
    PAGE_OF("Recent ROMs", recent_items),
    PAGE_OF("Options", options_items),
    PAGE_OF("Video", video_items),
    PAGE_OF("Sound", sound_items),
    PAGE_OF("Emulation", emulation_items),
    PAGE_OF("Keyboard", keyboard_items),
    PAGE_OF("Gamepad", gamepad_items),
    PAGE_OF("Players", players_items),
    PAGE_OF("Debug", debug_items),
    PAGE_OF("Save state", save_state_items),
    PAGE_OF("Load state", load_state_items),
    PAGE_OF("4 players", four_items),
    PAGE_OF("Printer", printer_items),
};

_Static_assert(SDL_arraysize(recent_items) == GBF_SETTINGS_RECENT,
               "a menu item per recent ROM");
_Static_assert(SDL_arraysize(keyboard_items) == GBS_ACTION_COUNT,
               "a keyboard binding per action");
_Static_assert(SDL_arraysize(gamepad_items) == GBS_ACTION_COUNT + 2u,
               "a gamepad binding per action");

/* The host's values: the debug switches, fullscreen, the cable, the
 * adapter's ports and the printer. */
static const char *action_value(void *user, unsigned id)
{
    gbs_app *app = user;

    if (id == DO_LINK)
        return app->peer != NULL ? "On" : "Off";
    if (id == DO_PRINTER)
        return app->printer != NULL ? "On" : "Off";
    if (id == DO_PAPER_WINDOW)
        return gbs_printer_open(app) ? "On" : "Off";
    if (id >= DO_PORT && id < DO_PORT + 3u)
        return app->four != NULL && app->four->port[id - DO_PORT + 1u] != NULL
                   ? "On"
                   : "Off";
    if (id == DO_FULLSCREEN)
        return (SDL_GetWindowFlags(app->window) & SDL_WINDOW_FULLSCREEN)
                   ? "On"
                   : "Off";
    if (id >= DO_LAYER_BG && id <= DO_LAYER_OBJ) {
        static const uint8_t layer[3] = {GB_LAYER_BG, GB_LAYER_WINDOW,
                                         GB_LAYER_OBJ};

        return (gbs_active(app)->layers & layer[id - DO_LAYER_BG]) ? "Off"
                                                                   : "On";
    }
    if (id >= DO_CH1 && id < DO_CH1 + 4u)
        return (gbs_active(app)->muted & (1u << (id - DO_CH1))) ? "Off" : "On";
    return NULL;
}

void gbs_menu_init(gbs_app *app)
{
    gbf_menu_init(&app->menu, pages, PAGE_COUNT, app->settings, action_value,
                  app, MENU_COLS, MENU_ROWS);
}

void gbs_menu_open(gbs_app *app)
{
    if (app->menu.open)
        return;
    gbs_input_release(app);
    gbf_menu_open(&app->menu);
    app->menu_drawn = SDL_GetTicks();
    app->stick_x = app->stick_y = 0;
    gbf_loop_set_paused(app->loop, GBF_PAUSE_MENU, 1);
    gbs_flush_battery(app);
}

void gbs_menu_close(gbs_app *app)
{
    gbf_menu_close(&app->menu);
    gbf_loop_set_paused(app->loop, GBF_PAUSE_MENU, 0);
}

/* --- Events --------------------------------------------------------------- */

static void ask_folder_done(void *user, const char *const *files, int filter)
{
    gbs_app *app = user;
    SDL_Event e;

    (void)filter;
    if (files == NULL || files[0] == NULL)
        return; /* an error or cancelled */
    /* The callback may run on another thread: hand the folder over, with
     * the key it was asked for (a string of the tables above). */
    SDL_zero(e);
    e.type = app->open_event;
    e.user.code = 1;
    e.user.data1 = SDL_strdup(files[0]);
    e.user.data2 = (void *)app->folder_key;
    if (e.user.data1 != NULL && !SDL_PushEvent(&e))
        SDL_free(e.user.data1);
}

static void handle(gbs_app *app, gbf_menu_event e)
{
    char path[GBS_PATH];

    switch (e.result) {
    case GBF_MENU_CHANGED:
        gbs_config_changed(app, e.key);
        break;
    case GBF_MENU_DO:
        if (e.id == DO_RESUME) {
            /* Resume plays the game, lifting the player's pause too; Back
             * or Escape only close the menu. SameBoy's Resume keeps its
             * pause (SDL/gui.c:929, main.c:592): the maintainer's choice. */
            gbs_set_paused(app, 0);
            gbs_menu_close(app);
        } else if (e.id == DO_OPEN) {
            /* The menu stays open, the game paused, while the dialog is;
             * the ROM it opens closes the menu (gbs_open_rom()). */
            gbs_input_open_dialog(app, 0);
        } else if (e.id == DO_LINK) {
            /* A2: the dialog picks the second console's ROM, which opens
             * its window; with the cable plugged, either window's entry
             * unplugs it. */
            if (app->peer != NULL) {
                gbs_menu_close(app);
                gbs_link_unplug(app, NULL);
            } else if (app->four != NULL) {
                gbs_error(app, "Unplug the\n4 players first");
            } else if (app->have_rom) {
                gbs_input_open_dialog(app, 1);
            } else {
                gbs_error(app, "No ROM loaded");
            }
        } else if (e.id >= DO_PORT && e.id < DO_PORT + 3u) {
            /* The menu stays, for the other ports. */
            gbs_four_toggle(app, e.id - DO_PORT + 1u);
        } else if (e.id == DO_PRINTER) {
            gbs_printer_toggle(app);
        } else if (e.id == DO_PAPER_WINDOW) {
            gbs_printer_toggle_window(app);
        } else if (e.id == DO_RESET) {
            gbs_menu_close(app);
            gbs_reset(app);
        } else if (e.id == DO_QUIT) {
            GBS_FIRST(app)->quit = 1;
        } else if (e.id == DO_FULLSCREEN) {
            gbs_video_toggle_fullscreen(app);
        } else if (e.id >= DO_LAYER_BG && e.id <= DO_LAYER_OBJ) {
            static const uint8_t layer[3] = {GB_LAYER_BG, GB_LAYER_WINDOW,
                                             GB_LAYER_OBJ};

            gbs_input_toggle_layer(app, layer[e.id - DO_LAYER_BG]);
        } else if (e.id >= DO_CH1 && e.id < DO_CH1 + 4u) {
            gbs_input_toggle_channel(app, e.id - DO_CH1);
        } else if (e.id >= DO_SAVE_STATE && e.id < DO_LOAD_STATE + 10u) {
            /* Back to the game, as a hotkey leaves it, so its message
             * shows; a pause the player set stays (Back's rule). */
            gbs_menu_close(app);
            if (e.id < DO_LOAD_STATE)
                gbs_save_state(app, e.id - DO_SAVE_STATE);
            else
                gbs_load_state(app, e.id - DO_LOAD_STATE);
        }
        break;
    case GBF_MENU_OPEN:
        /* The path lives in the settings, which opening it changes. */
        if (e.path != NULL && strlen(e.path) < sizeof path) {
            memcpy(path, e.path, strlen(e.path) + 1u);
            gbs_menu_close(app);
            (void)gbs_open_rom(app, path);
        }
        break;
    case GBF_MENU_ASK_FOLDER: {
        const char *now = gbf_settings_get(app->settings, e.key);

        /* The first console takes the answer, as the open dialog's: the
         * second may be gone by then (link.c). */
        GBS_FIRST(app)->folder_key = e.key;
        SDL_ShowOpenFolderDialog(ask_folder_done, GBS_FIRST(app), app->window,
                                 now != NULL && *now != '\0' ? now : NULL,
                                 false);
        break;
    }
    case GBF_MENU_CLOSED:
        gbs_menu_close(app);
        break;
    default:
        break;
    }
}

void gbs_menu_folder(gbs_app *app, const char *key, const char *folder)
{
    handle(app, gbf_menu_set_folder(&app->menu, key, folder));
}

static void input(gbs_app *app, gbf_menu_input in)
{
    handle(app, gbf_menu_input_event(&app->menu, in));
}

static int is_modifier(SDL_Scancode sc)
{
    return sc >= SDL_SCANCODE_LCTRL && sc <= SDL_SCANCODE_RGUI;
}

/* A key while a binding waits: Escape cancels; a keyboard binding takes
 * the key with its modifiers; a gamepad binding waits on. */
static void capture_key(gbs_app *app, const SDL_KeyboardEvent *k)
{
    char text[GBF_SETTINGS_VALUE];

    if (k->repeat)
        return;
    if (k->scancode == SDL_SCANCODE_ESCAPE) {
        gbf_menu_cancel(&app->menu);
        return;
    }
    if (strncmp(app->menu.capturing, "key.", 4) != 0 || is_modifier(k->scancode)
        || SDL_GetScancodeName(k->scancode)[0] == '\0')
        return;
    gbs_config_format_key(k->scancode, gbs_input_mods(k->mod), text,
                          sizeof text);
    handle(app, gbf_menu_bind(&app->menu, text));
}

/* A gamepad button, or a trigger pressed past its threshold. */
static void capture_button(gbs_app *app, int control)
{
    const char *name = gbs_pad_name(control);

    if (strncmp(app->menu.capturing, "pad.", 4) != 0 || name == NULL)
        return;
    handle(app, gbf_menu_bind(&app->menu, name));
}

static int menu_key(SDL_Scancode sc)
{
    return sc == SDL_SCANCODE_UP || sc == SDL_SCANCODE_DOWN
           || sc == SDL_SCANCODE_LEFT || sc == SDL_SCANCODE_RIGHT
           || sc == SDL_SCANCODE_RETURN || sc == SDL_SCANCODE_KP_ENTER
           || sc == SDL_SCANCODE_ESCAPE || sc == SDL_SCANCODE_BACKSPACE
           || sc == SDL_SCANCODE_DELETE;
}

/* A key bound to a Game Boy button stands for the menu key it means, as
 * SameBoy's run_gui() remaps them (SDL/gui.c:2434-2455): only with no
 * modifier held, and never in place of the menu's own keys. */
static SDL_Scancode remap(const gbs_app *app, SDL_Scancode sc, unsigned mods)
{
    const gbs_key *keys = app->options.keys;

    if (mods != 0u || menu_key(sc))
        return sc;
    if (sc == keys[GBS_UP].scancode)
        return SDL_SCANCODE_UP;
    if (sc == keys[GBS_DOWN].scancode)
        return SDL_SCANCODE_DOWN;
    if (sc == keys[GBS_LEFT].scancode)
        return SDL_SCANCODE_LEFT;
    if (sc == keys[GBS_RIGHT].scancode)
        return SDL_SCANCODE_RIGHT;
    if (sc == keys[GBS_A].scancode || sc == keys[GBS_START].scancode)
        return SDL_SCANCODE_RETURN;
    if (sc == keys[GBS_B].scancode
        || (sc == keys[GBS_MENU].scancode && keys[GBS_MENU].mods == 0u))
        return SDL_SCANCODE_ESCAPE;
    return sc;
}

static void key_down(gbs_app *app, const SDL_KeyboardEvent *k)
{
    const gbs_key *quit = &app->options.keys[GBS_QUIT];
    unsigned mods = gbs_input_mods(k->mod);
    SDL_Scancode sc = remap(app, k->scancode, mods);

    if (sc == SDL_SCANCODE_UP)
        input(app, k->repeat ? GBF_MENU_UP_REPEAT : GBF_MENU_UP);
    else if (sc == SDL_SCANCODE_DOWN)
        input(app, k->repeat ? GBF_MENU_DOWN_REPEAT : GBF_MENU_DOWN);
    else if (sc == SDL_SCANCODE_LEFT)
        input(app, GBF_MENU_LEFT);
    else if (sc == SDL_SCANCODE_RIGHT)
        input(app, GBF_MENU_RIGHT);
    else if (sc == SDL_SCANCODE_RETURN || sc == SDL_SCANCODE_KP_ENTER)
        input(app, GBF_MENU_ENTER);
    else if (sc == SDL_SCANCODE_ESCAPE)
        input(app, GBF_MENU_BACK);
    else if (sc == SDL_SCANCODE_BACKSPACE || sc == SDL_SCANCODE_DELETE)
        input(app, GBF_MENU_CLEAR);
    else if (k->scancode == quit->scancode && mods == quit->mods)
        app->quit = 1;
}

/* The gamepad alone never clears the buttons that enter and go back in
 * the menu, or it could no longer leave it; the keyboard still can. */
static int keeps_pad_role(const gbs_app *app)
{
    const char *key = gbf_menu_selected_key(&app->menu);

    return key != NULL
           && (strcmp(key, "pad.a") == 0 || strcmp(key, "pad.b") == 0
               || strcmp(key, "pad.menu") == 0);
}

static void button_down(gbs_app *app, int b)
{
    const int *pad = app->options.pad;

    if (b == SDL_GAMEPAD_BUTTON_DPAD_UP)
        input(app, GBF_MENU_UP);
    else if (b == SDL_GAMEPAD_BUTTON_DPAD_DOWN)
        input(app, GBF_MENU_DOWN);
    else if (b == SDL_GAMEPAD_BUTTON_DPAD_LEFT)
        input(app, GBF_MENU_LEFT);
    else if (b == SDL_GAMEPAD_BUTTON_DPAD_RIGHT)
        input(app, GBF_MENU_RIGHT);
    else {
        const gbf_menu_pad roles = {pad[GBS_A], pad[GBS_B], pad[GBS_MENU],
                                    pad[GBS_SELECT]};
        gbf_menu_input in;

        if (gbf_menu_pad_button(&roles, b, &in)
            && !(in == GBF_MENU_CLEAR && keeps_pad_role(app)))
            input(app, in);
    }
}

/* The left stick moves once each time it crosses SameBoy's threshold. */
static void axis(gbs_app *app, SDL_GamepadAxis a, int value)
{
    int8_t dir = (int8_t)(value > STICK_HIGH    ? 1
                          : value < -STICK_HIGH ? -1
                                                : 0);
    int8_t *last;

    if (a == SDL_GAMEPAD_AXIS_LEFTX)
        last = &app->stick_x;
    else if (a == SDL_GAMEPAD_AXIS_LEFTY)
        last = &app->stick_y;
    else
        return;
    if (dir != 0 && dir != *last)
        input(app, a == SDL_GAMEPAD_AXIS_LEFTX
                       ? (dir > 0 ? GBF_MENU_RIGHT : GBF_MENU_LEFT)
                       : (dir > 0 ? GBF_MENU_DOWN : GBF_MENU_UP));
    *last = dir;
}

int gbs_menu_event(gbs_app *app, const SDL_Event *e)
{
    if (!app->menu.open)
        return 0;
    switch (e->type) {
    case SDL_EVENT_KEY_DOWN:
        if (app->menu.capturing != NULL)
            capture_key(app, &e->key);
        else
            key_down(app, &e->key);
        return 1;
    case SDL_EVENT_KEY_UP:
    case SDL_EVENT_GAMEPAD_BUTTON_UP:
        return 1;
    case SDL_EVENT_GAMEPAD_BUTTON_DOWN:
        if (app->menu.capturing != NULL)
            capture_button(app, (int)e->gbutton.button);
        else
            button_down(app, (int)e->gbutton.button);
        return 1;
    case SDL_EVENT_GAMEPAD_AXIS_MOTION: {
        SDL_GamepadAxis a = (SDL_GamepadAxis)e->gaxis.axis;
        int down = 0;
        int trigger = gbs_input_trigger(app, a, e->gaxis.value, &down);

        if (trigger != GBS_PAD_NONE) {
            if (!down)
                return 1;
            if (app->menu.capturing != NULL)
                capture_button(app, trigger);
            else
                button_down(app, trigger);
        } else if (app->menu.capturing == NULL)
            axis(app, a, e->gaxis.value);
        return 1;
    }
    default:
        return 0; /* gamepads added or removed, focus: input.c */
    }
}

/* --- Drawing -------------------------------------------------------------- */

void gbs_menu_draw(gbs_app *app)
{
    /* Over the Game Boy's screen, in the middle of an SGB's border
     * (video.c), with the whole picture dimmed. */
    SDL_FRect all = {0.0f, 0.0f, (float)app->view_w, (float)app->view_h};
    float ox = (float)(app->view_w - GB_SCREEN_WIDTH) / 2.0f;
    float oy = (float)(app->view_h - GB_SCREEN_HEIGHT) / 2.0f;
    char line[GBF_MENU_LINE_SIZE];
    uint64_t now = SDL_GetTicks();
    unsigned row;

    /* The marquee's time (loop/menu.h): what passed since the last
     * drawing, or since the menu opened. */
    gbf_menu_advance(&app->menu, (unsigned)(now - app->menu_drawn));
    app->menu_drawn = now;
    (void)SDL_SetRenderDrawBlendMode(app->renderer, SDL_BLENDMODE_BLEND);
    (void)SDL_SetRenderDrawColor(app->renderer, 0, 0, 0, 208);
    (void)SDL_RenderFillRect(app->renderer, &all);
    (void)SDL_SetRenderDrawBlendMode(app->renderer, SDL_BLENDMODE_NONE);
    for (row = 0; row < MENU_ROWS; row++) {
        int selected = gbf_menu_line(&app->menu, row, line);
        float y = oy + (float)(row * TEXT_PX);
        SDL_FRect band = {ox, y, (float)GB_SCREEN_WIDTH, (float)TEXT_PX};

        if (row == 0u) {
            (void)SDL_SetRenderDrawColor(app->renderer, 80, 80, 80, 255);
            (void)SDL_RenderFillRect(app->renderer, &band);
            (void)SDL_SetRenderDrawColor(app->renderer, 255, 255, 255, 255);
        } else if (selected) {
            (void)SDL_SetRenderDrawColor(app->renderer, 255, 255, 255, 255);
            (void)SDL_RenderFillRect(app->renderer, &band);
            (void)SDL_SetRenderDrawColor(app->renderer, 0, 0, 0, 255);
        } else {
            (void)SDL_SetRenderDrawColor(app->renderer, 255, 255, 255, 255);
        }
        (void)SDL_RenderDebugText(app->renderer, ox, y, line);
    }
}
