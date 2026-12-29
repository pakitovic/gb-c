/*
 * config.c - the settings file and the options it holds (app.h;
 * docs/research/phase-9.md, P8, D13, D19, D22, D24).
 *
 * The file is "settings.txt" in SDL's per-user folder for gb-c with no
 * organisation (SDL_GetPrefPath("", "gb-c")),
 * key = value lines (../loop/settings.h). It is read at start; every key
 * this build knows and the file lacks is added with its default and the
 * file written back, so the options can also be edited by hand. The menu
 * (menu.c) changes them in the file and calls gbs_config_changed(), which
 * reads them back, applies them and writes the file. Keys:
 *
 *   key.<action>   a key: an SDL scancode name ("X", "Return", "F12"),
 *                  after any of "Mod+" (Cmd on macOS, Ctrl elsewhere),
 *                  "Alt+" and "Shift+"; empty leaves the action unbound
 *   player.<n>     what plays player 1 to 4: "auto", "keyboard" or
 *                  "pad1" to "pad4" (docs/research/phase-14.md, the
 *                  addendum of D12, A7)
 *   pad.<action>   a gamepad button, SDL's name ("a", "dpup", "start")
 *   pad.directions dpad, stick or both
 *   rumble         off, weak or strong (D24)
 *   scale          window scale, 1 to 8
 *   palette        grey, dmg, mgb or gbl (SameBoy's GB_PALETTE_*)
 *   blending       0 or 1
 *   colour_correction  off, curves, balanced, accurate, boost, reduced or
 *                  low: SameBoy's modes (../loop/colour.h), for a CGB's,
 *                  an AGB's and an SGB's picture and a borrowed border
 *   border         off, sgb or always, as SameBoy's border modes: with
 *                  sgb a Super Game Boy shows its 256x224 picture with
 *                  the border; with off, only the Game Boy's 160x144 in
 *                  the SGB's colours; always also shows the border of an
 *                  SGB-enhanced game around the picture of the other
 *                  models, borrowed from a throwaway SGB
 *                  (docs/research/phase-13.md, D23, D25)
 *   hud            bottom-left, bottom-right, top-left, top-right or off:
 *                  where the status text goes, or none
 *   volume, mute   0 to 100; 0 or 1
 *   fast_forward   2, 4 or 0 for no cap
 *   fast_forward_mode  hold or toggle: fast forward while its key or
 *                  button is held, or turned on and off by a press
 *   rewind_seconds, rewind_megabytes   the rewind's length, and its
 *                  memory cap in decimal megabytes (1,000,000 bytes);
 *                  a value off the menu's list (1024, written when the
 *                  cap counted 2^20 bytes) is used as it is, and the
 *                  menu shows its default for it until another is chosen
 *   audio_target, audio_cap   in sample frames at 48 kHz (D19)
 *   model          auto, dmg-0, dmg-a, dmg-b, dmg-c, mgb, sgb, sgb-pal,
 *                  sgb2, cgb-0, cgb-a to cgb-e, agb-0 or agb-a: the model
 *                  at the next reset or ROM (../loop/model.h;
 *                  docs/research/phase-12.md, D23; phase-13.md, D23;
 *                  phase-15.md, D28; phase-16.md, the addendum of D7).
 *                  auto is the CGB-E for a game with the CGB flag, the
 *                  SGB2 for one with an SGB's functions and the DMG-B for
 *                  any other. Any other text is auto, the benches' mgl
 *                  among it, which the menu then shows
 *   boot_rom_dir, skip_boot_rom   the folder holding each model's boot
 *                  ROM (dmg0_boot.bin, dmg_boot.bin for the DMG-A to the
 *                  DMG-C, mgb_boot.bin, cgb_boot.bin for the CGB-A to the
 *                  CGB-D, cgbE_boot.bin, cgb_agb0_boot.bin,
 *                  cgb_agb_boot.bin), checked by its SHA-256; 1 runs
 *                  without it
 *   saves_dir      where .sav files go; empty: beside the ROM (D22)
 *   printer_speed  real or fast: the Game Boy Printer's motor
 *                  (docs/research/phase-18.md, C5)
 *   recent.1 ...   the recent ROMs
 *
 * The defaults are SameBoy's where it has one (SDL/configuration.c,
 * SDL/main.c): its keys, its hotkeys with their modifier, a window scale
 * of 2, the DMG palette, 120 s of rewind.
 */
