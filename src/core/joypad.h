/*
 * joypad.h - the joypad behind JOYP (joypad.c; phase-6.md, M1, M2, M4, D1,
 * D2).
 * Private to src/core, which reaches it through core.h.
 */
#ifndef GB_CORE_JOYPAD_H
#define GB_CORE_JOYPAD_H

#include "gb/gb.h"

#include <stdint.h>

typedef struct gb_joypad {
    uint8_t buttons; /* GB_BUTTON_* as gb_set_joypad() last set them */
    uint8_t changed; /* the buttons changed since they last reached lines */
    uint8_t select;  /* JOYP bits 5-4 as written, which reads return */
    uint8_t wired;   /* the rows wired: select, or more during a switch */
    uint8_t delay;   /* clocks left of the selection switch (M3), or 0 */
    uint8_t lines;   /* JOYP bits 3-0, the visible lines, low = pressed */
} gb_joypad;

/* $CF: both rows selected, every line high. The buttons are kept. */
void gb_joypad_reset(gb_core_t *gb, int power_on);
void gb_joypad_set_buttons(gb_core_t *gb, uint8_t pressed);
/* The SGB's host drives the four lines; nothing on another model. */
void gb_joypad_host_lines(gb_core_t *gb, uint8_t lines);
/* `clocks` clocks advance: a selection switch under way may end, and
 * changed buttons reach the lines. */
void gb_joypad_advance(gb_core_t *gb, unsigned clocks);
uint8_t gb_joypad_read(const gb_core_t *gb);
void gb_joypad_write(gb_core_t *gb, uint8_t value);

#endif /* GB_CORE_JOYPAD_H */
