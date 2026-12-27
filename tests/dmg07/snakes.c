/*
 * dmg07-snakes: a whole game of Den of Snakes on one adapter, with a check
 * that needs no oracle (docs/research/phase-17.md, D7.4).
 *
 * Den of Snakes (bbbbbr, gbdk-gb-4-player, 44296d1) was written and played
 * on a real adapter. Each console runs the whole game, takes every button,
 * its own too, from the adapter's packets, and ticks once a packet
 * (README.md, "Game Implementation"; src/gameplay.c, process_packets()).
 * So at a given tick the consoles hold the same game, and a byte lost or
 * moved on its way to one of them parts it from the rest. So does a changed
 * one, unless it is a bit the game does not read, as the low half of its
 * heartbeat.
 *
 *   dmg07-snakes ROM MODEL... [--leaves PORT TICK] [--every N] [--show]
 *
 * One MODEL per console, from port 1 on. The consoles are switched on
 * apart; one of them presses START, and each one has a player (steer()). At
 * each tick the bytes of the game's state are compared between the consoles, up
 * to the end of the game; then one presses A, which sends them all back to the
 * ping, and they must connect again. With --leaves the plug of PORT is pulled
 * at that tick, and the others play on. With --every the session is cut by a
 * save state every N instructions (bench_cut()), and the game must still be
 * the same. --show prints the board after each move.
 *
 * The last line is the game's result: how long each snake was, who won,
 * the ticks it took and the SHA-256 of every tick's state, which
 * tests/roms/dmg07.cmake holds. The digest guards the game against
 * changes; that the consoles agree is what the check is worth.
 *
 * Exit status: 0; 1 when the consoles disagree or the game does not go
 * on; 2 for a usage error; 77 with no ROM (skipped).
 */
#include "bench.h"
#include "model.h"
#include "sha256.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define PORTS    GB_DMG07_PORTS
#define ROM_SIZE 32768u
#define SECOND   4194304u

/* The game's variables, from the linker's map of the ROM that
 * tests/cmake/den_of_snakes.cmake builds and checks by its SHA-256. */
#define MODE        0xC0B1u /* _4p_mode: 0 ping, 2 transmission */
#define CONNECTED   0xC0B3u /* _4p_connect_status, the last status byte */
#define STATUS      0xC0E2u /* game_this_player_status */
#define READY       0xC0E3u /* game_players_all_signaled_ready */
#define TICK        0xC0E8u /* game_tick */
#define SNAKES      0xC0EAu /* snakes, 12 bytes each */
#define BOARD       0xC11Du /* game_board, 20 by 16 */
#define STATE_FIRST TICK    /* from game_tick, */
#define STATE_LAST  0xC264u /* to game_is_paused: the whole game */
#define SEED        0xC26Bu /* __rand_seed, 2 bytes */
#define STATE_SIZE  (STATE_LAST - STATE_FIRST + 1u + 2u)

#define SNAKE_SIZE   12u
#define SNAKE_DIR    0u
#define SNAKE_X      3u
#define SNAKE_Y      4u
#define SNAKE_LENGTH 7u /* two digits, tens first */
#define SNAKE_ALIVE  9u
#define SNAKE_LEFT   10u /* got_disconnected: its block read zero */
#define BOARD_WIDTH  20u
#define BOARD_HEIGHT 16u
#define STATUS_LOST  1u
#define STATUS_WON   2u
#define STATUS_NONE  3u /* nobody won: the last ones died together */

/* A game longer than this is stuck, and so is a console that counts no
 * tick for a second. */
#define MAX_TICKS 6000u

/* How long a button is held: about three frames. */
#define HOLD 200000u

/* From this tick on the player of the last port heads for its end, and
 * the one before it GIVE_UP_STEP ticks later, and so on; port 1's never
 * does. */
#define GIVE_UP      240u
#define GIVE_UP_STEP 60u

typedef struct game {
    bench b;
    unsigned consoles;
    unsigned tick[PORTS];    /* ticks since the game began */
    uint8_t low[PORTS];      /* game_tick, their low byte */
    uint64_t counted[PORTS]; /* when it counted the last one */
    uint64_t release[PORTS];
    unsigned known; /* ticks in state */
    int show;
    unsigned long every, since; /* --every, and since the last cut */
    uint8_t pattern;            /* of the next cut */
} game;

static uint8_t states[MAX_TICKS][STATE_SIZE];

static int fail(const char *what, unsigned port, unsigned tick)
{
    printf("console %u, tick %u: %s\n", port + 1u, tick, what);
    return 0;
}

