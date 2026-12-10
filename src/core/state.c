/*
 * state.c - save states: the whole emulated state of gb_core_t in a buffer
 * (docs/research/phase-11.md; include/gb/gb.h, "Save states").
 *
 * The first step of the phase (D16) declares the API and lands the round
 * trip harness before the serialiser: until the second step walks each
 * unit (D7), a state is empty and a load is refused, so every round trip
 * test is pending (tests/roms/pending.cmake).
 */
#include "core.h"

size_t gb_state_size(const gb_core_t *gb)
{
    (void)gb;
    return 0u;
}

gb_status gb_save_state(const gb_core_t *gb, uint8_t *buffer, size_t size)
{
    (void)gb;
    (void)buffer;
    (void)size;
    return GB_ERR_UNSUPPORTED;
}

gb_status gb_load_state(gb_core_t *gb, const uint8_t *buffer, size_t size)
{
    (void)gb;
    (void)buffer;
    (void)size;
    return GB_ERR_UNSUPPORTED;
}
