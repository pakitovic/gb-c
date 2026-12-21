/*
 * serial.h - the serial port (serial.c; phase-3.md, M6; phase-14.md, M3,
 * M4, D4; phase-15.md, M12).
 * Private to src/core, which reaches it through core.h.
 */
#ifndef GB_CORE_SERIAL_H
#define GB_CORE_SERIAL_H

#include "gb/gb.h"

#include <stdint.h>

typedef struct gb_serial {
    uint8_t sb;
    uint8_t sc;    /* bits 7 and 0, and bit 1 on a CGB; the rest read 1 */
    uint8_t clock; /* the divide-by-two stage after counter bit 7 */
    uint8_t count; /* bits shifted since the last SC write, 0 to 7 */
    uint8_t sent;  /* the last 8 bits shifted out; nothing reads it since
                    * the byte callback went, and it stays so that a state
                    * keeps its bytes (phase-14.md, D5, D9) */
} gb_serial;

/* Power-on state if power_on, else the DMG boot ROM's handoff at $0100. */
void gb_serial_reset(gb_core_t *gb, int power_on);
/* The counter's falling bits, of which the internal clock watches bit 7,
 * or bit 2 for the CGB's fast clock. */
void gb_serial_counter_edge(gb_core_t *gb, unsigned falling);
uint8_t gb_serial_read(const gb_core_t *gb, uint8_t reg);
void gb_serial_write(gb_core_t *gb, uint8_t reg, uint8_t value);
/* The far side of the cable: the bit the port gives to an external clock,
 * and one pulse of that clock with bit (0 or 1) on SIN. */
int gb_serial_data_out(const gb_core_t *gb);
void gb_serial_pulse(gb_core_t *gb, unsigned bit);

#endif /* GB_CORE_SERIAL_H */
