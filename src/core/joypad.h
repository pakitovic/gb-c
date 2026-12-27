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
    uint8_t delay;   /* ticks left of the selection switch (M3), or 0 */
    uint8_t lines;   /* JOYP bits 3-0, the visible lines, low = pressed */
    uint8_t filter;  /* the interrupt filter's last four samples, bit 0 the
                      * newest, 1 = some line low (joypad.c) */
} gb_joypad;

/* $CF: both rows selected, every line high. The buttons are kept. */
void gb_joypad_reset(gb_core_t *gb, int power_on);
void gb_joypad_set_buttons(gb_core_t *gb, uint8_t pressed);
/* The SGB's host drives the four lines; nothing on another model. */
void gb_joypad_host_lines(gb_core_t *gb, uint8_t lines);
/* `ticks` ticks advance: a selection switch under way may end, and
 * changed buttons reach the lines. */
void gb_joypad_advance(gb_core_t *gb, unsigned ticks);
/* An M-cycle ends: the interrupt's filter samples the lines. */
void gb_joypad_m_cycle(gb_core_t *gb);
/* The filter once it is full of samples of these lines. */
static inline uint8_t gb_joypad_full(unsigned lines)
{
    return lines == 0x0Fu ? 0x00u : 0x0Fu;
}
/* The lines and, above them, the samples that differ from a full filter:
 * how a state holds both (state.c). */
static inline uint8_t gb_joypad_packed(const gb_joypad *j)
{
    return (uint8_t)((j->filter ^ gb_joypad_full(j->lines)) << 4 | j->lines);
}
/* Whether a sample would change nothing. */
static inline int gb_joypad_settled(const gb_joypad *j)
{
    return !j->changed && !j->delay && j->filter == gb_joypad_full(j->lines);
}
uint8_t gb_joypad_read(const gb_core_t *gb);
void gb_joypad_write(gb_core_t *gb, uint8_t value);

#endif /* GB_CORE_JOYPAD_H */
