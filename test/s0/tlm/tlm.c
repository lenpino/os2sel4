/*
 * TLM.EXE (Spec S0, group F, as amended by Spec S10, R0; D-193, D-206).
 * Dual: imports DosWrite, DosQuerySysInfo, DosExit, DosSleep,
 * DosAllocThreadLocalMemory, DosFreeThreadLocalMemory, DosCreateThread,
 * DosWaitThread, DosQueryMem, DosAllocMem and DosFreeMem. Only thread 1
 * writes; thread 2 stores what it sees.
 *   nueve      9 DWORDs in one call (APIRET)
 *   cero       cb = 0
 *   bloque     1 DWORD: address, offset in its page, initial content; it is
 *              written with 0xA1A1A1A1
 *   agotar     blocks of 8 DWORDs and then of 1 until a call fails: DWORDs
 *              obtained, APIRET of the first failure of each size, offset of
 *              each block from «bloque»; then all of them are freed
 *   doble      the first block of «agotar» freed again
 *   reuso      4 DWORDs written with 0x5A5A5A5A, freed and asked for again:
 *              same address or not, and the content
 *   hilo2      a thread created afterwards: content of the «bloque» DWORD in
 *              it, its own block of 1 DWORD
 *   qm1, qm2   DosQueryMem over the 64 KB block that holds the page, region
 *              by region (offset, length, flags), from thread 1 and from
 *              thread 2
 *   qm30, qma8, qm1000
 *              (added after the run of 29 October 2026, D-193) DosQueryMem
 *              region by region from +0x30 (the first block), +0xA8 (the
 *              last DWORD) and +0x1000 (the second page) of the 64 KB block
 *              to its end, from thread 1
 *   barrido    DosAllocMem reservations of 16 MB, then 1 MB, then 64 KB,
 *              until each size fails: whether one overlaps that 64 KB block;
 *              all of them are freed
 *   freemem    DosFreeMem on the page (last, since it could free it)
 *
 * TLMP.EXE (-DTLM_PADRE; ArcaOS only, D-160: DosAllocSharedMem and
 * DosExecPgm are outside the map): asks for 1 DWORD (padre: address),
 * scans its 64 KB block (qmp), sweeps the same way with DosAllocSharedMem
 * (OBJ_GETTABLE, unnamed; barrido_comp) and then runs TLM.EXE with
 * EXEC_SYNC while it keeps its block, so the output holds the address in two
 * processes (the child writes its own lines, with its header, in the middle)
 * and the RESULTCODES of the child (hijo).
 */

#include "s0.h"

#define BLOQUE 0x10000u
#define TRAMOS 16

/* A DosQueryMem scan of a range, region by region. */
typedef struct {
    ULONG n;
    ULONG off[TRAMOS], cb[TRAMOS], flag[TRAMOS], rc[TRAMOS];
} ESCANEO;

static void escanear(ESCANEO *s, ULONG base, ULONG tam)
{
    ULONG off = 0;

    s->n = 0;
    while (off < tam && s->n < TRAMOS) {
        ULONG cb = tam - off, fl = 0;
        APIRET rc = DosQueryMem((void *)(base + off), &cb, &fl);

        s->off[s->n] = off;
        s->cb[s->n] = cb;
        s->flag[s->n] = fl;
        s->rc[s->n] = rc;
        s->n++;
        if (rc != 0 || cb == 0)
            break;
        off += cb;
    }
}

static const char HEX[] = "0123456789abcdef";

/* Field «t<i>_<sufijo>» of region i (one hexadecimal digit). */
static const char *campo_tramo(ULONG i, const char *sufijo)
{
    static char campo[16];
    ULONG k = 0;

    campo[0] = 't';
    campo[1] = HEX[i];
    campo[2] = '_';
    while (sufijo[k] != 0 && k < 12) {
        campo[3 + k] = sufijo[k];
        k++;
    }
    campo[3 + k] = 0;
    return campo;
}