#include "app.h"

#include "gb/gb_persist.h"

#include <stdio.h>
#include <string.h>

/* The settings file is at most GBF_SETTINGS_LINES lines of a key and a
 * value. */
#define FILE_MAX                                                               \
    (GBF_SETTINGS_LINES * (GBF_SETTINGS_KEY + GBF_SETTINGS_VALUE + 4u))

/* clang-format off */
static const char *const action_names[GBS_ACTION_COUNT] = {
    "right", "left",     "up",           "down",         "a",
    "b",     "select",   "start",        "fast_forward", "rewind",
    "pause", "reset",    "open",         "fullscreen",   "screenshot",
    "mute",  "layer_bg", "layer_window", "layer_obj",    "ch1",
    "ch2",   "ch3",      "ch4",
    "save_state_0", "save_state_1", "save_state_2", "save_state_3",
    "save_state_4", "save_state_5", "save_state_6", "save_state_7",
    "save_state_8", "save_state_9",
    "load_state_0", "load_state_1", "load_state_2", "load_state_3",
    "load_state_4", "load_state_5", "load_state_6", "load_state_7",
    "load_state_8", "load_state_9",
    "quit",  "menu",     "next_player",  "enlarge",
};
/* clang-format on */

#ifdef __APPLE__
#define SCREENSHOT_KEY "Mod+S"       /* SameBoy: Cmd+S on macOS */
#define MUTE_KEY       "Mod+Shift+M" /* Cmd+M minimises (SameBoy) */
#else
#define SCREENSHOT_KEY "F12"
#define MUTE_KEY       "Mod+M"
#endif

/* The slots as SameBoy's SDL frontend binds them: Mod+N saves slot N,
 * Mod+Shift+N loads it (SDL/main.c, handle_events()). */
/* clang-format off */
static const char *const default_keys[GBS_ACTION_COUNT] = {
    "Right",        "Left",   "Up",    "Down",   "X",     "Z",     "Backspace",
    "Return",       "Space",  "Tab",   "Mod+P",  "Mod+R", "Mod+O", "Mod+F",
    SCREENSHOT_KEY, MUTE_KEY, "Alt+B", "Alt+W",  "Alt+O", "Alt+1", "Alt+2",
    "Alt+3",        "Alt+4",
    "Mod+0", "Mod+1", "Mod+2", "Mod+3", "Mod+4",
    "Mod+5", "Mod+6", "Mod+7", "Mod+8", "Mod+9",
    "Mod+Shift+0", "Mod+Shift+1", "Mod+Shift+2", "Mod+Shift+3",
    "Mod+Shift+4", "Mod+Shift+5", "Mod+Shift+6", "Mod+Shift+7",
    "Mod+Shift+8", "Mod+Shift+9",
    "Mod+Q",        "Escape", "Mod+N", "Mod+E",
};
/* clang-format on */

/* SDL's standard layout: A south, B east (SameBoy's defaults). */
static const char *const default_pad[GBS_ACTION_COUNT] = {
    "dpright",
    "dpleft",
    "dpup",
    "dpdown",
    "a",
    "b",
    "back",
    "start",
    "rightshoulder",
    "leftshoulder",
    "",
    "",
    "",
    "",
    "",
    "",
    "",
    "",
    "",
    "",
    "",
    "",
    "",
    /* clang-format off */
    "", "", "", "", "", "", "", "", "", "", /* save_state_0-9 */
    "", "", "", "", "", "", "", "", "", "", /* load_state_0-9 */
    /* clang-format on */
    "", /* quit */
    "guide",
    "", /* next_player */
    "", /* enlarge */
};

static const char *const palette_names[GBF_PALETTE_COUNT] = {"grey", "dmg",
                                                             "mgb", "gbl"};
