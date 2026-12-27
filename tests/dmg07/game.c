/*
 * dmg07-game: a commercial game with four consoles on one adapter
 * (docs/research/phase-17.md, D7.5, "Step 5 as built").
 *
 * SameBoy has no adapter, so there is no second emulator to compare with:
 * a person looked at the pictures --show writes and saw the four play one
 * game, and the result kept in tests/roms/dmg07.cmake guards that session
 * against changes. It is no evidence of its own.
 *
 *   dmg07-game ROM SHA256 PLAN FRAMES RESULT
 *   dmg07-game ROM SHA256 PLAN FRAMES --show FILE FRAME...
 *
 * Four DMG-Bs with the ROM are switched on apart (bench.h), with an empty
 * cartridge RAM, and their players press what PLAN says, a line for each
 * button:
 *
 *   PORTS FIRST LAST EVERY BUTTON HOLD
 *
 * "13 100 400 60 a 5" is A on the consoles of ports 1 and 3, at frames
 * 100, 160 and on up to 400, held for 5 frames. A frame here is one of a
 * console's own, 70,224 clocks from its start after the boot ROM; "#"
 * starts a comment. The run ends when every console has run FRAMES.
 *
 * The session must reach the transmission with the four connected and stay
 * in it to the end, and each console must have listened to the adapter in
 * its last SILENCE frames, or the result is only the sentence that says
 * which of these failed, as the build without hacks has it for one game.
 * The adapter itself does not notice a console that hangs: nothing leaves the
 * four connected in the transmission but a request. A game that goes on
 * listening and does nothing else shows only in its pictures. Otherwise
 * RESULT is
 *
 *   "rate RR, size S, N packets, SHA-256"
 *
 * the settings the game asked for, the packets that began in the
 * transmission, and the digest of the four consoles' digests of all their
 * frames. --show writes instead a PGM, a row for each FRAME, with the last
 * picture each console had finished by then, port 1's on the left; the
 * FRAMEs ascend and none is past the run's end.
 *
 * Exit status: 0; 1 when the session or its result is another; 2 for a
 * usage error or a bad PLAN, with the ROM missing too; 77 with no ROM
 * (skipped).
 */
#include "bench.h"
#include "hashes.h"
#include "script.h"
#include "sha256.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define PORTS        GB_DMG07_PORTS
#define MAX_ROM      0x80000u
#define FRAME_CLOCKS 70224u
#define PIXELS       ((size_t)GB_SCREEN_WIDTH * GB_SCREEN_HEIGHT)
#define MAX_SHOWN    32u

/* What a pulse finds the adapter in (src/dmg07/dmg07.c). */
#define TRANSMISSION 2u

/* A console listens to a byte if its port waits for the adapter's clock in
 * the middle of it: SC with bit 7, a transfer, and without bit 0, its own
 * clock (Pan Docs, "Serial Data Transfer"). */
#define MIDDLE_BIT 4u
#define SC         0xFF02u
#define SILENCE    60u /* frames, a second */

typedef struct player {
    rt_script script;
    rt_hashes hashes;
    gb_pixel drawn[GB_SCREEN_WIDTH * GB_SCREEN_HEIGHT];
    gb_pixel shown[GB_SCREEN_WIDTH * GB_SCREEN_HEIGHT]; /* the last whole one */
    unsigned row; /* the next of the sheet */
    int done;
} player;

typedef struct sheet {
    unsigned long frame[MAX_SHOWN];
    unsigned rows;
    uint8_t *shades; /* rows of PORTS pictures */
} sheet;

static player players[PORTS];

static void on_vblank(void *user)
{
    player *p = user;

    memcpy(p->shown, p->drawn, sizeof p->shown);
    if (!p->done)
        rt_hashes_frame(&p->hashes, p->shown, PIXELS);
}

static int add_press(rt_script *s, unsigned long frame, const char *button,
                     unsigned long hold)
{
    char text[64];

    (void)snprintf(text, sizeof text, "%llu:%s:press",
                   (unsigned long long)frame * FRAME_CLOCKS, button);
    if (!rt_script_add(s, text))
        return 0;
    (void)snprintf(text, sizeof text, "%llu:%s:release",
                   (unsigned long long)(frame + hold) * FRAME_CLOCKS, button);
    return rt_script_add(s, text);
}

