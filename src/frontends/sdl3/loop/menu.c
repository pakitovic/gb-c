/*
 * menu.c - the player's menu with no SDL (menu.h; docs/research/
 * phase-9.md, D7, D13), after SameBoy's SDL/gui.c.
 */
#include "menu.h"

#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define NO_ITEM 0xFFFFFFFFu

static const gbf_menu_page *page_of(const gbf_menu *m)
{
    return &m->pages[m->stack[m->depth].page];
}

static const char *recent_path(const gbf_menu *m, const gbf_menu_item *it)
{
    return gbf_settings_recent(m->settings, it->id);
}

static int visible(const gbf_menu *m, const gbf_menu_item *it)
{
    return it->kind != GBF_MENU_RECENT || recent_path(m, it) != NULL;
}

/* The next visible item from index i going by dir (+1 or -1), or
 * NO_ITEM. */
static unsigned next_visible(const gbf_menu *m, const gbf_menu_page *p,
                             unsigned i, int dir)
{
    while (i < p->count) {
        if (visible(m, &p->items[i]))
            return i;
        if (dir < 0 && i == 0u)
            break;
        i = dir > 0 ? i + 1u : i - 1u;
    }
    return NO_ITEM;
}

/* Where item i stands among the visible ones. */
static unsigned position(const gbf_menu *m, const gbf_menu_page *p, unsigned i)
{
    unsigned n = 0, j;

    for (j = 0; j < i && j < p->count; j++)
        if (visible(m, &p->items[j]))
            n++;
    return n;
}

/* Keeps the selection within the rows below the title. */
static void follow(gbf_menu *m)
{
    const gbf_menu_page *p = page_of(m);
    unsigned rows = m->rows > 1u ? m->rows - 1u : 1u;
    unsigned sel = m->stack[m->depth].selection, pos;

    if (sel == NO_ITEM) {
        m->stack[m->depth].scroll = 0;
        return;
    }
    pos = position(m, p, sel);
    if (pos < m->stack[m->depth].scroll)
        m->stack[m->depth].scroll = pos;
    else if (pos >= m->stack[m->depth].scroll + rows)
        m->stack[m->depth].scroll = pos - rows + 1u;
}

static void enter_page(gbf_menu *m, unsigned depth, unsigned page)
{
    m->depth = depth;
    m->stack[depth].page = page;
    m->stack[depth].selection = next_visible(m, &m->pages[page], 0, 1);
    m->stack[depth].scroll = 0;
}

void gbf_menu_init(gbf_menu *m, const gbf_menu_page *pages, unsigned page_count,
                   gbf_settings *settings,
                   const char *(*value)(void *user, unsigned id), void *user,
                   unsigned width, unsigned rows)
{
    memset(m, 0, sizeof *m);
    m->pages = pages;
    m->page_count = page_count;
    m->settings = settings;
    m->value = value;
    m->user = user;
    m->width = width < 4u               ? 4u
               : width > GBF_MENU_WIDTH ? GBF_MENU_WIDTH
                                        : width;
    m->rows = rows < 2u ? 2u : rows;
}

void gbf_menu_open(gbf_menu *m)
{
    m->open = 1;
    m->capturing = NULL;
    m->marquee_ms = 0;
    enter_page(m, 0, 0);
}

void gbf_menu_advance(gbf_menu *m, unsigned ms)
{
    /* Unsigned, so it wraps after 49 days with the menu open at the
     * least: one jump of the marquee, nothing worse. */
    m->marquee_ms += ms;
}

/* Columns are UTF-8 code points, as SDL draws one glyph per code point
 * (SDL_RenderDebugText(), SDL_StepUTF8()). The bytes of the column at s:
 * a lead byte with the 1 to 3 continuation bytes (0x80 to 0xBF) its
 * value announces, when they all follow and make a valid code point;
 * any other byte alone, a stray continuation byte included. SDL_StepUTF8()
 * gives U+FFFD for each such byte, and refuses overlong forms, UTF-16
 * surrogates and code points past U+10FFFF the same way. A column thus
 * never holds more than 4 bytes (GBF_MENU_LINE_SIZE). */