static const char *const rumble_names[3] = {"off", "weak", "strong"};
/* In the order of GBS_HUD_RIGHT and GBS_HUD_TOP, then GBS_HUD_OFF. */
static const char *const hud_names[5] = {"bottom-left", "bottom-right",
                                         "top-left", "top-right", "off"};
_Static_assert(GBS_HUD_RIGHT == 1u && GBS_HUD_TOP == 2u && GBS_HUD_OFF == 4u
                   && SDL_arraysize(hud_names) == 5u,
               "hud_names follows the GBS_HUD_* bits");
static const char *const direction_names[3] = {"dpad", "stick", "both"};
/* In GBF_CONTROL_* order (../loop/menu.h). */
static const char *const control_names[6] = {"auto", "keyboard", "pad1",
                                             "pad2", "pad3",     "pad4"};
_Static_assert(SDL_arraysize(control_names)
                   == (size_t)GBF_CONTROL_PAD1 + GBS_MAX_PADS,
               "a name for every control a player can have");
/* In gbf_colour_mode order (loop/colour.h). */
static const char *const colour_names[GBF_COLOUR_MODES] = {
    "off", "curves", "balanced", "accurate", "boost", "reduced", "low"};
static const char *const border_names[3] = {"off", "sgb", "always"};
static const char *const fast_mode_names[2] = {"hold", "toggle"};
static const char *const printer_speed_names[2] = {"real", "fast"};

const char *gbs_pad_name(int control)
{
    if (control == GBS_PAD_LEFT_TRIGGER)
        return SDL_GetGamepadStringForAxis(SDL_GAMEPAD_AXIS_LEFT_TRIGGER);
    if (control == GBS_PAD_RIGHT_TRIGGER)
        return SDL_GetGamepadStringForAxis(SDL_GAMEPAD_AXIS_RIGHT_TRIGGER);
    if (control < 0 || control >= GBS_PAD_LEFT_TRIGGER)
        return NULL;
    return SDL_GetGamepadStringForButton((SDL_GamepadButton)control);
}

int gbs_pad_parse(const char *name)
{
    if (*name == '\0')
        return GBS_PAD_NONE;
    switch (SDL_GetGamepadAxisFromString(name)) {
    case SDL_GAMEPAD_AXIS_LEFT_TRIGGER:
        return GBS_PAD_LEFT_TRIGGER;
    case SDL_GAMEPAD_AXIS_RIGHT_TRIGGER:
        return GBS_PAD_RIGHT_TRIGGER;
    default:
        return (int)SDL_GetGamepadButtonFromString(name);
    }
}

const char *gbs_action_name(gbs_action action)
{
    return action_names[action];
}

/* --- Bindings ------------------------------------------------------------- */

static gbs_key parse_key(const char *text)
{
    gbs_key k = {SDL_SCANCODE_UNKNOWN, 0};
    static const struct {
        const char *prefix;
        unsigned mod;
    } prefixes[] = {{"Mod+", GBS_MOD_PRIMARY},
                    {"Alt+", GBS_MOD_ALT},
                    {"Shift+", GBS_MOD_SHIFT}};
    int again = 1;

    while (again) {
        size_t i;

        again = 0;
        for (i = 0; i < SDL_arraysize(prefixes); i++) {
            size_t n = strlen(prefixes[i].prefix);

            /* "Mod+" alone names no key: the '+' is then the key. */
            if (strncmp(text, prefixes[i].prefix, n) == 0 && text[n] != '\0') {
                k.mods |= prefixes[i].mod;
                text += n;
                again = 1;
            }
        }
    }
    if (*text != '\0')
        k.scancode = SDL_GetScancodeFromName(text);
    return k;
}

/* --- Reading the options -------------------------------------------------- */

/* Adds key = value when the file lacks key; nonzero when it was added. */
static int ensure(gbf_settings *s, const char *key, const char *value)
{
    if (gbf_settings_get(s, key) != NULL)
        return 0;
    (void)gbf_settings_set(s, key, value);
    return 1;
}

