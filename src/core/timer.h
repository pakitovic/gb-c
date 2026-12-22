/*
 * timer.h - the system counter and the timer (timer.c; phase-3.md, M4, D1,
 * D2).
 * Private to src/core, which reaches it through core.h.
 */
#ifndef GB_CORE_TIMER_H
#define GB_CORE_TIMER_H

#include "gb/gb.h"

#include <stdint.h>

/* One 16-bit counter of clocks, stepped by 4 once per M-cycle. DIV is its
 * upper byte; the timer, the serial port and the APU watch its bits. Every
 * change goes through gb_timer_set_counter(), which reports falling edges to
 * them, as SameBoy's GB_set_internal_div_counter() does (timing.c:271-295). */
typedef struct gb_timer {
    uint16_t counter;
    uint8_t tima;
    uint8_t tma;
    uint8_t tac;    /* bits 2-0 */
    uint8_t input;  /* the latch: last TAC.enable AND counter[bit] (D2) */
    uint8_t reload; /* overflow state, TIMA_* in timer.c (D2) */
    uint8_t held;   /* clocks STOP's DIV reset is still held (timer.c) */
} gb_timer;

/* Pan Docs, "DIV-APU": DIV bit 4, and bit 5 in double speed, so that the
 * events keep their rate (SameBoy, timing.c:284). */
#define DIV_APU_BIT(gb) (0x1000u << (gb)->cgb.double_speed)

/* Power-on state if power_on, else the DMG boot ROM's handoff at $0100
 * (phase-3.md, D6). */
void gb_timer_reset(gb_core_t *gb, int power_on);
void gb_timer_set_counter(gb_core_t *gb, uint16_t value);
/* One M-cycle of the counter and the reload state. */
void gb_timer_m_cycle(gb_core_t *gb);
/* $FF04-$FF07, reg = 4-7. */
uint8_t gb_timer_read(const gb_core_t *gb, uint8_t reg);
void gb_timer_write(gb_core_t *gb, uint8_t reg, uint8_t value);

#endif /* GB_CORE_TIMER_H */
