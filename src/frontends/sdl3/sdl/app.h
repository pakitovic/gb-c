/*
 * app.h - the SDL3 layer of the player (docs/research/phase-9.md, D12,
 * D15): the window and its picture, the audio stream, the keyboard and
 * gamepads, rumble, the file dialog, the settings file, the .sav policy,
 * the hotkeys and the on-screen text.
 *
 * The emulation and its timing live in the loop with no SDL (../loop/):
 * this layer is one of its hosts (gbf_host), as the headless mode is
 * another. It never runs the core itself and never passes host time to
 * it: the only host clock the core's state sees is the Unix time read for
 * the .sav (D23).
 *
 *   main.c    start-up, the main loop, opening ROMs, the loop's host
 *   video.c   window, integer-scaled picture, on-screen text, screenshot
 *   audio.c   the audio stream the loop paces against (D19)
 *   input.c   bindings, keyboard, gamepads and their rumble (D13, D24)
 *   config.c  the settings file, the options it holds, the boot ROMs
 *   menu.c    the menu: its pages, its input and its drawing (D7, D13)
 *   link.c    the second console's window and the cable between the two
 *             (docs/research/phase-14.md, the addendum of D12)
 *   four.c    the consoles on a Four Player Adapter, all in one window
 *             (docs/research/phase-17.md, its addendum)
 *   printer.c the Game Boy Printer, its paper and the paper's window
 *             (docs/research/phase-18.md, its addendum)
 *
 * Unlike the core, this layer may allocate, and it does so once at
 * start-up (D15).
 */
#ifndef GBS_APP_H
#define GBS_APP_H

#include "loop/battery.h"
#include "loop/border.h"
#include "loop/grid.h"
#include "loop/hub.h"
#include "loop/loop.h"
#include "loop/menu.h"
#include "loop/model.h"
#include "loop/pair.h"
#include "loop/paper.h"
#include "loop/picture.h"
#include "loop/printer.h"
#include "loop/settings.h"

#include "gb/gb_persist.h"

#include <SDL3/SDL.h>

#include <stddef.h>
#include <stdint.h>

/* The largest cartridge ROM (MBC5, 8 MiB). */
#define GBS_MAX_ROM  (8ul * 1024ul * 1024ul)
#define GBS_PATH     GBF_BATTERY_PATH
#define GBS_MAX_PADS 4

/* What the keyboard and the gamepads can be bound to (D13). The first
 * eight are the Game Boy's buttons, in GB_BUTTON_* bit order. */
typedef enum gbs_action {
    GBS_RIGHT,
    GBS_LEFT,
    GBS_UP,
    GBS_DOWN,
    GBS_A,
    GBS_B,
    GBS_SELECT,
    GBS_START,
    GBS_FAST_FORWARD, /* held */
    GBS_REWIND,       /* held */
    GBS_PAUSE,
    GBS_RESET,
    GBS_OPEN,
    GBS_FULLSCREEN,
    GBS_SCREENSHOT,
    GBS_MUTE,
    GBS_LAYER_BG,
    GBS_LAYER_WINDOW,
    GBS_LAYER_OBJ,
    GBS_CH1,
    GBS_CH2,
    GBS_CH3,
    GBS_CH4,
    /* The ten save-state slots (slots.c): GBS_SAVE_STATE_0 + n saves slot
     * n, GBS_LOAD_STATE_0 + n loads it. */
    GBS_SAVE_STATE_0,
    GBS_SAVE_STATE_9 = GBS_SAVE_STATE_0 + 9,
    GBS_LOAD_STATE_0,
    GBS_LOAD_STATE_9 = GBS_LOAD_STATE_0 + 9,
    GBS_QUIT,
    GBS_MENU,
    GBS_NEXT_PLAYER, /* another console on the adapter is the active one */
    GBS_ENLARGE,     /* that one alone in the window, or all */
    GBS_ACTION_COUNT
} gbs_action;

