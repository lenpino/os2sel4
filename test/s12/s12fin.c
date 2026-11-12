/*
 * S12FIN.EXE (Spec S12, R5; D-223, D-255, 3): the end of a process with a
 * write of several chunks in progress. Thread 2 replaces FIN.TMP and writes
 * half the space limit to it in one DosWrite (several windows), over and
 * over; thread 1 waits and calls EXIT_PROCESS, most likely while a write is
 * in progress. S12VER.EXE, the next program, checks that the reservation, the
 * handles and the window were freed: the space is the whole limit again.
 * S12_LIMITE comes from files_space of idl/servers.toml (scripts/s0-build.sh).
 */

#include "s0.h"

#ifndef S12_LIMITE
#error "S12_LIMITE: files_space of idl/servers.toml (scripts/s0-build.sh)"
#endif

#define MITAD ((ULONG)S12_LIMITE / 2u)
#define PILA 0x4000u
#define FLAGS (CREATE_READY | STACK_COMMITTED)
#define ESPERA_MS 50u

static UCHAR *buf;
static volatile ULONG vueltas;

static void __syscall escritor(ULONG a)
{
    ULONG h, accion, n;

    (void)a;
    for (;;) {
        if (DosOpen("FIN.TMP", &h, &accion, 0, FILE_NORMAL, OPEN_ACTION_CREATE_IF_NEW | OPEN_ACTION_REPLACE_IF_EXISTS,
                    OPEN_SHARE_DENYNONE | OPEN_ACCESS_READWRITE, 0) != 0)
            continue;
        DosWrite(h, buf, MITAD, &n);
        DosClose(h);
        vueltas++;
    }
}

ULONG __syscall sonda(const S0_ENTRADA *e)
{
    ULONG tid, i;

    (void)e;
    s0_ini("S12FIN");
    if (DosAllocMem((void **)&buf, MITAD, PAG_READ | PAG_WRITE | PAG_COMMIT) != 0)
        return 1;
    for (i = 0; i < MITAD; i++)
        buf[i] = (UCHAR)(i * 7u + 3u);
    if (DosCreateThread(&tid, escritor, 0, FLAGS, PILA) != 0)
        return 1;
    DosSleep(ESPERA_MS);
    s0_dec("fin", "vueltas_no_cero", vueltas != 0);
    DosExit(EXIT_PROCESS, 0);
    return 1;
}
