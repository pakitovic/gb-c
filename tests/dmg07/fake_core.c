/* The fake core of the Four Player Adapter's tests: see fake_core.h. */
#include "fake_core.h"

#include <string.h>

void fake_core_init(gb_core_t *gb, gb_model model)
{
    memset(gb, 0, sizeof *gb);
    gb->model = model;
    gb->sc = 0x80u;
    gb->step = 4u;
}

gb_model gb_get_model(const gb_core_t *gb)
{
    return gb->model;
}

uint8_t gb_peek(const gb_core_t *gb, uint16_t addr)
{
    return addr == 0xFF02u ? gb->sc : 0xFFu;
}

uint32_t gb_step(gb_core_t *gb)
{
    uint32_t clocks = gb->until != NULL ? (uint32_t)*gb->until : gb->step;

    gb->steps++;
    gb->ran += clocks;
    return clocks;
}

/* gb.h: the bit while a transfer on the external clock waits, 0 with SC
 * bit 7 clear, 1 while the port clocks itself. */
int gb_serial_out(const gb_core_t *gb)
{
    if (!(gb->sc & 0x80u))
        return 0;
    if (gb->sc & 1u)
        return 1;
    return (int)(gb->reply >> (7u - gb->bits) & 1u);
}

void gb_serial_clock(gb_core_t *gb, int bit)
{
    if (gb->bits == 0u) {
        gb->before = gb->first;
        gb->first = gb->ran;
    }
    gb->last = gb->ran;
    gb->pulses++;
    gb->shifted = (uint8_t)(gb->shifted << 1 | (bit != 0));
    if (++gb->bits < 8u)
        return;
    gb->bits = 0u;
    gb->bytes++;
    if (gb->byte != NULL)
        gb->byte(gb, gb->shifted);
}
