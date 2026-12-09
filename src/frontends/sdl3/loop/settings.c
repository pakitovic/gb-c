/*
 * settings.c - the settings file's lines (settings.h;
 * docs/research/phase-9.md, P8, D13).
 */
#include "settings.h"

#include <limits.h>
#include <stdio.h>
#include <string.h>

void gbf_settings_init(gbf_settings *s)
{
    s->count = 0;
}

static int is_blank(char c)
{
    return c == ' ' || c == '\t' || c == '\r';
}

/* Copies [begin, end) trimmed into out (size bytes); 0 when too long. */
static int copy_trimmed(char *out, size_t size, const char *begin,
                        const char *end)
{
    size_t n;

    while (begin < end && is_blank(*begin))
        begin++;
    while (end > begin && is_blank(end[-1]))
        end--;
    n = (size_t)(end - begin);
    if (n >= size)
        return 0;
    memcpy(out, begin, n);
    out[n] = '\0';
    return 1;
}

static int find(const gbf_settings *s, const char *key, size_t *at)
{
    size_t i;

    for (i = 0; i < s->count; i++) {
        if (s->line[i].key[0] != '\0' && strcmp(s->line[i].key, key) == 0) {
            *at = i;
            return 1;
        }
    }
    return 0;
}

/* Stores the line; 0 when it is dropped. */
static int parse_line(gbf_settings *s, const char *begin, const char *end)
{
    gbf_settings_line *l = &s->line[s->count];
    const char *p = begin, *eq;
    size_t at;

    while (p < end && is_blank(*p))
        p++;
    if (p == end || *p == '#') {
        /* A comment or a blank line, kept as written. */
        l->key[0] = '\0';
        if (!copy_trimmed(l->value, sizeof l->value, begin, end))
            return 0;
        s->count++;
        return 1;
    }
    eq = memchr(p, '=', (size_t)(end - p));
    if (eq == NULL || !copy_trimmed(l->key, sizeof l->key, p, eq)
        || l->key[0] == '\0'
        || !copy_trimmed(l->value, sizeof l->value, eq + 1, end))
        return 0;
    if (find(s, l->key, &at))
        return 0; /* the first value wins */
    s->count++;
    return 1;
}

size_t gbf_settings_parse(gbf_settings *s, const char *text, size_t length)
{
    const char *p = text, *end = text + length;
    size_t dropped = 0;

    s->count = 0;
    while (p < end) {
        const char *nl = memchr(p, '\n', (size_t)(end - p));
        const char *stop = nl != NULL ? nl : end;

        if (s->count == GBF_SETTINGS_LINES || !parse_line(s, p, stop))
            dropped++;
        p = nl != NULL ? nl + 1 : end;
    }
    return dropped;
}

size_t gbf_settings_format(const gbf_settings *s, char *out, size_t capacity)
{
    size_t used = 0, i;

    for (i = 0; i < s->count; i++) {
        const gbf_settings_line *l = &s->line[i];
        size_t room = capacity - used;
        int n;

        if (l->key[0] == '\0')
            n = snprintf(out + used, room, "%s\n", l->value);
        else
            n = snprintf(out + used, room, "%s = %s\n", l->key, l->value);
        if (n < 0 || (size_t)n >= room)
            return 0;
        used += (size_t)n;
    }
    return used;
}

const char *gbf_settings_get(const gbf_settings *s, const char *key)
{
    size_t at;

    return find(s, key, &at) ? s->line[at].value : NULL;
}

/* Text a line keeps as it is: no line break, which would split the line,
 * and no blank at either end, which reading trims. */
static int storable(const char *text)
{
    size_t n = strlen(text);

    if (strpbrk(text, "\n\r") != NULL)
        return 0;
    return n == 0u || (!is_blank(text[0]) && !is_blank(text[n - 1u]));
}

int gbf_settings_set(gbf_settings *s, const char *key, const char *value)
{
    size_t at;
    size_t key_len = strlen(key), value_len = strlen(value);

    if (key_len == 0 || key_len >= GBF_SETTINGS_KEY
        || value_len >= GBF_SETTINGS_VALUE || strchr(key, '=') != NULL
        || key[0] == '#' || !storable(key) || !storable(value))
        return -1;
    if (!find(s, key, &at)) {
        if (s->count == GBF_SETTINGS_LINES)
            return -1;
        at = s->count++;
        memcpy(s->line[at].key, key, key_len + 1u);
    }
    memcpy(s->line[at].value, value, value_len + 1u);
    return 0;
}

void gbf_settings_remove(gbf_settings *s, const char *key)
{
    size_t at;

    while (find(s, key, &at)) {
        memmove(&s->line[at], &s->line[at + 1u],
                (s->count - at - 1u) * sizeof s->line[0]);
        s->count--;
    }
}

long gbf_settings_get_int(const gbf_settings *s, const char *key, long fallback,
                          long min, long max)
{
    const char *v = gbf_settings_get(s, key);
    long n = 0;
    int negative = 0, digits = 0;

    if (v == NULL)
        return fallback;
    if (*v == '-') {
        negative = 1;
        v++;
    }
    for (; *v >= '0' && *v <= '9'; v++, digits++) {
        if (n > (LONG_MAX - 9) / 10)
            return fallback; /* would overflow */
        n = n * 10 + (*v - '0');
    }
    if (*v != '\0' || digits == 0)
        return fallback;
    if (negative)
        n = -n;
    return n < min || n > max ? fallback : n;
}

int gbf_settings_set_int(gbf_settings *s, const char *key, long value)
{
    char text[24];

    (void)snprintf(text, sizeof text, "%ld", value);
    return gbf_settings_set(s, key, text);
}

static void recent_key(char *key, unsigned n)
{
    (void)snprintf(key, GBF_SETTINGS_KEY, "recent.%u", n);
}

const char *gbf_settings_recent(const gbf_settings *s, unsigned n)
{
    char key[GBF_SETTINGS_KEY];

    recent_key(key, n);
    return gbf_settings_get(s, key);
}

int gbf_settings_push_recent(gbf_settings *s, const char *path)
{
    char list[GBF_SETTINGS_RECENT][GBF_SETTINGS_VALUE];
    char key[GBF_SETTINGS_KEY];
    unsigned kept = 0, n;

    if (strlen(path) >= GBF_SETTINGS_VALUE)
        return -1;
    memcpy(list[kept++], path, strlen(path) + 1u);
    for (n = 1; n <= GBF_SETTINGS_RECENT; n++) {
        const char *old = gbf_settings_recent(s, n);

        if (old != NULL && strcmp(old, path) != 0 && kept < GBF_SETTINGS_RECENT)
            memcpy(list[kept++], old, strlen(old) + 1u);
        recent_key(key, n);
        gbf_settings_remove(s, key);
    }
    for (n = 0; n < kept; n++) {
        recent_key(key, n + 1u);
        if (gbf_settings_set(s, key, list[n]) != 0)
            return -1;
    }
    return 0;
}
