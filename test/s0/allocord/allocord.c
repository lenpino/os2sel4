/*
 * ALLOCORD.EXE (Spec S0, group D; ejecucion-os2.md §3.1). Dual: imports
 * DosWrite, DosQuerySysInfo, DosExit, DosAllocMem and DosFreeMem. A fixed
 * sequence of DosAllocMem (PAG_COMMIT | PAG_READ | PAG_WRITE) and
 * DosFreeMem with reallocation:
 *   a1 4 KB, a2 64 KB, a3 128 KB, a4 4 KB; free a2; a5 64 KB; free a3;
 *   a6 4 KB; a7 128 KB; then every block still allocated is freed.
 * Every step writes its APIRET and address (dir, excluded from the
 * comparison) and the difference with a1 (menos_a1, compared), and every
 * reallocation whether it took the address of a freed block (reusa_aN).
 */

#include "s0.h"

#define FLAGS (PAG_COMMIT | PAG_READ | PAG_WRITE)

static void *a[8];
static char caso[] = "a0";

static void pedir(ULONG i, ULONG cb)
{
    APIRET rc;

    a[i] = 0;
    caso[1] = (char)('0' + i);
    rc = DosAllocMem(&a[i], cb, FLAGS);
    s0_dec(caso, "apiret", rc);
    s0_hex(caso, "dir", (ULONG)a[i]);
    s0_hex(caso, "menos_a1", (ULONG)a[i] - (ULONG)a[1]);
}

static void liberar(ULONG i)
{
    caso[1] = (char)('0' + i);
    s0_dec(caso, "libera", DosFreeMem(a[i]));
}

ULONG __syscall sonda(const S0_ENTRADA *e)
{
    ULONG i;

    (void)e;
    s0_ini("ALLOCORD");
    pedir(1, 0x1000);
    pedir(2, 0x10000);
    pedir(3, 0x20000);
    pedir(4, 0x1000);
    liberar(2);
    pedir(5, 0x10000);
    s0_dec("derivado", "reusa_a2_en_a5", a[5] == a[2]);
    liberar(3);
    pedir(6, 0x1000);
    s0_dec("derivado", "reusa_a3_en_a6", a[6] == a[3]);
    pedir(7, 0x20000);
    s0_dec("derivado", "reusa_a3_en_a7", a[7] == a[3]);
    for (i = 1; i <= 7; i++)
        if (i != 2 && i != 3 && a[i] != 0)
            liberar(i);
    return 0;
}
