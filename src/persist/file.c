/*
 * file.c - the persistence files (include/gb/gb_persist.h): save names,
 * reading a whole file and writing one atomically, for frontends with a
 * file system (docs/research/persistence-layer.md, decision 1;
 * docs/research/phase-9.md, D22).
 *
 * The atomic write is the usual one: the new contents go to a temporary
 * file beside the target, are flushed to the disk (fsync(), or _commit()
 * on Windows), and the temporary file is renamed over the target. POSIX
 * rename() replaces the target in one step; Windows' rename() refuses an
 * existing target, so MoveFileExW() with MOVEFILE_REPLACE_EXISTING does it
 * there. A crash leaves the old save or the new one, never a part: the
 * truncated saves that a plain fopen("wb") leaves behind are what this
 * guards against. On macOS fsync() stops at the drive's cache, so
 * F_FULLFSYNC is asked first, as SQLite does, with fsync() as its
 * fallback. The folder itself is not flushed, so a crash right after the
 * rename may still find the old save, which is whole.
 *
 * Known limits: the new file takes the default permissions, not the old
 * one's, and a symbolic link at path is replaced by a plain file. The
 * temporary name is fixed, so two processes must not write the same save
 * at once: a frontend running two cores on one game (phase 14) gives each
 * its own save name.
 *
 * Paths are UTF-8; Windows' narrow fopen() reads them in the ANSI code
 * page, so there they are widened and opened with _wfopen(). The CMake
 * target defines _POSIX_C_SOURCE elsewhere, for fileno() and fsync(), and
 * _DARWIN_C_SOURCE on macOS, for F_FULLFSYNC.
 */
#include "gb/gb_persist.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <io.h>
#include <windows.h>
#else
#include <fcntl.h>
#include <unistd.h>
#endif

static const char tmp_suffix[] = ".tmp";

#ifdef _WIN32

/* UTF-8 to a malloc'd wide string, or NULL. */
static wchar_t *widen(const char *s)
{
    int n = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, s, -1, NULL, 0);
    wchar_t *w;

    if (n <= 0)
        return NULL;
    w = malloc((size_t)n * sizeof *w);
    if (w != NULL
        && MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, s, -1, w, n)
               != n) {
        free(w);
        w = NULL;
    }
    return w;
}

static FILE *open_file(const char *path, const char *mode)
{
    wchar_t wmode[4] = {0};
    wchar_t *wpath = widen(path);
    FILE *f = NULL;
    size_t i;

    for (i = 0; mode[i] != '\0' && i < 3u; i++)
        wmode[i] = (wchar_t)mode[i];
    if (wpath != NULL)
        f = _wfopen(wpath, wmode);
    free(wpath);
    return f;
}

static int sync_file(FILE *f)
{
    return _commit(_fileno(f));
}

static int replace_file(const char *from, const char *to)
{
    wchar_t *wfrom = widen(from);
    wchar_t *wto = widen(to);
    int ok = wfrom != NULL && wto != NULL
             && MoveFileExW(wfrom, wto,
                            MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH);

    free(wfrom);
    free(wto);
    return ok ? 0 : -1;
}

static void remove_file(const char *path)
{
    wchar_t *wpath = widen(path);

    if (wpath != NULL)
        (void)_wremove(wpath);
    free(wpath);
}

#else

static FILE *open_file(const char *path, const char *mode)
{
    return fopen(path, mode);
}

static int sync_file(FILE *f)
{
#ifdef F_FULLFSYNC
    if (fcntl(fileno(f), F_FULLFSYNC) == 0)
        return 0;
#endif
    return fsync(fileno(f));
}

static int replace_file(const char *from, const char *to)
{
    return rename(from, to);
}

static void remove_file(const char *path)
{
    (void)remove(path);
}

#endif

static int is_separator(char c)
{
    return c == '/' || c == '\\';
}

/* The ROM's file name with its extension replaced by ext, which
 * has its dot, inside dir or beside the ROM. */
static gb_persist_status save_path(const char *rom_path, const char *dir,
                                   const char *ext, char *out, size_t out_size)
{
    const char *base = rom_path;
    const char *dot = NULL;
    const char *p;
    size_t prefix, stem, sep = 0, ext_size = strlen(ext) + 1u;

    if (rom_path == NULL || out == NULL)
        return GB_PERSIST_INVALID_ARGUMENT;
    for (p = rom_path; *p != '\0'; p++) {
        if (is_separator(*p)) {
            base = p + 1;
            dot = NULL;
        } else if (*p == '.') {
            dot = p;
        }
    }
    stem = (size_t)((dot != NULL ? dot : p) - base);
    if (stem == 0u)
        return GB_PERSIST_INVALID_ARGUMENT;
    if (dir == NULL) {
        dir = rom_path;
        prefix = (size_t)(base - rom_path);
    } else {
        prefix = strlen(dir);
        sep = prefix > 0u && !is_separator(dir[prefix - 1u]);
    }
    if (prefix + sep + stem + ext_size > out_size)
        return GB_PERSIST_TOO_LARGE;
    memcpy(out, dir, prefix);
    if (sep)
        out[prefix] = '/';
    memcpy(out + prefix + sep, base, stem);
    memcpy(out + prefix + sep + stem, ext, ext_size);
    return GB_PERSIST_OK;
}

