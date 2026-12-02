/*
 * sst_json: a small pull parser for the SingleStepTests JSON files.
 *
 * It never allocates and keeps no state outside the sst_json it is given:
 * it walks a caller-owned buffer and hands back pointers into it. It reads
 * only what the SingleStepTests files contain (objects, arrays, strings,
 * unsigned integers and null) and rejects anything else, so a change in
 * the upstream format surfaces as a parse error instead of being skipped.
 *
 * Every function returns nonzero on success. The first error is sticky:
 * once one is recorded every later call fails, so a caller may chain calls
 * and check sst_json_ok() once.
 */
#ifndef SST_JSON_H
#define SST_JSON_H

#include <stddef.h>
#include <stdint.h>

typedef struct sst_json {
    const char *begin;
    const char *pos;
    const char *end;
    const char *error;     /* NULL while there is no error */
    const char *error_pos; /* where the error was detected */
} sst_json;

void sst_json_init(sst_json *j, const char *text, size_t len);

int sst_json_ok(const sst_json *j);

/* Next character after blanks, without consuming it; 0 at the end of the
 * input or after an error. */
int sst_json_peek(sst_json *j);

/* Consumes the character c after blanks. */
int sst_json_expect(sst_json *j, char c);

/* Iterates over the elements of an array or the members of an object whose
 * opening bracket has been consumed. Returns 1 when another element
 * follows (consuming the separating comma) and 0 when the closing bracket
 * close is reached (consuming it) or on error. *index counts the elements
 * seen and must start at 0. */
int sst_json_more(sst_json *j, char close, size_t *index);

/* A string: *s points at its first character inside the buffer and *len is
 * its raw length. Escape sequences are accepted but not decoded. */
int sst_json_string(sst_json *j, const char **s, size_t *len);

/* An object member name followed by its colon. */
int sst_json_key(sst_json *j, const char **s, size_t *len);

/* An unsigned decimal integer no greater than max. */
int sst_json_uint(sst_json *j, uint32_t max, uint32_t *out);

/* Consumes a null literal if one comes next and returns 1. Returns 0
 * without recording an error if the next value does not start with 'n',
 * so the caller can read it as something else. */
int sst_json_null(sst_json *j);

/* Records an error at the current position (e.g. an unexpected key). */
int sst_json_fail(sst_json *j, const char *message);

/* 1-based line and column of the error position. */
void sst_json_error_location(const sst_json *j, unsigned long *line,
                             unsigned long *column);

#endif /* SST_JSON_H */
