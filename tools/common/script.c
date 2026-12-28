/*
 * script.c - the input script of the test benches. See script.h.
 */
#include "script.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* In GB_BUTTON_* bit order (gb/gb.h), which is SameBoy's GB_key_t order. */
static const char *const button_names[8] = {"right", "left", "up",     "down",
                                            "a",     "b",    "select", "start"};

void rt_script_init(rt_script *s)
{
    memset(s, 0, sizeof *s);
}

/* Copies the field of text up to the next ':' (or the end) into out. */
static const char *field(const char *text, char *out, size_t size)
{
    size_t n = 0;

    while (text[n] != '\0' && text[n] != ':')
        n++;
    if (n == 0 || n >= size)
        return NULL;
    memcpy(out, text, n);
    out[n] = '\0';
    return text + n;
}

static int parse_when(const char *when, rt_input *in)
{
    char *end;
    unsigned long long v;

    if (strcmp(when, "ld-b-b") == 0) {
        in->trigger = RT_TRIGGER_LD_B_B;
        return 1;
    }
    if (strcmp(when, "ld-c-c") == 0) {
        in->trigger = RT_TRIGGER_LD_C_C;
        return 1;
    }
    if (*when < '0' || *when > '9')
        return 0;
    errno = 0;
    v = strtoull(when, &end, 10);
    if (*end != '\0' || errno == ERANGE)
        return 0;
    in->trigger = RT_TRIGGER_CLOCK;
    in->clock = (uint64_t)v;
    return 1;
}

int rt_script_add(rt_script *s, const char *text)
{
    char when[24], button[8], action[8];
    rt_input in;
    unsigned i;

    memset(&in, 0, sizeof in);
    if (s->count == RT_SCRIPT_MAX)
        return 0;
    text = field(text, when, sizeof when);
    if (text == NULL || *text != ':')
        return 0;
    text = field(text + 1, button, sizeof button);
    if (text == NULL || *text != ':')
        return 0;
    text = field(text + 1, action, sizeof action);
    if (text == NULL || *text != '\0' || !parse_when(when, &in))
        return 0;

    for (i = 0; i < 8u; i++)
        if (strcmp(button, button_names[i]) == 0)
            break;
    if (i == 8u)
        return 0;
    in.button = (uint8_t)i;
    if (strcmp(action, "press") == 0)
        in.press = 1u;
    else if (strcmp(action, "release") != 0)
        return 0;
    in.state = RT_INPUT_WAITING;
    s->inputs[s->count++] = in;
    s->rescan = 1;
    return 1;
}

static int add_at(rt_script *s, unsigned long frame, const char *button,
                  const char *action)
{
    char text[64];

    (void)snprintf(text, sizeof text, "%llu:%s:%s",
                   (unsigned long long)frame * RT_SCRIPT_FRAME, button, action);
    return rt_script_add(s, text);
}

int rt_script_add_presses(rt_script *s, const char *line)
{
    unsigned long first, last, every, hold, frame;
    char button[8], more;

    if (sscanf(line, "%lu %lu %lu %7s %lu %c", &first, &last, &every, button,
               &hold, &more)
            != 5
        || every == 0u || hold == 0u || last < first)
        return 0;
    for (frame = first; frame <= last; frame += every) {
        if (!add_at(s, frame, button, "press")
            || !add_at(s, frame + hold, button, "release"))
            return 0;
    }
    return 1;
}

void rt_script_resume(rt_script *s, uint64_t origin)
{
    s->handed_off = 1;
    s->origin = origin;
    s->rescan = 1;
}

uint8_t rt_script_host_lines(uint8_t pressed, uint8_t joyp)
{
    unsigned low = 0u;

    if (!(joyp & 0x10u)) /* the d-pad */
        low |= pressed & 0x0Fu;
    if (!(joyp & 0x20u)) /* A, B, Select, Start */
        low |= (unsigned)pressed >> 4;
    return (uint8_t)(~low & 0x0Fu);
}

int rt_script_boundary(rt_script *s, uint16_t pc, uint64_t clock)
{
    uint8_t before = s->pressed;
    size_t i;

    if (!s->handed_off) {
        if (pc != RT_SCRIPT_HANDOFF_PC)
            return 0;
        s->handed_off = 1;
        s->origin = clock;
        s->rescan = 1;
    }
    /* Nothing fired and no clock input is due: nothing lands here. */
    if (!s->rescan && clock - s->origin < s->next_due)
        return 0;
    s->rescan = 0;
    s->next_due = UINT64_MAX;
    for (i = 0; i < s->count; i++) {
        rt_input *in = &s->inputs[i];
        uint8_t bit = (uint8_t)(1u << in->button);

        if (in->state == RT_INPUT_DONE)
            continue;
        if (in->state != RT_INPUT_FIRED
            && !(in->trigger == RT_TRIGGER_CLOCK
                 && clock - s->origin >= in->clock)) {
            if (in->trigger == RT_TRIGGER_CLOCK && in->clock < s->next_due)
                s->next_due = in->clock;
            continue;
        }
        if (in->press)
            s->pressed = (uint8_t)(s->pressed | bit);
        else
            s->pressed = (uint8_t)(s->pressed & ~bit);
        in->state = RT_INPUT_DONE;
    }
    return s->pressed != before;
}

void rt_script_fetched(rt_script *s, uint8_t opcode)
{
    rt_trigger trigger;
    size_t i;

    if (!s->handed_off)
        return;
    if (opcode == RT_OPCODE_LD_B_B)
        trigger = RT_TRIGGER_LD_B_B;
    else if (opcode == RT_OPCODE_LD_C_C)
        trigger = RT_TRIGGER_LD_C_C;
    else
        return;
    for (i = 0; i < s->count; i++) {
        rt_input *in = &s->inputs[i];
        if (in->trigger == trigger && in->state == RT_INPUT_WAITING) {
            in->state = RT_INPUT_FIRED;
            s->rescan = 1;
            return;
        }
    }
}
