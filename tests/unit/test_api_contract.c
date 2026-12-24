/*
 * Guards the public API contract (include/gb/gb.h), docs/ROADMAP.md phase 0.
 *
 * gb.h is included first, before any other header, so this file also proves
 * the header is self-contained: it compiles on its own, with no hidden
 * dependency on what a frontend happened to include earlier.
 *
 * Most checks are _Static_assert (C11 6.7.10): they run on every CI target,
 * compiler and C standard at build time, so a contract change that breaks a
 * data model (ILP32, LLP64) or a hardware constant fails the build there.
 * Phase 0 has no implementation, so no API function is called or referenced.
 */
#include "gb/gb.h"

#include <limits.h>
#include <stddef.h>
#include <stdint.h>

#include "gbt.h"

/* --- Hardware constants (Pan Docs, "Rendering overview" and "Timing") ---- */
_Static_assert(GB_SCREEN_WIDTH == 160u, "LCD is 160 pixels wide");
_Static_assert(GB_SCREEN_HEIGHT == 144u, "LCD is 144 pixels high");
_Static_assert(GB_CLOCK_HZ == UINT32_C(4194304), "master clock is 2^22 Hz");
_Static_assert(GB_CLOCKS_PER_LINE == UINT32_C(456), "a line is 456 dots");
_Static_assert(GB_LINES_PER_FRAME == UINT32_C(154), "144 visible + 10 vblank");
_Static_assert(GB_CLOCKS_PER_FRAME == UINT32_C(70224),
               "a frame is 154 * 456 clocks, computed without overflow");
_Static_assert(GB_DMG_BOOT_ROM_SIZE == 256u, "DMG boot ROM is 256 bytes");

/* gb_run_frame() returns a frame's clocks, plus the overshoot of the last
 * instruction, in a uint32_t. */
_Static_assert(GB_CLOCKS_PER_FRAME < UINT32_MAX / 2u,
               "a frame fits the execution API's uint32_t clock counts");

/* --- Joypad bits ----------------------------------------------------------
 * Eight distinct single-bit masks that fill the uint8_t of gb_set_joypad(). */
#define GB_IS_ONE_BIT(x) ((x) != 0u && ((x) & ((x) - 1u)) == 0u)
_Static_assert(GB_IS_ONE_BIT(GB_BUTTON_RIGHT) && GB_IS_ONE_BIT(GB_BUTTON_LEFT)
                   && GB_IS_ONE_BIT(GB_BUTTON_UP)
                   && GB_IS_ONE_BIT(GB_BUTTON_DOWN)
                   && GB_IS_ONE_BIT(GB_BUTTON_A) && GB_IS_ONE_BIT(GB_BUTTON_B)
                   && GB_IS_ONE_BIT(GB_BUTTON_SELECT)
                   && GB_IS_ONE_BIT(GB_BUTTON_START),
               "each button is a single bit");
_Static_assert((GB_BUTTON_RIGHT | GB_BUTTON_LEFT | GB_BUTTON_UP | GB_BUTTON_DOWN
                | GB_BUTTON_A | GB_BUTTON_B | GB_BUTTON_SELECT
                | GB_BUTTON_START)
                   == 0xFFu,
               "the eight buttons are distinct and fill one byte");

/* --- Status codes and models ---------------------------------------------- */
_Static_assert(GB_OK == 0, "success is 0, so `if (status)` tests for error");
_Static_assert(GB_MODEL_DMG_B != 0, "0 is never a model: zeroed = invalid");
_Static_assert(GB_MODEL_DMG_B == 1, "the value save states were written with");
_Static_assert(GB_MODEL_DMG_A == GB_MODEL_DMG_B,
               "the DMG-A is a name for the DMG-B (phase-12.md, D7)");
_Static_assert(GB_MODEL_MGL == GB_MODEL_MGB,
               "the Game Boy Light is a name for the MGB (phase-12.md, D15)");
