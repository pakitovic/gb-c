/*
 * dmg07.c - the Four Player Adapter library: the adapter and the session
 * of its consoles. See include/gb/gb_dmg07.h; docs/research/phase-17.md,
 * M4-M7, D3-D6, "Step 2 as built".
 *
 * SameBoy has no adapter. The protocol is Pan Docs' ("4-Player Adapter"),
 * and where it differs from the four captures of a real one (bbbbbr,
 * gbdk-gb-4-player, 44296d1), the captures win (D4). "Measured" below is
 * what they show; they have one console, on port 0. What they do not show
 * is marked "unmeasured" (D5).
 */
#include "gb/gb_dmg07.h"

#include <stddef.h>
#include <string.h>

enum {
    PHASE_PING,         /* $FE and three status bytes */
    PHASE_START,        /* $CC: the transmission comes next */
    PHASE_TRANSMISSION, /* what the four sent in the packet before */
    PHASE_RESTART       /* $FF: the ping comes next */
};

#define PING_BYTES  4u
#define PING_HEADER 0xFEu
#define PING_ANSWER 0x88u
#define ASK_START   0xAAu /* three, in a ping packet's three last replies */
#define SAY_START   0xCCu
#define ASK_RESTART 0xFFu /* three in a row, in the transmission */
#define SAY_RESTART 0xFFu
#define ASK_LENGTH  3u

/* The adapter's times, in clocks (M4, M6). A step runs from a byte's
 * first pulse to the next byte's; a packet lasts at least its floor. */
#define BIT_CLOCKS     67    /* 15.96 us */
#define PING_STEP      6497  /* 1.549 ms */
#define STEP           4203  /* 1.002 ms, and for each unit of the rate's */
#define STEP_PER_UNIT  441   /* high half 0.105 ms more */
#define FLOOR          71270 /* 16.992 ms, and for each unit of the */
#define FLOOR_PER_UNIT 4184  /* rate's low half 0.998 ms more */
#define TAIL           1611  /* 0.384 ms, after a packet past its floor */

/* Every console but the SGB has the connector (phase-14.md, D8). The
 * adapter is wired and knows no models; the later consoles take a plug of
 * another shape (Pan Docs). */
static int has_port(const gb_core_t *gb)
{
    gb_model model = gb_get_model(gb);

    return model != GB_MODEL_SGB_NTSC && model != GB_MODEL_SGB_PAL;
}

/* --- The adapter ---------------------------------------------------------- */

/* The adapter as it wakes: the ping, nobody connected, and the rate and
 * size of its first packets, $00 and 1 (the size unmeasured). */
static void switch_on(gb_dmg07_t *hub)
{
    memset(hub->in, 0, sizeof hub->in);
    memset(hub->received, 0, sizeof hub->received);
    memset(hub->sending, 0, sizeof hub->sending);
    memset(hub->run, 0, sizeof hub->run);
    hub->phase = PHASE_PING;
    hub->position = hub->bit = 0u;
    hub->answered = hub->connected = hub->change = 0u;
    hub->next_rate = hub->rate = 0u;
    hub->size = 1u;
}

/* The byte in progress on port's data in line. Every console gets the
 * same one, but for the number of its port in the ping. */
static unsigned byte_out(const gb_dmg07_t *hub, unsigned port)
{
    const uint8_t *block;

    switch (hub->phase) {
    case PHASE_PING:
        if (hub->position == 0u)
            return PING_HEADER;
        return (unsigned)hub->connected << 4 | (port + 1u);
    case PHASE_START:
        return SAY_START;
    case PHASE_TRANSMISSION:
        block = hub->sending[hub->position / hub->size];
        return block[hub->position % hub->size];
    default:
        return SAY_RESTART;
    }
}

/* Whether port may ask for the other phase: any connected console may,
 * once port 0's is (bbbbbr's hardware notes). The captures' evidence is
 * mixed: the $FF of their port 3, never connected, return the adapter
 * seldom, not never (D5). */
static int may_ask(const gb_dmg07_t *hub, unsigned port)
{
    return (hub->connected >> port & 1u) && (hub->connected & 1u);
}

/* A reply to the ping. It answers the byte before it, so the first reply
 * of a packet, the size, belongs to the packet before. Two $88 connect a
 * port, and the last status byte of the same packet shows it. Port 0's
 * rate and size count (the others' unmeasured) once it is connected: a
 * rate of $00 leaves the one there was, and so does a size out of 1 to 4
 * (unmeasured). An $AA in the place of the second $88 begins a request and
 * does not drop the port: Faceball 2000 always asks from there on, and
 * waits for $CC (inferred; phase-17.md, "Step 7 as built"). */