static size_t column_bytes(const char *s)
{
    static const uint32_t least[4] = {0, 0x80u, 0x800u, 0x10000u};
    unsigned char c = (unsigned char)*s;
    size_t need = c >= 0xF0u && c <= 0xF7u   ? 3u
                  : c >= 0xE0u && c <= 0xEFu ? 2u
                  : c >= 0xC0u && c <= 0xDFu ? 1u
                                             : 0u;
    uint32_t cp = c & (0x3Fu >> need);
    size_t i;

    for (i = 1; i <= need; i++) {
        unsigned char b = (unsigned char)s[i];

        if ((b & 0xC0u) != 0x80u)
            return 1;
        cp = (cp << 6) | (b & 0x3Fu);
    }
    if (need > 0u
        && (cp < least[need] || (cp >= 0xD800u && cp <= 0xDFFFu)
            || cp > 0x10FFFFu))
        return 1;
    return need + 1u;
}

/* The columns s takes. */
static size_t columns(const char *s)
{
    size_t n = 0;

    for (; *s != '\0'; s += column_bytes(s))
        n++;
    return n;
}

/* s after its first n columns (its end when it has fewer). */
static const char *after_columns(const char *s, size_t n)
{
    for (; *s != '\0' && n > 0u; n--)
        s += column_bytes(s);
    return s;
}

/* Appends the first n columns of s at out + *at; returns the columns
 * copied. */
static size_t put(char *out, size_t *at, const char *s, size_t n)
{
    size_t bytes = (size_t)(after_columns(s, n) - s);

    memcpy(out + *at, s, bytes);
    *at += bytes;
    out[*at] = '\0';
    return columns(s) < n ? columns(s) : n;
}

/* The first column of a label of length ll shown in room columns. */
static size_t marquee_offset(const gbf_menu *m, size_t ll, size_t room)
{
    unsigned long last, t;

    if (ll <= room)
        return 0;
    last = (unsigned long)(ll - room);
    t = m->marquee_ms
        % (2ul * GBF_MENU_MARQUEE_HOLD_MS
           + (last - 1ul) * GBF_MENU_MARQUEE_STEP_MS);
    if (t < GBF_MENU_MARQUEE_HOLD_MS)
        return 0;
    t = (t - GBF_MENU_MARQUEE_HOLD_MS) / GBF_MENU_MARQUEE_STEP_MS + 1ul;
    return (size_t)(t < last ? t : last);
}

void gbf_menu_close(gbf_menu *m)
{
    m->open = 0;
    m->capturing = NULL;
}

/* --- Values --------------------------------------------------------------- */

static unsigned choice_index(const gbf_menu *m, const gbf_menu_item *it)
{
    const char *v = gbf_settings_get(m->settings, it->key);
    unsigned i;

    for (i = 0; v != NULL && i < it->count; i++)
        if (strcmp(v, it->values[i]) == 0)
            return i;
    return it->fallback < it->count ? it->fallback : 0u;
}

static long number_value(const gbf_menu *m, const gbf_menu_item *it)
{
    return gbf_settings_get_int(m->settings, it->key, it->def, it->min,
                                it->max);
}

static gbf_menu_event changed(const char *key)
{
    gbf_menu_event e = {GBF_MENU_CHANGED, 0, NULL, NULL};

    e.key = key;
    return e;
}

static gbf_menu_event set(gbf_menu *m, const char *key, const char *value)
{
    gbf_menu_event none = {GBF_MENU_NONE, 0, NULL, NULL};

    if (gbf_settings_set(m->settings, key, value) != 0)
        return none;
    return changed(key);
}