/* One line of a plan; whether it is right. */
static int add_line(const char *line)
{
    char ports[8], button[8], more;
    unsigned long first, last, every, hold, frame;
    const char *port;

    if (sscanf(line, "%7s %lu %lu %lu %7s %lu %c", ports, &first, &last, &every,
               button, &hold, &more)
            != 6
        || every == 0u || hold == 0u || last < first)
        return 0;
    for (port = ports; *port != '\0'; port++) {
        if (*port < '1' || *port >= '1' + (int)PORTS)
            return 0;
        for (frame = first; frame <= last; frame += every) {
            if (!add_press(&players[*port - '1'].script, frame, button, hold))
                return 0;
        }
    }
    return 1;
}

static int read_plan(const char *path)
{
    FILE *file = fopen(path, "r");
    char line[128];
    unsigned number = 0;
    int ok = file != NULL;

    while (ok && fgets(line, sizeof line, file) != NULL) {
        number++;
        if (line[0] != '#' && line[strspn(line, " \r\n")] != '\0')
            ok = add_line(line);
    }
    if (file != NULL)
        (void)fclose(file);
    if (!ok)
        fprintf(stderr, "dmg07-game: %s: line %u is not a plan's\n", path,
                number);
    return ok;
}

/* The adapter as the run goes on. */
typedef struct session {
    unsigned long packets;
    uint64_t heard[PORTS]; /* when each console last listened, its clock */
    uint8_t position, bit;
    int began, left; /* the transmission */
} session;

static void listen(session *s, const bench *b)
{
    unsigned port;

    for (port = 0; port < PORTS; port++) {
        if ((gb_peek(b->gb[port], SC) & 0x81u) == 0x80u)
            s->heard[port] = gb_clock_count(b->gb[port]);
    }
}

static void watch(session *s, const bench *b)
{
    const gb_dmg07_t *hub = &b->hub;

    if (hub->phase == TRANSMISSION) {
        if (!s->began || (hub->position == 0u && s->position != 0u))
            s->packets++;
        s->began = 1;
    } else if (s->began) {
        s->left = 1;
    }
    if (hub->bit == MIDDLE_BIT && s->bit != MIDDLE_BIT)
        listen(s, b);
    s->position = hub->position;
    s->bit = hub->bit;
}

static void draw(sheet *out, unsigned port, const player *p)
{
    size_t width = (size_t)PORTS * GB_SCREEN_WIDTH;
    uint8_t *at = out->shades + p->row * width * GB_SCREEN_HEIGHT
                  + (size_t)port * GB_SCREEN_WIDTH;
    size_t i;

    for (i = 0; i < PIXELS; i++) {
        gb_pixel shade = p->shown[i];

        at[i / GB_SCREEN_WIDTH * width + i % GB_SCREEN_WIDTH] =
            (uint8_t)(shade > 3u ? 255u : 255u - 85u * shade);
    }
}

static void play(bench *b, session *s, sheet *out, unsigned long frames)
{
    unsigned running = PORTS;

    while (running != 0u) {
        unsigned port = gb_dmg07_next(&b->hub);
        gb_core_t *gb = b->gb[port];
        player *p = &players[port];
        uint64_t clock = gb_clock_count(gb);

        /* Past the handoff the script no longer looks at the PC. */
        if (rt_script_boundary(&p->script, RT_SCRIPT_HANDOFF_PC, clock))
            gb_set_joypad(gb, p->script.pressed);
        while (p->row < out->rows
               && clock >= (uint64_t)out->frame[p->row] * FRAME_CLOCKS) {
            draw(out, port, p);
            p->row++;
        }
        if (!p->done && clock >= (uint64_t)frames * FRAME_CLOCKS) {
            p->done = 1;
            running--;
        }
        (void)gb_dmg07_step(&b->hub);
        watch(s, b);
    }
}