static unsigned pick(const char *value, const char *const *names,
                     unsigned count, unsigned fallback)
{
    unsigned i;

    for (i = 0; value != NULL && i < count; i++)
        if (strcmp(value, names[i]) == 0)
            return i;
    return fallback;
}

static void copy_text(char *out, size_t size, const char *value)
{
    (void)snprintf(out, size, "%s", value != NULL ? value : "");
}

/* Adds the missing keys; nonzero when any was added. */
static int add_defaults(gbf_settings *s)
{
    char key[GBF_SETTINGS_KEY];
    int added = 0;
    unsigned a;

    for (a = 0; a < GBS_ACTION_COUNT; a++) {
        (void)snprintf(key, sizeof key, "key.%s", action_names[a]);
        added |= ensure(s, key, default_keys[a]);
        (void)snprintf(key, sizeof key, "pad.%s", action_names[a]);
        added |= ensure(s, key, default_pad[a]);
    }
    added |= ensure(s, "pad.directions", "both");
    for (a = 0; a < GBF_PLAYERS; a++) {
        (void)snprintf(key, sizeof key, "player.%u", a + 1u);
        added |= ensure(s, key, "auto");
    }
    added |= ensure(s, "rumble", "strong");
    added |= ensure(s, "scale", "2");
    added |= ensure(s, "palette", "dmg");
    added |= ensure(s, "blending", "1");
    added |= ensure(s, "colour_correction", "balanced");
    added |= ensure(s, "border", "sgb");
    added |= ensure(s, "hud", "bottom-left");
    added |= ensure(s, "volume", "100");
    added |= ensure(s, "mute", "0");
    added |= ensure(s, "fast_forward", "0");
    added |= ensure(s, "fast_forward_mode", "hold");
    added |= ensure(s, "rewind_seconds", "120");
    added |= ensure(s, "rewind_megabytes", "256");
    added |= ensure(s, "audio_target", "2048");
    added |= ensure(s, "audio_cap", "6000");
    added |= ensure(s, "model", "auto");
    added |= ensure(s, "boot_rom_dir", "");
    added |= ensure(s, "skip_boot_rom", "0");
    added |= ensure(s, "saves_dir", "");
    added |= ensure(s, "printer_speed", "real");
    return added;
}

/* The text of a key binding, as parse_key() reads it. */
void gbs_config_format_key(SDL_Scancode scancode, unsigned mods, char *out,
                           size_t size)
{
    (void)snprintf(
        out, size, "%s%s%s%s", (mods & GBS_MOD_PRIMARY) ? "Mod+" : "",
        (mods & GBS_MOD_ALT) ? "Alt+" : "",
        (mods & GBS_MOD_SHIFT) ? "Shift+" : "", SDL_GetScancodeName(scancode));
}

