/*
 * link.c - the link library: the cable between two consoles and the
 * session that keeps them in step. See include/gb/gb_link.h;
 * docs/research/phase-14.md, M4, M6, M10, D6-D8.
 *
 * It is SameBoy's frontend for two consoles, rewritten
 * (libretro/libretro.c, at the commit tools/sameboy-compare pins): the
 * cable is its four serial callbacks (lines 336-359) and the session its
 * rule of who runs (lines 1484-1492). Nothing here is a behaviour of the
 * port: what a pulse does to a console is the core's (src/core/serial.c).
 */
#include "gb/gb_link.h"

#include <stddef.h>

_Static_assert(GB_LINK_CONSOLES == 2u, "a cable has two ends");

/* The DMG, the Pocket and the Light have the connector, and so does the
 * SGB2; the SGB has none (phase-14.md, M9, D8). SameBoy's frontends link
 * any two consoles. */
static int has_port(const gb_core_t *gb)
{
    switch (gb_get_model(gb)) {
    case GB_MODEL_DMG_0:
    case GB_MODEL_DMG_B:
    case GB_MODEL_DMG_C:
    case GB_MODEL_MGB:
    case GB_MODEL_SGB2:
        return 1;
    default:
        return 0;
    }
}

gb_status gb_link_init(gb_link_t *link, gb_core_t *first, gb_core_t *second)
{
    if (link == NULL || first == NULL || second == NULL || first == second)
        return GB_ERR_INVALID_ARGUMENT;
    if (!has_port(first) || !has_port(second))
        return GB_ERR_UNSUPPORTED;
    link->console[0] = first;
    link->console[1] = second;
    /* "bit_to_send1 = true, bit_to_send2 = true" (libretro.c:336). */
    link->bit[0] = link->bit[1] = 1u;
    link->lead = 0;
    return GB_OK;
}

/* serial_start1(), serial_start2() (libretro.c:338-341, 349-352). */
void gb_link_bit_start(gb_link_t *link, unsigned console, int bit)
{
    link->bit[console & 1u] = bit != 0;
}

/* serial_end1(), serial_end2() (libretro.c:343-347, 354-358): "bool ret =
 * GB_serial_get_data_bit(&gameboy[1]); GB_serial_set_data_bit(
 * &gameboy[1], bit_to_send1); return ret;". The bit is read before the
 * pulse, which moves the other console's SB. When the other console is a
 * master that has just ended its byte, its SC bit 7 is clear and the bit
 * read is 0: the second of two masters to end reads $FE, not $FF (M6;
 * maintainer's decision on Q9). */
int gb_link_bit_end(gb_link_t *link, unsigned console)
{
    gb_core_t *other = link->console[(console ^ 1u) & 1u];
    int bit = gb_serial_out(other);

    gb_serial_clock(other, link->bit[console & 1u]);
    return bit;
}

/* "if (delta >= 0) delta -= GB_run(&gameboy[0]); else delta +=
 * GB_run(&gameboy[1]);" (libretro.c:1484-1492). libretro starts its delta
 * anew at every frame; this one runs on, as the comparison with two
 * linked SameBoys does (phase-14.md, "Step 1 as built"). */
unsigned gb_link_next(const gb_link_t *link)
{
    return link->lead >= 0 ? 0u : 1u;
}

uint32_t gb_link_step(gb_link_t *link)
{
    unsigned next = gb_link_next(link);
    uint32_t clocks = gb_step(link->console[next]);

    /* One instruction is 24 clocks at most, so the lead stays small. */
    if (next == 0u)
        link->lead -= (int32_t)clocks;
    else
        link->lead += (int32_t)clocks;
    return clocks;
}

/* --- Save state -----------------------------------------------------------
 * As the Super Game Boy library's (src/sgb/state.c): a version, then
 * every value the link holds but the two cores it joins. */

#define STATE_VERSION 1u
/* The longest step of a core, in clocks (CALL, or a HALT's last cycle
 * and the dispatch it wakes to, 4 + 20): console 0 runs at a lead of 0
 * or more, console 1 below it, so the lead stays from -24 to 23. It is a
 * fact of the DMG's CPU held here: a core with a longer step, phase 15's
 * double speed to be checked, must raise it, or a session would save a
 * state it then refuses to load. */
#define LONGEST       24

_Static_assert(GB_LINK_STATE_SIZE == 1u + GB_LINK_CONSOLES + 4u,
               "version, a bit for each console, the lead");

int gb_link_save_state(const gb_link_t *link, uint8_t *buffer, size_t size)
{
    uint32_t lead;
    unsigned i;

    if (link == NULL || buffer == NULL || size < GB_LINK_STATE_SIZE)
        return 0;
    /* Two's complement, whatever the target's int32_t is made of. */
    lead = link->lead < 0 ? 0u - (uint32_t)(-link->lead) : (uint32_t)link->lead;
    buffer[0] = STATE_VERSION;
    buffer[1] = link->bit[0];
    buffer[2] = link->bit[1];
    for (i = 0; i < 4u; i++)
        buffer[3u + i] = (uint8_t)(lead >> (8u * i));
    return 1;
}

int gb_link_load_state(gb_link_t *link, const uint8_t *buffer, size_t size)
{
    uint32_t lead = 0;
    unsigned i;

    if (link == NULL || buffer == NULL || size != GB_LINK_STATE_SIZE
        || buffer[0] != STATE_VERSION || buffer[1] > 1u || buffer[2] > 1u)
        return 0;
    for (i = 0; i < 4u; i++)
        lead |= (uint32_t)buffer[3u + i] << (8u * i);
    if (lead >= (uint32_t)LONGEST && lead < 0u - (uint32_t)LONGEST)
        return 0;
    link->bit[0] = buffer[1];
    link->bit[1] = buffer[2];
    link->lead =
        lead < (uint32_t)LONGEST ? (int32_t)lead : -(int32_t)(0u - lead);
    return 1;
}
