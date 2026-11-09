/*
 * SINKMED.EXE (Spec S11, R0; D-224): measures DosWrite towards the sink
 * server, handle 3 of the s11 image, on the output library of S0.
 *
 * Under Fusion the time stamp counter jumps in fixed steps of about 62.5 µs
 * when the guest leaves the virtual machine (D-201), so a single DosWrite
 * cannot be timed. For every size of D-224 it writes batches of DosWrite
 * lasting at least UMBRAL_C cycles (about 100 ms; the counter has a coarse
 * resolution of a few ms in practice) and reports the median and
 * the p95 of the cycles per call among MUESTRAS batches and the number of
 * io.write calls that sink received. Then it verifies the content by the sum
 * of the bytes and, in batches as well, the cost of DosCreateThread with
 * DosWaitThread on the same slot. Times are in cycles of the counter;
 * scripts/s11_medidas.py converts them with «time: tsc hz» of COM2.
 */

#include "s0.h"

#define H_SINK 3u
#define MUESTRAS 51u
#define P95 48u                 /* index of the sorted samples */
#define UMBRAL_C 330000000u     /* minimum cycles of a batch: about 100 ms */
#define LOTE_MAX 0x10000u
#define MAX_TAM 0x100000u
#define PILA 0x4000u
#define FLAGS_HILO (CREATE_READY | STACK_COMMITTED)

/* Actions of the sink control channel, as test/s11/README.md. */
#define CTL_RESET 0
#define CTL_ESCRITURAS 1
#define CTL_SUMA 2
#define CTL_SUMA_SI 3
#define CTL_SUMA_NO 4

ULONG __syscall sk_rdtsc(void);
/* Test API of the s11 image (test/s11/api/sinkapi.toml). */
APIRET __syscall SinkRead(ULONG ulCorte, void *pBuf, ULONG cb, ULONG *pcbActual);

static const ULONG tamanos[] = { 1u, 64u, 440u, 441u, 4096u, 16384u, 65536u, 1048576u };
static const char *const casos[] = { "m1", "m64", "m440", "m441", "m4k", "m16k", "m64k", "m1m" };
static const char *const sumas[] = { "s1", "s64", "s440", "s441", "s4k", "s16k", "s64k", "s1m" };
static const char *const lecturas[] = { "l1", "l64", "l440", "l441", "l4k", "l16k", "l64k", "l1m" };
#define NT (sizeof tamanos / sizeof tamanos[0])

static UCHAR *buf;
static ULONG fallas;
static ULONG muestra[MUESTRAS];

static ULONG ctl(long accion)
{
    ULONG v = 0;

    if (DosSetFilePtr(H_SINK, accion, FILE_BEGIN, &v) != 0)
        fallas++;
    return v;
}

/* Cycles of lote calls of DosWrite of tam bytes. */
static ULONG lote_c(ULONG tam, ULONG lote)
{
    ULONG i, n, ini = sk_rdtsc();

    for (i = 0; i < lote; i++) {
        if (DosWrite(H_SINK, buf, tam, &n) != 0 || n != tam)
            fallas++;
    }
    return sk_rdtsc() - ini;
}

static void ordenar(ULONG *v, ULONG n)
{
    ULONG i, j, x;

    for (i = 1; i < n; i++) {
        x = v[i];
        for (j = i; j > 0 && v[j - 1] > x; j--)
            v[j] = v[j - 1];
        v[j] = x;
    }
}

static void serie(const char *caso, ULONG tam)
{
    ULONG lote = 1, i, escrituras;

    while (lote < LOTE_MAX && lote_c(tam, lote) < UMBRAL_C)
        lote *= 2;
    ctl(CTL_RESET);
    for (i = 0; i < MUESTRAS; i++)
        muestra[i] = lote_c(tam, lote) / lote;
    escrituras = ctl(CTL_ESCRITURAS);
    ordenar(muestra, MUESTRAS);
    s0_dec(caso, "tam", tam);
    s0_dec(caso, "lote", lote);
    s0_dec(caso, "muestras", MUESTRAS);
    s0_dec(caso, "mediana_c", muestra[MUESTRAS / 2]);
    s0_dec(caso, "p95_c", muestra[P95]);
    s0_dec(caso, "escrituras", escrituras);
}

