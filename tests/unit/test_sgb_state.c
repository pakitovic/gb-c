/*
 * The Super Game Boy library's save state (include/gb/gb_sgb.h,
 * src/sgb/state.c; docs/research/phase-13.md, D15; docs/ROADMAP.md, phase
 * 13 gate, "the state round trip of phase 11, core and library").
 *
 * As the core's round trip (docs/research/phase-11.md, D22): a session
 * with the library is played uncut and then cut by states, each loaded
 * into the library filled with garbage, and both must give the same
 * pictures and the same lines. A member the state forgets comes back as
 * garbage and changes them. The session is a list of the calls a host
 * makes, so a cut falls between any two of them: in the middle of a
 * packet, of a line, of a transfer's three frames and of a border's
 * fade.
 */
#include "gb/gb_sgb.h"

#include <stddef.h>
#include <stdlib.h>
#include <string.h>

#include "gb/gb.h"
#include "gbt.h"

/* A host's calls. */
enum { JOYP, BUTTONS, PIXELS, HRESET, VRESET, FRAME };

typedef struct op {
    uint8_t kind;
    uint8_t value; /* JOYP: the write; BUTTONS: player * 16 + a pattern;
                      PIXELS: how many of the next line */
} op;

#define OPS_MAX 200000u

static op ops[OPS_MAX];
static unsigned op_count;
/* What the screen shows, as test_sgb.c's: cell n is the 16 bytes at
 * n * 16 read as a tile; a session changes it between frames, so every
 * FRAME op carries the data in force by its index here. */
static uint8_t data[8][GB_SGB_CELLS * 16u];
static unsigned data_now;

static void emit(unsigned kind, unsigned value)
{
    if (op_count == OPS_MAX)
        abort();
    ops[op_count].kind = (uint8_t)kind;
    ops[op_count].value = (uint8_t)value;
    op_count++;
}

static void emit_packet(const uint8_t *packet)
{
    unsigned i;

    emit(JOYP, 0x00u);
    emit(JOYP, 0x30u);
    for (i = 0; i <= GB_SGB_PACKET_SIZE * 8u; i++) { /* and the stop bit */
        unsigned bit = i < GB_SGB_PACKET_SIZE * 8u
                       && (((unsigned)packet[i / 8u] >> (i & 7u)) & 1u);

        emit(JOYP, bit ? 0x10u : 0x20u);
        emit(JOYP, 0x30u);
    }
}

static void emit_command(unsigned first, unsigned b1, unsigned b2, unsigned b3)
{
    uint8_t packet[GB_SGB_PACKET_SIZE] = {0};

    packet[0] = (uint8_t)first;
    packet[1] = (uint8_t)b1;
    packet[2] = (uint8_t)b2;
    packet[3] = (uint8_t)b3;
    emit_packet(packet);
}

/* A frame: lines whole lines of the data in force, the last one cut in
 * two so that a state is taken in the middle of it, then the frame. The
 * PIXELS op's value is the count; the data's index rides in a VRESET's. */
static void emit_frame(unsigned lines)
{
    unsigned y;

    emit(VRESET, data_now);
    for (y = 0; y < lines; y++) {
        emit(PIXELS, y + 1u == lines ? 77u : GB_SGB_SCREEN_WIDTH);
        if (y + 1u == lines)
            emit(PIXELS, GB_SGB_SCREEN_WIDTH - 77u);
        emit(HRESET, 0u);
    }
    emit(FRAME, 0u);
}

static void emit_frames(unsigned frames)
{
    while (frames--)
        emit_frame(GB_SGB_SCREEN_HEIGHT);
}

/* Fills the data at index with a pattern of its own. */
static void pattern(unsigned index, unsigned seed)
{
    unsigned i;

    for (i = 0; i < sizeof data[0]; i++)
        data[index][i] = (uint8_t)((i * 7u + i / 16u * 13u + seed) ^ (i >> 5));
}

/* The session: the header over the wire, the start, four players, every
 * colour command, the four transfers and what reads them, a frozen
 * screen, incomplete frames and a border's whole fade, twice. */