#define GBS_BUTTON_COUNT 8

/* Modifiers of a key binding. GBS_MOD_PRIMARY is Cmd on macOS and Ctrl
 * elsewhere, as SameBoy's MODIFIER (SDL/main.c). */
#define GBS_MOD_PRIMARY 0x1u
#define GBS_MOD_ALT     0x2u
#define GBS_MOD_SHIFT   0x4u

/* A gamepad control an action is bound to: an SDL_GamepadButton, or one
 * of the two triggers, which SDL reports as axes (on the Switch Pro
 * Controller ZL and ZR, digital as they are) and the player takes as
 * buttons pressed past a threshold (input.c); GBS_PAD_NONE unbound. */
#define GBS_PAD_NONE          ((int)SDL_GAMEPAD_BUTTON_INVALID)
#define GBS_PAD_LEFT_TRIGGER  ((int)SDL_GAMEPAD_BUTTON_COUNT)
#define GBS_PAD_RIGHT_TRIGGER (GBS_PAD_LEFT_TRIGGER + 1)

typedef struct gbs_key {
    SDL_Scancode scancode; /* SDL_SCANCODE_UNKNOWN: unbound */
    unsigned mods;
} gbs_key;

/* Which gamepad controls move the D-pad (D13). */
typedef enum gbs_directions {
    GBS_DIRECTIONS_DPAD,
    GBS_DIRECTIONS_STICK,
    GBS_DIRECTIONS_BOTH
} gbs_directions;

/* The options the settings file holds (config.c reads them). */
/* Where the status text goes (the hud setting): bit 0 at the right, else
 * at the left; bit 1 at the top, else at the bottom; GBS_HUD_OFF none. */
#define GBS_HUD_RIGHT 1u
#define GBS_HUD_TOP   2u
#define GBS_HUD_OFF   4u

/* When the Super Game Boy's border shows (the border setting), as
 * SameBoy's GB_BORDER_NEVER, _SGB and _ALWAYS: never, around an SGB, or
 * also borrowed around any other model (docs/research/phase-13.md, D23,
 * D25). */
#define GBS_BORDER_OFF    0u
#define GBS_BORDER_SGB    1u
#define GBS_BORDER_ALWAYS 2u

typedef struct gbs_options {
    gbs_key keys[GBS_ACTION_COUNT];
    int pad[GBS_ACTION_COUNT]; /* a control (GBS_PAD_*), or GBS_PAD_NONE */
    gbs_directions directions;
    /* What plays each player, GBF_CONTROL_* (../loop/menu.h;
     * docs/research/phase-14.md, the addendum of D12, A7). */
    uint8_t player[GBF_PLAYERS];
    unsigned rumble; /* 0 off, 1 weak, 2 strong (D24) */
    unsigned scale;  /* window scale, 1-8 */
    gbf_palette_id palette;
    int blending;
    gbf_colour_mode colour; /* the colour correction */
    unsigned border;        /* GBS_BORDER_* */
    unsigned hud;           /* GBS_HUD_*: the status text's corner, or none */
    unsigned volume;        /* 0-100 */
    int mute;
    uint8_t fast_forward; /* 2, 4 or GBF_FAST_UNCAPPED */
    int fast_toggle;      /* a press turns fast forward on or off */
    unsigned rewind_seconds;
    unsigned rewind_megabytes;
    unsigned audio_target, audio_cap; /* D19 */
    gb_model model; /* of the next reset or ROM (D23), or GBF_MODEL_AUTO */
    char boot_rom_dir[GBS_PATH]; /* "" none */
    int skip_boot_rom;
    char saves_dir[GBS_PATH]; /* "" beside the ROM */
    int printer_fast;         /* its motor (../loop/printer.h) */
} gbs_options;

/* The consoles on a Four Player Adapter (four.c), the first on port 1. */
typedef struct gbs_four {
    gbf_hub hub;
    struct gbs_app *port[GB_DMG07_PORTS]; /* NULL: an empty port */
    int enlarged;      /* the window shows the active console alone */
    SDL_Surface *grid; /* else this: every picture in its cell (video.c) */
} gbs_four;

