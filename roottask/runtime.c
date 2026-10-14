/*
 * Soporte mínimo para una root task sin libc (D-09): salida de depuración y
 * los símbolos que libsel4 y sel4runtime esperan de una libc.
 */

#include <sel4/sel4.h>

#include "debug.h"

void put_str(const char *s)
{
    while (*s != '\0') {
        seL4_DebugPutChar(*s++);
    }
}

void put_dec(seL4_Word n)
{
    char buf[24];
    int i = 0;

    do {
        buf[i++] = (char)('0' + n % 10);
        n /= 10;
    } while (n != 0);
    while (i > 0) {
        seL4_DebugPutChar(buf[--i]);
    }
}

/* Lo usa seL4_DebugNameThread de libsel4. */
char *strcpy(char *dst, const char *src)
{
    char *d = dst;

    while ((*d++ = *src++) != '\0') {
    }
    return dst;
}

/* Lo usan las aserciones de libsel4 (seL4_Assert, seL4_Fail). */
void __assert_fail(const char *str, const char *file, int line, const char *function)
{
    put_str("assert: ");
    put_str(str);
    put_str(" en ");
    put_str(file);
    put_str(":");
    put_dec((seL4_Word)line);
    put_str(" (");
    put_str(function);
    put_str(")\n");
    seL4_TCB_Suspend(seL4_CapInitThreadTCB);
    for (;;) {
    }
}
