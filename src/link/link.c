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

/* The DMG, the Pocket and the Light have the connector, and so do the
 * SGB2, the CGB and the AGB; the SGB has none (phase-14.md, M9, D8;
 * phase-15.md, D14; phase-16.md, D3).
 * SameBoy's frontends link any two consoles. */
static int has_port(const gb_core_t *gb)
{
    switch (gb_get_model(gb)) {
    case GB_MODEL_DMG_0:
    case GB_MODEL_DMG_B:
    case GB_MODEL_DMG_C:
    case GB_MODEL_MGB:
    case GB_MODEL_SGB2:
    case GB_MODEL_CGB_E:
    case GB_MODEL_CGB_D:
    case GB_MODEL_CGB_C:
    case GB_MODEL_CGB_B:
    case GB_MODEL_CGB_A:
    case GB_MODEL_CGB_0:
    case GB_MODEL_AGB_A:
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
    link->held[0] = link->held[1] = 0u;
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

    /* One instruction is 24 clocks at most, and a CGB's general transfer
     * 4,100 more, so the lead stays within a step (LONGEST, below). */
    if (next == 0u)
        link->lead -= (int32_t)clocks;
    else
        link->lead += (int32_t)clocks;
    return clocks;
}

_Static_assert(GB_CLOCKS_PER_FRAME % GB_LINK_HELD_CLOCKS == 0u,
               "a frame is a whole number of held steps");

int gb_link_hold(gb_link_t *link)
{
    unsigned next = gb_link_next(link);

    if (next == 0u)
        link->lead -= (int32_t)GB_LINK_HELD_CLOCKS;
    else
        link->lead += (int32_t)GB_LINK_HELD_CLOCKS;
    link->held[next] += GB_LINK_HELD_CLOCKS;
    if (link->held[next] < GB_CLOCKS_PER_FRAME)
        return 0;
    link->held[next] = 0u;
    return 1;
}

void gb_link_restart(gb_link_t *link, unsigned console)
{
    link->held[console & 1u] = 0u;
}

/* --- Save state -----------------------------------------------------------
 * As the Super Game Boy library's (src/sgb/state.c): a version, then
 * every value the link holds but the two cores it joins. */

#define STATE_VERSION 2u
/* The longest step of a console, in clocks. On a DMG it is a held one's,
 * GB_LINK_HELD_CLOCKS, past a core's own longest (CALL, or a HALT's last
 * cycle and the dispatch it wakes to, 4 + 20). A CGB's general transfer
 * holds the CPU from the write to HDMA5 to its last byte, 2 clocks a
 * byte in either speed, 2,048 bytes at most, and 4 clocks to start
 * (Pan Docs, "VRAM DMA Transfers"; SameBoy GB_hdma_run(); measured in
 * phase-15.md, "Step 15 as built"): 4,100 clocks inside the instruction
 * that writes HDMA5, 24 at most. Console 0 runs at a lead of 0 or more,
 * console 1 below it, so the lead stays from -LONGEST to LONGEST - 1; a
 * step longer than this would save a state that its load refuses. */
#define LONGEST       (4u + 2048u * 2u + 24u)
_Static_assert(LONGEST >= GB_LINK_HELD_CLOCKS, "a held step is a step");

_Static_assert(GB_LINK_STATE_SIZE == 1u + GB_LINK_CONSOLES * 5u + 4u,
               "version, a bit for each console, the lead, the held clocks");

static void put32(uint8_t *at, uint32_t value)
{
    unsigned i;

    for (i = 0; i < 4u; i++)
        at[i] = (uint8_t)(value >> (8u * i));
}

static uint32_t get32(const uint8_t *at)
{
    uint32_t value = 0;
    unsigned i;

    for (i = 0; i < 4u; i++)
        value |= (uint32_t)at[i] << (8u * i);
    return value;
}

int gb_link_save_state(const gb_link_t *link, uint8_t *buffer, size_t size)
{
    if (link == NULL || buffer == NULL || size < GB_LINK_STATE_SIZE)
        return 0;
    buffer[0] = STATE_VERSION;
    buffer[1] = link->bit[0];
    buffer[2] = link->bit[1];
    /* Two's complement, whatever the target's int32_t is made of. */
    put32(buffer + 3,
          link->lead < 0 ? 0u - (uint32_t)(-link->lead) : (uint32_t)link->lead);
    put32(buffer + 7, link->held[0]);
    put32(buffer + 11, link->held[1]);
    return 1;
}

int gb_link_load_state(gb_link_t *link, const uint8_t *buffer, size_t size)
{
    uint32_t lead, held[GB_LINK_CONSOLES];
    unsigned i;

    if (link == NULL || buffer == NULL || size != GB_LINK_STATE_SIZE
        || buffer[0] != STATE_VERSION || buffer[1] > 1u || buffer[2] > 1u)
        return 0;
    lead = get32(buffer + 3);
    if (lead >= LONGEST && lead < 0u - LONGEST)
        return 0;
    for (i = 0; i < GB_LINK_CONSOLES; i++) {
        held[i] = get32(buffer + 7u + 4u * i);
        if (held[i] >= GB_CLOCKS_PER_FRAME
            || held[i] % GB_LINK_HELD_CLOCKS != 0u)
            return 0;
    }
    link->bit[0] = buffer[1];
    link->bit[1] = buffer[2];
    link->lead = lead < LONGEST ? (int32_t)lead : -(int32_t)(0u - lead);
    link->held[0] = held[0];
    link->held[1] = held[1];
    return 1;
}