/* The printer on the port, its strip and its window (printer.c). */
typedef struct gbs_printer gbs_printer;

typedef struct gbs_app {
    /* SDL */
    SDL_Window *window;
    SDL_Renderer *renderer;
    SDL_Texture *texture;
    SDL_AudioStream *stream; /* NULL: no device, the queue is simulated */
    uint64_t silent_ns;      /* the simulated queue's clock */
    size_t silent_queued;
    SDL_Gamepad *pads[GBS_MAX_PADS];
    Uint32 open_event;         /* registered: the dialog chose a file (code 0),
                                  a folder for the key in data2 (code 1), or the
                                  open dialog closed with none (code 2) */
    int dialog_open;           /* the open dialog is up: the loop waits */
    SDL_AtomicInt dialog_lost; /* its closing event could not be posted */

    /* The loop and its memory */
    gbf_loop *loop;
    void *core_memory;
    void *rewind_memory;
    size_t rewind_size;
    gbf_picture picture;
    uint32_t pixels[GB_SGB_WIDTH * GB_SGB_HEIGHT]; /* as shown */
    int view_w, view_h;     /* the picture shown: 160x144, or 256x224 with
                               a border (video.c) */
    int window_w, window_h; /* the picture the window is sized for: that
                               one, or the whole grid of a session on the
                               adapter */
    int size_owed;          /* the window has not taken that picture's size */
    /* The border borrowed for the running ROM on a model that is not an
     * SGB (loop/border.h): looked for once per ROM, when first wanted. */
    uint16_t borrowed[GB_SGB_WIDTH * GB_SGB_HEIGHT];
    int border_tried, has_border;

    /* The cartridge: two buffers, so a failed load keeps the old one */
    uint8_t *rom[2];
    unsigned rom_live; /* index of the running one */
    int have_rom;
    size_t rom_size;  /* of the running one */
    gb_model running; /* the choice it runs as: a DMG-A or an AGB-0 too,
                         which the loop knows by the model the core
                         runs (loop/model.h) */
    char rom_path[GBS_PATH];
    uint8_t rom_sha256[GB_PERSIST_SHA256_SIZE]; /* the states' envelope */
    uint8_t boot[GB_CGB_BOOT_ROM_SIZE];
    gbf_battery *battery;

    /* Settings */
    gbf_settings *settings;
    char settings_path[GBS_PATH];
    gbs_options options;

    /* Input */
    uint8_t held_key[GBS_ACTION_COUNT];
    uint8_t held_pad[GBS_ACTION_COUNT];
    /* GB_BUTTON_* bits each gamepad holds, by its slot in pads, and its
     * left stick's directions, kept by the first console for both
     * (GBS_FIRST()): the players' setting says whose they are
     * (gbs_input_buttons()). */
    uint8_t pad_buttons[GBS_MAX_PADS];
    uint8_t pad_stick[GBS_MAX_PADS];
    unsigned char trigger[2]; /* the triggers pressed (gbf_pad_trigger) */
    int fast, rewinding;      /* the pause is the loop's (gbf_loop_paused()) */
    int fast_latched;         /* fast forward turned on, with fast_toggle */
    uint8_t layers, muted;

    /* The menu (menu.c) */
    gbf_menu menu;
    const char *folder_key;  /* the folder the dialog was opened for */
    int8_t stick_x, stick_y; /* the left stick's direction in the menu */
    uint64_t menu_drawn;     /* SDL_GetTicks() at its last drawing */

    /* On-screen text */
    char message[64];
    uint64_t message_until; /* SDL_GetTicks() */
    int message_is_error;   /* shown even with the HUD off */
    int quit;

    /* The link cable (link.c): a second gbs_app is the second console,
     * with its own window, stream, loop, cartridge and menu, while the
     * cable is plugged. */
    struct gbs_app *peer;  /* the other console, or NULL with no cable */
    gbf_pair *pair;        /* the session, the same one for both */
    unsigned console;      /* 0, or 1 for the second console; on the
                              adapter, its port */
    struct gbs_app *first; /* the first console of the session, which is
                              itself when it is alone */
    gbs_four *four;        /* the adapter's session, the same one for all
                              its consoles, or NULL */
    gbs_printer *printer;  /* on the port of a console that is alone, or
                              NULL */
    int second_files;      /* it opened the ROM file the other was running:
                              its game is the .sa2 and its slots the
                              .sa2.s0 to .sa2.s9 (A8) */
    /* Kept by the first console alone (GBS_FIRST()), with the gamepads,
     * the open dialog's state, fast, fast_latched and quit above: */
    int focus;      /* the console whose window has the focus; on the
                       adapter, the active one's port */
    int dialog_for; /* whose ROM the open dialog picks: a console, or
                       GBS_DIALOG_LINK for a second console to plug */
    int unplug;     /* the cable is unplugged before the next frames */
} gbs_app;

