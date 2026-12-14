/*
 * serial_bits.c - see serial_bits.h.
 */
#include "serial_bits.h"

void rt_serial_bits_init(rt_serial_bits *s)
{
    s->byte = 0;
    s->count = 0;
    s->bit = 0;
    s->pending = 0;
}

void rt_serial_bits_start(rt_serial_bits *s, int bit)
{
    if (s->pending) { /* an SC write started the transfer anew */
        s->byte = 0;
        s->count = 0;
    }
    s->bit = bit != 0;
    s->pending = 1;
}

int rt_serial_bits_end(rt_serial_bits *s, uint8_t *byte)
{
    if (!s->pending)
        return 0;
    s->pending = 0;
    s->byte = (uint8_t)(s->byte << 1 | s->bit);
    s->count = (uint8_t)(s->count + 1u);
    if (s->count < 8u)
        return 0;
    *byte = s->byte;
    s->byte = 0;
    s->count = 0;
    return 1;
}