_Static_assert(GB_MODEL_DMG_0 != GB_MODEL_DMG_B
                   && GB_MODEL_DMG_C != GB_MODEL_DMG_B
                   && GB_MODEL_MGB != GB_MODEL_DMG_B
                   && GB_MODEL_DMG_0 != GB_MODEL_DMG_C
                   && GB_MODEL_DMG_0 != GB_MODEL_MGB
                   && GB_MODEL_DMG_C != GB_MODEL_MGB && GB_MODEL_DMG_0 != 0
                   && GB_MODEL_DMG_C != 0 && GB_MODEL_MGB != 0,
               "four models with a behaviour of their own, none of them 0");
_Static_assert(GB_MODEL_SGB == GB_MODEL_SGB_NTSC,
               "the SGB is a name for the NTSC one (phase-13.md, D4)");
_Static_assert(GB_MODEL_SGB_NTSC == 5 && GB_MODEL_SGB_PAL == 6
                   && GB_MODEL_SGB2 == 7,
               "three SGB models past the four a save state already names");
_Static_assert(GB_MODEL_CGB_E == 8 && GB_MODEL_CGB_D == 9
                   && GB_MODEL_CGB_C == 10 && GB_MODEL_CGB_B == 11
                   && GB_MODEL_CGB_0 == 12 && GB_MODEL_CGB_A == 13,
               "six CGB models past the seven a save state already names");
_Static_assert(GB_MODEL_AGB_A == 14,
               "the AGB-A past the thirteen a save state already names");

/* --- Pixels ----------------------------------------------------------------
 * One type for DMG shade indices (0-3) and CGB 15-bit colours. */
_Static_assert(sizeof(gb_pixel) == 2u, "a pixel holds a 15-bit CGB colour");

/* --- CPU register snapshot -------------------------------------------------
 * Eight 8-bit and two 16-bit registers. The exact size may include padding,
 * but every member must exist with its fixed width. */
_Static_assert(sizeof(((gb_cpu_regs *)0)->a) == 1u, "8-bit registers");
_Static_assert(sizeof(((gb_cpu_regs *)0)->sp) == 2u, "16-bit SP");
_Static_assert(sizeof(((gb_cpu_regs *)0)->pc) == 2u, "16-bit PC");
_Static_assert(sizeof(gb_cpu_regs) >= 12u, "all registers are present");

/* --- Audio changes (docs/research/phase-8.md, D13) -------------------------
 * Four channel levels, NR50, NR51 and the DAC mask, numbered from 0 so a
 * frontend can index its own state with them. */
_Static_assert(GB_AUDIO_CH1 == 0 && GB_AUDIO_CH4 == 3,
               "channel n is GB_AUDIO_CH1 + n - 1");
_Static_assert(GB_AUDIO_DACS + 1 == GB_AUDIO_WHAT_COUNT,
               "GB_AUDIO_WHAT_COUNT counts every value reported");

/* --- Run-time checks ------------------------------------------------------ */

/* A zero-initialised callbacks struct means "no callbacks": every member is
 * a null pointer, which gb_set_callbacks() treats as a disabled event. */
static void test_zeroed_callbacks_are_empty(gbt_ctx *t)
{
    static const gb_callbacks none = {0};

    GBT_CHECK(t, none.user == NULL);
    GBT_CHECK(t, none.vblank == NULL);
    GBT_CHECK(t, none.audio == NULL);
    GBT_CHECK(t, none.serial_bit_start == NULL);
    GBT_CHECK(t, none.serial_bit_end == NULL);
    GBT_CHECK(t, none.instruction == NULL);
    GBT_CHECK(t, none.icd_pixel == NULL);
    GBT_CHECK(t, none.icd_hreset == NULL);
    GBT_CHECK(t, none.icd_vreset == NULL);
    GBT_CHECK(t, none.joyp_write == NULL);
}

int main(void)
{
    static const gbt_case cases[] = {
        {"zeroed_callbacks_are_empty", test_zeroed_callbacks_are_empty},
    };
    return gbt_run(cases, GBT_COUNT(cases));
}