static void read_state(const gb_core_t *gb, uint8_t *state)
{
    unsigned i, n = STATE_SIZE - 2u;

    for (i = 0; i < n; i++)
        state[i] = gb_peek(gb, (uint16_t)(STATE_FIRST + i));
    state[n] = gb_peek(gb, SEED);
    state[n + 1u] = gb_peek(gb, SEED + 1u);
}

static void show(const uint8_t *state, unsigned tick)
{
    const uint8_t *board = state + (BOARD - STATE_FIRST);
    unsigned x, y;

    printf("tick %u\n", tick);
    for (y = 0; y < BOARD_HEIGHT; y++) {
        for (x = 0; x < BOARD_WIDTH; x++, board++)
            putchar(*board == 0u     ? '.'
                    : *board & 0xF0u ? (int)('1' + (*board & 3u))
                    : *board & 0x08u ? 'x'
                                     : 'o');
        putchar('\n');
    }
}

static void hold(game *g, unsigned port, uint8_t buttons)
{
    gb_set_joypad(g->b.gb[port], buttons);
    g->release[port] = gb_clock_count(g->b.gb[port]) + HOLD;
}

/* Runs one instruction of the session, and lets go of the buttons whose
 * time is over. Returns the port of the console that ran. */
static unsigned step(game *g)
{
    unsigned port = gb_dmg07_next(&g->b.hub);

    (void)gb_dmg07_step(&g->b.hub);
    if (g->release[port] != 0u
        && gb_clock_count(g->b.gb[port]) >= g->release[port]) {
        gb_set_joypad(g->b.gb[port], 0u);
        g->release[port] = 0u;
    }
    if (g->every != 0u && ++g->since == g->every) {
        g->since = 0u;
        bench_cut(&g->b, g->pattern);
        g->pattern = (uint8_t)(g->pattern + 85u);
    }
    return port;
}

/* Runs until every console that is plugged in reads value at addr under
 * mask, or for a time that is more than it takes. */
static int all_read(game *g, uint16_t addr, uint8_t mask, uint8_t value)
{
    uint64_t end = gb_clock_count(g->b.gb[0]) + 8u * (uint64_t)SECOND;
    unsigned port, reads;

    do {
        (void)step(g);
        for (port = reads = 0; port < g->consoles; port++) {
            if (g->b.hub.console[port] == NULL
                || (gb_peek(g->b.gb[port], addr) & mask) == value)
                reads++;
        }
        if (reads == g->consoles)
            return 1;
    } while (gb_clock_count(g->b.gb[0]) < end);
    return 0;
}

/* What a cell of the board does to a snake that enters it (src/snakes.h,
 * "Bits stored per board/tile entry"). */
static int is_fatal(uint8_t cell)
{
    return (cell & ~0x04u) != 0u;
}

static int is_heart(uint8_t cell)
{
    return cell == 0x04u;
}

/* The steps from one place to another on a side that wraps round. */
static unsigned steps(unsigned from, unsigned to, unsigned side)
{
    unsigned ahead = (to + side - from) % side;

    return ahead < side - ahead ? ahead : side - ahead;
}

/* The steps from x, y to the nearest cell of a kind; without one, more
 * than any. */
static unsigned nearest(const uint8_t *board, unsigned x, unsigned y,
                        int (*wanted)(uint8_t))
{
    unsigned i, best = BOARD_WIDTH + BOARD_HEIGHT;

    for (i = 0; i < BOARD_WIDTH * BOARD_HEIGHT; i++) {
        unsigned away = steps(x, i % BOARD_WIDTH, BOARD_WIDTH)
                        + steps(y, i / BOARD_WIDTH, BOARD_HEIGHT);

        if (wanted(board[i]) && away < best)
            best = away;
    }
    return best;
}

static int is_skull(uint8_t cell)
{
    return (cell & 0x08u) != 0u;
}

/* Whether a live snake of a lower port may enter x, y in this move. The
 * others give way to it, or two would stand in each other's way for ever. */
static int is_contested(unsigned port, const uint8_t *snakes, unsigned x,
                        unsigned y)
{
    unsigned i;

    for (i = 0; i < port; i++, snakes += SNAKE_SIZE) {
        if (snakes[SNAKE_ALIVE] != 0u
            && steps(x, snakes[SNAKE_X], BOARD_WIDTH)
                       + steps(y, snakes[SNAKE_Y], BOARD_HEIGHT)
                   == 1u)
            return 1;
    }
    return 0;
}

