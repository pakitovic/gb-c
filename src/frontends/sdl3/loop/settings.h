/*
 * settings.h - the player's settings, a plain text file of key = value
 * lines (docs/research/phase-9.md, P8, D7, D13).
 *
 * The file lives in SDL's per-user folder and is read at start and written
 * whenever an option changes (the SDL layer does the I/O, through
 * include/gb/gb_persist.h). This module only turns its text into entries
 * and back, with no I/O, so that it is tested on its own:
 *
 *   - one entry per line, "key = value", blanks around both trimmed;
 *   - lines starting with '#' and blank lines are kept as they are, and so
 *     are keys this build does not know, so that a newer build's options
 *     survive an older one (gb-cycle needed migrations; lessons only);
 *   - a key repeated keeps its first value; setting a key replaces that
 *     line in place, or appends one;
 *   - values are text: the typed getters parse them and fall back to a
 *     default when a value is missing or out of range, never failing.
 *
 * Fixed sizes, no allocation: the host allocates one gbf_settings.
 */
#ifndef GBF_SETTINGS_H
#define GBF_SETTINGS_H

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

#define GBF_SETTINGS_LINES 256u
#define GBF_SETTINGS_KEY   64u   /* bytes, with the terminating NUL */
#define GBF_SETTINGS_VALUE 1024u /* bytes, with the terminating NUL */

/* The recent ROMs, kept as recent.1 (newest) to recent.N (D13); twenty,
 * more than a menu page shows (maintainer's choice, 2026-12-10). */
#define GBF_SETTINGS_RECENT 20u

typedef struct gbf_settings_line {
    char key[GBF_SETTINGS_KEY];     /* "" for a comment or blank line */
    char value[GBF_SETTINGS_VALUE]; /* the whole line when key is "" */
} gbf_settings_line;

/* Private: of known size so that the host allocates it. */
typedef struct gbf_settings {
    gbf_settings_line line[GBF_SETTINGS_LINES];
    size_t count;
} gbf_settings;

void gbf_settings_init(gbf_settings *s);

/* Replaces s with the lines of text (length bytes, not NUL-terminated).
 * Lines beyond GBF_SETTINGS_LINES, keys or values too long, lines with no
 * '=' or an empty key, and repeated keys are dropped; returns how many, so
 * that a host can leave a file it could not keep whole as it is. */
size_t gbf_settings_parse(gbf_settings *s, const char *text, size_t length);

/* Writes the lines into out (capacity bytes), each ending in "\n", and
 * returns the bytes written, not counting a NUL that follows them; 0 when
 * they do not fit. */
size_t gbf_settings_format(const gbf_settings *s, char *out, size_t capacity);

/* The value of key, or NULL when there is none. */
const char *gbf_settings_get(const gbf_settings *s, const char *key);

/* Sets key to value. Returns 0, or -1 when the key or the value is too
 * long, holds a line break or starts or ends with a blank (it would not
 * read back the same), or the file is full. */
int gbf_settings_set(gbf_settings *s, const char *key, const char *value);

/* Removes every line of key. */
void gbf_settings_remove(gbf_settings *s, const char *key);

/* The value of key as a decimal integer within [min, max], else fallback. */
long gbf_settings_get_int(const gbf_settings *s, const char *key, long fallback,
                          long min, long max);

/* Sets key to a decimal integer. */
int gbf_settings_set_int(gbf_settings *s, const char *key, long value);

/* Puts path first in the recent ROMs, dropping a copy of it further down
 * and the oldest beyond GBF_SETTINGS_RECENT. Returns 0, or -1 when it
 * does not fit. */
int gbf_settings_push_recent(gbf_settings *s, const char *path);

/* The n-th recent ROM, 1 newest, or NULL. */
const char *gbf_settings_recent(const gbf_settings *s, unsigned n);

#ifdef __cplusplus
}
#endif

#endif /* GBF_SETTINGS_H */
