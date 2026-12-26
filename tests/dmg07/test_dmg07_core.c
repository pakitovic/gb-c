/*
 * The Four Player Adapter library with real cores: what its pulses do at
 * the link port of a console that runs a program (include/gb/gb_dmg07.h;
 * docs/research/phase-17.md, D3, D5, D6). The adapter's own rules are in
 * test_dmg07.c, over fake consoles.
 */
#include "gb/gb_dmg07.h"

#include <stdlib.h>
#include <string.h>

#include "gbt.h"

#define ROM_SIZE 0x8000u

/* A ping packet at rate $00: 16.992 ms. */
#define PACKET 71270u

typedef struct console {
    void *memory;
    gb_core_t *gb;
    uint8_t rom[ROM_SIZE];
} console;

/* Replies $88 for ever: SB = $88, SC = $80, wait for SC bit 7 to clear,
 * B = SB. The rate is $88 too, and as a size it does not count. */
static const uint8_t answers[] = {
    0x3E, 0x88, 0xE0, 0x01, 0x3E, 0x80, 0xE0, 0x02, /* arm */
    0xF0, 0x02, 0x07, 0x38, 0xFB,                   /* wait */
    0xF0, 0x01, 0x47, 0x18, 0xEE,                   /* keep it, again */
};

/* The same reply, but each byte on the console's own clock. */
static const uint8_t clocks_itself[] = {
    0x3E, 0x88, 0xE0, 0x01, 0x3E, 0x81, 0xE0, 0x02, 0xF0,
    0x02, 0x07, 0x38, 0xFB, 0xF0, 0x01, 0x47, 0x18, 0xEE,
};

/* Arms one byte and stops. */
static const uint8_t stops[] = {
    0x3E, 0x88, 0xE0, 0x01, 0x3E, 0x80, 0xE0, 0x02, 0x10, 0x00, 0x76,
};

static void console_new(console *c, gb_model model, const uint8_t *code,
                        size_t length)
{
    memset(c->rom, 0x76, sizeof c->rom);
    memset(c->rom + 0x0104, 0x00, 0x4C);
    /* JP $0150: the program is longer than the entry point's room. */
    c->rom[0x0100] = 0xC3;
    c->rom[0x0101] = 0x50;
    c->rom[0x0102] = 0x01;
    memcpy(c->rom + 0x0150, code, length);
    c->memory = malloc(gb_core_size());
    if (c->memory == NULL
        || gb_init(c->memory, gb_core_size(), model, &c->gb) != GB_OK
        || gb_load_rom(c->gb, c->rom, sizeof c->rom) != GB_OK)
        abort();
    gb_reset(c->gb);
}

/* Runs the session until the console on port 0 has run clocks more. */
static void run(gb_dmg07_t *hub, const console *first, uint64_t clocks)
{
    uint64_t end = gb_clock_count(first->gb) + clocks;

    while (gb_clock_count(first->gb) < end)
        (void)gb_dmg07_step(hub);
}

static uint8_t reg_b(const console *c)
{
    gb_cpu_regs regs;

    gb_get_cpu_regs(c->gb, &regs);
    return regs.b;
}

/* Runs until the console has just read a byte that is not the header, and
 * returns it. */
static uint8_t status(gb_dmg07_t *hub, const console *first, const console *c)
{
    unsigned i;

    for (i = 0; i < 64u && (reg_b(c) == 0xFEu || i == 0u); i++)
        run(hub, first, 6000u);
    return reg_b(c);
}

/* Four consoles of different models, started apart, connect and each one
 * reads its own number and the four bits. */
static void test_four_consoles_connect(gbt_ctx *t)
{
    static const gb_model model[4] = {GB_MODEL_DMG_B, GB_MODEL_MGB,
                                      GB_MODEL_CGB_E, GB_MODEL_AGB_A};
    static console c[4];
    gb_dmg07_t hub;
    unsigned i, n;

    gb_dmg07_init(&hub);
    for (i = 0; i < 4u; i++) {
        console_new(&c[i], model[i], answers, sizeof answers);
        for (n = 0; n < 1000u * i; n++)
            (void)gb_step(c[i].gb);
        GBT_CHECK(t, gb_dmg07_plug(&hub, i, c[i].gb) == GB_OK);
    }
    run(&hub, &c[0], 4u * PACKET);
    for (i = 0; i < 4u; i++)
        GBT_CHECK(t, status(&hub, &c[0], &c[i]) == (0xF0u | (i + 1u)));
    for (i = 0; i < 4u; i++)
        free(c[i].memory);
}

