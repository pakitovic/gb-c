/*
 * start.h - the Super Game Boy library's start: the logo it draws while
 * the console starts (start.c, start_logo.c; docs/research/sgb-start.md).
 */
#ifndef GB_SGB_START_H
#define GB_SGB_START_H

#include <stdint.h>

/* The logo: a value from 0 to 15 for each pixel, drawn in the middle
 * rows of the Game Boy's screen. */
#define GB_SGB_LOGO_WIDTH  160u
#define GB_SGB_LOGO_HEIGHT 56u
#define GB_SGB_LOGO_PIXELS (GB_SGB_LOGO_WIDTH * GB_SGB_LOGO_HEIGHT)

/* Fills logo's GB_SGB_LOGO_PIXELS bytes (start_logo.c). */
void gb_sgb_start_logo(uint8_t *logo);

/* Draws the start's animation on the screen of a composed picture whose
 * screen is black (gb/gb_sgb.h, gb_sgb_frame()). frame counts as
 * SameBoy's intro_animation does, from -9 for the first picture to 199
 * for the last one before the Game Boy is shown. */
void gb_sgb_start_picture(int frame, uint16_t *picture);

#endif
