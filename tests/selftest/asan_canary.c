/*
 * ASan canary: writes one element past the end of a stack array. Only built
 * when ASan is enabled; CTest expects an "AddressSanitizer" report.
 *
 * The write goes through a pointer, not buf[index]: with an array subscript
 * UBSan's bounds check (-fsanitize=bounds, part of "undefined") fires first
 * and aborts before ASan ever sees the access, so the canary would not prove
 * that ASan is active. The index is volatile so the compiler cannot prove the
 * overflow at compile time.
 */
#include <stddef.h>
#include <stdio.h>

int main(void)
{
    unsigned char buf[4] = { 0, 0, 0, 0 };
    volatile unsigned char *p = buf;
    volatile size_t index = sizeof(buf);
    p[index] = 1;
    printf("asan canary not caught: %u\n", (unsigned)buf[0]);
    return 0;
}
