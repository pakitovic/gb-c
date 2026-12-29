/*
 * printer.c - the Game Boy Printer in the player (app.h;
 * docs/research/phase-18.md, "Addendum: the printer in the SDL3 player",
 * C1 to C7).
 *
 * The printer is on the port of the only console: the link cable and the
 * Four Player Adapter are refused while it is plugged in, and it with them.
 * Its paper is one strip (../loop/paper.h) in a window of its own, which
 * opens by itself, without taking the keyboard from the game, when a strip
 * begins. Closing it only hides it. A picture is one PNG beside the .sav,
 * however many pages the game printed it in, written when it ends (C2) or
 * before it would be lost: when the printer is unplugged, another ROM is
 * opened, the strip is full or the player quits. It stays in the window
 * until the next one begins.
 *
 * Each dot is a pixel of the file, in the greys of the headless mode's
 * (docs/research/phase-18.md, "Step 3 as built").
 */
#include "app.h"

#include <stdio.h>
#include <string.h>

/* The longest strip: some 157 pages with their margins, in 5 MB. */
#define SHEETS 2048u

/* Clocks of a frame. */
#define FRAME_CLOCKS 70224u

#define MARGIN 4 /* dots at each side of the strip in the window */
#define SHOWN_ROWS                                                             \
    224 /* of the window when it opens: a page, 208, and more                  \
         */
#define DESK        0x55, 0x57, 0x5E, 0xFF
#define SCROLL_ROWS 16.0f /* for a notch of the wheel */

struct gbs_printer {
    gb_printer_t device;
    gbf_paper paper;
    uint8_t *dots;
    int unsaved;              /* the strip ended, and is not in its file */
    uint32_t named;           /* the strip that path is of, plus 1 */
    char path[GBS_PATH + 64]; /* its file */
    int open;                 /* its window is to be seen */
    uint32_t back;            /* rows scrolled up from the end */
    SDL_Window *window;
    SDL_Renderer *renderer;
    SDL_Texture *texture; /* tall rows of paper */
    int tall;
};

static const SDL_Color greys[4] = {{255, 255, 255, 255},
                                   {170, 170, 170, 255},
                                   {85, 85, 85, 255},
                                   {0, 0, 0, 255}};

/* --- The strip ------------------------------------------------------------ */

/* A strip that went on after a rewind goes to the file it had: it is the
 * same picture. */
static int save(gbs_app *app)
{
    gbs_printer *p = app->printer;
    SDL_Surface *surface;
    SDL_Palette *palette;
    int ok = 0;

    if (p->named != p->paper.strip + 1u) {
        if (gbs_dated_path(app, "printer-", p->path, sizeof p->path) != 0)
            return 0;
        p->named = p->paper.strip + 1u;
    }
    surface = SDL_CreateSurfaceFrom(
        GB_PRINTER_WIDTH, (int)gbf_paper_rows(&p->paper),
        SDL_PIXELFORMAT_INDEX8, p->paper.dots, GB_PRINTER_WIDTH);
    if (surface == NULL)
        return 0;
    palette = SDL_CreateSurfacePalette(surface);
    if (palette != NULL
        && SDL_SetPaletteColors(palette, greys, 0, (int)SDL_arraysize(greys)))
        ok = SDL_SavePNG(surface, p->path);
    SDL_DestroySurface(surface);
    if (ok)
        SDL_Log("gb-c: %s", p->path);
    return ok;
}

int gbs_printer_keep(gbs_app *app)
{
    gbs_printer *p = app->printer;

    if (p == NULL)
        return 0;
    if (gbf_paper_end(&p->paper))
        p->unsaved = 1;
    if (!p->unsaved)
        return 0;
    if (!save(app)) {
        gbs_error(app, "Cannot write\nthe paper");
        return -1;
    }
    p->unsaved = 0;
    gbs_message(app, "Paper saved");
    return 0;
}

void gbs_printer_frames(gbs_app *app, unsigned frames)
{
    gbs_printer *p = app->printer;

    /* A frame shown while going back is run again: its picture may yet be
     * taken in. */
    if (p == NULL || frames == 0u || app->loop->rewinding)
        return;
    if (gbf_paper_run(&p->paper, &p->device, frames * FRAME_CLOCKS)) {
        p->unsaved = 1;
        (void)gbs_printer_keep(app);
    }
}

static int fullscreen(const gbs_app *app)
{
    return (SDL_GetWindowFlags(app->window) & SDL_WINDOW_FULLSCREEN) != 0u;
}

