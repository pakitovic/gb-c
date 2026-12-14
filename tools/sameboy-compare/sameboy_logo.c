/*
 * sameboy_logo.c - SameBoy's logo in the place of gb-c's, for the bench
 * alone (docs/research/sgb-start.md, D5).
 *
 * The Super Game Boy library draws its start's animation over the logo
 * gb_sgb_start_logo() gives it (src/sgb/start.h). gb-c's logo is not
 * SameBoy's, so the two pictures of the start could never match. This
 * file defines that function over SameBoy's own data, read from the
 * fetched tree and never committed, and is a source of the tool itself:
 * the linker then never takes src/sgb/start_logo.c, which defines nothing
 * else, out of the library. What is compared is the animation's code;
 * gb-c's own logo is tested apart (tests/unit/test_sgb_start.c).
 */
#include <stdint.h>
#include <string.h>

void gb_sgb_start_logo(uint8_t *logo);

#include "Core/graphics/sgb_animation_logo.inc"

/* As src/sgb/start.h has them. */
_Static_assert(sizeof animation_logo == 160u * 56u,
               "SameBoy's logo is not 160x56 any more");

void gb_sgb_start_logo(uint8_t *logo)
{
    (void)animation_logo_height;
    memcpy(logo, animation_logo, sizeof animation_logo);
}
