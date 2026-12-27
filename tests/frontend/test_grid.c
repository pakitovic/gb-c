/*
 * Unit tests of the grid of a four-player session (src/frontends/sdl3/loop/
 * grid.h; docs/research/phase-17.md, "Addendum: the SDL3 player with the
 * adapter", B1): its size, its cells, the console under a click, the next
 * one and the scale that fits.
 */
#include "gbt.h"
#include "loop/grid.h"

#include <stddef.h>

/* Bit n: a console on port n. */
#define TWO  0x3u
#define FOUR 0xFu

/* Ports 1 and 2 alone stand side by side; anyone on port 3 or 4 opens
 * the second row, whoever is missing. */
static void test_the_size_follows_the_ports(gbt_ctx *t)
{
    static const struct {
        unsigned plugged;
        int h;
    } cases[] = {{TWO, 148},  {0x1u, 148}, {0x7u, 296},
                 {FOUR, 296}, {0x9u, 296}, {0xBu, 296}};
    size_t i;

    for (i = 0; i < GBT_COUNT(cases); i++) {
        gbf_rect grid = gbf_grid_size(cases[i].plugged);

        GBT_CHECK(t, grid.x == 0 && grid.y == 0);
        GBT_CHECK(t, grid.w == 328 && grid.h == cases[i].h);
    }
}

/* Each picture has 2 pixels around it, so two are 4 apart, and a port
 * keeps its cell. */
static void test_a_port_keeps_its_cell(gbt_ctx *t)
{
    static const int x[] = {2, 166, 2, 166}, y[] = {2, 2, 150, 150};
    unsigned port;

    for (port = 0; port < GBF_GRID_CELLS; port++) {
        gbf_rect cell = gbf_grid_cell(port), picture = gbf_grid_picture(port);

        GBT_CHECK(t, picture.x == x[port] && picture.y == y[port]);
        GBT_CHECK(t, picture.w == 160 && picture.h == 144);
        GBT_CHECK(t, cell.x == x[port] - 2 && cell.y == y[port] - 2);
        GBT_CHECK(t, cell.w == 164 && cell.h == 148);
    }
}

/* A click makes the console under it active; one on an empty cell, or
 * outside the grid, nobody. */
static void test_the_console_under_a_click(gbt_ctx *t)
{
    static const struct {
        unsigned plugged;
        int x, y;
        unsigned port;
    } cases[] = {
        {FOUR, 0, 0, 0},     {FOUR, 163, 147, 0}, {FOUR, 164, 147, 1},
        {FOUR, 327, 0, 1},   {FOUR, 163, 148, 2}, {FOUR, 0, 295, 2},
        {FOUR, 164, 148, 3}, {FOUR, 327, 295, 3}, {FOUR, 328, 10, 4},
        {FOUR, 10, 296, 4},  {FOUR, -1, 10, 4},   {FOUR, 10, -1, 4},
        {0x7u, 200, 200, 4}, {0xBu, 10, 200, 4},  {0xBu, 200, 200, 3},
        {TWO, 10, 200, 4},   {TWO, 200, 100, 1},  {0xDu, 200, 100, 4},
    };
    size_t i;

    for (i = 0; i < GBT_COUNT(cases); i++)
        GBT_CHECK(t, gbf_grid_at(cases[i].plugged, cases[i].x, cases[i].y)
                         == cases[i].port);
}

/* The hotkey goes round the consoles plugged in, past the empty ports. */
static void test_the_next_console(gbt_ctx *t)
{
    static const struct {
        unsigned plugged, active, next;
    } cases[] = {
        {FOUR, 0, 1}, {FOUR, 3, 0}, {TWO, 1, 0},  {0x9u, 0, 3}, {0x9u, 3, 0},
        {0x5u, 1, 2}, {0x1u, 0, 0}, {0xBu, 2, 3}, {0x1u, 4, 0},
    };
    size_t i;

    for (i = 0; i < GBT_COUNT(cases); i++)
        GBT_CHECK(t, gbf_grid_next(cases[i].plugged, cases[i].active)
                         == cases[i].next);
}

/* The setting's scale, or the largest whole one below it that fits, and
 * never less than 1. */
static void test_the_scale_that_fits(gbt_ctx *t)
{
    gbf_rect four = gbf_grid_size(FOUR), one = {0, 0, 160, 144};
    int scale;

    GBT_CHECK(t, gbf_grid_scale(four, 1470, 890, 4) == 3);
    GBT_CHECK(t, gbf_grid_scale(four, 1470, 890, 2) == 2);
    GBT_CHECK(t, gbf_grid_scale(four, 1312, 1184, 4) == 4);
    GBT_CHECK(t, gbf_grid_scale(four, 1311, 1184, 4) == 3);
    GBT_CHECK(t, gbf_grid_scale(four, 1312, 1183, 4) == 3);
    GBT_CHECK(t, gbf_grid_scale(four, 300, 200, 4) == 1);
    /* One picture in the window of four is twice the size. */
    for (scale = 1; scale <= 8; scale++)
        GBT_CHECK(t, gbf_grid_scale(one, four.w * scale, four.h * scale, 99)
                         == 2 * scale);
}

int main(void)
{
    static const gbt_case cases[] = {
        {"the size follows the ports", test_the_size_follows_the_ports},
        {"a port keeps its cell", test_a_port_keeps_its_cell},
        {"the console under a click", test_the_console_under_a_click},
        {"the next console", test_the_next_console},
        {"the scale that fits", test_the_scale_that_fits},
    };
    return gbt_run(cases, GBT_COUNT(cases));
}
