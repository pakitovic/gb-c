/*
 * printer-game: a commercial game that prints (docs/research/phase-18.md,
 * D7.5, "Step 5 as built").
 *
 *   printer-game [--turn CLOCKS] ROM SHA256 MODEL PLAN FRAMES RESULT
 *   printer-game ... FRAMES --show SHEET PAPER FRAME...
 *
 * A console of MODEL with the ROM, a printer at its link port and no boot
 * ROM, whose player does what PLAN says. Its lines are the presses of
 * rt_script_add_presses() (script.h), and
 *
 *   ram OFFSET BYTE...
 *
 * up to 16 bytes, in hexadecimal, of the cartridge's battery RAM, as its
 * .sav file has them; the rest is zero. A game that prints only what a
 * player has won needs a few. "#" starts a comment.
 *
 * The run lasts FRAMES frames of 70,224 clocks, and RESULT is the paper that
 * came out, as paper_text() writes it (paper.h), or the sentence that says
 * that there was none, or that the printer had not ended. The printer turns
 * at its real speed, or at that of --turn (gb_printer_set_turn()), as the
 * player's fast printing.
 *
 * --show writes instead what a person looks at: SHEET, a PPM with a row for
 * each FRAME, the last picture the console had finished by then; and PAPER,
 * a PGM with the strip. The FRAMEs ascend and none is past the run's end.
 *
 * Exit status: 0; 1 when the result is another, or with --show when it is
 * no paper; 2 for a usage error or a bad PLAN, with the ROM missing too; 77
 * with no ROM (skipped).
 */
#include "gb/gb.h"
#include "gb/gb_printer.h"
#include "model.h"
#include "paper.h"
#include "script.h"
#include "sha256.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MAX_ROM    0x800000u
#define MAX_RAM    0x20000u
#define MAX_FOOTER 48u /* of a clock in the cartridge */
#define RAM_BYTES  16u /* in a line of the plan */
#define MAX_SHOWN  32u
#define MAX_SHEETS 256u
#define PIXELS     ((size_t)GB_SCREEN_WIDTH * GB_SCREEN_HEIGHT)
#define DOTS       ((size_t)GB_PRINTER_WIDTH * GB_PRINTER_ROWS)

typedef struct bench {
    gb_core_t *gb;
    gb_printer_t printer;
    rt_script script;
    paper_digest paper;
    unsigned sheets;
    int colours;
    uint32_t turn; /* 0: the real one */

    uint8_t ram[MAX_RAM + MAX_FOOTER];
    size_t ram_size; /* one past the last byte the plan gives */

    gb_pixel drawn[GB_SCREEN_WIDTH * GB_SCREEN_HEIGHT];
    gb_pixel shown[GB_SCREEN_WIDTH * GB_SCREEN_HEIGHT]; /* the last whole */

    /* What --show writes. */
    unsigned long frame[MAX_SHOWN];
    unsigned rows, row;
    uint8_t sheet[MAX_SHOWN * GB_SCREEN_WIDTH * GB_SCREEN_HEIGHT * 3u];
    uint8_t strip[MAX_SHEETS * GB_PRINTER_WIDTH * GB_PRINTER_ROWS];
} bench;

/* --- The plan ------------------------------------------------------------- */

static int add_ram(bench *b, const char *text)
{
    char *end;
    unsigned long at = strtoul(text, &end, 16);
    unsigned count = 0;

    if (end == text)
        return 0;
    for (text = end; text[strspn(text, " \r\n")] != '\0'; text = end) {
        unsigned long byte = strtoul(text, &end, 16);

        if (end == text || byte > 0xFFu || at >= MAX_RAM || ++count > RAM_BYTES)
            return 0;
        b->ram[at++] = (uint8_t)byte;
    }
    if (b->ram_size < at)
        b->ram_size = (size_t)at;
    return count != 0u;
}

static int read_plan(bench *b, const char *path)
{
    FILE *file = fopen(path, "r");
    char line[128];
    unsigned number = 0;
    int ok = file != NULL;

    while (ok && fgets(line, sizeof line, file) != NULL) {
        number++;
        if (line[0] == '#' || line[strspn(line, " \r\n")] == '\0')
            continue;
        ok = strncmp(line, "ram ", 4) == 0
                 ? add_ram(b, line + 4)
                 : rt_script_add_presses(&b->script, line);
    }
    if (file != NULL)
        (void)fclose(file);
    if (!ok)
        fprintf(stderr, "printer-game: %s: line %u is not a plan's\n", path,
                number);
    return ok;
}

