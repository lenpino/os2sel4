/*
 * Minimal support without libc (D-09) for the root task and the tasks: debug
 * output and the functions that GCC, libsel4 and sel4runtime expect from a
 * libc.
 */

#include <stddef.h>

#include <sel4/sel4.h>

#include "os2sel4_boot.h"

void os2sel4_puts(const char *s)
{
    while (*s != '\0')
        seL4_DebugPutChar(*s++);
}

void os2sel4_put_dec(uint64_t n)
{
    char buf[24];
    int i = 0;

    do {
        buf[i++] = (char)('0' + n % 10);
        n /= 10;
    } while (n != 0);
    while (i > 0)
        seL4_DebugPutChar(buf[--i]);
}

void os2sel4_put_hex(uint64_t n)
{
    char buf[16];
    int i = 0;

    do {
        buf[i++] = "0123456789abcdef"[n & 0xF];
        n >>= 4;
    } while (n != 0);
    seL4_DebugPutChar('0');
    seL4_DebugPutChar('x');
    while (i > 0)
        seL4_DebugPutChar(buf[--i]);
}

void *memcpy(void *dst, const void *src, size_t n)
{
    unsigned char *d = dst;
    const unsigned char *s = src;

    while (n--)
        *d++ = *s++;
    return dst;
}

void *memmove(void *dst, const void *src, size_t n)
{
    unsigned char *d = dst;
    const unsigned char *s = src;

    if (d < s) {
        while (n--)
            *d++ = *s++;
    } else {
        while (n--)
            d[n] = s[n];
    }
    return dst;
}

void *memset(void *dst, int c, size_t n)
{
    unsigned char *d = dst;

    while (n--)
        *d++ = (unsigned char)c;
    return dst;
}

int memcmp(const void *a, const void *b, size_t n)
{
    const unsigned char *x = a, *y = b;

    for (; n--; x++, y++) {
        if (*x != *y)
            return *x - *y;
    }
    return 0;
}

/* Used by seL4_DebugNameThread of libsel4. */
char *strcpy(char *dst, const char *src)
{
    char *d = dst;

    while ((*d++ = *src++) != '\0') {
    }
    return dst;
}

/* Used by the libsel4 assertions (seL4_Assert, seL4_Fail). */
void __assert_fail(const char *str, const char *file, int line, const char *function)
{
    os2sel4_puts("assert: ");
    os2sel4_puts(str);
    os2sel4_puts(" en ");
    os2sel4_puts(file);
    os2sel4_puts(":");
    os2sel4_put_dec((uint64_t)line);
    os2sel4_puts(" (");
    os2sel4_puts(function);
    os2sel4_puts(")\n");
    for (;;)
        seL4_Yield();
}
