/*
 * state.c - the Super Game Boy library's save state (include/gb/gb_sgb.h;
 * docs/research/phase-13.md, D15).
 *
 * As the core's (src/core/state.c; docs/research/phase-11.md, M3, M4): a
 * version, then every member of gb_sgb_t written by one walk, a byte
 * each and the 16-bit ones low byte first, so a state holds the same
 * bytes on every target. A load walks twice: the first pass refuses a
 * value the library never holds and that would index outside an array
 * (a cell's palette above 3, a fifth player), so a refused load leaves
 * the library untouched.
 */
#include "gb/gb_sgb.h"

#include <stddef.h>

#define STATE_VERSION 2u

/* out: a save; in: a load, with check its first pass; neither: only the
 * size is counted. */
typedef struct walker {
    uint8_t *out;
    const uint8_t *in;
    size_t pos;
    unsigned check, bad;
} walker;

/* n bytes of one member, none above max. */
static void bytes(walker *w, uint8_t *member, size_t n, unsigned max)
{
    size_t i;

    for (i = 0; i < n; i++, w->pos++) {
        if (w->out != NULL)
            w->out[w->pos] = member[i];
        else if (w->check)
            w->bad |= w->in[w->pos] > max;
        else if (w->in != NULL)
            member[i] = w->in[w->pos];
    }
}

static void word(walker *w, uint16_t *member)
{
    uint8_t b[2];

    b[0] = (uint8_t)*member;
    b[1] = (uint8_t)(*member >> 8);
    bytes(w, b, 2u, 0xFFu);
    if (w->in != NULL && !w->check)
        *member = (uint16_t)(b[0] | (unsigned)b[1] << 8);
}

static void quad(walker *w, uint32_t *member)
{
    uint16_t half[2];

    half[0] = (uint16_t)*member;
    half[1] = (uint16_t)(*member >> 16);
    word(w, &half[0]);
    word(w, &half[1]);
    if (w->in != NULL && !w->check)
        *member = half[0] | (uint32_t)half[1] << 16;
}

#define MEMBER(m, max) bytes(w, (uint8_t *)&s->m, sizeof s->m, (max))

static void walk(walker *w, gb_sgb_t *s)
{
    uint8_t version = STATE_VERSION, players = s->players;
    unsigned i;

    bytes(w, &version, 1u, 0xFFu);
    MEMBER(command, 0xFFu);
    word(w, &s->bits);
    MEMBER(select, 3u);
    MEMBER(armed, 1u);
    MEMBER(stop, 1u);
    MEMBER(off, 1u);
    MEMBER(header_done, 1u);
    /* 1, 2, 3 or 4: the current player is masked with it less one. */
    players--;
    if (w->check)
        w->bad |= (w->in[w->pos + 1u] & ~(unsigned)w->in[w->pos]) != 0u;
    bytes(w, &players, 1u, 3u);
    if (w->in != NULL && !w->check)
        s->players = (uint8_t)(players + 1u);
    MEMBER(player, GB_SGB_PLAYERS_MAX - 1u);
    MEMBER(buttons, 0xFFu);
    MEMBER(header, 0xFFu);
    MEMBER(x, 0xFFu);
    MEMBER(line, 0xFFu);
    MEMBER(whole, 1u);
    MEMBER(start, 0xFFu);
    for (i = 0; i < 11u; i++)
        quad(w, &s->jingle[i]);
    for (i = 0; i < 16u; i++)
        word(w, &s->palettes[i]);
    MEMBER(mask, 3u);
    MEMBER(attributes, 3u);
    MEMBER(transfer, 3u);
    MEMBER(dest, 4u);
    MEMBER(fade, 105u);
    MEMBER(ram_palettes, 0xFFu);
    MEMBER(files, 0xFFu);
    MEMBER(border.tiles, 0xFFu);
    MEMBER(border.data, 0xFFu);
    MEMBER(pending.tiles, 0xFFu);
    MEMBER(pending.data, 0xFFu);
    MEMBER(screen, 3u);
    MEMBER(shown, 3u);
}

size_t gb_sgb_state_size(const gb_sgb_t *s)
{
    walker w = {NULL, NULL, 0u, 0u, 0u};

    if (s == NULL)
        return 0u;
    walk(&w, (gb_sgb_t *)s); /* counting stores nothing into it */
    return w.pos;
}

int gb_sgb_save_state(const gb_sgb_t *s, uint8_t *buffer, size_t size)
{
    walker w = {NULL, NULL, 0u, 0u, 0u};

    if (s == NULL || buffer == NULL || size < gb_sgb_state_size(s))
        return 0;
    w.out = buffer;
    walk(&w, (gb_sgb_t *)s); /* a save stores nothing into it */
    return 1;
}

int gb_sgb_load_state(gb_sgb_t *s, const uint8_t *buffer, size_t size)
{
    walker w = {NULL, NULL, 0u, 1u, 0u};

    if (s == NULL || buffer == NULL || size != gb_sgb_state_size(s)
        || buffer[0] != STATE_VERSION)
        return 0;
    w.in = buffer;
    walk(&w, s);
    if (w.bad)
        return 0;
    w.pos = 0u;
    w.check = 0u;
    walk(&w, s);
    return 1;
}