/* A choice one step forward or back, wrapping around. */
static gbf_menu_event cycle(gbf_menu *m, const gbf_menu_item *it, int dir)
{
    unsigned i = choice_index(m, it);

    if (it->count == 0u) {
        gbf_menu_event none = {GBF_MENU_NONE, 0, NULL, NULL};

        return none;
    }
    i = dir > 0 ? (i + 1u) % it->count : (i + it->count - 1u) % it->count;
    return set(m, it->key, it->values[i]);
}

/* A number one step up or down, stopping at its ends. */
static gbf_menu_event step(gbf_menu *m, const gbf_menu_item *it, int dir)
{
    gbf_menu_event none = {GBF_MENU_NONE, 0, NULL, NULL};
    long v = number_value(m, it), n;

    n = dir > 0 ? (v > it->max - it->step ? it->max : v + it->step)
                : (v < it->min + it->step ? it->min : v - it->step);
    if (n == v || gbf_settings_set_int(m->settings, it->key, n) != 0)
        return none;
    return changed(it->key);
}

/* --- Input ---------------------------------------------------------------- */

static void move(gbf_menu *m, int dir, int wrap)
{
    const gbf_menu_page *p = page_of(m);
    unsigned sel = m->stack[m->depth].selection, next;

    if (sel == NO_ITEM)
        return;
    next = dir < 0 && sel == 0u
               ? NO_ITEM
               : next_visible(m, p, dir > 0 ? sel + 1u : sel - 1u, dir);
    /* Past either end a press wraps the selection to the other, a choice
     * of gb-c's own: SameBoy's stops (SDL/gui.c, run_gui()), and so does
     * a held key's repeat, so holding it to reach an end stays there. */
    if (next == NO_ITEM && wrap && p->count > 0u)
        next = next_visible(m, p, dir > 0 ? 0u : p->count - 1u, dir);
    if (next != NO_ITEM)
        m->stack[m->depth].selection = next;
}

static gbf_menu_event act(gbf_menu *m, const gbf_menu_item *it)
{
    gbf_menu_event e = {GBF_MENU_NONE, 0, NULL, NULL};

    switch (it->kind) {
    case GBF_MENU_PAGE:
        if (m->depth + 1u < GBF_MENU_DEPTH && it->page < m->page_count)
            enter_page(m, m->depth + 1u, it->page);
        break;
    case GBF_MENU_ACTION:
        e.result = GBF_MENU_DO;
        e.id = it->id;
        break;
    case GBF_MENU_CHOICE:
        e = cycle(m, it, 1);
        break;
    case GBF_MENU_NUMBER:
        break;
    case GBF_MENU_BINDING:
        m->capturing = it->key;
        e.result = GBF_MENU_CAPTURE;
        e.key = it->key;
        break;
    case GBF_MENU_FOLDER:
        e.result = GBF_MENU_ASK_FOLDER;
        e.key = it->key;
        break;
    case GBF_MENU_RECENT:
        e.result = GBF_MENU_OPEN;
        e.path = recent_path(m, it);
        break;
    }
    return e;
}

