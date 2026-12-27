/*
 * grid.h - the one window of a session on the Four Player Adapter
 * (docs/research/phase-17.md, "Addendum: the SDL3 player with the
 * adapter", B1): where each console's picture goes, which one is under a
 * click and at what scale the window opens.
 *
 * Lengths are pixels of the Game Boy's picture; the SDL layer scales them.
 * A cell is a picture with GBF_GRID_EDGE pixels around it, the part lit for
 * the active console, so two pictures are twice that apart. Port 1 is
 * number 0, and plugged has bit n set for a console on port n.
 *
 * C17 under the core's rules, as the loop.
 */
#ifndef GBF_GRID_H
#define GBF_GRID_H

#ifdef __cplusplus
extern "C" {
#endif

#define GBF_GRID_CELLS 4u
#define GBF_GRID_EDGE  2

typedef struct gbf_rect {
    int x, y, w, h;
} gbf_rect;

/* The whole grid, from 0, 0: ports 1 and 2 side by side, and with a
 * console on port 3 or 4 the four cells, the empty ones included. */
gbf_rect gbf_grid_size(unsigned plugged);

/* The cell of port, 0 to 3, and the picture in it. They never move,
 * whoever comes or goes. */
gbf_rect gbf_grid_cell(unsigned port);
gbf_rect gbf_grid_picture(unsigned port);

/* The port whose cell holds x, y, or GBF_GRID_CELLS outside the grid and
 * on the cell of an empty port. */
unsigned gbf_grid_at(unsigned plugged, int x, int y);

/* The port of the next console after active's, which may be empty, round
 * the ports; active itself when there is no other. From GBF_GRID_CELLS,
 * nobody, it is any console. */
unsigned gbf_grid_next(unsigned plugged, unsigned active);

/* The largest whole scale, up to most, at which a picture of size fits in
 * w x h, and 1 when none does. */
int gbf_grid_scale(gbf_rect size, int w, int h, int most);

#ifdef __cplusplus
}
#endif

#endif /* GBF_GRID_H */