/* The first console of app's session: app itself with no cable. */
#define GBS_FIRST(app)  ((app)->first)
#define GBS_DIALOG_LINK 2

/* main.c */
/* A console with its memory, nothing started; NULL when there is none. */
gbs_app *gbs_app_new(void);
void gbs_app_free(gbs_app *app);
/* Starts its loop, with the rewind of the options when rewind is set:
 * 0, or -1. */
int gbs_app_start_loop(gbs_app *app, int rewind);
uint64_t gbs_unix_time(void);
int gbs_open_rom(gbs_app *app, const char *path);
/* Starts the ROM in buffer index (size bytes, read from path) in app, as
 * the model of its options: 0, or -1 with a message. */
int gbs_start_rom(gbs_app *app, unsigned index, size_t size, const char *path);
void gbs_reset(gbs_app *app);
/* Writes the .sav now (D22); the first console's on the adapter, every
 * console's. */
void gbs_flush_battery(gbs_app *app);

/* slots.c: saves or loads save-state slot 0-9 of the running ROM, with a
 * message either way. */
void gbs_save_state(gbs_app *app, unsigned slot);
void gbs_load_state(gbs_app *app, unsigned slot);

/* video.c */
int gbs_video_init(gbs_app *app);
void gbs_video_quit(gbs_app *app);
void gbs_video_apply_options(gbs_app *app);
/* A mouse event's place, of the window's, becomes one of its picture as
 * things stand. 0 when it cannot be told. */
int gbs_video_to_picture(gbs_app *app, SDL_Event *e);
/* The window at the options' scale, once it is not fullscreen. */
void gbs_video_resize(gbs_app *app);
void gbs_video_present(gbs_app *app);
void gbs_video_toggle_fullscreen(gbs_app *app);
void gbs_video_screenshot(gbs_app *app);
/* The path of a picture taken now: that of the .sav with "-", what and the
 * date in place of ".sav", and ".png". 0, or -1. */
int gbs_dated_path(gbs_app *app, const char *what, char *path, size_t size);
void gbs_message(gbs_app *app, const char *text);
/* A message that reports a failure, which the HUD's Off still shows. */
void gbs_error(gbs_app *app, const char *text);

/* audio.c */
void gbs_audio_init(gbs_app *app);
void gbs_audio_quit(gbs_app *app);
void gbs_audio_apply_options(gbs_app *app);
void gbs_audio_clear(gbs_app *app);
size_t gbs_audio_queued(void *user);
void gbs_audio_push(void *user, const int16_t *samples, size_t frames);

/* input.c */
void gbs_input_event(gbs_app *app, const SDL_Event *e);
/* The buttons held for controller 0 to 3 of app's console: those of
 * every device, the keyboard and the gamepads, that plays the player
 * who sits there (gbf_player_of(), ../loop/menu.h; the "Player N"
 * settings, docs/research/phase-14.md, the addendum of D12, A7). */
