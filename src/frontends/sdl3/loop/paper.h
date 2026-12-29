/*
 * paper.h - the roll of paper a Game Boy Printer prints on, in the frontend
 * (docs/research/phase-18.md, D6, "Addendum: the printer in the SDL3
 * player", C2, C3): one strip, which grows by a sheet of 16 rows at a time
 * until its picture ends, however many jobs the game made of it.
 *
 * The printer does not say when that is: its busy bit ends with each job.
 * The game does, by the paper it asks for after the image: none, or a feed,
 * when more of the picture comes, and three feeds, which bring it out of the
 * printer, when it is over (C2, the 19 recordings).
 *
 * Going back takes paper in: a rewind's snapshot keeps where the roll was
 * at its frame (gbf_paper_save(), as gbf_host's save_extra), and a restore
 * gives back what came out since, which the printer then prints again. So
 * the strip never has a band twice, and no frame shown while the rewind key
 * is held leaves its paper there.
 *
 * The host writes the file, and this says when, and whether over the one the
 * strip has: a picture gone back into and printed again is the same one. A
 * strip shorter than its file never replaces it.
 *
 * C17 under the core's rules, as the loop: the host lends the memory.
 */
#ifndef GBF_PAPER_H
#define GBF_PAPER_H

#include "gb/gb.h"
#include "gb/gb_printer.h"

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Bytes of a sheet: a byte a dot, from 0, white, to 3, black. */
#define GBF_PAPER_SHEET ((size_t)GB_PRINTER_WIDTH * GB_PRINTER_ROWS)

/* Bytes of what a snapshot keeps. */
#define GBF_PAPER_MARK 10u

/* The feeds that end a picture. */
#define GBF_PAPER_END_FEEDS 3u

/* The clocks without a job or data that end one whose game never asks for
 * them: 30 s. The longest wait inside a recorded picture is 23.5 s. */
#define GBF_PAPER_QUIET (30u * (uint64_t)GB_CLOCK_HZ)

struct gbf_paper;

/* Writes the strip: over the file it wrote last when again is nonzero, or to
 * a new one. Returns 0, or -1 when it could not. */
typedef int (*gbf_paper_write)(void *user, const struct gbf_paper *p,
                               int again);

typedef struct gbf_paper {
    uint8_t *dots;     /* the host's */
    uint32_t capacity; /* sheets */
    gbf_paper_write write;
    void *user;
    uint32_t sheets;
    uint32_t strip; /* which one this is, from 0 */
    uint32_t filed; /* the sheets in its file; 0: it has none */
    uint8_t fresh;  /* there is paper on it that no file has */
    uint8_t feeds;  /* the last sheets that are feeds, up to END_FEEDS */
    uint8_t ended;  /* its picture is whole: the next sheet starts another */
    uint64_t quiet; /* clocks without a job or data */
} gbf_paper;

/* A roll with nothing printed, whose strip holds capacity sheets of
 * GBF_PAPER_SHEET bytes in dots. */
void gbf_paper_init(gbf_paper *p, uint8_t *dots, uint32_t capacity,
                    gbf_paper_write write, void *user);

/* A sheet more: 16 rows of dots, or blank ones for NULL (gb_printer_paper).
 * It starts another strip when this one had ended, or is full and could be
 * written. Returns 1 when it is the first of its strip and 0 when not, or
 * -1 with the sheet lost and the strip as it was: its picture ended, or is
 * all it holds, and could not be written yet. */
int gbf_paper_add(gbf_paper *p, const uint8_t *dots);

/* After clocks of the console's time with printer on its port: writes the
 * picture when it ended in them. It did when the printer stopped after
 * GBF_PAPER_END_FEEDS feeds or by a Break, or has been GBF_PAPER_QUIET
 * without a job or data. Returns 0, or -1 when it could not be written: the
 * next sheet, or gbf_paper_keep(), tries again. */
int gbf_paper_run(gbf_paper *p, const gb_printer_t *printer, uint32_t clocks);

/* The strip is about to be lost: ends its picture and writes what no file
 * has. Nothing for a blank strip. Returns 0, or -1 when it could not be
 * written, with the picture as it was. */
int gbf_paper_keep(gbf_paper *p);

/* Rows of the strip. */
uint32_t gbf_paper_rows(const gbf_paper *p);

/* The mark of a snapshot, GBF_PAPER_MARK bytes, and the way back to it. A
 * strip that had ended goes on when the mark is of the middle of it, and
 * stays as it is when the mark is from before it began. */
void gbf_paper_save(const gbf_paper *p, uint8_t *mark);
void gbf_paper_restore(gbf_paper *p, const uint8_t *mark);

/* The first row that a window of height rows shows, when the last one it
 * shows is back rows before the end of the strip. A strip shorter than the
 * window starts at row 0; *back is held to what there is to go back. */
uint32_t gbf_paper_top(const gbf_paper *p, uint32_t height, uint32_t *back);

#ifdef __cplusplus
}
#endif

#endif /* GBF_PAPER_H */