gb_persist_status gb_persist_sav_path(const char *rom_path, const char *dir,
                                      char *out, size_t out_size)
{
    return save_path(rom_path, dir, ".sav", out, out_size);
}

gb_persist_status gb_persist_player_sav_path(const char *rom_path,
                                             const char *dir, unsigned player,
                                             char *out, size_t out_size)
{
    char ext[] = ".sav";

    if (player < 1u || player > 4u)
        return GB_PERSIST_INVALID_ARGUMENT;
    ext[3] = (char)(player == 1u ? 'v' : '0' + player);
    return save_path(rom_path, dir, ext, out, out_size);
}

/* A slot's name ends in before, at most ".sa2", and ".s0" to ".s9". */
static gb_persist_status slot_path(const char *rom_path, const char *dir,
                                   const char *before, unsigned slot, char *out,
                                   size_t out_size)
{
    char ext[sizeof ".sa2.s0"];

    if (slot > 9u)
        return GB_PERSIST_INVALID_ARGUMENT;
    (void)snprintf(ext, sizeof ext, "%s.s%u", before, slot);
    return save_path(rom_path, dir, ext, out, out_size);
}

gb_persist_status gb_persist_state_path(const char *rom_path, const char *dir,
                                        unsigned slot, char *out,
                                        size_t out_size)
{
    return slot_path(rom_path, dir, "", slot, out, out_size);
}

gb_persist_status gb_persist_second_state_path(const char *rom_path,
                                               const char *dir, unsigned slot,
                                               char *out, size_t out_size)
{
    return slot_path(rom_path, dir, ".sa2", slot, out, out_size);
}

gb_persist_status gb_persist_session_state_path(const char *rom_path,
                                                const char *dir, unsigned slot,
                                                char *out, size_t out_size)
{
    return slot_path(rom_path, dir, ".4p", slot, out, out_size);
}

gb_persist_status gb_persist_read_file(const char *path, uint8_t *buffer,
                                       size_t capacity, size_t *size)
{
    gb_persist_status status = GB_PERSIST_OK;
    FILE *f;
    size_t n;

    if (path == NULL || buffer == NULL || size == NULL)
        return GB_PERSIST_INVALID_ARGUMENT;
    errno = 0;
    f = open_file(path, "rb");
    if (f == NULL)
        return errno == ENOENT ? GB_PERSIST_NOT_FOUND : GB_PERSIST_IO_ERROR;
    n = fread(buffer, 1, capacity, f);
    if (!ferror(f) && n == capacity && fgetc(f) != EOF)
        status = GB_PERSIST_TOO_LARGE;
    if (ferror(f))
        status = GB_PERSIST_IO_ERROR;
    if (fclose(f) != 0 && status == GB_PERSIST_OK)
        status = GB_PERSIST_IO_ERROR;
    *size = n;
    return status;
}

/* Writes and flushes data into a new file at tmp; 0 on success. */
static int write_whole(const char *tmp, const uint8_t *data, size_t size)
{
    FILE *f = open_file(tmp, "wb");
    int ok;

    if (f == NULL)
        return -1;
    ok = (size == 0u || fwrite(data, 1, size, f) == size) && fflush(f) == 0
         && sync_file(f) == 0;
    if (fclose(f) != 0)
        ok = 0;
    if (!ok)
        remove_file(tmp);
    return ok ? 0 : -1;
}

gb_persist_status gb_persist_write_file(const char *path, const uint8_t *data,
                                        size_t size)
{
    gb_persist_status status = GB_PERSIST_OK;
    size_t len;
    char *tmp;

    if (path == NULL || (data == NULL && size != 0u))
        return GB_PERSIST_INVALID_ARGUMENT;
    len = strlen(path);
    tmp = malloc(len + sizeof tmp_suffix);
    if (tmp == NULL)
        return GB_PERSIST_IO_ERROR;
    memcpy(tmp, path, len);
    memcpy(tmp + len, tmp_suffix, sizeof tmp_suffix);
    if (write_whole(tmp, data, size) != 0) {
        status = GB_PERSIST_IO_ERROR;
    } else if (replace_file(tmp, path) != 0) {
        remove_file(tmp);
        status = GB_PERSIST_IO_ERROR;
    }
    free(tmp);
    return status;
}