/* A sheet left the printer. */
static void on_paper(void *user, const uint8_t *dots, unsigned exposure)
{
    gbs_app *app = user;
    gbs_printer *p = app->printer;

    (void)exposure; /* not in the picture (D5) */
    /* What cannot be written stays, and what comes out is lost, which the
     * message says. */
    if (p->unsaved && gbs_printer_keep(app) != 0)
        return;
    if (gbf_paper_rows(&p->paper) == 0u || p->paper.ended) {
        p->open = 1;
        p->back = 0;
        if (fullscreen(app)) /* where its window waits (C1) */
            gbs_message(app, "Printing");
    }
    if (gbf_paper_add(&p->paper, dots) != 0 /* full: another begins */
        && (gbs_printer_keep(app) != 0 || gbf_paper_add(&p->paper, dots) != 0))
        return;
    if (p->back > 0u) /* what is being looked at stays still */
        p->back += GB_PRINTER_ROWS;
}

/* The rewind's snapshots hold where the strip was (../loop/paper.h). */
void gbs_printer_save_mark(void *user, uint8_t *mark)
{
    const gbs_app *app = user;

    if (app->printer != NULL)
        gbf_paper_save(&app->printer->paper, mark);
}

void gbs_printer_load_mark(void *user, const uint8_t *mark)
{
    gbs_app *app = user;

    if (app->printer != NULL)
        gbf_paper_restore(&app->printer->paper, mark);
}

/* --- Plugging ------------------------------------------------------------- */

static void close_window(gbs_printer *p)
{
    SDL_DestroyTexture(p->texture);
    SDL_DestroyRenderer(p->renderer);
    SDL_DestroyWindow(p->window);
    p->texture = NULL;
    p->renderer = NULL;
    p->window = NULL;
    p->tall = 0;
}

static void drop(gbs_app *app)
{
    gbs_printer *p = app->printer;

    gbf_printer_unplug(app->loop);
    app->printer = NULL;
    close_window(p);
    SDL_free(p->dots);
    SDL_free(p);
}

void gbs_printer_apply_options(gbs_app *app)
{
    if (app->printer != NULL)
        gb_printer_set_turn(&app->printer->device, app->options.printer_fast
                                                       ? GBF_PRINTER_FAST_TURN
                                                       : GB_PRINTER_TURN);
}

int gbs_printer_plug(gbs_app *app)
{
    gbs_printer *p;

    if (!app->have_rom) {
        gbs_error(app, "No ROM loaded");
        return -1;
    }
    if (app->peer != NULL || app->four != NULL) { /* on the same port */
        gbs_error(app, app->peer != NULL ? "Unplug the\nlink cable first"
                                         : "Unplug the\n4 players first");
        return -1;
    }
    p = SDL_calloc(1, sizeof *p);
    if (p != NULL)
        p->dots = SDL_malloc(SHEETS * GBF_PAPER_SHEET);
    if (p == NULL || p->dots == NULL) {
        SDL_free(p);
        gbs_error(app, "Out of memory");
        return -1;
    }
    gb_printer_init(&p->device, on_paper, app);
    gbf_paper_init(&p->paper, p->dots, SHEETS);
    app->printer = p;
    if (gbf_printer_plug(app->loop, &p->device) != 0) {
        drop(app);
        gbs_error(app, "No printer: a model\nwith no link port");
        return -1;
    }
    gbs_printer_apply_options(app);
    gbs_message(app, "Printer plugged");
    return 0;
}

void gbs_printer_toggle(gbs_app *app)
{
    if (app->printer == NULL) {
        (void)gbs_printer_plug(app);
    } else if (gbs_printer_keep(app) == 0) { /* else its paper stays */
        drop(app);
        gbs_message(app, "Printer unplugged");
    }
}

void gbs_printer_restarted(gbs_app *app)
{
    if (app->printer == NULL || gbf_printer_restarted(app->loop) == 0)
        return;
    if (gbs_printer_keep(app) == 0)
        gbs_error(app, "Printer unplugged:\nno link port");
    drop(app);
}

void gbs_printer_quit(gbs_app *app)
{
    if (app->printer == NULL)
        return;
    if (gbs_printer_keep(app) != 0)
        SDL_Log("gb-c: the printer's paper was not saved");
    drop(app);
}

/* --- Its window ----------------------------------------------------------- */

int gbs_printer_open(const gbs_app *app)
{
    return app->printer != NULL && app->printer->open;
}

void gbs_printer_toggle_window(gbs_app *app)
{
    if (app->printer == NULL)
        gbs_error(app, "No printer");
    else
        app->printer->open = !app->printer->open;
}

/* Beside the game's window, at the options' scale, no taller than the
 * display. It does not take the focus: the game keeps its keys. */