/* --- The console and its printer ------------------------------------------ */

static void on_vblank(void *user)
{
    bench *b = user;

    memcpy(b->shown, b->drawn, sizeof b->shown);
}

static void on_bit_start(void *user, int bit)
{
    bench *b = user;

    gb_printer_bit_start(&b->printer, gb_clock_count(b->gb), bit);
}

static int on_bit_end(void *user)
{
    bench *b = user;

    return gb_printer_bit_end(&b->printer, gb_clock_count(b->gb));
}

static void on_paper(void *user, const uint8_t *dots, unsigned exposure)
{
    bench *b = user;
    size_t i;

    paper_add(&b->paper, dots, exposure);
    if (b->sheets < MAX_SHEETS) {
        for (i = 0; i < DOTS; i++)
            b->strip[b->sheets * DOTS + i] =
                (uint8_t)(255u - 85u * (dots != NULL ? dots[i] : 0u));
    }
    b->sheets++;
}

/* The console, reset, with the plan's battery RAM. */
static int start(bench *b, gb_model model, const uint8_t *rom, size_t size)
{
    gb_callbacks callbacks = {0};
    void *memory = malloc(gb_core_size());
    size_t battery;

    if (memory == NULL
        || gb_init(memory, gb_core_size(), model, &b->gb) != GB_OK
        || gb_load_rom(b->gb, rom, size) != GB_OK) {
        fputs("printer-game: the core refuses the ROM\n", stderr);
        free(memory);
        return 0;
    }
    callbacks.user = b;
    callbacks.vblank = on_vblank;
    callbacks.serial_bit_start = on_bit_start;
    callbacks.serial_bit_end = on_bit_end;
    gb_set_callbacks(b->gb, &callbacks);
    gb_set_framebuffer(b->gb, b->drawn);
    gb_reset(b->gb);
    /* All of it, or the core leaves what is past the plan's last byte as
     * the power-on had it. */
    battery = gb_battery_size(b->gb);
    if (b->ram_size > battery || battery > sizeof b->ram
        || gb_load_battery(b->gb, b->ram, battery, 0u) != GB_OK) {
        fputs("printer-game: the cartridge has no such battery RAM\n", stderr);
        free(memory);
        return 0;
    }
    gb_printer_init(&b->printer, on_paper, b);
    if (b->turn != 0u)
        gb_printer_set_turn(&b->printer, b->turn);
    paper_init(&b->paper);
    rt_script_resume(&b->script, 0u);
    return 1;
}

/* A row of the sheet: colours of 15 bits, or shades from 0, white. */
static void draw(bench *b)
{
    uint8_t *at = b->sheet + b->row * PIXELS * 3u;
    size_t i;
    unsigned c;

    for (i = 0; i < PIXELS; i++) {
        unsigned pixel = b->shown[i];

        for (c = 0; c < 3u; c++) {
            if (b->colours)
                *at++ = (uint8_t)((pixel >> (5u * c) & 0x1Fu) * 255u / 31u);
            else
                *at++ = (uint8_t)(pixel > 3u ? 255u : 255u - 85u * pixel);
        }
    }
}

static void play(bench *b, unsigned long frames)
{
    unsigned long frame = 0;

    while (frame < frames) {
        uint64_t clock = gb_clock_count(b->gb);

        if (rt_script_boundary(&b->script, RT_SCRIPT_HANDOFF_PC, clock))
            gb_set_joypad(b->gb, b->script.pressed);
        if (clock >= (uint64_t)(frame + 1u) * RT_SCRIPT_FRAME) {
            frame++;
            gb_printer_advance(&b->printer, clock);
            if (b->row < b->rows && b->frame[b->row] == frame) {
                draw(b);
                b->row++;
            }
        }
        (void)gb_step(b->gb);
    }
}

