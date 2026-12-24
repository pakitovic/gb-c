/*
 * video.c - the window, its picture and the on-screen text (app.h;
 * docs/research/phase-9.md, P4, D11, D25, D29, D30).
 *
 * The picture is a 160x144 streaming texture, XRGB8888 as the loop's
 * picture tables give it (../loop/picture.h), drawn with nearest-pixel
 * scaling into SDL's logical presentation of 160x144 with integer scale:
 * the window may take any size, the picture keeps whole pixels and the
 * rest is black (P4). No shader, no vsync (D13): the audio queue paces
 * the loop (D6, D19).
 *
 * A Super Game Boy with "Border" on shows its library's 256x224 picture
 * instead, and the texture, the logical presentation and the window
 * follow (layout()); with it off, the Game Boy's 160x144 from the middle
 * of that picture, in the SGB's colours (docs/research/phase-13.md,
 * D23). The text and the menu stay over the Game Boy's screen, in the
 * middle of the border.
 *
 * With "Border" set to always, any other model shows the border an
 * SGB-enhanced game sends, borrowed once per ROM from a throwaway SGB
 * (../loop/border.h; D25), around its own picture; a game with none
 * keeps the plain 160x144.
 *
 * The on-screen text uses SDL's own 8x8 font, SDL_RenderDebugText()
 * (D30), drawn in the same 160x144 logical space, so it scales with the
 * picture and a line holds 20 characters: white on a black band at the
 * bottom, as SameBoy's (SDL/main.c, show_osd_text()).
 */
#include "app.h"

#include "gb/gb_persist.h"

#include <stdio.h>
#include <string.h>

#define MESSAGE_MS 2000u /* how long a message stays */
#define TEXT_PX    SDL_DEBUG_TEXT_FONT_CHARACTER_SIZE

/* The window at the options' scale of the picture shown. */
static void window_size(gbs_app *app)
{
    (void)SDL_SetWindowSize(app->window, app->view_w * (int)app->options.scale,
                            app->view_h * (int)app->options.scale);
    app->size_owed = 0;
}

/* Looks for the border to borrow for the running ROM, once, when the
 * options first want it on a model that is not an SGB: on a throwaway
 * SGB with its boot ROM when the folder has it, else with none. As
 * SameBoy's first frame with GB_BORDER_ALWAYS does (Core/display.c:
 * 250-251). */
static void borrow(gbs_app *app)
{
    uint8_t boot[GB_DMG_BOOT_ROM_SIZE];
    gbf_loop *spare;
    void *core;
    int has_boot;

    if (!app->have_rom || app->border_tried
        || app->options.border != GBS_BORDER_ALWAYS
        || gbf_loop_sgb(app->loop) != NULL)
        return;
    app->border_tried = 1;
    spare = SDL_malloc(sizeof *spare);
    core = SDL_malloc(gb_core_size());
    has_boot = gbs_config_boot_rom_quiet(app, GB_MODEL_SGB_NTSC, boot);
    if (spare != NULL && core != NULL)
        app->has_border = gbf_border_borrow(
            spare, core, app->rom[app->rom_live], app->rom_size,
            has_boot ? boot : NULL, has_boot ? sizeof boot : 0u, app->borrowed);
    SDL_free(core);
    SDL_free(spare);
}

/* Sets the texture, the logical presentation and the window up for the
 * picture to show now: 256x224 for a Super Game Boy with its border or
 * another model with a borrowed one, else 160x144. Nothing when it is
 * the size already shown; -1, with the size kept, when the texture
 * cannot be made. */
static int layout(gbs_app *app)
{
    int sgb = app->have_rom && gbf_loop_sgb(app->loop) != NULL;
    int border = sgb ? app->options.border != GBS_BORDER_OFF
                     : app->have_rom && app->has_border
                           && app->options.border == GBS_BORDER_ALWAYS;
    int w = border ? (int)GB_SGB_WIDTH : GB_SCREEN_WIDTH;
    int h = border ? (int)GB_SGB_HEIGHT : GB_SCREEN_HEIGHT;
    SDL_Texture *texture;

    if (w == app->view_w && h == app->view_h)
        return 0;
    texture = SDL_CreateTexture(app->renderer, SDL_PIXELFORMAT_XRGB8888,
                                SDL_TEXTUREACCESS_STREAMING, w, h);
    if (texture == NULL)
        return -1;
    if (app->texture != NULL)
        SDL_DestroyTexture(app->texture);
    app->texture = texture;
    app->view_w = w;
    app->view_h = h;
    (void)SDL_SetTextureScaleMode(texture, SDL_SCALEMODE_NEAREST);
    (void)SDL_SetRenderLogicalPresentation(
        app->renderer, w, h, SDL_LOGICAL_PRESENTATION_INTEGER_SCALE);
    (void)SDL_SetWindowMinimumSize(app->window, w, h);
    /* A fullscreen window takes the picture's size when it leaves
     * fullscreen (gbs_video_toggle_fullscreen()). */
    app->size_owed = 1;
    if (!(SDL_GetWindowFlags(app->window) & SDL_WINDOW_FULLSCREEN))
        window_size(app);
    return 0;
}