static void build(void)
{
    uint8_t header[6u * 14u] = {0};
    unsigned i, n;

    op_count = 0u;
    for (i = 0; i < GB_SGB_HEADER_SIZE; i++)
        header[i] = (uint8_t)(0x41u + i);
    header[0x42] = 0x03u;
    header[0x47] = 0x33u;
    for (n = 0; n < 6u; n++) {
        uint8_t packet[GB_SGB_PACKET_SIZE] = {0};

        packet[0] = (uint8_t)(0xF1u + 2u * n);
        memcpy(&packet[2], &header[14u * n], 14u);
        for (i = 2u; i < GB_SGB_PACKET_SIZE; i++)
            packet[1] = (uint8_t)(packet[1] + packet[i]);
        emit_packet(packet);
    }
    for (i = 0; i < 8u; i++)
        pattern(i, i * 31u);
    for (i = 0; i < 208u; i++) /* the start, with no picture */
        emit(FRAME, 0u);
    emit_command(0x89u, 0x03u, 0u, 0u); /* MLT_REQ: four players */
    for (i = 0; i < 4u; i++)
        emit(BUTTONS, i * 16u + i + 1u);
    for (i = 0; i < 6u; i++) { /* each player's two rows */
        emit(JOYP, 0x10u);
        emit(JOYP, 0x20u);
        emit(JOYP, 0x30u);
    }
    emit_command(0x01u, 0x1Fu, 0x7Cu, 0xE0u); /* PAL01 */
    emit_command(0x09u, 0xFFu, 0x03u, 0x00u); /* PAL23 */
    emit_command(0x31u, 0x45u, 0x09u, 0x00u); /* ATTR_DIV */
    emit_command(0x29u, 0x02u, 0x83u, 0x45u); /* ATTR_LIN */
    emit_command(0x39u, 0x02u, 0x03u, 0x05u); /* ATTR_CHR, 5 cells */
    emit_command(0x21u, 0x01u, 0x07u, 0x1Bu); /* ATTR_BLK */
    emit_frames(3u);
    data_now = 1u;
    emit_command(0x59u, 0u, 0u, 0u); /* PAL_TRN */
    emit_frames(4u);
    data_now = 2u;
    emit_command(0xA9u, 0u, 0u, 0u); /* ATTR_TRN */
    emit_frames(4u);
    emit_command(0x51u, 0x01u, 0x00u, 0x02u); /* PAL_SET */
    emit_command(0xB1u, 0x05u, 0u, 0u);       /* ATTR_SET */
    emit_frames(2u);
    data_now = 3u;
    emit_command(0x99u, 0x00u, 0u, 0u); /* CHR_TRN, low tiles */
    emit_frames(3u);
    data_now = 4u;
    emit_command(0x99u, 0x01u, 0u, 0u); /* CHR_TRN, high tiles */
    emit_frames(3u);
    data_now = 5u;
    for (i = 1u; i < 0x800u; i += 2u) /* a map whose entries are drawn */
        data[5][i] &= 0xFCu;
    emit_command(0xA1u, 0u, 0u, 0u); /* PCT_TRN */
    emit_frames(3u);
    /* A header packet with a wrong sum, long after the header's last:
     * ignored, where a library that forgot the header was over would
     * turn its commands off (Core/sgb.c:152-166). Four times, a write
     * apart, so that each kind of garbage is the one in place for one. */
    for (i = 0; i < 4u; i++) {
        emit_command(0xF1u, 0x55u, 0x01u, 0u);
        emit(JOYP, 0x30u);
    }
    for (i = 0; i < 230u; i++) { /* two fades, over a picture that moves */
        data_now = 6u + (i & 1u);
        if (i == 20u)
            emit_command(0xB9u, 0x01u, 0u, 0u); /* MASK_EN: freeze */
        if (i == 30u)
            emit_command(0xB9u, 0x00u, 0u, 0u);
        if (i == 120u)
            emit_command(0xA1u, 0u, 0u, 0u); /* a second border */
        emit_frame(i % 9u == 4u ? 100u : GB_SGB_SCREEN_HEIGHT);
    }
}

static uint16_t picture[GB_SGB_WIDTH * GB_SGB_HEIGHT];
static uint8_t state[2][0x20000];

static uint32_t fold(uint32_t hash, unsigned value)
{
    return (hash ^ value) * 16777619u; /* FNV-1a */
}

/* Plays the session and returns a hash of every picture and of the lines
 * after every call. cuts: 0 for none, else a state is saved, the
 * library filled with garbage and the state loaded after every JOYP
 * write, around every frame and after every cuts-th other call. */
