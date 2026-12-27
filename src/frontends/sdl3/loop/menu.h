/*
 * menu.h - the player's menu with no SDL (docs/research/phase-9.md, D7,
 * D13): pages of items, moved through with six inputs, that read and
 * change the settings file's lines (settings.h) and report what only the
 * host can do (open a ROM, ask for a folder, wait for a key).
 *
 * The model is SameBoy's SDL menu (SDL/gui.c): a list of items per page,
 * up and down to select (wrapping at both ends, unlike SameBoy's, which
 * stops), left and right to cycle a value, Enter to act,
 * Escape to go back a page and, from the first page, to close the menu
 * (SDL/gui.c, the SDL_SCANCODE_ESCAPE case of run_gui()). An item that
 * cycles a value wraps around at both ends, as SameBoy's cycle_*()
 * handlers do; a number stops at its ends, as its volume does.
 *
 * The settings file is the menu's only state for options: an item names
 * its key, cycling writes the new value there, and the host reads its
 * options back from the file (sdl/config.c) and writes the file. So what
 * the menu shows is always what the file holds, and the menu is tested
 * without SDL. Items whose state is the host's own (the debug switches,
 * fullscreen) show a value the host supplies.
 *
 * Text: one line per row, the page's title first, then the items: '>'
 * in the first column marks the selected one, the label follows and the
 * value ends one column before the line's width, at least two blanks
 * after the label. A value too long for that keeps its end (a path's
 * last folder) after "...". A column is a UTF-8 code point, as SDL draws
 * one glyph per code point (SDL_RenderDebugText(), SDL_StepUTF8()), so a
 * cut or a step never splits a character; a line may thus take up to
 * GBF_MENU_LINE_SIZE bytes. A combining mark (a name in NFD, as macOS
 * may give) still takes a column of its own: SDL draws it as a glyph.
 *
 * Marquee: on the selected line, a label with no value that is too
 * long for its line (a recent ROM's file name), or a value too long for
 * the room after its label (a folder), scrolls through instead of being
 * cut: it holds at its start for GBF_MENU_MARQUEE_HOLD_MS, moves one
 * column every GBF_MENU_MARQUEE_STEP_MS until its end shows, holds there
 * as long and starts again. Any input, and opening the menu, take it
 * back to its start; the other lines are cut as above. The time is the
 * host's, reported with gbf_menu_advance(). gb-c's own choice: SameBoy's
 * menu lists no ROMs.
 *
 * Fixed sizes, no allocation: the pages are const tables of the host.
 */
#ifndef GBF_MENU_H
#define GBF_MENU_H

#include "settings.h"

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define GBF_MENU_DEPTH           6u  /* pages open at once */
#define GBF_MENU_WIDTH           40u /* widest line, without the NUL */
/* Bytes a line may take: a column is a UTF-8 code point, at most 4. */
#define GBF_MENU_LINE_SIZE       (4u * GBF_MENU_WIDTH + 1u)
#define GBF_MENU_MARQUEE_HOLD_MS 1000u /* at the start and at the end */
#define GBF_MENU_MARQUEE_STEP_MS 150u  /* per column */

typedef enum gbf_menu_kind {
    GBF_MENU_PAGE,    /* opens the page numbered by .page */
    GBF_MENU_ACTION,  /* reported to the host with its .id */
    GBF_MENU_CHOICE,  /* .key cycles through .values */
    GBF_MENU_NUMBER,  /* .key from .min to .max by .step */
    GBF_MENU_BINDING, /* .key holds a key or button the host waits for */
    GBF_MENU_FOLDER,  /* .key holds a folder the host asks for */
    GBF_MENU_RECENT   /* the recent ROM numbered .id, from 1; hidden
                         when there is none */
} gbf_menu_kind;

typedef struct gbf_menu_item {
    gbf_menu_kind kind;
    const char *label;
    unsigned id;     /* ACTION, RECENT */
    unsigned page;   /* PAGE */
    const char *key; /* CHOICE, NUMBER, BINDING, FOLDER */
    /* CHOICE: the values written to the file and the names shown, count
     * of each; a value the file holds that is not listed shows, and
     * cycles from, the one numbered fallback. */
    const char *const *values;
    const char *const *names;
    unsigned count, fallback;
    /* NUMBER: its range, step, default and unit ("%", "x"). */
    long min, max, step, def;
    const char *unit;
    /* BINDING, FOLDER: shown when the value is empty. */
    const char *empty;
} gbf_menu_item;