int gbs_video_init(gbs_app *app)
{
    int scale = (int)app->options.scale;

    if (!SDL_CreateWindowAndRenderer(
            "gb-c", GB_SCREEN_WIDTH * scale, GB_SCREEN_HEIGHT * scale,
            SDL_WINDOW_RESIZABLE, &app->window, &app->renderer))
        return -1;
    if (layout(app) != 0)
        return -1;
    gbs_video_apply_options(app);
    return 0;
}

void gbs_video_quit(gbs_app *app)
{
    if (app->texture != NULL)
        SDL_DestroyTexture(app->texture);
    if (app->renderer != NULL)
        SDL_DestroyRenderer(app->renderer);
    if (app->window != NULL)
        SDL_DestroyWindow(app->window);
}

void gbs_video_apply_options(gbs_app *app)
{
    gbf_picture_init(&app->picture, app->options.palette, app->options.blending,
                     app->options.colour);
}

void gbs_message(gbs_app *app, const char *text)
{
    /* A failure still on screen is not replaced by a status message
     * (a Reset after its .sav failed to write), so Off keeps it. */
    if (app->message_is_error && SDL_GetTicks() < app->message_until)
        return;
    (void)snprintf(app->message, sizeof app->message, "%s", text);
    app->message_until = SDL_GetTicks() + MESSAGE_MS;
    app->message_is_error = 0;
}

void gbs_error(gbs_app *app, const char *text)
{
    (void)snprintf(app->message, sizeof app->message, "%s", text);
    app->message_until = SDL_GetTicks() + MESSAGE_MS;
    app->message_is_error = 1;
}

/* The text shown now: a message, or what a held key or a pause does. */
static const char *current_text(const gbs_app *app)
{
    if (app->message[0] != '\0' && SDL_GetTicks() < app->message_until)
        return app->message;
    if (!app->have_rom)
        return "Drop a ROM\nEsc for menu";
    if (gbf_loop_paused(app->loop, GBF_PAUSE_USER))
        return "PAUSE";
    /* A VCR's marks, short so that they cover little of the game. */
    if (app->rewinding && app->pair == NULL)
        return "<<REW";
    if (GBS_FIRST(app)->fast)
        return "FF>>";
    /* With two windows, which one is silent stays in sight (the
     * maintainer's decision, 2026-12-15; A3). */
    if (app->pair != NULL && app->options.mute)
        return "MUTE";
    return NULL;
}

/* Lines of 20 characters at most, split at '\n', each on a black box
 * only as wide as its text, in the picture's corner the hud setting
 * names (GBS_HUD_*), 1 pixel from its edge, so that it covers as
 * little of the game as it can; or, with full, on a band across the
 * picture, which covers the menu's rows whole. The picture here is the
 * Game Boy's screen, in the middle of an SGB's border. */
static void draw_text(gbs_app *app, const char *text, unsigned hud, int full)
{
    float ox = (float)(app->view_w - GB_SCREEN_WIDTH) / 2.0f;
    float oy = (float)(app->view_h - GB_SCREEN_HEIGHT) / 2.0f;
    int top = (hud & GBS_HUD_TOP) != 0u;
    int right = (hud & GBS_HUD_RIGHT) != 0u;
    char lines[3][GB_SCREEN_WIDTH / TEXT_PX + 1];
    unsigned count = 0, i;
    size_t used = 0;

    for (; *text != '\0' && count < 3u; text++) {
        if (*text == '\n') {
            lines[count++][used] = '\0';
            used = 0;
        } else if (used < sizeof lines[0] - 1u) {
            lines[count][used++] = *text;
        }
    }
    if (count < 3u && used > 0u)
        lines[count++][used] = '\0';
    for (i = 0; i < count; i++) {
        float y =
            top ? (float)(2 + (int)i * (TEXT_PX + 2))
                : (float)(GB_SCREEN_HEIGHT - (int)(count - i) * (TEXT_PX + 2));
        /* A full line of 20 glyphs is 160 pixels: no margin is left. */
        float w = full ? (float)GB_SCREEN_WIDTH
                       : SDL_min((float)(strlen(lines[i]) * TEXT_PX + 4u),
                                 (float)GB_SCREEN_WIDTH);
        float x = right ? (float)GB_SCREEN_WIDTH - w : 0.0f;
        float tx = x + (w - (float)(strlen(lines[i]) * TEXT_PX)) / 2.0f;
        SDL_FRect band = {ox + x, oy + y - 1.0f, w, (float)(TEXT_PX + 2)};

        (void)SDL_SetRenderDrawColor(app->renderer, 0, 0, 0, 255);
        (void)SDL_RenderFillRect(app->renderer, &band);
        (void)SDL_SetRenderDrawColor(app->renderer, 255, 255, 255, 255);
        (void)SDL_RenderDebugText(app->renderer, ox + (full ? 2.0f : tx),
                                  oy + y, lines[i]);
    }
}

