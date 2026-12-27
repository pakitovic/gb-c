/*
 * grid.c - the geometry of a four-player session's window (grid.h;
 * docs/research/phase-17.md, B1).
 */
#include "grid.h"

#include "gb/gb.h"

#define COLUMNS   2
#define PICTURE_W ((int)GB_SCREEN_WIDTH)
#define PICTURE_H ((int)GB_SCREEN_HEIGHT)
#define CELL_W    (PICTURE_W + 2 * GBF_GRID_EDGE)
#define CELL_H    (PICTURE_H + 2 * GBF_GRID_EDGE)

/* The ports of the second row, 3 and 4. */
#define SECOND_ROW 0xCu

gbf_rect gbf_grid_size(unsigned plugged)
{
    int rows = (plugged & SECOND_ROW) != 0u ? 2 : 1;
    gbf_rect size = {0, 0, COLUMNS * CELL_W, rows * CELL_H};

    return size;
}

gbf_rect gbf_grid_cell(unsigned port)
{
    gbf_rect cell = {(int)port % COLUMNS * CELL_W, (int)port / COLUMNS * CELL_H,
                     CELL_W, CELL_H};

    return cell;
}

gbf_rect gbf_grid_picture(unsigned port)
{
    gbf_rect cell = gbf_grid_cell(port);
    gbf_rect picture = {cell.x + GBF_GRID_EDGE, cell.y + GBF_GRID_EDGE,
                        PICTURE_W, PICTURE_H};

    return picture;
}

unsigned gbf_grid_at(unsigned plugged, int x, int y)
{
    unsigned port;

    for (port = 0; port < GBF_GRID_CELLS; port++) {
        gbf_rect cell = gbf_grid_cell(port);

        if ((plugged >> port & 1u) != 0u && x >= cell.x && x < cell.x + cell.w
            && y >= cell.y && y < cell.y + cell.h)
            return port;
    }
    return GBF_GRID_CELLS;
}

unsigned gbf_grid_next(unsigned plugged, unsigned active)
{
    unsigned i;

    for (i = 1; i <= GBF_GRID_CELLS; i++) {
        unsigned port = (active + i) % GBF_GRID_CELLS;

        if ((plugged >> port & 1u) != 0u)
            return port;
    }
    return active;
}

int gbf_grid_scale(gbf_rect size, int w, int h, int most)
{
    int scale = w / size.w < h / size.h ? w / size.w : h / size.h;

    if (scale > most)
        scale = most;
    return scale > 1 ? scale : 1;
}