static void escribir_escaneo(const char *caso, const ESCANEO *s)
{
    ULONG i;

    s0_dec(caso, "tramos", s->n);
    for (i = 0; i < s->n; i++) {
        s0_hex(caso, campo_tramo(i, "off"), s->off[i]);
        s0_hex(caso, campo_tramo(i, "cb"), s->cb[i]);
        s0_hex(caso, campo_tramo(i, "flag"), s->flag[i]);
        s0_dec(caso, campo_tramo(i, "apiret"), s->rc[i]);
    }
}

/* Reservation sweep: sizes of 16 MB, 1 MB and 64 KB, each until it fails. */
#define RESERVAS 2048
static void *res[RESERVAS];

static void barrido(const char *caso, ULONG lo, int compartida)
{
    static const ULONG tam[3] = { 0x1000000u, 0x100000u, 0x10000u };
    static const char *const nombre[3] = { "rc16m", "rc1m", "rc64k" };
    ULONG n = 0, k, solapa = 0, abajo = 0, arriba = 0xFFFFFFFFu, fallos = 0;
    ULONG hi = lo + BLOQUE;

    for (k = 0; k < 3; k++) {
        APIRET rc = 0;

        while (n < RESERVAS) {
            void *p = 0;
            ULONG a;

#ifdef TLM_PADRE
            if (compartida)
                rc = DosAllocSharedMem(&p, 0, tam[k], PAG_READ | PAG_WRITE | OBJ_GETTABLE);
            else
#endif
                rc = DosAllocMem(&p, tam[k], PAG_READ | PAG_WRITE);
            if (rc != 0)
                break;
            res[n++] = p;
            a = (ULONG)p;
            if (a < hi && a + tam[k] > lo)
                solapa = 1;
            if (a + tam[k] <= lo && a + tam[k] > abajo)
                abajo = a + tam[k];
            if (a >= hi && a < arriba)
                arriba = a;
        }
        s0_dec(caso, nombre[k], rc);
    }
    (void)compartida;
    s0_dec(caso, "reservas", n);
    s0_dec(caso, "solapa", solapa);
    s0_hex(caso, "fin_abajo", abajo);
    s0_hex(caso, "ini_arriba", arriba);
    while (n > 0)
        if (DosFreeMem(res[--n]) != 0)
            fallos++;
    s0_dec(caso, "fallos_free", fallos);
}

static ULONG *pedir(const char *caso, ULONG cdw)
{
    ULONG *p = 0;

    s0_dec(caso, "apiret", DosAllocThreadLocalMemory(cdw, &p));
    return p;
}

#ifndef TLM_PADRE

static ULONG *b1;
static ESCANEO qm[2], qmd;
static ULONG pagina;
static volatile ULONG visto2, rc2, *dir2;

static void __syscall hilo(ULONG arg)
{
    (void)arg;
    visto2 = *b1;
    escanear(&qm[1], pagina & ~(BLOQUE - 1), BLOQUE);
    rc2 = DosAllocThreadLocalMemory(1, (ULONG **)&dir2);
}