typedef struct gbf_menu_page {
    const char *title;
    const gbf_menu_item *items;
    unsigned count;
} gbf_menu_page;

typedef enum gbf_menu_input {
    GBF_MENU_UP,
    GBF_MENU_DOWN,
    GBF_MENU_LEFT,
    GBF_MENU_RIGHT,
    GBF_MENU_ENTER,
    GBF_MENU_BACK,
    GBF_MENU_CLEAR,      /* empties a binding or a folder */
    GBF_MENU_UP_REPEAT,  /* a held key's repeat: moves, but stops at the */
    GBF_MENU_DOWN_REPEAT /* ends instead of wrapping, as SameBoy's */
} gbf_menu_input;

typedef enum gbf_menu_result {
    GBF_MENU_NONE,       /* nothing for the host, but redraw */
    GBF_MENU_CHANGED,    /* .key changed in the settings: read them again */
    GBF_MENU_DO,         /* do the action .id */
    GBF_MENU_OPEN,       /* open the ROM at .path */
    GBF_MENU_CAPTURE,    /* wait for a key or button for .key, then call
                            gbf_menu_bind() or gbf_menu_cancel() */
    GBF_MENU_ASK_FOLDER, /* ask for a folder for .key, then
                            gbf_menu_set_folder() */
    GBF_MENU_CLOSED      /* the menu closed itself */
} gbf_menu_result;

typedef struct gbf_menu_event {
    gbf_menu_result result;
    unsigned id;      /* DO */
    const char *key;  /* CHANGED, CAPTURE, ASK_FOLDER */
    const char *path; /* OPEN: valid until the settings change */
} gbf_menu_event;

/* Private: of known size so that the host allocates it. */
typedef struct gbf_menu {
    const gbf_menu_page *pages;
    unsigned page_count;
    gbf_settings *settings;
    /* The host's value for an ACTION item, or NULL for none. */
    const char *(*value)(void *user, unsigned id);
    void *user;
    unsigned width, rows; /* of the text, the title line included */
    int open;
    const char *capturing; /* the binding's key while waiting, or NULL */
    unsigned depth;
    unsigned long marquee_ms; /* since the last input or the opening */
    struct {
        unsigned page, selection, scroll;
    } stack[GBF_MENU_DEPTH];
} gbf_menu;

/* Sets m up on pages (page 0 first) and settings, closed, for text of
 * width columns (at most GBF_MENU_WIDTH) and rows lines. value may be
 * NULL. */
void gbf_menu_init(gbf_menu *m, const gbf_menu_page *pages, unsigned page_count,
                   gbf_settings *settings,
                   const char *(*value)(void *user, unsigned id), void *user,
                   unsigned width, unsigned rows);

/* Opens the menu on its first page, first item; closes it. */
void gbf_menu_open(gbf_menu *m);
void gbf_menu_close(gbf_menu *m);

/* One input while the menu is open (ignored while capturing). */
gbf_menu_event gbf_menu_input_event(gbf_menu *m, gbf_menu_input input);

/* Ends a capture: writes text (a key or button in the file's syntax) as
 * the binding, or leaves it as it was. */
gbf_menu_event gbf_menu_bind(gbf_menu *m, const char *text);
void gbf_menu_cancel(gbf_menu *m);

/* The folder the host was asked for (GBF_MENU_ASK_FOLDER), into key. */
gbf_menu_event gbf_menu_set_folder(gbf_menu *m, const char *key,
                                   const char *folder);

/* ms milliseconds of the host's time have passed (the marquee). */
void gbf_menu_advance(gbf_menu *m, unsigned ms);

/* The key of the selected item (a CHOICE, NUMBER, BINDING or FOLDER),
 * or NULL. */
const char *gbf_menu_selected_key(const gbf_menu *m);

/* The text of line row (0 the title) into out, width bytes and a NUL
 * (out holds at least GBF_MENU_LINE_SIZE bytes). Returns 1 when the line
 * is the selected one, else 0; an empty line past the last item is "". */
int gbf_menu_line(const gbf_menu *m, unsigned row, char *out);

