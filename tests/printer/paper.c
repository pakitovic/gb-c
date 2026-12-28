/*
 * paper.c - see paper.h.
 */
#include "paper.h"

#include "gb/gb_printer.h"

#include <stdio.h>

void paper_init(paper_digest *p)
{
    sha256_init(&p->sha);
    p->bands = p->feeds = 0u;
}

void paper_add(paper_digest *p, const uint8_t *dots, unsigned exposure)
{
    uint8_t first = (uint8_t)(dots != NULL ? exposure : 0xFFu);

    sha256_update(&p->sha, &first, 1u);
    if (dots != NULL) {
        sha256_update(&p->sha, dots,
                      (size_t)GB_PRINTER_ROWS * GB_PRINTER_WIDTH);
        p->bands++;
    } else {
        p->feeds++;
    }
}

void paper_text(paper_digest *p, char text[PAPER_TEXT])
{
    uint8_t digest[SHA256_DIGEST_SIZE];
    int at =
        snprintf(text, PAPER_TEXT, "%u bands, %u feeds, ", p->bands, p->feeds);
    unsigned i;

    sha256_final(&p->sha, digest);
    for (i = 0; i < SHA256_DIGEST_SIZE; i++, at += 2)
        (void)snprintf(text + at, PAPER_TEXT - (size_t)at, "%02x",
                       (unsigned)digest[i]);
}