/* The player of port's console, who sees only what that console holds: it
 * makes for the nearest heart and keeps off what kills, and once it gives
 * up it makes for a skull. It goes on as it was when nothing is better.
 * So the game goes on and ends whatever hearts the ticks of the first
 * presses, the game's seed, bring. */
static void steer(game *g, unsigned port, unsigned tick, const uint8_t *state)
{
    static const uint8_t button[4] = {GB_BUTTON_RIGHT, GB_BUTTON_LEFT,
                                      GB_BUTTON_UP, GB_BUTTON_DOWN};
    static const unsigned dx[4] = {1u, BOARD_WIDTH - 1u, 0u, 0u};
    static const unsigned dy[4] = {0u, 0u, BOARD_HEIGHT - 1u, 1u};
    const uint8_t *snakes = state + (SNAKES - STATE_FIRST);
    const uint8_t *snake = snakes + (size_t)port * SNAKE_SIZE;
    const uint8_t *board = state + (BOARD - STATE_FIRST);
    unsigned dir = 0, i, pick, best = 0xFFFFu;
    int gives_up =
        port != 0u
        && tick >= GIVE_UP + GIVE_UP_STEP * (g->consoles - 1u - port);

    if (snake[SNAKE_ALIVE] == 0u)
        return;
    while (dir < 3u && button[dir] != snake[SNAKE_DIR])
        dir++;
    pick = dir;
    for (i = 0; i < 4u; i++) {
        unsigned way = (dir + i) % 4u;
        unsigned x = (snake[SNAKE_X] + dx[way]) % BOARD_WIDTH;
        unsigned y = (snake[SNAKE_Y] + dy[way]) % BOARD_HEIGHT;
        unsigned cost = nearest(board, x, y, gives_up ? is_skull : is_heart);

        if (way == (dir ^ 1u)) /* a snake cannot turn back */
            continue;
        if (!gives_up && is_fatal(board[y * BOARD_WIDTH + x]))
            cost += 1000u;
        if (!gives_up && is_contested(port, snakes, x, y))
            cost += 100u;
        if (cost < best) {
            best = cost;
            pick = way;
        }
    }
    if (pick != dir)
        hold(g, port, button[pick]);
}

/* The game has just counted a tick on port's console: what the tick before
 * left is now whole, and must be what the first console to get here had. */
static int compare(game *g, unsigned port)
{
    uint8_t state[STATE_SIZE];
    unsigned tick = g->tick[port]++;

    if (tick == MAX_TICKS)
        return fail("the game does not end", port, tick);
    read_state(g->b.gb[port], state);
    if (tick == g->known) {
        memcpy(states[tick], state, sizeof state);
        g->known++;
        if (g->show && tick % 16u == 0u)
            show(state, tick);
    } else if (memcmp(states[tick], state, sizeof state) != 0) {
        return fail("another game than the console before", port, tick);
    }
    /* A move is every 16 ticks. Each player presses at a tick of its own,
     * far enough from the next move for the button to go round. */
    if (tick % 16u == 2u + 2u * port)
        steer(g, port, tick, state);
    return 1;
}

/* Plays until the game is over on every console. */
static int play(game *g, unsigned leaver, unsigned leaves_at)
{
    unsigned port, over = 0;

    for (port = 0; port < g->consoles; port++)
        g->counted[port] = gb_clock_count(g->b.gb[port]);
    while (over != (1u << g->consoles) - 1u) {
        const gb_core_t *gb;
        uint8_t low;

        port = step(g);
        gb = g->b.gb[port];
        low = gb_peek(gb, TICK);

        if (over >> port & 1u)
            continue;
        if (low != g->low[port] && gb_peek(gb, READY) != 0u) {
            g->low[port] = low;
            g->counted[port] = gb_clock_count(gb);
            if (!compare(g, port))
                return 0;
            if (port + 1u == leaver && g->tick[port] == leaves_at) {
                bench_unplug(&g->b, port);
                over |= 1u << port;
            }
        }
        if (gb_peek(gb, STATUS) != 0u) {
            /* The last tick, which no other follows. */
            if (!compare(g, port))
                return 0;
            over |= 1u << port;
        }
        if (gb_peek(gb, MODE) != 2u)
            return fail("back in the ping", port, g->tick[port]);
        if (gb_clock_count(gb) - g->counted[port] > SECOND)
            return fail("no more ticks", port, g->tick[port]);
    }
    return 1;
}

