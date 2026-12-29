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

static int has_port(const gbf_loop *l)
{
    return l->model != GB_MODEL_SGB_NTSC && l->model != GB_MODEL_SGB_PAL;
}

int gbf_printer_plug(gbf_loop *l, gb_printer_t *printer)
{
    if (!has_port(l))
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

void gbf_printer_unplug(gbf_loop *l)
{
    if (l->printer == NULL)
        return;
    if (l->rewind_enabled) /* its frames have one */
        gbf_rewind_clear(&l->rewind);
    l->printer = NULL;
    l->callbacks.serial_bit_start = NULL;
    l->callbacks.serial_bit_end = NULL;
    gb_set_callbacks(l->gb, &l->callbacks);
}

int gbf_printer_restarted(gbf_loop *l)
{
    if (l->printer == NULL || has_port(l))
        return 0;
    gbf_printer_unplug(l);
    return -1;
}

gb_status gbf_printer_load_state(gbf_loop *l, const uint8_t *state, size_t size,
                                 const uint8_t *host, size_t host_size)
{
    gb_printer_t *printer = l->printer, spare;
    size_t library = gbf_loop_host_state_size(l)
                     - (printer != NULL ? GB_PRINTER_STATE_SIZE : 0u);
    gb_status status;

    if (printer == NULL && host_size == library + GB_PRINTER_STATE_SIZE) {
        gb_printer_init(&spare, NULL, NULL);
        if (!gb_printer_load_state(&spare, host + library,
                                   GB_PRINTER_STATE_SIZE))
            return GB_ERR_BAD_STATE;
        host_size = library;
    }
    if (host_size == library)
        l->printer = NULL; /* not a part of this state */
    status = gbf_loop_load_state(l, state, size, host, host_size);
    l->printer = printer;
    return status;
}
