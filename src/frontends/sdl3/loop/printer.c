/*
 * printer.c - a Game Boy Printer on a loop's link port (printer.h;
 * docs/research/phase-18.md, D2, D3, D6, D8).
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
    if (l->rewind_enabled) /* its frames have no printer */
        gbf_rewind_clear(&l->rewind);
    /* The console may have run for a while: no time passes for that. */
    gb_printer_set_clock(printer, gbf_loop_timeline(l));
    l->printer = printer;
    l->callbacks.serial_bit_start = on_serial_bit_start;
    l->callbacks.serial_bit_end = on_serial_bit_end;
    gb_set_callbacks(l->gb, &l->callbacks);
    return 0;
}