static void read_options(gbs_app *app)
{
    const gbf_settings *s = app->settings;
    gbs_options *o = &app->options;
    char key[GBF_SETTINGS_KEY];
    long fast;
    unsigned a;

    for (a = 0; a < GBS_ACTION_COUNT; a++) {
        const char *v;

        (void)snprintf(key, sizeof key, "key.%s", action_names[a]);
        v = gbf_settings_get(s, key);
        o->keys[a] = parse_key(v != NULL ? v : "");
        (void)snprintf(key, sizeof key, "pad.%s", action_names[a]);
        v = gbf_settings_get(s, key);
        o->pad[a] = v != NULL ? gbs_pad_parse(v) : GBS_PAD_NONE;
    }
    o->directions = (gbs_directions)pick(gbf_settings_get(s, "pad.directions"),
                                         direction_names, 3, 2);
    for (a = 0; a < GBF_PLAYERS; a++) {
        (void)snprintf(key, sizeof key, "player.%u", a + 1u);
        o->player[a] = (uint8_t)pick(gbf_settings_get(s, key), control_names, 6,
                                     GBF_CONTROL_AUTO);
    }
    o->rumble = pick(gbf_settings_get(s, "rumble"), rumble_names, 3, 2);
    o->scale = (unsigned)gbf_settings_get_int(s, "scale", 2, 1, 8);
    o->palette = (gbf_palette_id)pick(gbf_settings_get(s, "palette"),
                                      palette_names, GBF_PALETTE_COUNT, 1);
    o->blending = gbf_settings_get_int(s, "blending", 1, 0, 1) != 0;
    o->colour = (gbf_colour_mode)pick(gbf_settings_get(s, "colour_correction"),
                                      colour_names, GBF_COLOUR_MODES,
                                      GBF_COLOUR_BALANCED);
    o->border =
        pick(gbf_settings_get(s, "border"), border_names, 3, GBS_BORDER_SGB);
    o->hud = pick(gbf_settings_get(s, "hud"), hud_names,
                  (unsigned)SDL_arraysize(hud_names), 0);
    o->volume = (unsigned)gbf_settings_get_int(s, "volume", 100, 0, 100);
    o->mute = gbf_settings_get_int(s, "mute", 0, 0, 1) != 0;
    fast = gbf_settings_get_int(s, "fast_forward", 0, 0, 4);
    o->fast_forward =
        fast == 2 || fast == 4 ? (uint8_t)fast : (uint8_t)GBF_FAST_UNCAPPED;
    o->fast_toggle =
        pick(gbf_settings_get(s, "fast_forward_mode"), fast_mode_names, 2, 0)
        == 1u;
    o->rewind_seconds =
        (unsigned)gbf_settings_get_int(s, "rewind_seconds", 120, 0, 3600);
    o->rewind_megabytes =
        (unsigned)gbf_settings_get_int(s, "rewind_megabytes", 256, 0, 4096);
    o->audio_target = (unsigned)gbf_settings_get_int(
        s, "audio_target", GBF_AUDIO_TARGET, 256, 48000);
    o->audio_cap = (unsigned)gbf_settings_get_int(s, "audio_cap", GBF_AUDIO_CAP,
                                                  256, 96000);
    o->model = gbf_model_parse(gbf_settings_get(s, "model"));
    copy_text(o->boot_rom_dir, sizeof o->boot_rom_dir,
              gbf_settings_get(s, "boot_rom_dir"));
    o->skip_boot_rom = gbf_settings_get_int(s, "skip_boot_rom", 0, 0, 1) != 0;
    copy_text(o->saves_dir, sizeof o->saves_dir,
              gbf_settings_get(s, "saves_dir"));
    o->printer_fast =
        pick(gbf_settings_get(s, "printer_speed"), printer_speed_names, 2, 0)
        == 1u;
}

void gbs_config_load(gbs_app *app)
{
    char *text = SDL_malloc(FILE_MAX);
    /* SDL adds an organisation folder only when one is named. */
    char *pref = SDL_GetPrefPath("", "gb-c");
    size_t size = 0;
    gb_persist_status s;

    gbf_settings_init(app->settings);
    app->settings_path[0] = '\0';
    if (pref != NULL) {
        (void)snprintf(app->settings_path, sizeof app->settings_path,
                       "%ssettings.txt", pref);
        SDL_free(pref);
        s = text != NULL
                ? gb_persist_read_file(app->settings_path, (uint8_t *)text,
                                       FILE_MAX, &size)
                : GB_PERSIST_IO_ERROR;
        /* A file that cannot be read, or kept whole, is left as it is:
         * the player runs with what it read and the defaults, and writes
         * nothing (as a .sav, ../loop/battery.h). */
        if (s == GB_PERSIST_OK
            && gbf_settings_parse(app->settings, text, size) != 0u)
            s = GB_PERSIST_TOO_LARGE;
        if (s != GB_PERSIST_OK && s != GB_PERSIST_NOT_FOUND) {
            SDL_Log("gb-c: %s cannot be kept whole; it will not be written",
                    app->settings_path);
            app->settings_path[0] = '\0';
            gbs_error(app, "settings.txt kept\nas is: read only");
        }
    }
    SDL_free(text);
    if (add_defaults(app->settings))
        gbs_config_save(app);
    read_options(app);
}

