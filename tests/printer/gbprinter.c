/*
 * gbprinter.c - what the homebrew ROM gbprinter must print (mmuszkow/
 * gbprinter at 8309ce7; docs/research/phase-18.md, D7.4, "Step 3 as
 * built"). The ROM shows a keyboard, types what the cursor points at and
 * prints the page on Start, or a test pattern when the page begins with
 * PAT. printed_paper.cmake runs it through gb-headless --printer, between
 * the two uses of this program:
 *
 *   gbprinter keys TEXT
 *     Prints the arguments that type TEXT and press Start, one a line. A ~
 *     in TEXT is the end of a line of the page.
 *   gbprinter check PAPER ROM TEXT
 *     Fails unless PAPER, the file gb-headless wrote, is dot by dot what a
 *     printer makes of that page: a feed, the page or the pattern, and three
 *     feeds, the ROM's margins of $13 (phase-18.md, M6).
 *
 * The page is drawn here from the letters in the ROM file, and the pattern
 * from its description (the ROM's pattern.c), never from the library.
 */
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#define WIDTH    160u
#define FEED     16u /* rows */
#define COLUMNS  20u /* of the page, and of a row of tiles */
#define LINES    14u
#define TILE     8u
#define ROM_SIZE 0x8000u
#define MAX_ROWS (FEED * 4u + LINES * TILE)

/* Where the ROM keeps its letters: 16 bytes each, from character 0, both
 * bytes of a row equal, so a dot is white or black (font.h). */
#define FONT 0x025Eu

/* The keyboard, and what Select changes it to (the ROM's main.c). The last
 * key, ~ here, ends a line. */
#define KEYS 12u
static const char keyboard[2][4u * KEYS + 1u] = {
    "1234567890-="
    "QWERTYUIOP[]"
    "ASDFGHJKL;'\\"
    "ZXCVBNM,./ ~",
    "!@#$%^&*()_+"
    "qwertyuiop{}"
    "asdfghjkl:\"|"
    "zxcvbnm<>? ~",
};

static int fail(const char *what)
{
    fprintf(stderr, "gbprinter: %s\n", what);
    return 1;
}

/* --- The keys ------------------------------------------------------------- */

/* The ROM reads the buttons once a frame and waits for them to be let go,
 * so each press lasts two frames and so does each pause. It is ready some
 * frames after the reset. */
#define FRAME       70224ul
#define FIRST_FRAME 30ul
#define HELD        2ul

static unsigned long presses;

static void press(const char *button)
{
    unsigned long frame = FIRST_FRAME + 2ul * HELD * presses++;

    printf("--input\n%lu:%s:press\n--input\n%lu:%s:release\n", frame * FRAME,
           button, (frame + HELD) * FRAME, button);
}

static void move(unsigned *at, unsigned to, const char *less, const char *more)
{
    for (; *at > to; --*at)
        press(less);
    for (; *at < to; ++*at)
        press(more);
}

static int type(const char *text)
{
    unsigned x = 0, y = 0, shifted = 0;

    for (; *text != '\0'; text++) {
        const char *key = strchr(keyboard[shifted], *text);

        if (key == NULL) {
            key = strchr(keyboard[shifted ^ 1u], *text);
            if (key == NULL)
                return fail("a character the keyboard does not have");
            shifted ^= 1u;
            press("select");
        }
        move(&x, (unsigned)(key - keyboard[shifted]) % KEYS, "left", "right");
        move(&y, (unsigned)(key - keyboard[shifted]) / KEYS, "up", "down");
        press("a");
    }
    press("start");
    return 0;
}

/* --- The paper ------------------------------------------------------------ */

static uint8_t rom[ROM_SIZE];
static uint8_t expected[MAX_ROWS][WIDTH]; /* 0 white, 3 black */

/* Draws the page of text after the first feed. Returns the rows of paper the
 * print takes: the ROM sends pairs of lines, down to the last one that is
 * not blank. */
