/*
 * A fake core for the Four Player Adapter's tests: the five calls of
 * gb/gb.h that src/dmg07/dmg07.c makes, over a console that is only a
 * link port. A test links it in place of the core, as the CPU's tests
 * link a fake machine, so it chooses every reply and sees every pulse.
 *
 * The console waits on the external clock, always armed: reply is the
 * byte it sends next, and each eight pulses it calls byte(), if there is
 * one, with the byte received.
 */
#ifndef DMG07_FAKE_CORE_H
#define DMG07_FAKE_CORE_H

#include "gb/gb.h"

#include <stdint.h>

struct gb_core {
    gb_model model;
    uint8_t reply; /* sent at the next byte, bit 7 first */
    uint8_t sc;    /* what $FF02 reads: $80 to wait for the adapter */
    /* Clocks a gb_step() runs. With until set it runs *until instead:
     * straight to the pulse. */
    uint32_t step;
    const int32_t *until;
    void (*byte)(gb_core_t *gb, uint8_t received);
    void *user;

    uint8_t shifted; /* the byte received so far */
    unsigned bits;   /* of the byte in progress */
    unsigned long pulses;
    unsigned long bytes;
    unsigned long steps;
    uint64_t ran;    /* clocks run */
    uint64_t first;  /* ran at the first pulse of the byte in progress */
    uint64_t last;   /* ran at the last pulse */
    uint64_t before; /* first, of the byte before */
};

/* A console of model at time 0, waiting, that replies $00. */
void fake_core_init(gb_core_t *gb, gb_model model);

#endif /* DMG07_FAKE_CORE_H */