void gbs_video_present(gbs_app *app)
{
    const gb_pixel *now = app->have_rom ? gbf_loop_picture(app->loop) : NULL;
    int sgb = app->have_rom && gbf_loop_sgb(app->loop) != NULL;
    int cgb = app->have_rom && gbf_loop_cgb(app->loop);
    const uint16_t *composed = sgb ? gbf_loop_sgb_picture(app->loop) : NULL;
    const char *text = current_text(app);

    borrow(app);
    (void)layout(app);
    if (composed != NULL) {
        gbf_picture_render_sgb(&app->picture, composed,
                               gbf_loop_sgb_previous_picture(app->loop),
                               app->view_w != GB_SCREEN_WIDTH, app->pixels);
    } else if (!sgb && app->view_w != GB_SCREEN_WIDTH) {
        gbf_picture_render_borrowed(
            &app->picture, app->borrowed, gbf_loop_model(app->loop), now,
            gbf_loop_previous_picture(app->loop), app->pixels);
    } else if (cgb) {
        gbf_picture_render_cgb(&app->picture, gbf_loop_model(app->loop), now,
                               gbf_loop_previous_picture(app->loop),
                               app->pixels);
    } else if (now != NULL && !sgb) {
        gbf_picture_render(&app->picture, now,
                           gbf_loop_previous_picture(app->loop), app->pixels);
    } else {
        /* Nothing drawn yet: an LCD that is off (D29), or the black a
         * Super Game Boy starts on (phase-13.md, D20). */
        uint32_t off = sgb ? 0u : gbf_palette_colour(app->options.palette, 4);
        size_t i;

        for (i = 0; i < SDL_arraysize(app->pixels); i++)
            app->pixels[i] = off;
    }
    (void)SDL_UpdateTexture(app->texture, NULL, app->pixels,
                            app->view_w * (int)sizeof app->pixels[0]);
    (void)SDL_SetRenderDrawColor(app->renderer, 0, 0, 0, 255);
    (void)SDL_RenderClear(app->renderer);
    (void)SDL_RenderTexture(app->renderer, app->texture, NULL, NULL);
    if (app->menu.open) {
        gbs_menu_draw(app);
        /* A message over the menu's last lines (an option that applies
         * later, a switch toggled). */
        if (app->message[0] != '\0' && SDL_GetTicks() < app->message_until)
            draw_text(app, app->message, 0u, 1);
    } else if (text != NULL
               && (app->options.hud != GBS_HUD_OFF || !app->have_rom
                   || (text == app->message && app->message_is_error))) {
        /* Off hides the marks and the switches' messages, not a failure
         * (a .sav not written) or the hint shown with no ROM
         * (maintainer's choice, 2026-12-10). */
        draw_text(app, text, app->options.hud, 0);
    }
    (void)SDL_RenderPresent(app->renderer);
}

void gbs_video_toggle_fullscreen(gbs_app *app)
{
    int full = (SDL_GetWindowFlags(app->window) & SDL_WINDOW_FULLSCREEN) != 0;

    (void)SDL_SetWindowFullscreen(app->window, !full);
    /* Back in a window: the size of a picture that changed meanwhile,
     * which layout() left alone. */
    if (full && app->size_owed)
        window_size(app);
}

/* The picture as shown (palette and blending, 160x144, or an SGB's
 * colours and its border when it shows one), as a PNG beside
 * the .sav: the ROM's name, the date and time to the millisecond
 * (SDL_SavePNG(), P4). */
void gbs_video_screenshot(gbs_app *app)
{
    char sav[GBS_PATH], path[GBS_PATH + 32];
    const char *dir =
        app->options.saves_dir[0] != '\0' ? app->options.saves_dir : NULL;
    SDL_Time ticks;
    SDL_DateTime t;
    SDL_Surface *surface;
    size_t len;
    int ok = 0;

    if (!app->have_rom
        || gb_persist_sav_path(app->rom_path, dir, sav, sizeof sav)
               != GB_PERSIST_OK
        || !SDL_GetCurrentTime(&ticks)
        || !SDL_TimeToDateTime(ticks, &t, true)) {
        gbs_error(app, "No screenshot");
        return;
    }
    len = strlen(sav) - 4u; /* without ".sav" */
    (void)snprintf(path, sizeof path, "%.*s-%04d%02d%02d-%02d%02d%02d-%03d.png",
                   (int)len, sav, t.year, t.month, t.day, t.hour, t.minute,
                   t.second, t.nanosecond / 1000000);
    surface = SDL_CreateSurfaceFrom(app->view_w, app->view_h,
                                    SDL_PIXELFORMAT_XRGB8888, app->pixels,
                                    app->view_w * (int)sizeof app->pixels[0]);
    if (surface != NULL) {
        ok = SDL_SavePNG(surface, path);
        SDL_DestroySurface(surface);
    }
    if (ok)
        gbs_message(app, "Screenshot saved");
    else
        gbs_error(app, "Screenshot failed");
    if (ok)
        SDL_Log("gb-c: %s", path);
}
