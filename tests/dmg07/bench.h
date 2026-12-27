/*
 * bench.h - one to four real cores on the Four Player Adapter, for the
 * tests that run whole programs over it (docs/research/phase-17.md, D7,
 * "Step 3 as built").
 *
 * Four copies of one ROM started together do the same at every moment,
 * and a fault that depends on their order would not show
 * (docs/research/phase-17.md, "Pitfalls"), so each console runs some
 * clocks alone before it is plugged in.
 */
#ifndef DMG07_BENCH_H
#define DMG07_BENCH_H

#include "gb/gb_dmg07.h"

#include <stddef.h>
#include <stdint.h>

typedef struct bench {
    gb_dmg07_t hub;
    void *memory[GB_DMG07_PORTS];
    gb_core_t *gb[GB_DMG07_PORTS]; /* NULL: no console was ever there */
} bench;

/* An adapter with nothing plugged in. */
void bench_init(bench *b);
void bench_free(bench *b);

/* A console of model with rom, which stays the caller's, on port: it is
 * switched on, runs ahead clocks alone and is plugged in. A console that
 * was there before is freed. Stops the program if anything fails. */
void bench_plug(bench *b, unsigned port, gb_model model, const uint8_t *rom,
                size_t size, uint32_t ahead);

/* Pulls the plug of port's console, which stays in b->gb. */
void bench_unplug(bench *b, unsigned port);

/* Runs the session until port's console reads value at addr, for at most
 * clocks of the console on port 0; whether it did. */
int bench_until(bench *b, unsigned port, uint16_t addr, uint8_t value,
                uint64_t clocks);

/* Runs the session until every console plugged in has run clocks more. The
 * session runs them one after the other up to each pulse, so between two
 * pulses the console on port 0 is ahead of the rest. */
void bench_run(bench *b, uint64_t clocks);

/* The bytes of the session's state: each console's core, in the order of
 * the ports, and then the adapter's block. */
size_t bench_state_size(const bench *b);

/* Writes them into state, bench_state_size() bytes. */
void bench_save(const bench *b, uint8_t *state);

/* Cuts the session where it stands: saves its state, fills the cores that
 * are plugged in and the adapter with pattern (tests/harness/scramble.h)
 * and loads the state back. */
void bench_cut(bench *b, uint8_t pattern);

#endif /* DMG07_BENCH_H */
