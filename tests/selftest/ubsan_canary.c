/*
 * UBSan canary: performs a signed integer overflow (undefined behaviour,
 * C17 6.5p5). Only built when UBSan is enabled; CTest expects UBSan's
 * "runtime error" report. If the sanitizer were silently missing, the
 * program would exit cleanly without that text and the test would fail.
 */
#include <limits.h>
#include <stdio.h>

int main(void)
{
    volatile int big = INT_MAX;
    int result = big + 1;
    printf("ubsan canary not caught: %d\n", result);
    return 0;
}
