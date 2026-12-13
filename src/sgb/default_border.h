/*
 * default_border.h - the Super Game Boy library's own border
 * (default_border.c).
 */
#ifndef GB_SGB_DEFAULT_BORDER_H
#define GB_SGB_DEFAULT_BORDER_H

#include "gb/gb_sgb.h"

/* Fills b with the border shown until a game sends one. */
void gb_sgb_default_border(gb_sgb_border *b);

#endif
