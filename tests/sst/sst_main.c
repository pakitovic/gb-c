/*
 * sst_runner: runs every case of one SingleStepTests SM83 file against the
 * CPU it is linked with (docs/research/phase-1.md, D6).
 *
 *   sst_runner [--expect-fail] [--reports N] [--max-cases N]
 *              [--except NAME]... <file.json>
 *
 * Exit status, read by CTest:
 *   0   every case passed (with --expect-fail: every case failed)
 *   1   the verdict is not the expected one
 *   2   usage, read or parse error: never a verdict
 *   77  the file is missing, e.g. its download failed (SKIP_RETURN_CODE)
 *
 * --expect-fail exists for phase 1, where the runner is linked with an
 * empty CPU: it proves that the runner reports every case as failed
 * instead of passing what it cannot have checked. --reports limits how many
 * failing cases are described (default 5); 0 describes none. --except
 * applies one documented exception (sst.h, SST_EXCEPT_*): ei-with-ime-set or
 * cycles. --max-cases runs only the first N cases (default 0: all of them);
 * CI uses it where sanitizers run under QEMU, see GB_SST_MAX_CASES.
 */
#include "sst.h"

#include <stdlib.h>
#include <string.h>

#define EXIT_VERDICT 1
#define EXIT_ERROR   2
#define EXIT_SKIPPED 77

/* The largest pinned file is about 470 KB. */
#define SST_MAX_FILE (2ul * 1024ul * 1024ul)

static char file_buffer[SST_MAX_FILE];
static sst_machine machine;
static sst_case current;

static int read_file(const char *path, size_t *len)
{
    FILE *f = fopen(path, "rb");
    size_t n;

    if (f == NULL)
        return 0;
    n = fread(file_buffer, 1, sizeof file_buffer, f);
    if (ferror(f) || n == sizeof file_buffer) {
        fclose(f);
        fprintf(stderr, "error: %s: unreadable or larger than %lu bytes\n",
                path, (unsigned long)sizeof file_buffer);
        exit(EXIT_ERROR);
    }
    fclose(f);
    *len = n;
    return 1;
}

static int usage(void)
{
    fprintf(stderr,
            "usage: sst_runner [--expect-fail] [--reports N] [--max-cases N] "
            "[--except ei-with-ime-set|cycles]... <file.json>\n");
    return EXIT_ERROR;
}

int main(int argc, char **argv)
{
    const char *path = NULL;
    int expect_fail = 0;
    unsigned long reports = 5;
    unsigned long max_cases = 0;
    unsigned exceptions = 0;
    unsigned long total = 0, passed = 0, described = 0;
    size_t len = 0, index = 0;
    sst_json j;
    int i;

    for (i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--expect-fail") == 0) {
            expect_fail = 1;
        } else if (strcmp(argv[i], "--reports") == 0 && i + 1 < argc) {
            char *endp;
            reports = strtoul(argv[++i], &endp, 10);
            if (*endp != '\0')
                return usage();
        } else if (strcmp(argv[i], "--max-cases") == 0 && i + 1 < argc) {
            char *endp;
            max_cases = strtoul(argv[++i], &endp, 10);
            if (*endp != '\0')
                return usage();
        } else if (strcmp(argv[i], "--except") == 0 && i + 1 < argc) {
            const char *name = argv[++i];
            if (strcmp(name, "ei-with-ime-set") == 0)
                exceptions |= SST_EXCEPT_EI_WITH_IME_SET;
            else if (strcmp(name, "cycles") == 0)
                exceptions |= SST_EXCEPT_CYCLES;
            else
                return usage();
        } else if (argv[i][0] == '-' || path != NULL) {
            return usage();
        } else {
            path = argv[i];
        }
    }
    if (path == NULL)
        return usage();

    if (!read_file(path, &len)) {
        printf("skipped: %s is missing\n", path);
        return EXIT_SKIPPED;
    }

    sst_json_init(&j, file_buffer, len);
    if (sst_json_expect(&j, '[')) {
        while (sst_json_more(&j, ']', &index)) {
            int ok;
            if (!sst_parse_case(&j, &current))
                break;
            ok = sst_run_case(&machine, &current, exceptions,
                              described < reports ? stdout : NULL);
            total++;
            if (ok)
                passed++;
            else
                described++;
            if (total == max_cases)
                break;
        }
    }
    if (sst_json_ok(&j) && total != max_cases && sst_json_peek(&j) != 0)
        sst_json_fail(&j, "unexpected data after the case list");
    if (!sst_json_ok(&j)) {
        unsigned long line, column;
        sst_json_error_location(&j, &line, &column);
        fprintf(stderr, "error: %s:%lu:%lu: %s\n", path, line, column,
                j.error);
        return EXIT_ERROR;
    }
    if (total == 0) {
        fprintf(stderr, "error: %s holds no cases\n", path);
        return EXIT_ERROR;
    }

    printf("%s: %lu/%lu cases passed\n", path, passed, total);
    if (expect_fail) {
        if (passed != 0) {
            printf("expected every case to fail\n");
            return EXIT_VERDICT;
        }
        return EXIT_SUCCESS;
    }
    return passed == total ? EXIT_SUCCESS : EXIT_VERDICT;
}