static void open_window(gbs_app *app)
{
    gbs_printer *p = app->printer;
    int scale = (int)app->options.scale;
    int w = ((int)GB_PRINTER_WIDTH + 2 * MARGIN) * scale;
    int h = SHOWN_ROWS * scale;
    int x = 0, y = 0, game = 0;
    SDL_Rect room;

    if (SDL_GetDisplayUsableBounds(SDL_GetDisplayForWindow(app->window), &room))
        h = SDL_min(h, room.h * 9 / 10);
    (void)SDL_SetHint(SDL_HINT_WINDOW_ACTIVATE_WHEN_SHOWN, "0");
    if (!SDL_CreateWindowAndRenderer("gb-c - Paper", w, h,
                                     SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIDDEN,
                                     &p->window, &p->renderer)) {
        p->open = 0;
        gbs_error(app, "No window for\nthe paper");
    } else {
        (void)SDL_SetWindowMinimumSize(p->window, GB_PRINTER_WIDTH + 2 * MARGIN,
                                       (int)GB_PRINTER_ROWS);
        if (SDL_GetWindowPosition(app->window, &x, &y)
            && SDL_GetWindowSize(app->window, &game, NULL))
            (void)SDL_SetWindowPosition(p->window, x + game + 8, y);
        (void)SDL_ShowWindow(p->window);
    }
    (void)SDL_ResetHint(SDL_HINT_WINDOW_ACTIVATE_WHEN_SHOWN);
}

/* The rows from top on into the texture, rows of them. */
static int fill_texture(gbs_printer *p, uint32_t top, int rows)
{
    const uint8_t *dots = p->paper.dots + (size_t)top * GB_PRINTER_WIDTH;
    void *pixels;
    int pitch, x, y;
    const SDL_Rect part = {0, 0, (int)GB_PRINTER_WIDTH, rows};

    if (p->tall < rows) {
        SDL_DestroyTexture(p->texture);
        p->texture = SDL_CreateTexture(p->renderer, SDL_PIXELFORMAT_XRGB8888,
                                       SDL_TEXTUREACCESS_STREAMING,
                                       (int)GB_PRINTER_WIDTH, rows);
        p->tall = p->texture != NULL ? rows : 0;
        if (p->texture == NULL)
            return -1;
        (void)SDL_SetTextureScaleMode(p->texture, SDL_SCALEMODE_NEAREST);
    }
    if (!SDL_LockTexture(p->texture, &part, &pixels, &pitch))
        return -1;
    for (y = 0; y < rows; y++) {
        uint32_t *line = (uint32_t *)((uint8_t *)pixels + (size_t)y * pitch);

        for (x = 0; x < (int)GB_PRINTER_WIDTH; x++)
            line[x] = greys[*dots++].r * 0x010101u;
    }
    SDL_UnlockTexture(p->texture);
    return 0;
}

void gbs_printer_present(gbs_app *app)
{
    gbs_printer *p = app->printer;
    int w = 0, h = 0, scale, rows, left;
    uint32_t top;

    if (p == NULL)
        return;
    /* Never over a fullscreen game: it waits (C1). */
    if (!p->open || fullscreen(app)) {
        close_window(p);
        return;
    }
    if (p->window == NULL)
        open_window(app);
    if (p->window == NULL
        || !SDL_GetCurrentRenderOutputSize(p->renderer, &w, &h))
        return;
    scale = SDL_max(1, w / ((int)GB_PRINTER_WIDTH + 2 * MARGIN));
    (void)SDL_SetRenderDrawColor(p->renderer, DESK);
    (void)SDL_RenderClear(p->renderer);
    top = gbf_paper_top(&p->paper, (uint32_t)(h / scale), &p->back);
    left = (w - (int)GB_PRINTER_WIDTH * scale) / 2;
    rows = SDL_min((int)(gbf_paper_rows(&p->paper) - top), h / scale);
    if (rows > 0 && fill_texture(p, top, rows) == 0) {
        /* The newest row at the bottom, where the paper comes out. */
        const SDL_FRect from = {0.0f, 0.0f, (float)GB_PRINTER_WIDTH,
                                (float)rows};
        const SDL_FRect to = {(float)left, (float)(h - rows * scale),
                              (float)((int)GB_PRINTER_WIDTH * scale),
                              (float)(rows * scale)};

        (void)SDL_RenderTexture(p->renderer, p->texture, &from, &to);
    }
    (void)SDL_RenderPresent(p->renderer);
}

int gbs_printer_event(gbs_app *app, const SDL_Event *e)
{
    gbs_printer *p = app->printer;

    if (p == NULL || p->window == NULL
        || SDL_GetWindowFromEvent(e) != p->window)
        return 0;
    if (e->type == SDL_EVENT_WINDOW_CLOSE_REQUESTED) {
        p->open = 0;
    } else if (e->type == SDL_EVENT_MOUSE_WHEEL) {
        float back = (float)p->back + e->wheel.y * SCROLL_ROWS;

        /* What is too much is held when it is drawn (gbf_paper_top()). */
        p->back = back > 0.0f ? (uint32_t)back : 0u;
    } else if (e->type != SDL_EVENT_MOUSE_BUTTON_DOWN) {
        return 0; /* the game's: a key, a ROM dropped */
    }
    return 1;
}