uint8_t gbs_input_buttons(const gbs_app *app, unsigned controller);
void gbs_input_rumble(void *user, uint32_t share);
void gbs_input_quit(gbs_app *app);
/* GBS_MOD_* of SDL's modifiers. */
unsigned gbs_input_mods(SDL_Keymod mod);
/* A trigger's axis moved: its control (GBS_PAD_*_TRIGGER) when it crossed
 * the press or release threshold, with *down set, else GBS_PAD_NONE. The
 * menu and the game share the state, so a trigger held while the menu
 * opens or closes is not pressed twice. */
int gbs_input_trigger(gbs_app *app, SDL_GamepadAxis axis, int value, int *down);
/* Lets go of every key and button held (the menu opened). */
void gbs_input_release(gbs_app *app);
/* The open dialog for app's ROM or, with link, for the ROM of a second
 * console to plug (A2). */
void gbs_input_open_dialog(gbs_app *app, int link);
/* The open dialog closed (failed: it could not be shown). */
void gbs_input_dialog_closed(gbs_app *app, int failed);
/* Lifts the dialog's pause if its closing event was lost. */
void gbs_input_dialog_check(gbs_app *app);
void gbs_input_toggle_layer(gbs_app *app, uint8_t layer);
void gbs_input_toggle_channel(gbs_app *app, unsigned channel);

/* link.c */
/* Plugs the cable: opens a second window on the ROM at path, as the
 * model of the options, and joins it to first's console. 0, or -1 with
 * a message, first running on alone. */
int gbs_link_open(gbs_app *first, const char *path);
/* Asks for the cable to be unplugged before the next frames, from
 * either console, with why as an error or, when NULL, a plain message:
 * the second window is not closed under the event being handled. */
void gbs_link_unplug(gbs_app *app, const char *why);
/* Unplugs now: the second console is saved, closed and freed. */
void gbs_link_close(gbs_app *first);
/* app was reset, or loaded a ROM or a state: it stays plugged, or the
 * cable is unplugged when its model has no port (A4, A6). */
void gbs_link_restarted(gbs_app *app);
/* app's settings changed: the other console takes them, but for its
 * own volume and mute (A3). */
void gbs_link_settings(gbs_app *app);
/* The player's pause and fast forward, the session's with the cable
 * plugged (A4). */
void gbs_set_paused(gbs_app *app, int on);
void gbs_set_fast_forward(gbs_app *app, uint8_t speed);

/* four.c */
/* The console whose window, stream, messages and hotkeys app uses: the
 * first on the adapter, else app itself. */
gbs_app *gbs_screen(gbs_app *app);
/* The console that the keyboard, the sound and the switches of one console
 * are for: the active one on the adapter, else app itself (B3, B4). */
gbs_app *gbs_active(gbs_app *app);
/* The consoles that act as one with app, app itself or, for the first on
 * the adapter, every one, in the order of the ports. Returns how many. */
unsigned gbs_consoles(gbs_app *app, gbs_app *of[GB_DMG07_PORTS]);
/* Bit n set for a console on port n (../loop/grid.h). */
unsigned gbs_four_plugged(const gbs_four *four);
/* Puts a console on port, 1 to 3, which is empty, with the first's ROM, and
 * the first on an adapter when it is not yet. 0, or -1 with a message. */
int gbs_four_plug(gbs_app *first, unsigned port);
/* Puts one there or takes it away; with the last goes the adapter (B2). */
void gbs_four_toggle(gbs_app *first, unsigned port);
/* Unplugs the adapter, if any, with why as an error or, when NULL, a plain
 * message: the first console runs on alone. */
void gbs_four_close(gbs_app *first, const char *why);
/* The others take the first's options; and the ROM it has just started. */
void gbs_four_options(gbs_app *first);
void gbs_four_rom(gbs_app *first);
/* Every console was reset or loaded a ROM: the adapter starts again, or is
 * unplugged when their model has no port (B5). */