/* Writes the session's result into text; whether the session is right. */
static int judge(const bench *b, const session *s, char *text, size_t size)
{
    uint8_t digests[PORTS][SHA256_DIGEST_SIZE];
    char hex[65];
    unsigned port;

    if (!s->began || s->left || b->hub.connected != (1u << PORTS) - 1u) {
        (void)snprintf(text, size,
                       "the four are not in one transmission to the end");
        return 0;
    }
    for (port = 0; port < PORTS; port++) {
        if (gb_clock_count(b->gb[port]) - s->heard[port]
            > (uint64_t)SILENCE * FRAME_CLOCKS) {
            (void)snprintf(text, size,
                           "console %u no longer listens to the adapter",
                           port + 1u);
            return 0;
        }
    }
    for (port = 0; port < PORTS; port++)
        sha256_final(&players[port].hashes.frames, digests[port]);
    sha256_hex(digests[0], sizeof digests, hex);
    (void)snprintf(text, size, "rate %02x, size %u, %lu packets, %s",
                   (unsigned)b->hub.rate, (unsigned)b->hub.size, s->packets,
                   hex);
    return 1;
}

static int write_sheet(const sheet *out, const char *path)
{
    size_t size = (size_t)out->rows * PORTS * PIXELS;
    FILE *file = fopen(path, "wb");
    int ok = file != NULL;

    if (ok) {
        ok = fprintf(file, "P5 %u %u 255\n", PORTS * GB_SCREEN_WIDTH,
                     out->rows * GB_SCREEN_HEIGHT)
                 > 0
             && fwrite(out->shades, 1, size, file) == size;
        ok = fclose(file) == 0 && ok;
    }
    if (!ok)
        fprintf(stderr, "dmg07-game: cannot write %s\n", path);
    return ok;
}

/* The frames to show, from the command line; whether they are right. */
static int read_frames(sheet *out, char **frame, unsigned rows,
                       unsigned long last)
{
    unsigned long before = 0;

    for (; out->rows < rows; out->rows++) {
        unsigned long next = strtoul(frame[out->rows], NULL, 10);

        if (next <= before || next > last)
            return 0;
        out->frame[out->rows] = before = next;
    }
    return 1;
}

static int usage(void)
{
    fputs("usage: dmg07-game ROM SHA256 PLAN FRAMES "
          "RESULT|--show FILE FRAME...\n",
          stderr);
    return 2;
}

int main(int argc, char **argv)
{
    static uint8_t rom[MAX_ROM];
    static sheet out;
    static bench b;
    session s = {0};
    unsigned long frames;
    unsigned port;
    size_t size;
    char text[128], hex[65];
    FILE *file;
    int show, ok;

    if (argc < 6)
        return usage();
    frames = strtoul(argv[4], NULL, 10);
    show = strcmp(argv[5], "--show") == 0;
    if (frames == 0u
        || (show ? argc < 8 || argc - 7 > (int)MAX_SHOWN : argc != 6)
        || (show && !read_frames(&out, argv + 7, (unsigned)argc - 7u, frames)))
        return usage();
    for (port = 0; port < PORTS; port++) {
        rt_script_init(&players[port].script);
        rt_hashes_init(&players[port].hashes);
    }
    if (!read_plan(argv[3]))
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
        fprintf(stderr, "dmg07-game: %s is another ROM: %s\n", argv[1], hex);
        return 2;
    }
    if (show) {
        out.shades = calloc(out.rows, PORTS * PIXELS);
        if (out.shades == NULL)
            return 2;
    }

    bench_init(&b);
    for (port = 0; port < PORTS; port++) {
        gb_callbacks callbacks = {0};

        bench_plug(&b, port, GB_MODEL_DMG_B, rom, size, 300007u * port);
        callbacks.user = &players[port];
        callbacks.vblank = on_vblank;
        gb_set_callbacks(b.gb[port], &callbacks);
        gb_set_framebuffer(b.gb[port], players[port].drawn);
        /* The console is past its handoff, at clock 0. */
        rt_script_resume(&players[port].script, 0u);
    }
    play(&b, &s, &out, frames);
    ok = judge(&b, &s, text, sizeof text);
    printf("%s\n", text);
    if (show) {
        ok = write_sheet(&out, argv[6]) && ok;
    } else {
        ok = strcmp(text, argv[5]) == 0;
        if (!ok)
            printf("expected:\n%s\n", argv[5]);
    }
    free(out.shades);
    bench_free(&b);
    return ok ? 0 : 1;
}
