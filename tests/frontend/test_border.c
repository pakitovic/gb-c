/*
 * Unit tests of the borrowed Super Game Boy border (src/frontends/sdl3/
 * loop/border.h; docs/research/phase-13.md, D25; SameBoy's
 * GB_borrow_sgb_border(), Core/gb.c:276-314): only a ROM that declares
 * SGB functions is run, on memory that is the caller's again afterwards,
 * and the border is the first one the game sends. The comparison with
 * the border an SGB shows is a ROM test (tests/cmake/
 * borrowed_border.cmake).
 */
#include "gbt.h"
#include "loop/border.h"
#include "sgb_rom.h"

#include "rom.h"

#include <stdlib.h>
#include <string.h>

static uint8_t rom[GBSC_ROM_SIZE];
static uint16_t picture[GBF_SGB_PIXELS];

typedef struct lent {
    gbf_loop *spare;
    void *core;
} lent;

static int lend(lent *m)
{
    m->spare = malloc(sizeof *m->spare);
    m->core = malloc(gb_core_size());
    if (m->spare != NULL && m->core != NULL) {
        memset(m->spare, 0xA5, sizeof *m->spare);
        memset(m->core, 0xA5, gb_core_size());
        memset(picture, 0xA5, sizeof picture);
        return 1;
    }
    free(m->spare);
    free(m->core);
    return 0;
}

/* Nonzero while every byte of p is still the pattern. */
static int untouched(const void *p, size_t size)
{
    const uint8_t *b = p;
    size_t i;

    for (i = 0; i < size; i++)
        if (b[i] != 0xA5u)
            return 0;
    return 1;
}

/* Core/gb.c:282: "Not an SGB game, nothing to borrow". Nothing runs. */
static void test_no_sgb_functions(gbt_ctx *t)
{
    lent m;

    if (!GBT_CHECK(t, lend(&m)))
        return;
    GBT_CHECK(t, gbsc_make_sgb_rom(rom, "sgb-border") == 0);
    rom[0x0146] = 0x00u;
    GBT_CHECK(t, !gbf_border_borrow(m.spare, m.core, rom, sizeof rom, NULL, 0,
                                    picture));
    GBT_CHECK(t,
              !gbf_border_borrow(m.spare, m.core, NULL, 0, NULL, 0, picture));
    rom[0x0146] = 0x03u;
    GBT_CHECK(
        t, !gbf_border_borrow(m.spare, m.core, rom, 0x0146u, NULL, 0, picture));
    GBT_CHECK(t, untouched(m.spare, sizeof *m.spare));
    GBT_CHECK(t, untouched(m.core, gb_core_size()));
    GBT_CHECK(t, untouched(picture, sizeof picture));
    free(m.spare);
    free(m.core);
}

/* A game that declares them and sends no border in the frames given:
 * none, and the picture is left alone. */
static void test_no_border_sent(gbt_ctx *t)
{
    lent m;

    if (!GBT_CHECK(t, lend(&m)))
        return;
    GBT_CHECK(t, gbsc_make_sgb_rom(rom, "sgb-palettes") == 0);
    GBT_CHECK(t, rom[0x0146] == 0x03u);
    GBT_CHECK(t, !gbf_border_borrow(m.spare, m.core, rom, sizeof rom, NULL, 0,
                                    picture));
    GBT_CHECK(t, untouched(picture, sizeof picture));
    free(m.spare);
    free(m.core);
}

/* D13's border ROM: the first border, drawn over black around the
 * screen, whatever the picture held. */
static void test_border_borrowed(gbt_ctx *t)
{
    lent m;
    size_t i, drawn = 0;

    if (!GBT_CHECK(t, lend(&m)))
        return;
    GBT_CHECK(t, gbsc_make_sgb_rom(rom, "sgb-border") == 0);
    GBT_CHECK(t, gbf_border_borrow(m.spare, m.core, rom, sizeof rom, NULL, 0,
                                   picture));
    for (i = 0; i < GBF_SGB_PIXELS; i++) {
        GBT_CHECK(t, picture[i] <= 0x7FFFu); /* a colour: not the pattern */
        drawn += picture[i] != 0u;
    }
    GBT_CHECK(t, drawn > GBF_SGB_PIXELS / 2u);
    free(m.spare);
    free(m.core);
}

int main(void)
{
    static const gbt_case cases[] = {
        {"no SGB functions, nothing to borrow", test_no_sgb_functions},
        {"no border sent", test_no_border_sent},
        {"the border borrowed", test_border_borrowed},
    };
    return gbt_run(cases, GBT_COUNT(cases));
}