static void take_ping(gb_dmg07_t *hub, unsigned port, unsigned reply)
{
    unsigned mask = 1u << port;
    int sets = port == 0u && (hub->connected & 1u);

    switch (hub->position) {
    case 0:
        if (sets && reply >= 1u && reply <= GB_DMG07_MAX_BYTES)
            hub->size = (uint8_t)reply;
        hub->run[port] = 0u;
        return;
    case 1:
        if (reply == PING_ANSWER)
            hub->answered = (uint8_t)(hub->answered | mask);
        break;
    case 2:
        if (reply == PING_ANSWER)
            hub->connected = (uint8_t)(hub->connected | (hub->answered & mask));
        else if (reply != ASK_START || !(hub->connected & mask))
            hub->answered = (uint8_t)(hub->answered & ~mask);
        break;
    default:
        if (sets && reply != 0u)
            hub->next_rate = (uint8_t)reply;
        break;
    }
    if (reply == ASK_START && ++hub->run[port] == ASK_LENGTH
        && may_ask(hub, port))
        hub->change = 1u;
}

/* A reply in the transmission. Replies 1 to SIZE are the console's data,
 * which the next packet carries. A request is complete at the third $FF of a
 * run, and at no later one. If that is data, it is in the buffer with it
 * and is seen when that packet has gone out; if not, as this one ends. So
 * with $FF from reply 1 on, a size of 1 or 2 changes at once and one of 3
 * or 4 a packet later (measured; the reason is inferred, O1). */
static void take_transmission(gb_dmg07_t *hub, unsigned port, unsigned reply)
{
    int data = hub->position >= 1u && hub->position <= hub->size;

    if (reply != ASK_RESTART)
        hub->run[port] = 0u;
    else if (++hub->run[port] == ASK_LENGTH && (hub->change == 0u || !data)
             && may_ask(hub, port))
        hub->change = data ? 2u : 1u;
}

/* The end of a byte: what each port replied to the one before. Both phases
 * fill the four-byte buffer with replies 1 to 4, the ping's fourth being
 * the next packet's first. The rate has its place there, so the $FF that
 * ask for the ping leave $FF in port 0's, and a console that then sends a
 * rate of $00 gets that one: 32 ms (measured, O2). */
static void take(gb_dmg07_t *hub)
{
    unsigned slot = (hub->position + PING_BYTES - 1u) % PING_BYTES;
    int pings = hub->phase == PHASE_PING;
    unsigned port;

    if (hub->phase == PHASE_START || hub->phase == PHASE_RESTART)
        return;
    for (port = 0; port < GB_DMG07_PORTS; port++) {
        if (pings || (hub->position >= 1u && hub->position <= PING_BYTES))
            hub->received[port][slot] = hub->in[port];
        if (pings)
            take_ping(hub, port, hub->in[port]);
        else
            take_transmission(hub, port, hub->in[port]);
    }
    if (!pings && hub->position == PING_BYTES - 1u)
        hub->next_rate = hub->in[0];
}

/* The end of a packet: which one comes next. */
static void end_packet(gb_dmg07_t *hub)
{
    int changes = hub->change == 1u;

    if (hub->change != 0u)
        hub->change--;
    if (hub->phase == PHASE_RESTART) {
        hub->connected = hub->answered = 0u;
        hub->phase = PHASE_PING;
    } else if (changes) {
        hub->phase = hub->phase == PHASE_PING ? PHASE_START : PHASE_RESTART;
    } else if (hub->phase == PHASE_PING) {
        /* A console that did not answer is no longer there (Pan Docs says
         * only that its bit is unset; the moment is unmeasured). */
        hub->connected = hub->answered;
        hub->answered = 0u;
        hub->rate = hub->next_rate;
    } else {
        /* The first packet carries what the ping left in the buffer
         * (measured: AA AA AA and the size, for port 0). */
        memcpy(hub->sending, hub->received, sizeof hub->sending);
        if (hub->phase == PHASE_START)
            memset(hub->run, 0, sizeof hub->run);
        hub->phase = PHASE_TRANSMISSION;
    }
}

/* Ends the byte in progress; the clocks from its first pulse to the next
 * byte's. The indicator of the return to the ping is a whole packet, not
 * four bytes (measured). */
static int32_t end_byte(gb_dmg07_t *hub)
{
    int32_t bytes = PING_BYTES, step = PING_STEP;
    int32_t period = FLOOR + (hub->rate & 15) * FLOOR_PER_UNIT;

    if (hub->phase == PHASE_TRANSMISSION || hub->phase == PHASE_RESTART) {
        bytes = (int32_t)GB_DMG07_PORTS * hub->size;
        step = STEP + (hub->rate >> 4) * STEP_PER_UNIT;
        if (period < bytes * step + TAIL)
            period = bytes * step + TAIL;
    }
    take(hub);
    if (++hub->position < bytes)
        return step;
    hub->position = 0u;
    end_packet(hub);
    return period - (bytes - 1) * step;
}

