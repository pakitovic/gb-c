/*
 * serial_bits.c - see serial_bits.h.
 */
#include "serial_bits.h"

void rt_serial_bits_init(rt_serial_bits *s)
{
    s->byte = 0;
    s->bit = 0;
}

void rt_serial_bits_start(rt_serial_bits *s, int bit)
{
    s->bit = bit != 0;
}

int rt_serial_bits_end(rt_serial_bits *s, int ended, uint8_t *byte)
{
    s->byte = (uint8_t)(s->byte << 1 | s->bit);
    if (!ended)
        return 0;
    *byte = s->byte;
    return 1;
}
