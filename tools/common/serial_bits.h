/*
 * serial_bits.h - the bytes a console sends over its link port, gathered
 * from the port's two moments (docs/research/phase-14.md, M4, D5).
 *
 * The core reports a transfer on its internal clock bit by bit: start,
 * with the bit it puts on the line, and end, the clock's edge
 * (gb_callbacks.serial_bit_start and serial_bit_end, as SameBoy's two
 * callbacks). A bench that reads what a test ROM prints over the port,
 * gb-romtest's serial detector, keeps the bit of each start and takes it
 * at the end that follows, as the far side of SameBoy's cable does
 * (libretro/libretro.c, serial_start1 and serial_end1); eight make a
 * byte, MSB first.
 *
 * A start that follows another with no end between them is a transfer
 * started anew by an SC write, since the core starts each bit but the
 * first from inside an end, so the byte is gathered from the top again.
 *
 * Like script.h it does not include gb/gb.h, so tools/sameboy-compare can
 * feed it from either core.
 */
#ifndef GB_BENCH_SERIAL_BITS_H
#define GB_BENCH_SERIAL_BITS_H

#include <stdint.h>

typedef struct rt_serial_bits {
    uint8_t byte;    /* the bits taken so far, the first one highest */
    uint8_t count;   /* how many, 0 to 7 */
    uint8_t bit;     /* the bit on the line */
    uint8_t pending; /* a start no end has taken yet */
} rt_serial_bits;

void rt_serial_bits_init(rt_serial_bits *s);

/* serial_bit_start: the console puts bit (0 or not 0) on the line. */
void rt_serial_bits_start(rt_serial_bits *s, int bit);

/* serial_bit_end: the edge takes the bit on the line. Returns 1 and
 * writes *byte when it was a byte's eighth, else 0. An end with no start
 * before it takes nothing. */
int rt_serial_bits_end(rt_serial_bits *s, uint8_t *byte);

#endif /* GB_BENCH_SERIAL_BITS_H */
