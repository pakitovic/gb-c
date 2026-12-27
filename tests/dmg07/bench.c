/*
 * bench.c - one to four real cores on the Four Player Adapter. See
 * bench.h.
 */
#include "bench.h"

#include "scramble.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void check(int ok, const char *what)
{
    if (ok)
        return;
    fprintf(stderr, "bench: %s failed\n", what);
    exit(2);
}

void bench_init(bench *b)
{
    memset(b, 0, sizeof *b);
    gb_dmg07_init(&b->hub);
}

void bench_free(bench *b)
{
    unsigned port;

    for (port = 0; port < GB_DMG07_PORTS; port++)
        free(b->memory[port]);
    bench_init(b);
}

void bench_plug(bench *b, unsigned port, gb_model model, const uint8_t *rom,
                size_t size, uint32_t ahead)
{
    gb_core_t *gb = NULL;

    bench_unplug(b, port);
    free(b->memory[port]);
    b->memory[port] = malloc(gb_core_size());
    check(b->memory[port] != NULL, "malloc()");
    check(gb_init(b->memory[port], gb_core_size(), model, &gb) == GB_OK,
          "gb_init()");
    check(gb_load_rom(gb, rom, size) == GB_OK, "gb_load_rom()");
    gb_reset(gb);
    while (gb_clock_count(gb) < ahead)
        (void)gb_step(gb);
    b->gb[port] = gb;
    check(gb_dmg07_plug(&b->hub, port, gb) == GB_OK, "gb_dmg07_plug()");
}

void bench_unplug(bench *b, unsigned port)
{
    check(gb_dmg07_plug(&b->hub, port, NULL) == GB_OK, "gb_dmg07_plug()");
}

int bench_until(bench *b, unsigned port, uint16_t addr, uint8_t value,
                uint64_t clocks)
{
    uint64_t end = gb_clock_count(b->gb[0]) + clocks;

    while (gb_peek(b->gb[port], addr) != value) {
        if (gb_clock_count(b->gb[0]) >= end)
            return 0;
        (void)gb_dmg07_step(&b->hub);
    }
    return 1;
}

void bench_run(bench *b, uint64_t clocks)
{
    uint64_t end[GB_DMG07_PORTS] = {0};
    unsigned port;

    for (port = 0; port < GB_DMG07_PORTS; port++) {
        if (b->hub.console[port] != NULL)
            end[port] = gb_clock_count(b->gb[port]) + clocks;
    }
    for (port = 0; port < GB_DMG07_PORTS; port++) {
        while (b->hub.console[port] != NULL
               && gb_clock_count(b->gb[port]) < end[port])
            (void)gb_dmg07_step(&b->hub);
    }
}

size_t bench_state_size(const bench *b)
{
    size_t size = GB_DMG07_STATE_SIZE;
    unsigned port;

    for (port = 0; port < GB_DMG07_PORTS; port++) {
        if (b->hub.console[port] != NULL)
            size += gb_state_size(b->gb[port]);
    }
    return size;
}

void bench_save(const bench *b, uint8_t *state)
{
    unsigned port;

    for (port = 0; port < GB_DMG07_PORTS; port++) {
        const gb_core_t *gb = b->hub.console[port];

        if (gb == NULL)
            continue;
        check(gb_save_state(gb, state, gb_state_size(gb)) == GB_OK,
              "gb_save_state()");
        state += gb_state_size(gb);
    }
    check(gb_dmg07_save_state(&b->hub, state, GB_DMG07_STATE_SIZE),
          "gb_dmg07_save_state()");
}

void bench_cut(bench *b, uint8_t pattern)
{
    uint8_t *state = malloc(bench_state_size(b)), *at = state;
    gb_dmg07_t plugged = b->hub;
    unsigned port;

    check(state != NULL, "malloc()");
    bench_save(b, state);
    memset(&b->hub, pattern, sizeof b->hub);
    for (port = 0; port < GB_DMG07_PORTS; port++) {
        gb_core_t *gb = plugged.console[port];

        b->hub.console[port] = gb; /* which consoles is no state */
        if (gb == NULL)
            continue;
        check(gbt_scramble_core(gb, pattern), "gbt_scramble_core()");
        check(gb_load_state(gb, at, gb_state_size(gb)) == GB_OK,
              "gb_load_state()");
        at += gb_state_size(gb);
    }
    check(gb_dmg07_load_state(&b->hub, at, GB_DMG07_STATE_SIZE),
          "gb_dmg07_load_state()");
    free(state);
}