/* Writes the run's result into text; whether there is paper. */
static int judge(bench *b, char text[PAPER_TEXT])
{
    if (gb_printer_busy(&b->printer)) {
        (void)snprintf(text, PAPER_TEXT, "still printing");
        return 0;
    }
    if (b->sheets == 0u) {
        (void)snprintf(text, PAPER_TEXT, "no paper");
        return 0;
    }
    paper_text(&b->paper, text);
    return 1;
}

/* --- The files ------------------------------------------------------------ */

static int write_picture(const char *path, const char *kind, unsigned width,
                         unsigned height, const uint8_t *bytes, size_t size)
{
    FILE *file = fopen(path, "wb");
    int ok = file != NULL;

    if (ok) {
        ok = fprintf(file, "%s %u %u 255\n", kind, width, height) > 0
             && fwrite(bytes, 1, size, file) == size;
        ok = fclose(file) == 0 && ok;
    }
    if (!ok)
        fprintf(stderr, "printer-game: cannot write %s\n", path);
    return ok;
}

static int write_show(const bench *b, char **path)
{
    unsigned sheets = b->sheets < MAX_SHEETS ? b->sheets : MAX_SHEETS;

    return write_picture(path[0], "P6", GB_SCREEN_WIDTH,
                         b->rows * GB_SCREEN_HEIGHT, b->sheet,
                         b->rows * PIXELS * 3u)
           && write_picture(path[1], "P5", GB_PRINTER_WIDTH,
                            sheets * GB_PRINTER_ROWS, b->strip, sheets * DOTS);
}

/* The frames to show, from the command line; whether they are right. */
static int read_frames(bench *b, char **frame, unsigned rows,
                       unsigned long last)
{
    unsigned long before = 0;

    for (; b->rows < rows; b->rows++) {
        unsigned long next = strtoul(frame[b->rows], NULL, 10);

        if (next <= before || next > last)
            return 0;
        b->frame[b->rows] = before = next;
    }
    return 1;
}

static int usage(void)
{
    fputs("usage: printer-game [--turn CLOCKS] ROM SHA256 MODEL PLAN FRAMES "
          "RESULT|--show SHEET PAPER FRAME...\n",
          stderr);
    return 2;
}

int main(int argc, char **argv)
{
    static uint8_t rom[MAX_ROM];
    static bench b;
    unsigned long frames;
    rt_model model;
    size_t size;
    char text[PAPER_TEXT], hex[65];
    FILE *file;
    int show, ok;

    if (argc > 2 && strcmp(argv[1], "--turn") == 0) {
        b.turn = (uint32_t)strtoul(argv[2], NULL, 10);
        if (b.turn == 0u)
            return usage();
        argc -= 2;
        argv += 2;
    }
    if (argc < 7)
        return usage();
    model = rt_model_parse(argv[3]);
    frames = strtoul(argv[5], NULL, 10);
    show = strcmp(argv[6], "--show") == 0;
    if (model == RT_MODEL_NONE || frames == 0u
        || (show ? argc < 10 || argc - 9 > (int)MAX_SHOWN : argc != 7)
        || (show && !read_frames(&b, argv + 9, (unsigned)argc - 9u, frames)))
        return usage();
    b.colours = rt_model_is_cgb(model);
    rt_script_init(&b.script);
    if (!read_plan(&b, argv[4]))
        return 2;
    file = fopen(argv[1], "rb");
    if (file == NULL) {
        printf("skipped: there is no %s\n", argv[1]);
        return 77;
    }
    size = fread(rom, 1, sizeof rom, file);
    (void)fclose(file);
    sha256_hex(rom, size, hex);
    if (strcmp(hex, argv[2]) != 0) {
        fprintf(stderr, "printer-game: %s is another ROM: %s\n", argv[1], hex);
        return 2;
    }
    if (!start(&b, (gb_model)rt_model_core(model), rom, size))
        return 2;
    play(&b, frames);
    ok = judge(&b, text);
    printf("%s\n", text);
    if (show) {
        ok = write_show(&b, argv + 7) && ok;
    } else {
        ok = strcmp(text, argv[6]) == 0;
        if (!ok)
            printf("expected:\n%s\n", argv[6]);
    }
    free(b.gb);
    return ok ? 0 : 1;
}