gbf_menu_event gbf_menu_input_event(gbf_menu *m, gbf_menu_input input)
{
    gbf_menu_event e = {GBF_MENU_NONE, 0, NULL, NULL};
    const gbf_menu_item *it;
    unsigned sel;

    if (!m->open || m->capturing != NULL)
        return e;
    m->marquee_ms = 0;
    sel = m->stack[m->depth].selection;
    /* Read only when sel is an item. */
    it = &page_of(m)->items[sel != NO_ITEM ? sel : 0u];
    switch (input) {
    case GBF_MENU_UP:
    case GBF_MENU_DOWN:
        move(m, input == GBF_MENU_DOWN ? 1 : -1, 1);
        break;
    case GBF_MENU_UP_REPEAT:
    case GBF_MENU_DOWN_REPEAT:
        move(m, input == GBF_MENU_DOWN_REPEAT ? 1 : -1, 0);
        break;
    case GBF_MENU_LEFT:
    case GBF_MENU_RIGHT: {
        int dir = input == GBF_MENU_RIGHT ? 1 : -1;

        if (sel != NO_ITEM && it->kind == GBF_MENU_CHOICE)
            e = cycle(m, it, dir);
        else if (sel != NO_ITEM && it->kind == GBF_MENU_NUMBER)
            e = step(m, it, dir);
        break;
    }
    case GBF_MENU_ENTER:
        if (sel != NO_ITEM)
            e = act(m, it);
        break;
    case GBF_MENU_BACK:
        if (m->depth > 0u) {
            m->depth--;
        } else {
            gbf_menu_close(m);
            e.result = GBF_MENU_CLOSED;
        }
        break;
    case GBF_MENU_CLEAR:
        if (sel != NO_ITEM
            && (it->kind == GBF_MENU_BINDING || it->kind == GBF_MENU_FOLDER))
            e = set(m, it->key, "");
        break;
    }
    if (m->open)
        follow(m);
    return e;
}

gbf_menu_event gbf_menu_bind(gbf_menu *m, const char *text)
{
    gbf_menu_event none = {GBF_MENU_NONE, 0, NULL, NULL};
    const char *key = m->capturing;

    if (key == NULL)
        return none;
    m->capturing = NULL;
    return set(m, key, text);
}

void gbf_menu_cancel(gbf_menu *m)
{
    m->capturing = NULL;
}

gbf_menu_event gbf_menu_set_folder(gbf_menu *m, const char *key,
                                   const char *folder)
{
    return set(m, key, folder);
}

/* --- Text ----------------------------------------------------------------- */

static const char *file_name(const char *path)
{
    const char *name = path, *p;

    for (p = path; *p != '\0'; p++)
        if (*p == '/' || *p == '\\')
            name = p + 1;
    return name;
}

/* The value shown for it into buf (GBF_MENU_WIDTH + 1 bytes), or NULL. */
static const char *value_text(const gbf_menu *m, const gbf_menu_item *it,
                              char *buf)
{
    const char *v;

    switch (it->kind) {
    case GBF_MENU_PAGE:
        return ">";
    case GBF_MENU_ACTION:
        return m->value != NULL ? m->value(m->user, it->id) : NULL;
    case GBF_MENU_CHOICE:
        if (it->count == 0u)
            return NULL;
        return (it->names != NULL ? it->names
                                  : it->values)[choice_index(m, it)];
    case GBF_MENU_NUMBER:
        (void)snprintf(buf, GBF_MENU_WIDTH + 1u, "%ld%s", number_value(m, it),
                       it->unit != NULL ? it->unit : "");
        return buf;
    case GBF_MENU_BINDING:
        if (m->capturing == it->key)
            return "...";
        /* fall through */
    case GBF_MENU_FOLDER:
        v = gbf_settings_get(m->settings, it->key);
        return v != NULL && *v != '\0' ? v : it->empty;
    case GBF_MENU_RECENT:
        return NULL;
    }
    return NULL;
}

