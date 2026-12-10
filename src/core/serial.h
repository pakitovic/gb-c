/*
 * serial.h - the serial port (serial.c; phase-3.md, M6, D3).
 * Private to src/core, which reaches it through core.h.
 */
#ifndef GB_CORE_SERIAL_H
#define GB_CORE_SERIAL_H

#include "gb/gb.h"

#include <stdint.h>

typedef struct gb_serial {
    uint8_t sb;
    uint8_t sc;    /* bits 7 and 0; the rest read 1 */
    uint8_t clock; /* the divide-by-two stage after counter bit 7 */
    uint8_t count; /* bits shifted in the current transfer */
    uint8_t sent;  /* the last 8 bits shifted out */
} gb_serial;

/* Power-on state if power_on, else the DMG boot ROM's handoff at $0100. */
void gb_serial_reset(gb_core_t *gb, int power_on);
/* A falling edge of counter bit 7. */
void gb_serial_counter_edge(gb_core_t *gb);
uint8_t gb_serial_read(const gb_core_t *gb, uint8_t reg);
void gb_serial_write(gb_core_t *gb, uint8_t reg, uint8_t value);

#endif /* GB_CORE_SERIAL_H */