void gbs_four_restarted(gbs_app *first);
/* The console on port, the next one, or the one drawn at x, y of the
 * window's picture becomes the active one (B1). */
void gbs_four_show(gbs_app *first, unsigned port);
void gbs_four_next(gbs_app *first);
void gbs_four_click(gbs_app *first, float x, float y);
/* The active console alone in the window, or all again. */
void gbs_four_enlarge(gbs_app *first);
/* A slot of the whole session (B7). */
void gbs_four_save_state(gbs_app *first, unsigned slot);
void gbs_four_load_state(gbs_app *first, unsigned slot);

/* printer.c */
/* Plugs the printer in: 0, or -1 with a message. Or in and out: out, its
 * paper is kept first, and one that cannot be leaves it in. */
int gbs_printer_plug(gbs_app *app);
void gbs_printer_toggle(gbs_app *app);
/* After app ran frames: writes the picture that ended in them (C2). */
void gbs_printer_frames(gbs_app *app, unsigned frames);
/* Writes the strip, which is about to be lost, unless it is blank or
 * written already. 0, or -1 with a message when it could not be. */
int gbs_printer_keep(gbs_app *app);
/* app was reset or loaded a ROM: the printer is unplugged when its model has
 * no port. */
void gbs_printer_restarted(gbs_app *app);
void gbs_printer_apply_options(gbs_app *app);
void gbs_printer_quit(gbs_app *app);
/* Its window: whether it is to be seen, the menu's switch, an event of its
 * own (1 when it took it), and its drawing. */
int gbs_printer_open(const gbs_app *app);
void gbs_printer_toggle_window(gbs_app *app);
int gbs_printer_event(gbs_app *app, const SDL_Event *e);
void gbs_printer_present(gbs_app *app);
/* The loop's bytes of a snapshot (gbf_host.save_extra, load_extra). */
void gbs_printer_save_mark(void *user, uint8_t *mark);
void gbs_printer_load_mark(void *user, const uint8_t *mark);

/* menu.c */
void gbs_menu_init(gbs_app *app);
void gbs_menu_open(gbs_app *app);
void gbs_menu_close(gbs_app *app);
/* An event while the menu is open: 1 when the menu took it. */
int gbs_menu_event(gbs_app *app, const SDL_Event *e);
/* The folder dialog of the menu chose folder for key. */
void gbs_menu_folder(gbs_app *app, const char *key, const char *folder);
/* Draws the menu over the picture (video.c, when it is open). */
void gbs_menu_draw(gbs_app *app);

/* config.c */
void gbs_config_load(gbs_app *app);
void gbs_config_save(gbs_app *app);
/* Sets an option of the file and writes the file. */
void gbs_config_set_int(gbs_app *app, const char *key, long value);
const char *gbs_action_name(gbs_action action);
/* A gamepad control's settings name (SDL's, "lefttrigger" and
 * "righttrigger" for the triggers) and back; NULL or GBS_PAD_NONE when
 * there is none. */
const char *gbs_pad_name(int control);
int gbs_pad_parse(const char *name);
/* The binding text of a key with GBS_MOD_* mods, as the file holds it. */
void gbs_config_format_key(SDL_Scancode scancode, unsigned mods, char *out,
                           size_t size);
/* key changed in the settings (the menu): reads the options back,
 * applies what changed and writes the file. */
void gbs_config_changed(gbs_app *app, const char *key);
/* The boot ROM of model into boot (gbf_model_boot_size() bytes), read
 * from the options' folder each time: 1 found and checked, 0 none to use
 * (a message says why when one was expected). */
int gbs_config_boot_rom(gbs_app *app, gb_model model, uint8_t *boot);
/* The same with no message, for the throwaway SGB of a borrowed border. */
int gbs_config_boot_rom_quiet(gbs_app *app, gb_model model, uint8_t *boot);

#endif /* GBS_APP_H */