int gbf_menu_line(const gbf_menu *m, unsigned row, char *out)
{
    const gbf_menu_page *p = page_of(m);
    unsigned len = m->width - 1u; /* a blank column on the right */
    unsigned want, pos = 0, i;
    unsigned sel = m->stack[m->depth].selection;
    const gbf_menu_item *it = NULL;
    const char *label, *value;
    char buf[GBF_MENU_WIDTH + 1];
    size_t ll, vl, at;

    out[0] = '\0';
    if (row == 0u) {
        (void)snprintf(out, len + 1u, "%s", p->title);
        return 0;
    }
    if (sel == NO_ITEM) {
        if (row == 1u)
            (void)snprintf(out, len + 1u, " (empty)");
        return 0;
    }
    want = m->stack[m->depth].scroll + row - 1u;
    for (i = 0; i < p->count; i++) {
        if (!visible(m, &p->items[i]))
            continue;
        if (pos++ == want) {
            it = &p->items[i];
            break;
        }
    }
    if (it == NULL)
        return 0;
    label =
        it->kind == GBF_MENU_RECENT ? file_name(recent_path(m, it)) : it->label;
    value = value_text(m, it, buf);
    out[0] = i == sel ? '>' : ' ';
    at = 1;
    ll = columns(label);
    if (i == sel && (value == NULL || *value == '\0')) {
        size_t skip = marquee_offset(m, ll, len - 1u);

        label = after_columns(label, skip);
        ll -= skip;
    }
    ll = put(out, &at, label, ll < len - 1u ? ll : len - 1u);
    if (value == NULL || *value == '\0' || 1u + ll + 2u >= len)
        return i == sel;
    vl = columns(value);
    {
        size_t room = len - 1u - ll - 2u; /* after the label and two blanks */
        size_t start = len - (vl < room ? vl : room);

        memset(out + at, ' ', start - 1u - ll);
        at += start - 1u - ll;
        if (vl <= room) {
            (void)put(out, &at, value, vl);
        } else if (i == sel) {
            (void)put(out, &at,
                      after_columns(value, marquee_offset(m, vl, room)), room);
        } else if (room > 3u) {
            (void)put(out, &at, "...", 3);
            (void)put(out, &at, after_columns(value, vl - (room - 3u)),
                      room - 3u);
        } else {
            (void)put(out, &at, after_columns(value, vl - room), room);
        }
    }
    return i == sel;
}

const char *gbf_menu_selected_key(const gbf_menu *m)
{
    const gbf_menu_page *p = page_of(m);
    unsigned sel = m->stack[m->depth].selection;

    return m->open && sel != NO_ITEM ? p->items[sel].key : NULL;
}

int gbf_menu_pad_button(const gbf_menu_pad *pad, int button, gbf_menu_input *in)
{
    if (button < 0)
        return 0;
    if (button == pad->a)
        *in = GBF_MENU_ENTER;
    else if (button == pad->b || button == pad->menu)
        *in = GBF_MENU_BACK;
    else if (button == pad->clear)
        *in = GBF_MENU_CLEAR;
    else
        return 0;
    return 1;
}

int gbf_pad_trigger(unsigned char *pressed, int value)
{
    if (!*pressed && value > GBF_PAD_PRESS)
        *pressed = 1;
    else if (*pressed && value < GBF_PAD_RELEASE)
        *pressed = 0;
    else
        return 0;
    return 1;
}

unsigned gbf_player_of(const uint8_t control[GBF_PLAYERS], unsigned device,
                       int join, unsigned focus, unsigned sgb_players)
{
    unsigned named = device == 0u ? (unsigned)GBF_CONTROL_KEYBOARD
                                  : (unsigned)GBF_CONTROL_PAD1 + device - 1u;
    unsigned p;

    for (p = 0; p < GBF_PLAYERS; p++)
        if (control[p] == named)
            return p;
    if (join == GBF_JOIN_ADAPTER)
        return (device == 0u ? focus : device - 1u) % GBF_PLAYERS;
    if (join == GBF_JOIN_CABLE)
        return device == 2u ? 1u : focus & 1u;
    return device >= 2u && device <= sgb_players ? device - 1u : 0u;
}

unsigned gbf_player_console(unsigned player, int join, unsigned sgb_console)
{
    if (join == GBF_JOIN_NONE)
        return 0u;
    if (join == GBF_JOIN_ADAPTER)
        return player;
    return player < 2u ? player : sgb_console & 1u;
}

unsigned gbf_player_controller(unsigned player, int join)
{
    if (join == GBF_JOIN_NONE)
        return player;
    if (join == GBF_JOIN_ADAPTER)
        return 0u;
    return player < 2u ? 0u : player - 1u;
}
