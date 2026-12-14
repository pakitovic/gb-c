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
 * (libretro/libretro.c, serial_start1 and serial_end1).
 *
 * A byte is the last eight bits taken when a transfer ends, and the
 * console says when: inside the end of a transfer's last bit its SC
 * bit 7 is already clear. The bench does not count to eight by itself,
 * since the port's count is not always eight ends from a start: an SC
 * write with the port's divide-by-two stage high is an edge of its own,
 * counted after the count was cleared, so the transfer it starts ends
 * seven edges later (SameBoy Core/memory.c:1748-1754).
 *
 * Like script.h it does not include gb/gb.h, so tools/sameboy-compare can
 * feed it from either core.
 */
#ifndef GB_BENCH_SERIAL_BITS_H
#define GB_BENCH_SERIAL_BITS_H

#include <stdint.h>

typedef struct rt_serial_bits {
    uint8_t byte; /* the last eight bits taken, the newest lowest */
    uint8_t bit;  /* the bit on the line */
} rt_serial_bits;

void rt_serial_bits_init(rt_serial_bits *s);

/* serial_bit_start: the console puts bit (0 or not 0) on the line. */
void rt_serial_bits_start(rt_serial_bits *s, int bit);

/* serial_bit_end: the edge takes the bit on the line. ended says whether
 * it was the transfer's last, the console's SC bit 7 read clear from
 * inside the callback. Returns 1 and writes *byte when it was, else 0. */
int rt_serial_bits_end(rt_serial_bits *s, int ended, uint8_t *byte);

#endif /* GB_BENCH_SERIAL_BITS_H */
