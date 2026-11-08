/*
 * HITO5.DLL (Spec H5, H5a; D-228): per-process initialization and termination
 * and the instance data of the program. Open Watcom C, without runtime (-zl).
 *
 * H5Registro adds a record to the checksum of its thread and counts it; the
 * EXE calls it while holding the mutex. H5Consulta returns both values. The
 * termination routine writes a fixed line to handle 1: DosWrite works there
 * (D-250, DLLTERM case 10).
 */

#include "hito5.h"

static ULONG cuenta[H5_HILOS];
static ULONG suma[H5_HILOS];

static const char linea[] = "hito5.dll: terminacion\r\n";

/* Entry routine of the loader: flag 0 is initialization and 1 is termination. */
ULONG __syscall H5Entrada(ULONG hmod, ULONG flag)
{
    ULONG i, escrito;

    (void)hmod;
    if (flag == 0) {
        for (i = 0; i < H5_HILOS; i++) {
            cuenta[i] = 0;
            suma[i] = 0;
        }
    } else {
        DosWrite(1, linea, sizeof linea - 1, &escrito);
    }
    return 1;
}

void __syscall H5Registro(ULONG hilo, const UCHAR *reg, ULONG cb)
{
    ULONG i;

    if (hilo >= H5_HILOS)
        return;
    for (i = 0; i < cb; i++)
        suma[hilo] = H5_SUMA(suma[hilo], reg[i]);
    cuenta[hilo]++;
}

void __syscall H5Consulta(ULONG hilo, ULONG *pcuenta, ULONG *psuma)
{
    *pcuenta = hilo < H5_HILOS ? cuenta[hilo] : 0;
    *psuma = hilo < H5_HILOS ? suma[hilo] : 0;
}
