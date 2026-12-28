/*
 * printer.c - a Game Boy Printer on a loop's link port (printer.h;
 * docs/research/phase-18.md, D2, D3, D6).
 */
#include "printer.h"

/* The printer's clock is the loop's timeline and not the core's count: the
 * printer stays switched on through a reset, which starts the count again,
 * and through the frames an SGB2 holds its CPU, which do not move it. */
static void on_serial_bit_start(void *user, int bit)
{
    gbf_loop *l = user;

    gb_printer_bit_start(l->printer, gbf_loop_timeline(l), bit);
}

static int on_serial_bit_end(void *user)
{
    gbf_loop *l = user;

    return gb_printer_bit_end(l->printer, gbf_loop_timeline(l));
}

int gbf_printer_plug(gbf_loop *l, gb_printer_t *printer)
{
    if (l->model == GB_MODEL_SGB_NTSC || l->model == GB_MODEL_SGB_PAL)
        return -1;
    gbf_loop_hold_rewind(l, 1);
    /* The console may have run for a while: no time passes for that. */
    gb_printer_set_clock(printer, gbf_loop_timeline(l));
    l->printer = printer;
    l->callbacks.serial_bit_start = on_serial_bit_start;
    l->callbacks.serial_bit_end = on_serial_bit_end;
    gb_set_callbacks(l->gb, &l->callbacks);
    return 0;
}

unsigned gbf_printer_pace(gbf_loop *l, unsigned max_frames)
{
    unsigned run = gbf_loop_pace(l, max_frames);

    gb_printer_advance(l->printer, gbf_loop_timeline(l));
    return run;
}