static uint32_t play(gbt_ctx *t, unsigned cuts)
{
    static const uint8_t garbage[4] = {0xA5u, 0x00u, 0x5Au, 0xFFu};
    static gb_sgb_t s;
    uint32_t hash = 2166136261u;
    size_t size = gb_sgb_state_size(&s);
    unsigned i, k, x = 0u, y = 0u, shown = 0u, made = 0u;

    gb_sgb_reset(&s);
    for (i = 0; i < op_count; i++) {
        const op *o = &ops[i];

        switch (o->kind) {
        case JOYP:
            hash = fold(hash, gb_sgb_joyp_write(&s, o->value));
            break;
        case BUTTONS:
            gb_sgb_set_buttons(&s, o->value >> 4, (uint8_t)(o->value * 17u));
            break;
        case PIXELS:
            for (k = 0; k < o->value; k++, x++) {
                const uint8_t *row =
                    &data[shown][(x / 8u + y / 8u * 20u) * 16u + (y & 7u) * 2u];
                unsigned bit = 7u - (x & 7u);

                gb_sgb_pixel(&s, (uint8_t)((row[0] >> bit & 1u)
                                           | (row[1] >> bit & 1u) << 1));
            }
            break;
        case HRESET:
            gb_sgb_hreset(&s);
            x = 0u;
            y++;
            break;
        case VRESET:
            gb_sgb_vreset(&s);
            shown = o->value;
            x = y = 0u;
            break;
        default:
            /* A few of the frame's samples of the start's jingle. */
            for (k = 0; k < 5u; k++)
                hash =
                    fold(hash, (unsigned)(gb_sgb_jingle(&s, 48000u) + 32768));
            gb_sgb_frame(&s, picture);
            for (k = 0; k < GB_SGB_WIDTH * GB_SGB_HEIGHT; k++)
                hash = fold(hash, picture[k]);
            hash = fold(hash, (unsigned)gb_sgb_holds_cpu(&s));
            break;
        }
        hash = fold(hash, gb_sgb_lines(&s));
        hash = fold(hash, gb_sgb_players(&s));
        if (cuts == 0u
            || !(o->kind == JOYP || o->kind == FRAME
                 || (i + 1u < op_count && ops[i + 1u].kind == FRAME)
                 || i % cuts == 0u))
            continue;
        if (!gb_sgb_save_state(&s, state[0], size)) {
            GBT_CHECK(t, 0);
            return 0u;
        }
        memset(&s, garbage[made++ & 3u], sizeof s);
        if (!gb_sgb_load_state(&s, state[0], size)) {
            GBT_CHECK(t, 0);
            return 0u;
        }
    }
    return hash;
}

static void test_round_trip(gbt_ctx *t)
{
    uint32_t uncut;

    build();
    uncut = play(t, 0u);
    GBT_CHECK(t, uncut != 0u);
    GBT_CHECK(t, play(t, 37u) == uncut);
}

/* A state is the library's whole machine: saved again after a load into
 * garbage, it holds the same bytes. */
static void test_same_bytes(gbt_ctx *t)
{
    static gb_sgb_t s;
    size_t size = gb_sgb_state_size(&s);

    GBT_CHECK(t, size > sizeof s - 8u);
    if (size >= sizeof state[0]) {
        GBT_CHECK(t, 0);
        return;
    }
    gb_sgb_reset(&s);
    gb_sgb_joyp_write(&s, 0x00u);
    gb_sgb_joyp_write(&s, 0x30u);
    gb_sgb_joyp_write(&s, 0x10u);
    GBT_CHECK(t, gb_sgb_save_state(&s, state[0], size));
    GBT_CHECK(t, state[0][0] == 2u); /* the version */
    memset(&s, 0x5A, sizeof s);
    GBT_CHECK(t, gb_sgb_load_state(&s, state[0], size));
    memset(state[1], 0xEE, sizeof state[1]);
    GBT_CHECK(t, gb_sgb_save_state(&s, state[1], size));
    GBT_CHECK(t, memcmp(state[0], state[1], size) == 0);
    GBT_CHECK(t, state[1][size] == 0xEEu); /* and not a byte more */
    GBT_CHECK(t, !gb_sgb_save_state(&s, state[1], size - 1u));
}

/* A refused load leaves the library untouched: another size, another
 * version, and each value the library never holds, above all one that
 * would index outside an array (review of PR #210, S2): a cell's palette
 * or a pixel's shade above 3, a fifth player, a sixth place for a
 * transfer; and a current player its count of players does not mask
 * (review of PR #213, S2; SameBoy clamps it on load, save_state.c:430).
 * Each member's offset is found by saving a library whose member holds
 * a mark; players is saved less one. */