/* The result's line; whether the consoles agree on it. */
static int result(const game *g, unsigned leaver)
{
    const uint8_t *last = states[g->known - 1u];
    unsigned port, winner = 0, winners = 0, losers = 0, nobody = 0;
    unsigned played = g->consoles - (leaver != 0u ? 1u : 0u);
    char hex[65];

    printf("game over:");
    for (port = 0; port < g->consoles; port++) {
        const uint8_t *snake = last + (SNAKES - STATE_FIRST);
        uint8_t status = gb_peek(g->b.gb[port], STATUS);

        snake += (size_t)port * SNAKE_SIZE + SNAKE_LENGTH;
        printf(" %u%u", snake[0], snake[1]);
        if (port + 1u == leaver) {
            if (snake[SNAKE_LEFT - SNAKE_LENGTH] == 0u)
                return fail("nobody saw it leave", port, g->tick[port]);
            continue;
        }
        if (g->tick[port] != g->known)
            return fail("ended at another tick", port, g->tick[port]);
        winners += status == STATUS_WON ? 1u : 0u;
        losers += status == STATUS_LOST ? 1u : 0u;
        nobody += status == STATUS_NONE ? 1u : 0u;
        if (status == STATUS_WON)
            winner = port + 1u;
    }
    if (nobody != played && (winners != 1u || losers != played - 1u))
        return fail("the consoles disagree on who won", 0u, g->known);
    sha256_hex(states[0], (size_t)g->known * STATE_SIZE, hex);
    printf(", winner %u, %u ticks, %s\n", winner, g->known, hex);
    return 1;
}

static int run(game *g, unsigned leaver, unsigned leaves_at)
{
    uint8_t there = (uint8_t)(((1u << g->consoles) - 1u) << 4);
    unsigned presses = g->consoles - 1u;

    if (!all_read(g, CONNECTED, 0xF0u, there))
        return fail("not everybody connected", 0u, 0u);
    /* The title may still be fading in, with no eye on the buttons. */
    bench_run(&g->b, SECOND);
    hold(g, presses, GB_BUTTON_START);
    if (!all_read(g, MODE, 0xFFu, 2u))
        return fail("the transmission did not start", 0u, 0u);
    if (!play(g, leaver, leaves_at) || !result(g, leaver))
        return 0;
    if (leaver != 0u)
        there = (uint8_t)(there & ~(0x08u << leaver));
    if (leaver == g->consoles)
        presses--;
    bench_run(&g->b, SECOND);
    hold(g, presses, GB_BUTTON_A);
    if (!all_read(g, MODE, 0xFFu, 0u) || !all_read(g, CONNECTED, 0xF0u, there))
        return fail("not everybody came back to the ping", 0u, 0u);
    return 1;
}

static int usage(void)
{
    fputs("usage: dmg07-snakes ROM MODEL... [--leaves PORT TICK] [--every N] "
          "[--show]\n",
          stderr);
    return 2;
}

int main(int argc, char **argv)
{
    static uint8_t rom[ROM_SIZE];
    static game g;
    unsigned leaver = 0, leaves_at = 0;
    FILE *file;
    size_t size;
    int i, ok;

    if (argc < 4)
        return usage();
    file = fopen(argv[1], "rb");
    if (file == NULL) {
        printf("skipped: there is no %s\n", argv[1]);
        return 77;
    }
    size = fread(rom, 1, sizeof rom, file);
    (void)fclose(file);
    if (size != sizeof rom)
        return usage();
    bench_init(&g.b);
    for (i = 2; i < argc; i++) {
        rt_model model = rt_model_parse(argv[i]);

        if (strcmp(argv[i], "--show") == 0) {
            g.show = 1;
        } else if (strcmp(argv[i], "--leaves") == 0 && i + 2 < argc) {
            leaver = (unsigned)strtoul(argv[++i], NULL, 10);
            leaves_at = (unsigned)strtoul(argv[++i], NULL, 10);
        } else if (strcmp(argv[i], "--every") == 0 && i + 1 < argc) {
            g.every = strtoul(argv[++i], NULL, 10);
        } else if (model != RT_MODEL_NONE && g.consoles < PORTS) {
            bench_plug(&g.b, g.consoles, (gb_model)rt_model_core(model), rom,
                       size, 300007u * g.consoles);
            g.consoles++;
        } else {
            return usage();
        }
    }
    if (g.consoles < 2u || leaver == 1u || leaver > g.consoles)
        return usage();
    ok = run(&g, leaver, leaves_at);
    bench_free(&g.b);
    return ok ? 0 : 1;
}
