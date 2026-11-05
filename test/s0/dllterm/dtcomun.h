/*
 * DLLTERM (Spec S13, R0; S0 group I): layout of the named shared memory that
 * the launcher DLLTERM.EXE creates and that the child DTEXE.EXE (or
 * DTFEXE.EXE) and the DLLs DTA, DTB, DTC and DTF open. The DLLs record
 * their termination here with plain stores, without calling any API, so
 * that a missing record tells «did not run» apart from «could not write
 * with DosWrite» (D-228). Only one child runs at a time.
 *
 * Every record starts filled with DT_NADA: the launcher prints only the
 * fields that someone wrote.
 */

#ifndef DTCOMUN_H
#define DTCOMUN_H

#include "s0.h"

/* Name of the shared memory: «\SHAREMEM\» prefix (docs/fuentes.md,
 * DosAllocSharedMem; cp1.inf, toc:68). */
#define DT_NOMBRE "\\SHAREMEM\\DLLTERM.MEM"
#define DT_MAGIA 0x4D524454u /* 'DTRM' */
#define DT_NADA 0xEEEEEEEEu
#define DT_MAX_REG 48u
#define DT_NX 12u

/* Record types. */
#define DT_INIT 1u      /* DLL entry routine, [ESP+8] = 0 */
#define DT_TERM 2u      /* DLL entry routine, [ESP+8] != 0 */
#define DT_EXE 3u       /* event of the EXE; x[0] = event */
#define DT_XL 4u        /* DosExitList routine of the EXE; x[0] = [ESP+4] */
#define DT_XCPT 5u      /* exception handler of the EXE; x[0..2] = number, flags, address */
#define DT_DESPIERTA 6u /* DLL termination routine after DosSleep(10000) (case 16) */

typedef struct {
    ULONG tipo;
    ULONG modulo; /* 'A', 'B', 'C', 'F', 'E' (EXE) */
    ULONG tid;    /* tib2_ultid */
    ULONG esp;    /* ESP at the entry of the routine (address of the return address) */
    ULONG pila_base, pila_tope; /* tib_pstack and tib_pstacklimit */
    ULONG a4, a8;               /* [ESP+4] and [ESP+8] */
    ULONG efl, fs;
    ULONG eax, ebx, ecx, edx, esi, edi, ebp;
    ULONG wrc, wcb; /* DosWrite of the routine: APIRET and bytes written */
    /* Calls of the routine (variant of case 14, D-250 (7)). DLL records only. */
    ULONG n_init, n_term; /* calls seen by this instance: counters in its own data */
    ULONG n_mem;          /* termination calls of this letter: counter in the shared memory */
    ULONG dir_mem;        /* the instance pointer to the shared memory at entry (0 = missing) */
    ULONG reabierta;      /* 1 if the pointer was missing and the memory was opened again */
    ULONG rc_reabrir;     /* APIRET of that DosGetNamedSharedMem */
    ULONG hmod_init;      /* [ESP+4] saved by this instance at its initialization */
    ULONG dir_inst;       /* address of the instance counters */
    ULONG pid, ppid, hmte; /* PIB: saved at initialization, or read with DosGetInfoBlocks when reopened */
    ULONG x[DT_NX];
} DT_REG;

typedef struct {
    ULONG magia;
    ULONG caso;
    ULONG n;        /* records used */
    ULONG perdidos; /* records that did not fit */
    volatile ULONG contador; /* case 7: incremented by a thread in a loop */
    ULONG hmtx;              /* cases 8 and 9 */
    volatile ULONG hilo_term; /* case 10: written by the thread created in a termination routine */
    char ruta[64];            /* case 10: temporary file */
    ULONG llamadas[4];        /* termination calls of DTA, DTB, DTC and DTF (variant of case 14) */
    DT_REG reg[DT_MAX_REG];
} DT_MEM;

#define DT_TAM 0x10000u

/* Offsets of the TIB (D-151; docs/fuentes.md, «Observado en ArcaOS 5.0.8 ...
 * ENTRADA»): +4 tib_pstack, +8 tib_pstacklimit, +0x0C tib_ptib2; TIB2 +0
 * tib2_ultid. */
#define DT_TIB_PSTACK 0x04u
#define DT_TIB_PSTACKLIMIT 0x08u
#define DT_TIB_PTIB2 0x0Cu

/* PIB, in ULONGs (bsetib.inc of the Toolkit 4.5: pib_ulpid, pib_ulppid,
 * pib_hmte; docs/fuentes.md, «DosGetInfoBlocks»). */
#define DT_PIB_PID 0
#define DT_PIB_PPID 1
#define DT_PIB_HMTE 2

#ifndef DT_SIN_REGISTRO
/* Takes the next record, filled with DT_NADA; 0 when the table is full.
 * Plain stores only (no API). */
static DT_REG *dt_nuevo(DT_MEM *m, ULONG tipo, ULONG modulo)
{
    DT_REG *r;
    ULONG *p;
    ULONG i;

    if (m == 0)
        return 0;
    if (m->n >= DT_MAX_REG) {
        m->perdidos++;
        return 0;
    }
    r = &m->reg[m->n++];
    p = (ULONG *)r;
    for (i = 0; i < sizeof *r / sizeof(ULONG); i++)
        p[i] = DT_NADA;
    r->tipo = tipo;
    r->modulo = modulo;
    r->tid = *(ULONG *)s0_fs(DT_TIB_PTIB2);
    r->pila_base = s0_fs(DT_TIB_PSTACK);
    r->pila_tope = s0_fs(DT_TIB_PSTACKLIMIT);
    return r;
}
#endif

/* Cases (argument of DTEXE.EXE and value of DT_MEM.caso). */
#define DT_ORDEN 1u
#define DT_CONTEXTO 2u
#define DT_EXIT_UNO 3u
#define DT_EXIT_OTRO 4u
#define DT_HILO1_THREAD 5u
#define DT_THREAD_NO_ULTIMO 6u
#define DT_VIVOS 7u
#define DT_MUTEX_OTRO 8u
#define DT_MUTEX_PROPIO 9u
#define DT_RECURSOS 10u
#define DT_RETORNO 11u
#define DT_XCPT_RUTINA 12u
#define DT_XCPT_EXE 13u
#define DT_CADENA 14u
#define DT_EXITLIST 15u
#define DT_NO_VUELVE 16u
#define DT_DIVISION 17u
#define DT_NCASOS 17u

/* Exit code of the EXE in each case: 40 + case. */
#define DT_SALIDA(c) (40u + (c))

/* QSV_MS_COUNT (Control Program API, pp. 110-112; docs/fuentes.md). */
#define DT_QSV_MS_COUNT 14u

#endif
