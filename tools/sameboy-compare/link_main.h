/*
 * link_main.h - sameboy-compare's link command (link_main.c), and the
 * helpers of main.c it shares.
 */
#ifndef GBSC_LINK_MAIN_H
#define GBSC_LINK_MAIN_H

#include <stddef.h>
#include <stdint.h>

typedef struct rt_script rt_script;

/* sameboy-compare link ...: the exit status. */
int gbsc_link_main(int argc, char **argv);

/* main.c: a whole file; 0, 77 when it is missing (and says so), or 2. */
int gbsc_tool_read_file(const char *path, uint8_t **data, size_t *size);

/* main.c: a cartridge ROM, the file (checked against sha256 when not
 * NULL) or the synthetic ROM named; exactly one of the two is given. 0,
 * 77 or 2, as read_file. */
int gbsc_tool_load_rom(const char *file, const char *sha256,
                       const char *synthetic, uint8_t **rom, size_t *size);

/* main.c: a console's .sav, checked against sha256 when not NULL. 0, 2,
 * or 77 when it is missing or has another digest (and says so). */
int gbsc_tool_load_sav(const char *file, const char *sha256, uint8_t **data,
                       size_t *size);

/* main.c: the inputs of a script file; 0, or -1 on a bad line. */
int gbsc_tool_add_input_file(rt_script *script, const char *path);

#endif /* GBSC_LINK_MAIN_H */