/* The bit on the data out line of a port's console. An empty port sends
 * zeros (D5; the captures' empty port 3 floats), and so does a console
 * that is not waiting for the adapter. gb_serial_out() answers 1 for one
 * on its own clock, a cable's rule; here nobody reads that console. */
static unsigned bit_in(const gb_core_t *gb)
{
    if (gb == NULL || (gb_peek(gb, 0xFF02u) & 1u))
        return 0u;
    return (unsigned)gb_serial_out(gb);
}

/* One pulse on the four ports, most significant bit first; the clocks to
 * the next. */
static int32_t pulse(gb_dmg07_t *hub)
{
    unsigned port;

    for (port = 0; port < GB_DMG07_PORTS; port++) {
        gb_core_t *gb = hub->console[port];

        hub->in[port] = (uint8_t)(hub->in[port] << 1 | bit_in(gb));
        if (gb != NULL)
            gb_serial_clock(gb,
                            (int)(byte_out(hub, port) >> (7u - hub->bit) & 1u));
    }
    if (++hub->bit < 8u)
        return BIT_CLOCKS;
    hub->bit = 0u;
    return end_byte(hub) - 7 * BIT_CLOCKS;
}

/* --- The session (D3) ----------------------------------------------------- */

/* Puts the next pulse clocks further on for every console, and returns
 * whether there is one. An empty port has no time of its own. */
static int postpone(gb_dmg07_t *hub, int32_t clocks)
{
    unsigned port;
    int any = 0;

    for (port = 0; port < GB_DMG07_PORTS; port++) {
        if (hub->console[port] == NULL)
            continue;
        hub->left[port] += clocks;
        any = 1;
    }
    return any;
}

/* Gives every pulse that all the consoles have reached. An adapter with
 * nothing on port 0 has no power: the time passes with no pulse. */
static void pulse_reached(gb_dmg07_t *hub)
{
    while (gb_dmg07_next(hub) == GB_DMG07_PORTS
           && postpone(hub, hub->console[0] != NULL ? pulse(hub) : FLOOR))
        continue;
}

void gb_dmg07_init(gb_dmg07_t *hub)
{
    unsigned port;

    for (port = 0; port < GB_DMG07_PORTS; port++) {
        hub->console[port] = NULL;
        hub->left[port] = 0;
        hub->held[port] = 0u;
    }
    switch_on(hub);
}

gb_status gb_dmg07_plug(gb_dmg07_t *hub, unsigned port, gb_core_t *gb)
{
    int32_t left = FLOOR;
    unsigned other;

    if (hub == NULL || port >= GB_DMG07_PORTS)
        return GB_ERR_INVALID_ARGUMENT;
    /* A console that arrives stands where the first of the others does. */
    for (other = GB_DMG07_PORTS; other-- > 0u;) {
        if (hub->console[other] == NULL)
            continue;
        if (hub->console[other] == gb && other != port)
            return GB_ERR_INVALID_ARGUMENT;
        left = hub->left[other];
    }
    if (gb != NULL && !has_port(gb))
        return GB_ERR_UNSUPPORTED;
    if (hub->console[port] == NULL)
        hub->left[port] = left;
    hub->console[port] = gb;
    hub->held[port] = 0u;
    if (port == 0u && gb != NULL) {
        /* The first pulse comes a packet's floor after the power
         * (unmeasured). */
        switch_on(hub);
        (void)postpone(hub, FLOOR - hub->left[0]);
    }
    pulse_reached(hub);
    return GB_OK;
}

unsigned gb_dmg07_next(const gb_dmg07_t *hub)
{
    unsigned port = 0;

    while (port < GB_DMG07_PORTS
           && (hub->console[port] == NULL || hub->left[port] <= 0))
        port++;
    return port;
}

uint32_t gb_dmg07_step(gb_dmg07_t *hub)
{
    unsigned port = gb_dmg07_next(hub);
    uint32_t clocks;

    if (port == GB_DMG07_PORTS)
        return 0u;
    clocks = gb_step(hub->console[port]);
    hub->left[port] -= (int32_t)clocks;
    pulse_reached(hub);
    return clocks;
}

_Static_assert(GB_CLOCKS_PER_FRAME % GB_DMG07_HELD_CLOCKS == 0u,
               "a frame is a whole number of held turns");

int gb_dmg07_hold(gb_dmg07_t *hub)
{
    unsigned port = gb_dmg07_next(hub);

    if (port == GB_DMG07_PORTS)
        return 0;
    hub->left[port] -= (int32_t)GB_DMG07_HELD_CLOCKS;
    hub->held[port] =
        (hub->held[port] + GB_DMG07_HELD_CLOCKS) % GB_CLOCKS_PER_FRAME;
    pulse_reached(hub);
    return hub->held[port] == 0u;
}