static void test_refusals(gbt_ctx *t)
{
    /* clang-format off */
    static const struct { size_t member; uint8_t mark, bad; } m[] = {
        {offsetof(gb_sgb_t, attributes) + GB_SGB_CELLS - 1u, 3u, 4u},
        {offsetof(gb_sgb_t, screen) + GB_SGB_SCREEN - 1u, 3u, 4u},
        {offsetof(gb_sgb_t, shown) + GB_SGB_SCREEN - 1u, 3u, 4u},
        {offsetof(gb_sgb_t, player), 3u, 4u},
        {offsetof(gb_sgb_t, dest), 4u, 5u},
        {offsetof(gb_sgb_t, players), 2u, 5u},
        {offsetof(gb_sgb_t, players), 2u, 0u},
        {offsetof(gb_sgb_t, players), 2u, 1u}, /* player 3 of 1 */
        {offsetof(gb_sgb_t, players), 2u, 3u}, /* player 3 of 3 */
        {offsetof(gb_sgb_t, select), 2u, 4u},
        {offsetof(gb_sgb_t, armed), 1u, 2u},
        {offsetof(gb_sgb_t, stop), 1u, 2u},
        {offsetof(gb_sgb_t, off), 1u, 2u},
        {offsetof(gb_sgb_t, header_done), 1u, 2u},
        {offsetof(gb_sgb_t, whole), 1u, 2u},
        {offsetof(gb_sgb_t, mask), 3u, 4u},
        {offsetof(gb_sgb_t, transfer), 3u, 4u},
        {offsetof(gb_sgb_t, fade), 105u, 106u},
    };
    /* clang-format on */
    static gb_sgb_t s, marked;
    size_t size = gb_sgb_state_size(&s), at, i, k;
    int players;

    GBT_CHECK(t, gb_sgb_state_size(NULL) == 0u);
    GBT_CHECK(t, !gb_sgb_save_state(NULL, state[0], size));
    GBT_CHECK(t, !gb_sgb_load_state(NULL, state[0], size));
    gb_sgb_reset(&s);
    gb_sgb_joyp_write(&s, 0x00u);
    s.players = 4u; /* so that every player is one of them */
    s.player = 3u;
    GBT_CHECK(t, gb_sgb_save_state(&s, state[0], size));
    GBT_CHECK(t, !gb_sgb_load_state(&s, state[0], size - 1u));
    GBT_CHECK(t, !gb_sgb_load_state(&s, state[0], size + 1u));
    GBT_CHECK(t, !gb_sgb_load_state(&s, state[0], 0u)); /* no host block */
    for (k = 0; k < GBT_COUNT(m) + 2u; k++) {
        memcpy(state[1], state[0], size);
        if (k >= GBT_COUNT(m)) {
            state[1][0] = k == GBT_COUNT(m) ? 1u : 3u; /* the version */
        } else {
            players = m[k].member == offsetof(gb_sgb_t, players);
            marked = s;
            ((uint8_t *)&marked)[m[k].member] ^= m[k].mark;
            GBT_CHECK(t, gb_sgb_save_state(&marked, state[1], size));
            for (i = 0, at = 0u; i < size; i++)
                if (state[1][i] != state[0][i])
                    at = i;
            GBT_CHECK(t, at != 0u);
            memcpy(state[1], state[0], size);
            /* The largest value it holds loads, one more does not. */
            state[1][at] = (uint8_t)(players ? 3u : m[k].mark);
            GBT_CHECK(t, gb_sgb_load_state(&marked, state[1], size));
            state[1][at] = (uint8_t)(m[k].bad - (players ? 1u : 0u));
        }
        GBT_CHECK(t, !gb_sgb_load_state(&s, state[1], size));
        memset(state[1], 0, size);
        GBT_CHECK(t, gb_sgb_save_state(&s, state[1], size));
        GBT_CHECK(t, memcmp(state[0], state[1], size) == 0);
    }
    GBT_CHECK(t, gb_sgb_load_state(&s, state[0], size));
}

int main(void)
{
    static const gbt_case cases[] = {
        {"round_trip", test_round_trip},
        {"same_bytes", test_same_bytes},
        {"refusals", test_refusals},
    };
    return gbt_run(cases, GBT_COUNT(cases));
}