ULONG __syscall sonda(const S0_ENTRADA *e)
{
    ULONG *ag[40], *r1, *r2;
    ULONG n = 0, dw = 0, i, tid = 0;
    APIRET rc, rc8 = 0, rc1 = 0;

    (void)e;
    s0_ini("TLM");
    pedir("nueve", 9);
    pedir("cero", 0);

    b1 = pedir("bloque", 1);
    s0_hex("bloque", "dir", (ULONG)b1);
    if (b1 == 0)
        return 1;
    pagina = (ULONG)b1 & ~0xFFFu;
    s0_hex4("bloque", "off_pagina", (ULONG)b1 & 0xFFFu);
    s0_hex("bloque", "inicial", *b1);
    *b1 = 0xA1A1A1A1u;

    /* Exhaustion: blocks of 8, then of 1, until each size fails. */
    while (n < 40 && (rc8 = DosAllocThreadLocalMemory(8, &ag[n])) == 0)
        n++, dw += 8;
    while (n < 40 && (rc1 = DosAllocThreadLocalMemory(1, &ag[n])) == 0)
        n++, dw += 1;
    s0_dec("agotar", "dwords", dw);
    s0_dec("agotar", "bloques", n);
    s0_dec("agotar", "rc8", rc8);
    s0_dec("agotar", "rc1", rc1);
    for (i = 0; i < n; i++) {
        static char campo[] = "bXX";

        campo[1] = HEX[i >> 4];
        campo[2] = HEX[i & 15];
        s0_hex4("agotar", campo, (ULONG)ag[i] - (ULONG)b1);
    }
    rc = 0;
    for (i = 0; i < n; i++)
        if (DosFreeThreadLocalMemory(ag[i]) != 0)
            rc++;
    s0_dec("agotar", "fallos_free", rc);
    if (n > 0)
        s0_dec("doble", "apiret", DosFreeThreadLocalMemory(ag[0]));

    r1 = pedir("reuso", 4);
    if (r1 != 0) {
        for (i = 0; i < 4; i++)
            r1[i] = 0x5A5A5A5Au;
        s0_dec("reuso", "libera", DosFreeThreadLocalMemory(r1));
        r2 = pedir("reuso2", 4);
        s0_dec("reuso", "misma_dir", r1 == r2);
        if (r2 != 0)
            for (i = 0; i < 4; i++) {
                static char campo[] = "c0";

                campo[1] = (char)('0' + i);
                s0_hex("reuso", campo, r2[i]);
            }
    }

    escanear(&qm[0], pagina & ~(BLOQUE - 1), BLOQUE);
    rc = DosCreateThread(&tid, hilo, 0, CREATE_READY | STACK_COMMITTED, 0x8000);
    s0_dec("hilo2", "crear", rc);
    if (rc == 0)
        s0_dec("hilo2", "esperar", DosWaitThread(&tid, DCWW_WAIT));
    s0_hex("hilo2", "visto", visto2);
    s0_dec("hilo2", "apiret", rc2);
    s0_hex4("hilo2", "menos_bloque", (ULONG)dir2 - (ULONG)b1);
    s0_hex("hilo1", "bloque_tras", *b1);

    s0_hex("qm", "base", pagina & ~(BLOQUE - 1));
    s0_hex4("qm", "off_pagina", pagina & (BLOQUE - 1));
    escribir_escaneo("qm1", &qm[0]);
    escribir_escaneo("qm2", &qm[1]);
    /* From inside the 64 KB block (D-193: provisional until this run). */
    escanear(&qmd, (pagina & ~(BLOQUE - 1)) + 0x30, BLOQUE - 0x30);
    escribir_escaneo("qm30", &qmd);
    escanear(&qmd, (pagina & ~(BLOQUE - 1)) + 0xA8, BLOQUE - 0xA8);
    escribir_escaneo("qma8", &qmd);
    escanear(&qmd, (pagina & ~(BLOQUE - 1)) + 0x1000, BLOQUE - 0x1000);
    escribir_escaneo("qm1000", &qmd);

    barrido("barrido", pagina & ~(BLOQUE - 1), 0);
    s0_dec("freemem", "apiret", DosFreeMem((void *)pagina));
    return 0;
}

#else

ULONG __syscall sonda(const S0_ENTRADA *e)
{
    static char objeto[64];
    ESCANEO qmp;
    RESULTCODES r;
    ULONG *b;
    APIRET rc;

    (void)e;
    s0_ini("TLM");
    b = pedir("padre", 1);
    s0_hex("padre", "dir", (ULONG)b);
    if (b == 0)
        return 1;
    *b = 0xB0B0B0B0u;
    escanear(&qmp, (ULONG)b & ~(BLOQUE - 1), BLOQUE);
    escribir_escaneo("qmp", &qmp);
    barrido("barrido_comp", (ULONG)b & ~(BLOQUE - 1), 1);
    r.codeTerminate = r.codeResult = 0xEEEEEEEEu;
    rc = DosExecPgm(objeto, sizeof objeto, EXEC_SYNC, "TLM.EXE\0", 0, &r, "TLM.EXE");
    s0_dec("hijo", "apiret", rc);
    s0_hex("hijo", "terminate", r.codeTerminate);
    s0_hex("hijo", "result", r.codeResult);
    s0_hex("padre", "bloque_tras", *b);
    return 0;
}

#endif