void gbs_config_save(gbs_app *app)
{
    /* The file is the first console's: the second's volume and mute,
     * which starts on, are its window's alone (link.c; A3). */
    const gbs_app *kept = GBS_FIRST(app);
    char *text;
    size_t n = 0;

    gbs_link_settings(app);
    if (app->four != NULL)
        gbs_four_options(app);
    if (app->settings_path[0] == '\0')
        return;
    text = SDL_malloc(FILE_MAX);
    if (text != NULL)
        n = gbf_settings_format(kept->settings, text, FILE_MAX);
    if (n == 0u
        || gb_persist_write_file(app->settings_path, (const uint8_t *)text, n)
               != GB_PERSIST_OK) {
        SDL_Log("gb-c: cannot write %s", app->settings_path);
        gbs_error(app, "Cannot write\nsettings.txt");
    }
    SDL_free(text);
}

void gbs_config_set_int(gbs_app *app, const char *key, long value)
{
    (void)gbf_settings_set_int(app->settings, key, value);
    gbs_config_save(app);
}

void gbs_config_changed(gbs_app *app, const char *key)
{
    unsigned old_scale = app->options.scale;

    read_options(app);
    gbs_config_save(app);
    if (strcmp(key, "scale") == 0 && app->options.scale != old_scale)
        gbs_video_resize(app);
    else if (strcmp(key, "palette") == 0 || strcmp(key, "blending") == 0
             || strcmp(key, "colour_correction") == 0)
        gbs_video_apply_options(app);
    else if (strcmp(key, "volume") == 0 || strcmp(key, "mute") == 0)
        gbs_audio_apply_options(app);
    else if (strcmp(key, "printer_speed") == 0)
        gbs_printer_apply_options(app);
    else if (strcmp(key, "fast_forward") == 0 && GBS_FIRST(app)->fast)
        gbs_set_fast_forward(app, app->options.fast_forward);
    else if (strcmp(key, "fast_forward_mode") == 0) {
        /* A change of mode starts with fast forward off. */
        GBS_FIRST(app)->fast_latched = 0;
        gbs_input_release(app);
    } else if (strncmp(key, "rewind_", 7) == 0)
        /* The rewind pool is taken once, at start-up (D15). */
        gbs_message(app, "Rewind: applies\nat the next start");
    else if (strcmp(key, "boot_rom_dir") == 0
             || strcmp(key, "skip_boot_rom") == 0)
        gbs_message(app, "Boot ROM: applies\nat the next reset");
    else if (strcmp(key, "model") == 0)
        /* Another model is another core: it starts with a reset or a
         * ROM, never under the running game (D23). */
        gbs_message(app, "Model: applies\nat the next reset");
}

/* --- The boot ROM --------------------------------------------------------- */

static int boot_rom(gbs_app *app, gb_model model, uint8_t *boot, int report)
{
    char path[GBS_PATH + 16];
    char text[48];
    size_t size = 0;
    const char *file = gbf_model_boot_file(model);
    const char *dir = app->options.boot_rom_dir;
    size_t len = strlen(dir);
    int slash = len > 0u && (dir[len - 1u] == '/' || dir[len - 1u] == '\\');

    if (app->options.skip_boot_rom || len == 0u)
        return 0;
    /* One file per model, taken only by its SHA-256 (../loop/model.h). */
    (void)snprintf(path, sizeof path, "%s%s%s", dir, slash ? "" : "/", file);
    if (gb_persist_read_file(path, boot, gbf_model_boot_size(model), &size)
            != GB_PERSIST_OK
        || size != gbf_model_boot_size(model)) {
        /* Names the file, which depends on the model. */
        (void)snprintf(text, sizeof text, "No %s\nin boot_rom_dir", file);
        if (report)
            gbs_error(app, text);
        return 0;
    }
    if (!gbf_model_boot_check(model, boot, size)) {
        if (report)
            gbs_error(app, "Boot ROM: wrong\nSHA-256, skipped");
        return 0;
    }
    return 1;
}

int gbs_config_boot_rom(gbs_app *app, gb_model model, uint8_t *boot)
{
    return boot_rom(app, model, boot, 1);
}

int gbs_config_boot_rom_quiet(gbs_app *app, gb_model model, uint8_t *boot)
{
    return boot_rom(app, model, boot, 0);
}
