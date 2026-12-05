/*
 * joypad.c - the joypad behind JOYP, $FF00 (docs/research/phase-6.md, M1,
 * M2, M4, D1, D2).
 *
 * A 2x4 matrix: JOYP bits 5-4 select the rows, the d-pad with bit 4 and
 * the buttons with bit 5, 0 = selected; bits 3-0 are four shared lines,
 * low where a button of a selected row is pressed (Pan Docs, "Joypad
 * Input"; GBCTR, "Port P1"). The interrupt is a high-to-low edge on those
 * lines (Pan Docs, "INT $60"), whatever moved them: a button or a write
 * of bits 5-4.
 *
 * The shape is SameBoy's (Core/joypad.c, Core/memory.c): the lines are a
 * stored value, computed again by GB_update_joyp() when a JOYP write
 * changes the selection, and when the clocks advance after the frontend
 * changed the buttons (GB_joypad_run, called first in GB_advance_cycles,
 * timing.c:553). A read returns the stored value after catching the
 * clocks up (GB_timing_sync, memory.c:647-653), which the bus does for
 * gb-c. Switch bounce and the opposing-direction mask stay out (D3).
 */
#include "core.h"

#define IF_JOYPAD 0x10u
#define SELECT    0x30u
#define LINES     0x0Fu

/* The lines as the matrix drives them now (SameBoy GB_update_joyp,
 * joypad.c:85-134, with no SGB): each selected row pulls low the lines of
 * its pressed buttons; with both rows a line is low if either pulls it. */
static uint8_t matrix_lines(const gb_joypad *j)
{
    unsigned low = 0u;

    if (!(j->select & 0x10u)) /* the d-pad: Right, Left, Up, Down */
        low |= j->buttons & 0x0Fu;
    if (!(j->select & 0x20u)) /* A, B, Select, Start */
        low |= (unsigned)j->buttons >> 4;
    return (uint8_t)(~low & LINES);
}

/* Drives the lines again; a line going from high to low requests the
 * joypad interrupt (SameBoy joypad.c:136-141). */
static void update_lines(gb_core_t *gb)
{
    gb_joypad *j = &gb->joypad;
    uint8_t lines = matrix_lines(j);

    if (j->lines & ~lines)
        gb->iflag = (uint8_t)(gb->iflag | IF_JOYPAD);
    j->lines = lines;
}

/* SameBoy's reset writes $CF, both rows selected and nothing low
 * (gb.c:1725), and the DMG boot ROM never writes JOYP, so the power-on
 * and the post-boot values are one (M1). The buttons are the frontend's
 * and stay, as SameBoy's keys sit outside the state its reset clears
 * (gb.h:684, gb.c:1715): a button held across the reset reaches the lines
 * when the frontend next sets the buttons or the selection changes. */
void gb_joypad_reset(gb_core_t *gb)
{
    gb->joypad.select = 0x00u;
    gb->joypad.lines = LINES;
}

/* gb_set_joypad(): stored now, driven onto the lines at the next clock
 * (M4, D2; SameBoy GB_set_key_state sets inputs_changed, joypad.c:
 * 144-152). */
void gb_joypad_set_buttons(gb_core_t *gb, uint8_t pressed)
{
    gb->joypad.buttons = pressed;
    gb->joypad.changed = 1u;
}

/* The clocks advance: buttons the frontend changed reach the lines
 * (SameBoy GB_joypad_run, joypad.c:200-206). */
void gb_joypad_advance(gb_core_t *gb)
{
    if (gb->joypad.changed) {
        gb->joypad.changed = 0u;
        update_lines(gb);
    }
}

/* Bits 7-6 unused and read 1 (Pan Docs). */
uint8_t gb_joypad_read(const gb_core_t *gb)
{
    return (uint8_t)(0xC0u | gb->joypad.select | gb->joypad.lines);
}

/* Only bits 5-4 are written; a write that changes them drives the lines
 * again at once (SameBoy memory.c:1595-1626). */
void gb_joypad_write(gb_core_t *gb, uint8_t value)
{
    uint8_t select = (uint8_t)(value & SELECT);

    if (select == gb->joypad.select)
        return;
    gb->joypad.select = select;
    update_lines(gb);
}
