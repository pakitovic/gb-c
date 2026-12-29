/*
 * paper.c - the roll of paper of a printer (paper.h;
 * docs/research/phase-18.md, D6, C2, C3).
 */
#include "paper.h"

#include <string.h>

void gbf_paper_init(gbf_paper *p, uint8_t *dots, uint32_t capacity,
                    gbf_paper_write write, void *user)
{
    memset(p, 0, sizeof *p);
    p->dots = dots;
    p->capacity = capacity;
    p->write = write;
    p->user = user;
}

static void next_strip(gbf_paper *p)
{
    p->strip++;
    p->sheets = p->filed = 0;
    p->fresh = p->feeds = p->ended = 0;
    p->quiet = 0;
}

static int write_strip(gbf_paper *p)
{
    int again = p->filed != 0u && p->sheets >= p->filed;

    if (!p->fresh)
        return 0;
    if (p->write(p->user, p, again) != 0) {
        p->filed = 0; /* the folder may be another when it is tried again */
        return -1;
    }
    p->filed = p->sheets;
    p->fresh = 0;
    return 0;
}

static int blank(const gbf_paper *p)
{
    size_t i;

    for (i = 0; i < p->sheets * GBF_PAPER_SHEET; i++)
        if (p->dots[i] != 0u)
            return 0;
    return 1;
}

/* The picture is whole. A blank strip is none, and is let go. */
static int end(gbf_paper *p)
{
    if (blank(p)) {
        next_strip(p);
        return 0;
    }
    p->ended = 1u;
    return write_strip(p);
}

int gbf_paper_keep(gbf_paper *p)
{
    uint8_t ended = p->ended;

    if (p->sheets == 0u)
        return 0;
    if (end(p) == 0)
        return 0;
    p->ended = ended;
    return -1;
}

int gbf_paper_add(gbf_paper *p, const uint8_t *dots)
{
    uint8_t *sheet;

    if (p->ended || p->sheets == p->capacity) {
        if (gbf_paper_keep(p) != 0)
            return -1;
        if (p->sheets != 0u) /* a blank one is gone already */
            next_strip(p);
    }
    sheet = p->dots + p->sheets * GBF_PAPER_SHEET;
    if (dots != NULL) {
        memcpy(sheet, dots, GBF_PAPER_SHEET);
        p->feeds = 0;
    } else {
        memset(sheet, 0, GBF_PAPER_SHEET);
        if (p->feeds < GBF_PAPER_END_FEEDS)
            p->feeds++;
    }
    p->sheets++;
    p->fresh = 1u;
    p->quiet = 0;
    return p->sheets == 1u;
}

int gbf_paper_run(gbf_paper *p, const gb_printer_t *printer, uint32_t clocks)
{
    if (p->ended || p->sheets == 0u)
        return 0;
    if (gb_printer_busy(printer)
        || (printer->stored != 0u && !printer->after_print)) {
        p->quiet = 0;
        return 0;
    }
    p->quiet += clocks;
    if (p->feeds < GBF_PAPER_END_FEEDS && !printer->blocked
        && p->quiet < GBF_PAPER_QUIET)
        return 0;
    return end(p);
}

uint32_t gbf_paper_rows(const gbf_paper *p)
{
    return p->sheets * GB_PRINTER_ROWS;
}

static void put32(uint8_t *at, uint32_t value)
{
    unsigned i;

    for (i = 0; i < 4u; i++)
        at[i] = (uint8_t)(value >> (8u * i));
}

static uint32_t get32(const uint8_t *at)
{
    return at[0] | (uint32_t)at[1] << 8 | (uint32_t)at[2] << 16
           | (uint32_t)at[3] << 24;
}

void gbf_paper_save(const gbf_paper *p, uint8_t *mark)
{
    put32(mark, p->strip);
    put32(mark + 4, p->sheets);
    mark[8] = p->feeds;
    mark[9] = p->ended;
}

void gbf_paper_restore(gbf_paper *p, const uint8_t *mark)
{
    int same = get32(mark) == p->strip;
    uint32_t sheets = same ? get32(mark + 4) : 0u;

    p->quiet = 0;
    if (p->ended && (sheets == 0u || mark[9]))
        return;
    if (sheets > p->sheets)
        return;
    if (sheets == 0u) {
        if (p->sheets > 0u) /* what comes is another picture */
            next_strip(p);
        return;
    }
    p->sheets = sheets;
    p->feeds = mark[8];
    p->ended = 0;
}

uint32_t gbf_paper_top(const gbf_paper *p, uint32_t height, uint32_t *back)
{
    uint32_t rows = gbf_paper_rows(p);
    uint32_t most = rows > height ? rows - height : 0u;

    if (*back > most)
        *back = most;
    return most - *back;
}