/* A console on its own clock is not heard, and the adapter's pulses do
 * not reach it: it reads the ones of a line that nobody drives. */
static void test_a_console_on_its_own_clock_is_not_heard(gbt_ctx *t)
{
    static console first, second;
    gb_dmg07_t hub;

    console_new(&first, GB_MODEL_DMG_B, answers, sizeof answers);
    console_new(&second, GB_MODEL_DMG_B, clocks_itself, sizeof clocks_itself);
    gb_dmg07_init(&hub);
    GBT_CHECK(t, gb_dmg07_plug(&hub, 0u, first.gb) == GB_OK);
    GBT_CHECK(t, gb_dmg07_plug(&hub, 1u, second.gb) == GB_OK);
    run(&hub, &first, 6u * PACKET);
    GBT_CHECK(t, status(&hub, &first, &first) == 0x11u);
    GBT_CHECK(t, reg_b(&second) == 0xFFu);
    free(first.memory);
    free(second.memory);
}

/* A console in STOP takes the byte it had armed, since the clock is not
 * its own (phase-14.md, M8), and then answers no more. */
static void test_a_console_in_stop_takes_its_byte(gbt_ctx *t)
{
    static console first, second;
    gb_dmg07_t hub;

    console_new(&first, GB_MODEL_DMG_B, answers, sizeof answers);
    console_new(&second, GB_MODEL_DMG_B, stops, sizeof stops);
    gb_dmg07_init(&hub);
    GBT_CHECK(t, gb_dmg07_plug(&hub, 0u, first.gb) == GB_OK);
    GBT_CHECK(t, gb_dmg07_plug(&hub, 1u, second.gb) == GB_OK);
    run(&hub, &first, 4u * PACKET);
    GBT_CHECK(t, gb_peek(second.gb, 0xFF01u) == 0xFEu);
    GBT_CHECK(t, gb_peek(second.gb, 0xFF02u) == 0x7Eu);
    GBT_CHECK(t, status(&hub, &first, &first) == 0x11u);
    free(first.memory);
    free(second.memory);
}

/* The console on port 0 is reset and plugged in again: the adapter starts
 * afresh, the other console connects again, and none stands more than an
 * instruction past a pulse the others wait for. */
static void test_the_first_console_is_reset(gbt_ctx *t)
{
    static console first, second;
    gb_dmg07_t hub;
    unsigned i;

    console_new(&first, GB_MODEL_DMG_B, answers, sizeof answers);
    console_new(&second, GB_MODEL_DMG_B, answers, sizeof answers);
    gb_dmg07_init(&hub);
    GBT_CHECK(t, gb_dmg07_plug(&hub, 0u, first.gb) == GB_OK);
    GBT_CHECK(t, gb_dmg07_plug(&hub, 1u, second.gb) == GB_OK);
    run(&hub, &first, 3u * PACKET);
    GBT_CHECK(t, status(&hub, &first, &second) == 0x32u);
    gb_reset(first.gb);
    GBT_CHECK(t, gb_dmg07_plug(&hub, 0u, first.gb) == GB_OK);
    GBT_CHECK(t, hub.connected == 0u);
    for (i = 0; i < 100000u; i++) {
        (void)gb_dmg07_step(&hub);
        GBT_CHECK(t, hub.left[0] > -24 && hub.left[1] > -24);
    }
    GBT_CHECK(t, status(&hub, &first, &second) == 0x32u);
    free(first.memory);
    free(second.memory);
}

int main(void)
{
    static const gbt_case cases[] = {
        {"four consoles connect", test_four_consoles_connect},
        {"a console on its own clock is not heard",
         test_a_console_on_its_own_clock_is_not_heard},
        {"a console in STOP takes its byte",
         test_a_console_in_stop_takes_its_byte},
        {"the first console is reset", test_the_first_console_is_reset},
    };

    return gbt_run(cases, GBT_COUNT(cases));
}