static unsigned draw_page(const char *text)
{
    unsigned x = 0, line = 0, last = 0, row, dot;

    for (; *text != '\0'; text++) {
        const uint8_t *letter = rom + FONT + (uint8_t)*text * 16u;

        if (*text == '~') {
            x = 0;
            line++;
            continue;
        }
        for (row = 0; row < TILE; row++)
            for (dot = 0; dot < TILE; dot++)
                if ((letter[row * 2u] >> (7u - dot) & 1u) != 0u)
                    expected[FEED + line * TILE + row][x * TILE + dot] = 3u;
        if (*text != ' ')
            last = line;
        if (++x == COLUMNS) {
            x = 0;
            line++;
        }
    }
    return FEED + (last / 2u + 1u) * 2u * TILE + 3u * FEED;
}

/* A dot of the pattern: a black frame, one tile high and two wide; on the
 * left a chequerboard of white and six shades, two rows of tiles each; two
 * tiles of black; and on the right three stripes, dark, light and white.
 * The first three shades are a colour on every other dot, the last three
 * the whole colour. */
static uint8_t pattern(unsigned x, unsigned y)
{
    unsigned column = x / TILE, line = y / TILE, shade;

    if (line == 0u || line == LINES - 1u || column < 2u || column >= 18u)
        return 3u;
    if (column >= 10u)
        return (uint8_t)(3u - (column - 10u) / 2u);
    shade = (line - 1u) / 2u;
    /* The first square of a row is white, and that of the next is not. */
    if ((column + line - 1u) % 2u == 0u)
        return 0u;
    if (shade < 3u && (x + y) % 2u == 0u)
        return 0u;
    return (uint8_t)(shade % 3u + 1u);
}

static unsigned draw_pattern(void)
{
    unsigned x, y;

    for (y = 0; y < LINES * TILE; y++)
        for (x = 0; x < WIDTH; x++)
            expected[FEED + y][x] = pattern(x, y);
    return MAX_ROWS;
}

static int check(FILE *paper, const char *text)
{
    static const uint8_t greys[4] = {255, 170, 85, 0};
    static uint8_t printed[MAX_ROWS + 1u][WIDTH]; /* and room for more */
    unsigned rows =
        strncmp(text, "PAT", 3) == 0 ? draw_pattern() : draw_page(text);
    unsigned width, height, depth, x, y;

    if (fscanf(paper, "P5 %u %u %u", &width, &height, &depth) != 3
        || fgetc(paper) != '\n')
        return fail("the paper is not a PGM");
    if (width != WIDTH || height != rows || depth != 255u) {
        fprintf(stderr, "%ux%u in %u greys, not %ux%u\n", width, height,
                depth + 1u, WIDTH, rows);
        return fail("the paper has another size");
    }
    if (fread(printed, 1, sizeof printed, paper) != (size_t)rows * WIDTH)
        return fail("the paper file is short, or goes on");
    for (y = 0; y < rows; y++) {
        for (x = 0; x < WIDTH; x++) {
            if (printed[y][x] == greys[expected[y][x]])
                continue;
            fprintf(stderr, "dot %u,%u is %u and not %u\n", x, y, printed[y][x],
                    greys[expected[y][x]]);
            return fail("the paper is not what was sent");
        }
    }
    printf("%u rows of paper, all as expected\n", rows);
    return 0;
}

static int read_rom(const char *path)
{
    FILE *f = fopen(path, "rb");
    size_t size;

    if (f == NULL)
        return fail("no ROM");
    size = fread(rom, 1, sizeof rom, f);
    fclose(f);
    return size == sizeof rom ? 0 : fail("the ROM is not whole");
}

int main(int argc, char **argv)
{
    FILE *paper;
    int status;

    if (argc == 3 && strcmp(argv[1], "keys") == 0)
        return type(argv[2]);
    if (argc != 5 || strcmp(argv[1], "check") != 0)
        return fail("usage: gbprinter keys TEXT | check PAPER ROM TEXT");
    if (read_rom(argv[3]) != 0)
        return 1;
    paper = fopen(argv[2], "rb");
    if (paper == NULL)
        return fail("no paper");
    status = check(paper, argv[4]);
    fclose(paper);
    return status;
}
