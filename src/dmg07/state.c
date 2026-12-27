/*
 * state.c - the Four Player Adapter library's save state
 * (include/gb/gb_dmg07.h; docs/research/phase-17.md, D8, "Step 4 as
 * built"), as the link library's (src/link/link.c): a version, then every
 * value of the adapter and its session but the consoles plugged in, each
 * number low byte first.
 */
#include "gb/gb_dmg07.h"

#include <string.h>

#define STATE_VERSION 1u

/* A console passes a pulse by less than one step. The longest is a CGB's
 * general transfer and the instruction after it (src/link/link.c,
 * LONGEST; phase-15.md, "Step 15 as built"). */
#define LONGEST  (4u + 2048u * 2u + 24u)
/* The furthest a pulse is taken to be. The longest wait of the adapter's
 * is 0.03 s. Only a host that plugs port 0 in again and again, before the
 * other consoles have had their turn, puts theirs further off, by 0.02 s
 * each time, so no exact figure bounds it: a second does. */
#define FURTHEST ((uint32_t)GB_CLOCK_HZ)

/* The state's parts, in order. */
enum {
    AT_VERSION,
    AT_PORTS, /* bit n: a console is on port n */
    AT_PHASE,
    AT_POSITION,
    AT_BIT,
    AT_ANSWERED,
    AT_CONNECTED,
    AT_CHANGE,
    AT_NEXT_RATE,
    AT_RATE,
    AT_SIZE,
    AT_IN,
    AT_RUN = AT_IN + GB_DMG07_PORTS,
    AT_RECEIVED = AT_RUN + GB_DMG07_PORTS,
    AT_SENDING = AT_RECEIVED + GB_DMG07_PORTS * GB_DMG07_MAX_BYTES,
    AT_LEFT = AT_SENDING + GB_DMG07_PORTS * GB_DMG07_MAX_BYTES,
    AT_HELD = AT_LEFT + 4 * GB_DMG07_PORTS,
    AT_END = AT_HELD + 4 * GB_DMG07_PORTS
};

_Static_assert(AT_END == GB_DMG07_STATE_SIZE, "the parts fill the state");

static void put32(uint8_t *at, uint32_t value)
{
    unsigned i;

    for (i = 0; i < 4u; i++)
        at[i] = (uint8_t)(value >> (8u * i));
}

static uint32_t get32(const uint8_t *at)
{
    return (uint32_t)at[0] | (uint32_t)at[1] << 8 | (uint32_t)at[2] << 16
           | (uint32_t)at[3] << 24;
}

static unsigned ports_of(const gb_dmg07_t *hub)
{
    unsigned port, ports = 0;

    for (port = 0; port < GB_DMG07_PORTS; port++)
        ports |= hub->console[port] != NULL ? 1u << port : 0u;
    return ports;
}

int gb_dmg07_save_state(const gb_dmg07_t *hub, uint8_t *buffer, size_t size)
{
    unsigned port;

    if (hub == NULL || buffer == NULL || size < GB_DMG07_STATE_SIZE)
        return 0;
    buffer[AT_VERSION] = STATE_VERSION;
    buffer[AT_PORTS] = (uint8_t)ports_of(hub);
    buffer[AT_PHASE] = hub->phase;
    buffer[AT_POSITION] = hub->position;
    buffer[AT_BIT] = hub->bit;
    buffer[AT_ANSWERED] = hub->answered;
    buffer[AT_CONNECTED] = hub->connected;
    buffer[AT_CHANGE] = hub->change;
    buffer[AT_NEXT_RATE] = hub->next_rate;
    buffer[AT_RATE] = hub->rate;
    buffer[AT_SIZE] = hub->size;
    memcpy(buffer + AT_IN, hub->in, sizeof hub->in);
    memcpy(buffer + AT_RUN, hub->run, sizeof hub->run);
    memcpy(buffer + AT_RECEIVED, hub->received, sizeof hub->received);
    memcpy(buffer + AT_SENDING, hub->sending, sizeof hub->sending);
    for (port = 0; port < GB_DMG07_PORTS; port++) {
        /* An empty port has no time of its own: what a console left there
         * is not state. Two's complement, whatever the target's is. */
        int here = hub->console[port] != NULL;

        put32(buffer + AT_LEFT + 4u * port,
              here ? (uint32_t)hub->left[port] : 0u);
        put32(buffer + AT_HELD + 4u * port, here ? hub->held[port] : 0u);
    }
    return 1;
}

/* Whether the adapter ever holds the values of a state's first part. The
 * phases are those of dmg07.c: the ping, its $CC, the transmission and its
 * $FF. The first two have packets of four bytes. */
static int adapter_holds(const uint8_t *s)
{
    static const uint8_t change[4] = {1, 0, 2, 0}; /* the most, by phase */
    unsigned size = s[AT_SIZE];

    return s[AT_PHASE] < 4u && size >= 1u && size <= GB_DMG07_MAX_BYTES
           && s[AT_POSITION] < 4u * (s[AT_PHASE] < 2u ? 1u : size)
           && s[AT_BIT] < 8u && s[AT_ANSWERED] < 16u && s[AT_CONNECTED] < 16u
           && s[AT_CHANGE] <= change[s[AT_PHASE]];
}

int gb_dmg07_load_state(gb_dmg07_t *hub, const uint8_t *buffer, size_t size)
{
    int32_t left[GB_DMG07_PORTS];
    uint32_t held[GB_DMG07_PORTS];
    unsigned port, waits = 0;

    if (hub == NULL || buffer == NULL || size != GB_DMG07_STATE_SIZE
        || buffer[AT_VERSION] != STATE_VERSION
        || buffer[AT_PORTS] != ports_of(hub) || !adapter_holds(buffer))
        return 0;
    for (port = 0; port < GB_DMG07_PORTS; port++) {
        uint32_t ahead = get32(buffer + AT_LEFT + 4u * port);
        uint32_t past = 0u - ahead; /* of a console past the pulse */

        held[port] = get32(buffer + AT_HELD + 4u * port);
        if ((ahead > FURTHEST && past >= LONGEST)
            || held[port] >= GB_CLOCKS_PER_FRAME
            || held[port] % GB_DMG07_HELD_CLOCKS != 0u
            || (hub->console[port] == NULL && (ahead | held[port]) != 0u))
            return 0;
        left[port] = ahead <= FURTHEST ? (int32_t)ahead : -(int32_t)past;
        waits |= left[port] > 0 ? 1u : 0u;
    }
    /* Once every console has reached a pulse it is given at once. */
    if (buffer[AT_PORTS] != 0u && !waits)
        return 0;
    hub->phase = buffer[AT_PHASE];
    hub->position = buffer[AT_POSITION];
    hub->bit = buffer[AT_BIT];
    hub->answered = buffer[AT_ANSWERED];
    hub->connected = buffer[AT_CONNECTED];
    hub->change = buffer[AT_CHANGE];
    hub->next_rate = buffer[AT_NEXT_RATE];
    hub->rate = buffer[AT_RATE];
    hub->size = buffer[AT_SIZE];
    memcpy(hub->in, buffer + AT_IN, sizeof hub->in);
    memcpy(hub->run, buffer + AT_RUN, sizeof hub->run);
    memcpy(hub->received, buffer + AT_RECEIVED, sizeof hub->received);
    memcpy(hub->sending, buffer + AT_SENDING, sizeof hub->sending);
    memcpy(hub->left, left, sizeof hub->left);
    memcpy(hub->held, held, sizeof hub->held);
    return 1;
}