/* Writes tam bytes with the sum enabled and compares it with the expected one. */
static void verificar(const char *caso, ULONG tam)
{
    ULONG i, n, esperada = 0, obtenida;

    for (i = 0; i < tam; i++)
        esperada += buf[i];
    ctl(CTL_SUMA_SI);
    ctl(CTL_RESET);
    if (DosWrite(H_SINK, buf, tam, &n) != 0 || n != tam)
        fallas++;
    obtenida = ctl(CTL_SUMA);
    ctl(CTL_SUMA_NO);
    if (obtenida != esperada)
        fallas++;
    s0_dec(caso, "esperada", esperada);
    s0_dec(caso, "obtenida", obtenida);
}

/* Reads tam bytes with SinkRead (corte, or 0 for all) and checks the amount and the pattern. */
static void leer(const char *caso, ULONG tam, ULONG corte)
{
    ULONG i, n = 0xFFFFFFFFu, esperado = corte != 0 && corte < tam ? corte : tam;
    APIRET r;

    for (i = 0; i < MAX_TAM; i++)
        buf[i] = 0;
    ctl(CTL_RESET);
    r = SinkRead(corte, buf, tam, &n);
    if (r != 0 || n != esperado)
        fallas++;
    for (i = 0; i < esperado; i++) {
        if (buf[i] != (UCHAR)(i * 13u + 1u)) {
            fallas++;
            break;
        }
    }
    /* A short read leaves the rest of the buffer untouched. */
    for (i = esperado; i < esperado + 16u && i < MAX_TAM; i++) {
        if (buf[i] != 0)
            fallas++;
    }
    s0_dec(caso, "leidos", n);
    s0_dec(caso, "error", r);
}

static void __syscall hilo(ULONG a)
{
    (void)a;
    DosExit(EXIT_THREAD, 0);
}

/* Cycles of lote rounds of DosCreateThread and DosWaitThread. */
static ULONG lote_hilo(ULONG lote)
{
    ULONG i, tid, r, ini = sk_rdtsc();

    for (i = 0; i < lote; i++) {
        r = DosCreateThread(&tid, hilo, 0, FLAGS_HILO, PILA);
        if (r != 0) {
            s0_dec("hilo", "crear", r);
            fallas++;
            continue;
        }
        /* 309: the thread already ended before the wait, a legitimate race. */
        r = DosWaitThread(&tid, DCWW_WAIT);
        if (r != 0 && r != 309) {
            s0_dec("hilo", "esperar", r);
            fallas++;
        }
    }
    return sk_rdtsc() - ini;
}

static void costo_hilo(void)
{
    ULONG lote = 1, i;

    while (lote < LOTE_MAX && lote_hilo(lote) < UMBRAL_C)
        lote *= 2;
    for (i = 0; i < MUESTRAS; i++)
        muestra[i] = lote_hilo(lote) / lote;
    ordenar(muestra, MUESTRAS);
    s0_dec("hilo", "lote", lote);
    s0_dec("hilo", "mediana_c", muestra[MUESTRAS / 2]);
    s0_dec("hilo", "p95_c", muestra[P95]);
}

static void rellenar(void)
{
    ULONG i;

    for (i = 0; i < MAX_TAM; i++)
        buf[i] = (UCHAR)(i * 13u + (i >> 8) + 1u);
}

ULONG __syscall sonda(const S0_ENTRADA *e)
{
    ULONG i, n;

    (void)e;
    s0_ini("SINKMED");
    if (DosAllocMem((void **)&buf, MAX_TAM, PAG_READ | PAG_WRITE | PAG_COMMIT) != 0) {
        s0_dec("alloc", "falla", 1);
        return 1;
    }
    rellenar();
    /* The first write fills the route cache of the monitor. */
    if (DosWrite(H_SINK, buf, 1, &n) != 0)
        fallas++;
    for (i = 0; i < NT; i++)
        serie(casos[i], tamanos[i]);
    for (i = 0; i < NT; i++)
        verificar(sumas[i], tamanos[i]);
    /* The reads zero the buffer: verificar runs first; the writes after them refill it. */
    for (i = 0; i < NT; i++)
        leer(lecturas[i], tamanos[i], 0);
    leer("corte0", 0x20000u, 440u);
    leer("corte1", 0x20000u, 5000u);
    leer("corte2", 0x20000u, 0x12000u);
    leer("corte3", 0x100u, 100u);
    costo_hilo();
    s0_dec("fin", "fallas", fallas);
    return fallas == 0 ? 0u : 1u;
}
