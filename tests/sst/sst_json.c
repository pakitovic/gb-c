#include "sst_json.h"

void sst_json_init(sst_json *j, const char *text, size_t len)
{
    j->begin = text;
    j->pos = text;
    j->end = text + len;
    j->error = NULL;
    j->error_pos = NULL;
}

int sst_json_ok(const sst_json *j)
{
    return j->error == NULL;
}

int sst_json_fail(sst_json *j, const char *message)
{
    if (j->error == NULL) {
        j->error = message;
        j->error_pos = j->pos;
    }
    return 0;
}

static int is_blank(char c)
{
    return c == ' ' || c == '\t' || c == '\n' || c == '\r';
}

static int is_digit(char c)
{
    return c >= '0' && c <= '9';
}

static void skip_blanks(sst_json *j)
{
    while (j->pos < j->end && is_blank(*j->pos))
        j->pos++;
}

int sst_json_peek(sst_json *j)
{
    if (j->error != NULL)
        return 0;
    skip_blanks(j);
    return j->pos < j->end ? (unsigned char)*j->pos : 0;
}

int sst_json_expect(sst_json *j, char c)
{
    if (sst_json_peek(j) != (unsigned char)c) {
        switch (c) {
        case '{':
            return sst_json_fail(j, "expected '{'");
        case '}':
            return sst_json_fail(j, "expected '}'");
        case '[':
            return sst_json_fail(j, "expected '['");
        case ']':
            return sst_json_fail(j, "expected ']'");
        case ':':
            return sst_json_fail(j, "expected ':'");
        case ',':
            return sst_json_fail(j, "expected ','");
        case '"':
            return sst_json_fail(j, "expected a string");
        default:
            return sst_json_fail(j, "unexpected character");
        }
    }
    j->pos++;
    return 1;
}

int sst_json_more(sst_json *j, char close, size_t *index)
{
    int c = sst_json_peek(j);

    if (j->error != NULL)
        return 0;
    if (c == (unsigned char)close) {
        j->pos++;
        return 0;
    }
    if (*index > 0 && !sst_json_expect(j, ','))
        return 0;
    if (c == 0)
        return sst_json_fail(j, "unexpected end of input");
    (*index)++;
    return 1;
}

int sst_json_string(sst_json *j, const char **s, size_t *len)
{
    const char *p;

    if (!sst_json_expect(j, '"'))
        return 0;
    p = j->pos;
    while (p < j->end && *p != '"') {
        if ((unsigned char)*p < 0x20u) {
            j->pos = p;
            return sst_json_fail(j, "control character in string");
        }
        if (*p == '\\') {
            p++; /* the escaped character never ends the string */
            if (p == j->end)
                break;
        }
        p++;
    }
    if (p == j->end) {
        j->pos = p;
        return sst_json_fail(j, "unterminated string");
    }
    *s = j->pos;
    *len = (size_t)(p - j->pos);
    j->pos = p + 1;
    return 1;
}

int sst_json_key(sst_json *j, const char **s, size_t *len)
{
    return sst_json_string(j, s, len) && sst_json_expect(j, ':');
}

int sst_json_uint(sst_json *j, uint32_t max, uint32_t *out)
{
    const char *p;
    uint32_t value = 0;

    if (!is_digit((char)sst_json_peek(j)))
        return sst_json_fail(j, "expected an unsigned integer");
    p = j->pos;
    if (*p == '0' && p + 1 < j->end && is_digit(p[1]))
        return sst_json_fail(j, "leading zero in integer");
    while (p < j->end && is_digit(*p)) {
        uint32_t digit = (uint32_t)(*p - '0');
        if (digit > max || value > (max - digit) / 10u) {
            j->pos = p;
            return sst_json_fail(j, "integer out of range");
        }
        value = value * 10u + digit;
        p++;
    }
    if (p < j->end && (*p == '.' || *p == 'e' || *p == 'E')) {
        j->pos = p;
        return sst_json_fail(j, "expected an unsigned integer");
    }
    j->pos = p;
    *out = value;
    return 1;
}

int sst_json_null(sst_json *j)
{
    static const char literal[] = "null";
    const char *p;
    size_t i;

    if (sst_json_peek(j) != 'n')
        return 0;
    p = j->pos;
    for (i = 0; i < sizeof literal - 1u; i++) {
        if (p + i >= j->end || p[i] != literal[i])
            return sst_json_fail(j, "invalid literal");
    }
    p += sizeof literal - 1u;
    if (p < j->end && ((*p >= 'a' && *p <= 'z') || is_digit(*p)))
        return sst_json_fail(j, "invalid literal");
    j->pos = p;
    return 1;
}

void sst_json_error_location(const sst_json *j, unsigned long *line,
                             unsigned long *column)
{
    const char *p;
    const char *stop = j->error_pos != NULL ? j->error_pos : j->pos;

    *line = 1;
    *column = 1;
    for (p = j->begin; p < stop; p++) {
        if (*p == '\n') {
            (*line)++;
            *column = 1;
        } else {
            (*column)++;
        }
    }
}
