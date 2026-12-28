/*
 * paper.h - what came out of a printer, in one line, so that the paper of a
 * game (game.c) and that of a recording (replay.c) can be compared without
 * storing either (docs/research/phase-18.md, "Step 5 as built").
 */
#ifndef PAPER_H
#define PAPER_H

#include "sha256.h"

#include <stddef.h>
#include <stdint.h>

typedef struct paper_digest {
    sha256_ctx sha;
    unsigned bands, feeds;
} paper_digest;

#define PAPER_TEXT 128u /* room for what paper_text() writes */

void paper_init(paper_digest *p);

/* One sheet, as gb_printer_paper gives it (gb/gb_printer.h): a band is
 * digested as its exposure and its dots, and a feed as one byte $FF, which
 * is no exposure. */
void paper_add(paper_digest *p, const uint8_t *dots, unsigned exposure);

/* Writes "B bands, F feeds, SHA-256" and ends the digest. */
void paper_text(paper_digest *p, char text[PAPER_TEXT]);

#endif /* PAPER_H */