/* The gamepad buttons that enter and go back in the menu, as the host's
 * numbers (SDL's; -1 when unbound), as SameBoy's menu reads them
 * (SDL/gui.c:2531-2539): the button bound to the Game Boy's A enters,
 * those bound to B and to the menu action go back, and no other button
 * does either, whatever its position. A gamepad with A or both of B and
 * the menu unbound has no way to enter or to go back, as in SameBoy; the
 * keyboard's Return and Escape always do. Only entering and going back
 * follow SameBoy: moving uses the physical D-pad and left stick, where
 * SameBoy reads the buttons bound to the directions and the hat
 * (gui.c:2540-2543). A button bound to several actions takes the first
 * of A, then B or the menu; SameBoy gives a button only the first role
 * of its enum (get_joypad_button(), gui.c:2207), so such a button can
 * differ (Start and the menu on one button goes back here and does
 * nothing there): a known limit, not imitated. */
typedef struct gbf_menu_pad {
    int a, b, menu;
    /* The button bound to Select empties a binding or a folder, as
     * Backspace does, so a gamepad alone can clear one; A, B and the menu
     * come first when they share its button. */
    int clear;
} gbf_menu_pad;

/* Sets *in to what button does in the menu and returns 1, or returns 0
 * when it does nothing there (the D-pad is the host's). */
int gbf_menu_pad_button(const gbf_menu_pad *pad, int button,
                        gbf_menu_input *in);

/* A trigger, which SDL reports as an axis from 0 to 32767, taken as a
 * button with SameBoy's stick thresholds and hysteresis (JOYSTICK_HIGH
 * and JOYSTICK_LOW, SDL/main.c): pressed above GBF_PAD_PRESS, let go
 * below GBF_PAD_RELEASE. *pressed holds its state; returns 1 when value
 * changes it, else 0. The menu and the game share one state per trigger,
 * so a trigger held while the menu opens or closes is not pressed
 * twice. */
#define GBF_PAD_PRESS   0x4000
#define GBF_PAD_RELEASE 0x3000
int gbf_pad_trigger(unsigned char *pressed, int value);

/* The players' setting (docs/research/phase-14.md, the addendum of D12,
 * A7): what plays each of the four players. A player is a linked
 * console, or a controller of a Super Game Boy game that reads several.
 * A device is the keyboard, 0, or the gamepad in slot 1 to 4, in the
 * order they were connected. */
#define GBF_PLAYERS 4u
#define GBF_DEVICES 5u
enum {
    GBF_CONTROL_AUTO,
    GBF_CONTROL_KEYBOARD,
    GBF_CONTROL_PAD1 /* to GBF_CONTROL_PAD1 + 3 */
};

/* What joins the consoles: nothing, one console alone; the link cable, two;
 * the Four Player Adapter, up to four. */
enum { GBF_JOIN_NONE, GBF_JOIN_CABLE, GBF_JOIN_ADAPTER };

/* The player, 0 to 3, device plays. A device a player's control names
 * plays that player, the first of them, whatever the rest. Any other
 * plays by "Auto":
 *   - with no cable, the first player, but a gamepad past the first
 *     its own number while the game has asked the Super Game Boy for
 *     sgb_players controllers (gb_sgb_players(): 1, 2 or 4; 1 on any
 *     other model), so every gamepad plays a one-player game
 *     (docs/research/phase-13.md, D23);
 *   - with the cable, the console whose window has the focus,
 *     0 or 1, but the second gamepad always console 2, also when an
 *     SGB2's game reads several controllers (the maintainer's decision,
 *     2026-12-15);
 *   - with the adapter, a gamepad the player of its number, whichever
 *     console is active, and the keyboard the active one, focus, 0 to 3
 *     (the maintainer's decision, 2026-12-27; docs/research/phase-17.md,
 *     B3). A player whose port is empty plays nothing, which the host
 *     sees to.
 * Devices that play the same player have their buttons combined (the
 * maintainer's decision, 2026-12-15). */
unsigned gbf_player_of(const uint8_t control[GBF_PLAYERS], unsigned device,
                       int join, unsigned focus, unsigned sgb_players);

/* Where a player sits. With no cable, at the first console's controller
 * of its number. With the cable, players 1 and 2 at the first
 * controller of consoles 0 and 1, and players 3 and 4 at the second and
 * third controllers of sgb_console, the console that is an SGB2 (the
 * first when both are, so the second's are then out of reach): the
 * only way to them while linked. With the adapter, at the first
 * controller of the console on the port of its number. */
unsigned gbf_player_console(unsigned player, int join, unsigned sgb_console);
unsigned gbf_player_controller(unsigned player, int join);

#ifdef __cplusplus
}
#endif

#endif /* GBF_MENU_H */
