/*
 * S12ARCH.EXE (Spec S12, R5; test/s12/README.md): cases 7, 1 (same process),
 * 2, 3 and 6 of ARCHIVOS repeated in os2sel4, with the case and field names of
 * the probe (test/s0/archivos/archivos.c), so that scripts/s12_comprobar.py
 * compares them with the ArcaOS run of docs/investigacion/s0/2026-11-11/.
 * Then the measurements of R5 with the method of SINKMED (test/s11/sinkmed.c):
 * DosRead of 64 KB and of the whole limit through the window (D-253, 2), and
 * DosOpen with DosClose on an existing file (D-256, 4).
 *
 * Differences with ARCHIVOS:
 * - No folder: files has none, and a name goes to C:\ (D-254, 4).
 * - No DosDelete (outside S12): a file is emptied with
 *   OPEN_ACTION_REPLACE_IF_EXISTS, so that its bytes return to the limit
 *   («vaciar» fields where ARCHIVOS has «borrar»).
 * - No children: the open from another process is the native image s12n.
 * - The sizes derive from the space limit S12_LIMITE, which
 *   scripts/s0-build.sh reads from files_space of idl/servers.toml (D-253,
 *   3): the writers of cases 2 and 3 use 64 KB and half the limit; the large
 *   read and case 6 use the whole limit. Every file is empty at the end.
 * - Every phase of cases 2 and 3 also reports «desalineadas»: the words of a
 *   writer whose index is not their offset / 4.
 */

#include "s0.h"

#ifndef S12_LIMITE
#error "S12_LIMITE: files_space of idl/servers.toml (scripts/s0-build.sh)"
#endif

/* Rows «DosOpen, fsOpenFlags», «DosOpen, fsOpenMode» and «Constantes OPEN_*
 * del Toolkit 4.5» (S12 R0): cp1.inf toc:761 and toc:762, addendum.inf
 * toc:35, bsedos.h lines 650-762. */
#define OPEN_ACTION_FAIL_IF_NEW 0x00u
#define OPEN_ACTION_FAIL_IF_EXISTS 0x00u
#define OPEN_ACCESS_READONLY 0x00u
#define OPEN_ACCESS_WRITEONLY 0x01u
#define OPEN_SHARE_DENYREADWRITE 0x10u
#define OPEN_SHARE_DENYWRITE 0x20u
#define OPEN_SHARE_DENYREAD 0x30u
#define OPEN_FLAGS_NOINHERIT 0x80u
#define QSV_MS_COUNT 14u

#define LIMITE ((ULONG)S12_LIMITE)
#define MITAD (LIMITE / 2u)
#define NADA 0xEEEEEEEEu
#define LIMITE_MS 60000u     /* longest wait for a writer */
#define MAX_SEG 64u          /* segments printed for a phase */
#define TAM_LECTURA (LIMITE + 0x10000u)
#define PILA 16384u

/* Measurements: as SINKMED (test/s11/sinkmed.c). */
#define MUESTRAS 51u
#define P95 48u
#define UMBRAL_C 330000000u  /* minimum cycles of a batch: about 100 ms */
#define LOTE_MAX 0x10000u

#define ESTADO_SIN_EMPEZAR 0u
#define ESTADO_EN_CURSO 1u
#define ESTADO_TERMINADO 2u

ULONG __syscall sk_rdtsc(void);   /* test/s11/sinke.asm */

typedef struct {
    ULONG h, abrir, tag, tam;
    ULONG *buf;
    volatile ULONG listo, estado;
    volatile ULONG *propio, *otro;
    ULONG rc_open, rc, pcb, pos, t0, t1, otro_ini, otro_fin;
} ESCRITOR;

static char ruta[64];
static char nombre[48];
static char campo[48];
static volatile ULONG ya;
static ULONG *bloque;     /* LIMITE bytes: the two writers, then the large file */
static ULONG *lectura;    /* TAM_LECTURA bytes */
static ULONG fallas;
static ULONG muestra[MUESTRAS];

static ULONG ms(void)
{
    ULONG v = 0;

    DosQuerySysInfo(QSV_MS_COUNT, QSV_MS_COUNT, &v, sizeof v);
    return v;
}

static char *poner(char *d, const char *s)
{
    while (*s)
        *d++ = *s++;
    *d = 0;
    return d;
}

static char *poner_dec(char *d, ULONG v)
{
    char t[12];
    int n = 0;

    do {
        t[n++] = (char)('0' + v % 10);
        v /= 10;
    } while (v);
    while (n)
        *d++ = t[--n];
    *d = 0;
    return d;
}

/* The name of a file, in ruta: there is no working folder. */
static const char *en_trabajo(const char *archivo)
{
    poner(ruta, archivo);
    return ruta;
}

static const char *nombre2(char *d, const char *a, const char *b, ULONG n, int con_n)
{
    char *p = poner(poner(d, a), b);

    if (con_n)
        poner_dec(p, n);
    return d;
}

static APIRET abrir(const char *r, ULONG *h, ULONG *accion, ULONG flags, ULONG modo)
{
    *h = NADA;
    *accion = NADA;
    return DosOpen(r, h, accion, 0, FILE_NORMAL, flags, modo, 0);
}

/* Empty file r (created or replaced), closed. */
static APIRET vaciar(const char *r)
{
    ULONG h, a;
    APIRET rc = abrir(r, &h, &a, OPEN_ACTION_CREATE_IF_NEW | OPEN_ACTION_REPLACE_IF_EXISTS,
                      OPEN_SHARE_DENYNONE | OPEN_ACCESS_READWRITE | OPEN_FLAGS_NOINHERIT);

    if (rc == 0)
        DosClose(h);
    return rc;
}

static ULONG posicion(ULONG h)
{
    ULONG p = NADA;

    if (DosSetFilePtr(h, 0, FILE_CURRENT, &p) != 0)
        return NADA;
    return p;
}

/* --- Case 7: basic cases (as ARCHIVOS BASICOS) -------------------------------- */

static void basico_abrir(const char *caso, const char *r, ULONG flags, ULONG modo, ULONG cb, ULONG *h)
{
    ULONG a = NADA;
    APIRET rc;

    *h = NADA;
    rc = DosOpen(r, h, &a, cb, FILE_NORMAL, flags, modo | OPEN_FLAGS_NOINHERIT, 0);
    s0_dec(caso, "apiret", rc);
    s0_hex(caso, "accion", a);
    s0_hex(caso, "handle", *h);
    if (rc != 0)
        *h = NADA;
}

static void basico_rw(const char *caso, ULONG h, int escribir, const void *b, ULONG n)
{
    ULONG cb = NADA, antes = posicion(h);
    APIRET rc = escribir ? DosWrite(h, b, n, &cb) : DosRead(h, (void *)b, n, &cb);

    s0_dec(caso, "apiret", rc);
    s0_hex(caso, "pcb", cb);
    s0_hex(caso, "pos_antes", antes);
    s0_hex(caso, "pos", posicion(h));
}

static void basicos(void)
{
    static const char diez[] = "0123456789";
    char b[100];
    ULONG h, h2, tam = NADA;
    const char *r;

    r = en_trabajo("BAS.TMP");
    basico_abrir("crear", r, OPEN_ACTION_CREATE_IF_NEW | OPEN_ACTION_FAIL_IF_EXISTS,
                 OPEN_SHARE_DENYNONE | OPEN_ACCESS_READWRITE, 0, &h);
    if (h == NADA)
        return;
    basico_rw("escribir_10", h, 1, diez, 10);
    basico_rw("escribir_0", h, 1, diez, 0);
    s0_dec("cerrar_crear", "apiret", DosClose(h));
    basico_abrir("abrir", r, OPEN_ACTION_FAIL_IF_NEW | OPEN_ACTION_OPEN_IF_EXISTS,
                 OPEN_SHARE_DENYNONE | OPEN_ACCESS_READWRITE, 0, &h);
    basico_rw("leer_0", h, 0, b, 0);
    basico_rw("leer_100", h, 0, b, 100);
    s0_texto("leer_100", "datos", b, 10);
    basico_rw("leer_fin", h, 0, b, 100);
    DosClose(h);
    basico_abrir("abrir_ambas", r, OPEN_ACTION_CREATE_IF_NEW | OPEN_ACTION_OPEN_IF_EXISTS,
                 OPEN_SHARE_DENYNONE | OPEN_ACCESS_READWRITE, 0, &h);
    DosClose(h);
    basico_abrir("existe_falla", r, OPEN_ACTION_CREATE_IF_NEW | OPEN_ACTION_FAIL_IF_EXISTS,
                 OPEN_SHARE_DENYNONE | OPEN_ACCESS_READWRITE, 0, &h);
    if (h != NADA)
        DosClose(h);
    basico_abrir("reemplazar", r, OPEN_ACTION_FAIL_IF_NEW | OPEN_ACTION_REPLACE_IF_EXISTS,
                 OPEN_SHARE_DENYNONE | OPEN_ACCESS_READWRITE, 0, &h);
    if (h != NADA) {
        DosSetFilePtr(h, 0, FILE_END, &tam);
        s0_hex("reemplazar", "tam", tam);
        DosClose(h);
    }
    basico_abrir("solo_lectura", r, OPEN_ACTION_OPEN_IF_EXISTS, OPEN_SHARE_DENYNONE | OPEN_ACCESS_READONLY, 0, &h);
    if (h != NADA) {
        basico_rw("escribir_solo_lectura", h, 1, diez, 10);
        DosClose(h);
    }
    basico_abrir("reemplazar_cb_solo_lectura", r, OPEN_ACTION_REPLACE_IF_EXISTS,
                 OPEN_SHARE_DENYNONE | OPEN_ACCESS_READONLY, 100, &h);
    if (h != NADA)
        DosClose(h);
    basico_abrir("compartir_0", r, OPEN_ACTION_OPEN_IF_EXISTS, OPEN_ACCESS_READWRITE, 0, &h);
    if (h != NADA)
        DosClose(h);
    basico_abrir("compartir_50", r, OPEN_ACTION_OPEN_IF_EXISTS, 0x50u | OPEN_ACCESS_READWRITE, 0, &h);
    if (h != NADA)
        DosClose(h);
    basico_abrir("acceso_3", r, OPEN_ACTION_OPEN_IF_EXISTS, OPEN_SHARE_DENYNONE | 3u, 0, &h);
    if (h != NADA)
        DosClose(h);
    basico_abrir("inexistente", en_trabajo("NOEXISTE.TMP"), OPEN_ACTION_FAIL_IF_NEW | OPEN_ACTION_OPEN_IF_EXISTS,
                 OPEN_SHARE_DENYNONE | OPEN_ACCESS_READWRITE, 0, &h);
    if (h != NADA)
        DosClose(h);
    /* Handle 0: close standard input and open a file. */
    s0_dec("cerrar_0", "apiret", DosClose(0));
    r = en_trabajo("CERO.TMP");
    basico_abrir("handle_0", r, OPEN_ACTION_CREATE_IF_NEW | OPEN_ACTION_REPLACE_IF_EXISTS,
                 OPEN_SHARE_DENYNONE | OPEN_ACCESS_READWRITE, 0, &h);
    if (h != NADA) {
        basico_rw("handle_0_escribir", h, 1, diez, 10);
        DosSetFilePtr(h, 0, FILE_BEGIN, &tam);
        basico_rw("handle_0_leer", h, 0, b, 100);
        basico_abrir("handle_0_otro", r, OPEN_ACTION_OPEN_IF_EXISTS, OPEN_SHARE_DENYNONE | OPEN_ACCESS_READWRITE, 0,
                     &h2);
        if (h2 != NADA)
            DosClose(h2);
        s0_dec("handle_0_cerrar", "apiret", DosClose(h));
    }
    s0_dec("handle_0_vaciar", "apiret", vaciar(r));
}

/* --- Case 1: sharing matrix from the same process ------------------------------ */

static const ULONG modos[] = {OPEN_SHARE_DENYREADWRITE, OPEN_SHARE_DENYWRITE, OPEN_SHARE_DENYREAD,
                              OPEN_SHARE_DENYNONE};
static const char *const modo_nombre[] = {"drw", "dw", "dr", "dn"};
static const ULONG accesos[] = {OPEN_ACCESS_READONLY, OPEN_ACCESS_WRITEONLY, OPEN_ACCESS_READWRITE};
static const char *const acceso_nombre[] = {"r", "w", "rw"};

static char *par(char *d, ULONG k)
{
    return poner(poner(poner(d, modo_nombre[k / 3]), "_"), acceso_nombre[k % 3]);
}

static ULONG fs_modo(ULONG k)
{
    return modos[k / 3] | accesos[k % 3];
}

static void compartir(void)
{
    ULONG k1, k2, h1, h2, a;
    APIRET rc, rc2;
    char *p;

    rc = vaciar(en_trabajo("COMP.TMP"));
    if (rc != 0) {
        s0_dec("compartir", "vaciar", rc);
        return;
    }
    for (k1 = 0; k1 < 12; k1++)
        for (k2 = 0; k2 < 12; k2++) {
            p = par(campo, k1);
            p = poner(p, "__");
            par(p, k2);
            rc = abrir(ruta, &h1, &a, OPEN_ACTION_OPEN_IF_EXISTS, fs_modo(k1) | OPEN_FLAGS_NOINHERIT);
            if (rc != 0) {
                s0_dec("primera", campo, rc);
                continue;
            }
            rc2 = abrir(ruta, &h2, &a, OPEN_ACTION_OPEN_IF_EXISTS, fs_modo(k2) | OPEN_FLAGS_NOINHERIT);
            if (rc2 == 0)
                DosClose(h2);
            s0_dec("mismo", campo, rc2);
            s0_dec("cerrar", campo, DosClose(h1));
            if (rc2 != 0) {
                rc2 = abrir(ruta, &h2, &a, OPEN_ACTION_OPEN_IF_EXISTS, fs_modo(k2) | OPEN_FLAGS_NOINHERIT);
                if (rc2 == 0)
                    DosClose(h2);
                s0_dec("mismo_cerrado", campo, rc2);
            }
        }
}

/* --- Cases 2 and 3: two writers ------------------------------------------------- */

/* Reads the whole file r into lectura; returns the bytes read. */
static ULONG leer_todo(const char *caso, const char *r)
{
    ULONG h, a, n, total = 0;
    APIRET rc = abrir(r, &h, &a, OPEN_ACTION_OPEN_IF_EXISTS,
                      OPEN_SHARE_DENYNONE | OPEN_ACCESS_READONLY | OPEN_FLAGS_NOINHERIT);

    if (rc != 0) {
        s0_dec(caso, "leer_abrir", rc);
        return 0;
    }
    for (;;) {
        n = 0;
        rc = DosRead(h, (char *)lectura + total, TAM_LECTURA - total, &n);
        if (rc != 0 || n == 0)
            break;
        total += n;
        if (total >= TAM_LECTURA)
            break;
    }
    if (rc != 0)
        s0_dec(caso, "leer_apiret", rc);
    DosClose(h);
    return total;
}

/* Segments of consecutive words of one writer, as ARCHIVOS, and the words of
 * a writer whose index is not their offset / 4 («desalineadas»). */
static void segmentos(const char *caso, ULONG bytes, ULONG max)
{
    const ULONG *w = lectura;
    ULONG n = bytes / 4, i = 0, k = 0, ini, tag;
    ULONG tag_bytes[3] = {0, 0, 0}, tag_seg[3] = {0, 0, 0}, otros = 0, saltos = 0, desalineadas = 0;
    ULONG visto[3] = {0, 0, 0}, ultimo[3] = {0, 0, 0};
    char *p;

    for (i = 0; i < n; i++) {
        tag = w[i] >> 28;
        if (w[i] == 0 || tag > 2)
            continue;
        if (visto[tag] && (w[i] & 0x0FFFFFFFu) != ultimo[tag] + 1)
            saltos++;
        if ((w[i] & 0x0FFFFFFFu) != i)
            desalineadas++;
        visto[tag] = 1;
        ultimo[tag] = w[i] & 0x0FFFFFFFu;
    }
    i = 0;
    while (i < n) {
        ini = i;
        while (i + 1 < n && ((w[i] == 0 && w[i + 1] == 0) ||
                             (w[i] != 0 && w[i + 1] == w[i] + 1 && (w[i + 1] >> 28) == (w[i] >> 28))))
            i++;
        i++;
        tag = w[ini] == 0 ? 0 : w[ini] >> 28;
        if (tag <= 2) {
            tag_bytes[tag] += (i - ini) * 4;
            tag_seg[tag]++;
        } else
            otros += (i - ini) * 4;
        if (k < max) {
            p = poner(poner(nombre, caso), "_s");
            poner_dec(p, k);
            s0_dec(nombre, "tag", w[ini] >> 28);
            s0_hex(nombre, "off", ini * 4);
            s0_hex(nombre, "len", (i - ini) * 4);
            s0_hex(nombre, "idx", w[ini] & 0x0FFFFFFFu);
        }
        k++;
    }
    s0_dec(caso, "segmentos", k);
    s0_dec(caso, "tag1_bytes", tag_bytes[1]);
    s0_dec(caso, "tag1_segmentos", tag_seg[1]);
    s0_dec(caso, "tag2_bytes", tag_bytes[2]);
    s0_dec(caso, "tag2_segmentos", tag_seg[2]);
    s0_dec(caso, "ceros_bytes", tag_bytes[0]);
    s0_dec(caso, "saltos", saltos);
    s0_dec(caso, "desalineadas", desalineadas);
    if (otros)
        s0_dec(caso, "otros_bytes", otros);
    if (bytes % 4)
        s0_dec(caso, "resto", bytes % 4);
}

static void __syscall hilo_escritor(ULONG arg)
{
    ESCRITOR *e = (ESCRITOR *)arg;
    ULONG a;

    if (e->abrir)
        e->rc_open = abrir(ruta, &e->h, &a, OPEN_ACTION_OPEN_IF_EXISTS,
                           OPEN_SHARE_DENYNONE | OPEN_ACCESS_READWRITE | OPEN_FLAGS_NOINHERIT);
    e->listo = 1;
    while (!ya)
        DosSleep(0);
    if (e->rc_open != 0)
        return;
    e->t0 = ms();
    *e->propio = ESTADO_EN_CURSO;
    e->otro_ini = *e->otro;
    e->rc = DosWrite(e->h, e->buf, e->tam, &e->pcb);
    e->otro_fin = *e->otro;
    *e->propio = ESTADO_TERMINADO;
    e->t1 = ms();
}

static void escritor_ini(ESCRITOR *e, ULONG tag, ULONG *buf, ULONG tam, ULONG abrir_propio)
{
    ULONG i;

    s0_llenar(e, 0, sizeof *e);
    e->tag = tag;
    e->buf = buf;
    e->tam = tam;
    e->abrir = abrir_propio;
    e->rc = e->pcb = e->otro_ini = e->otro_fin = NADA;
    e->propio = &e->estado;
    for (i = 0; i < tam / 4; i++)
        buf[i] = (tag << 28) | i;
}

static void escritor_informe(const char *caso, const char *w, const ESCRITOR *e)
{
    s0_dec(caso, nombre2(campo, w, "_rc_open", 0, 0), e->rc_open);
    s0_dec(caso, nombre2(campo, w, "_rc", 0, 0), e->rc);
    s0_hex(caso, nombre2(campo, w, "_pcb", 0, 0), e->pcb);
    s0_hex(caso, nombre2(campo, w, "_pos", 0, 0), e->pos);
    s0_dec(caso, nombre2(campo, w, "_otro_al_empezar", 0, 0), e->otro_ini);
    s0_dec(caso, nombre2(campo, w, "_otro_al_terminar", 0, 0), e->otro_fin);
    s0_dec(caso, nombre2(campo, w, "_t0", 0, 0), e->t0);
    s0_dec(caso, nombre2(campo, w, "_t1", 0, 0), e->t1);
}

#define MISMO 0u
#define PROPIOS 1u

/* One phase on an empty file: two writers of tam bytes each, both from
 * position 0, then the read-back; the file is emptied at the end. */
static void fase(const char *caso, ULONG tipo, ULONG tam)
{
    ESCRITOR e1, e2;
    ULONG h = NADA, a, tid1 = 0, tid2 = 0, t0, bytes;
    APIRET rc;

    rc = vaciar(en_trabajo("CONC.TMP"));
    if (rc != 0) {
        s0_dec(caso, "vaciar_antes", rc);
        return;
    }
    ya = 0;
    escritor_ini(&e1, 1, bloque, tam, tipo != MISMO);
    escritor_ini(&e2, 2, bloque + MITAD / 4, tam, tipo != MISMO);
    e1.otro = &e2.estado;
    e2.otro = &e1.estado;
    if (tipo == MISMO) {
        rc = abrir(ruta, &h, &a, OPEN_ACTION_OPEN_IF_EXISTS,
                   OPEN_SHARE_DENYNONE | OPEN_ACCESS_READWRITE | OPEN_FLAGS_NOINHERIT);
        if (rc != 0) {
            s0_dec(caso, "abrir", rc);
            return;
        }
        e1.h = e2.h = h;
    }
    s0_dec(caso, "crear1", DosCreateThread(&tid1, hilo_escritor, (ULONG)&e1, CREATE_READY | STACK_COMMITTED, PILA));
    s0_dec(caso, "crear2", DosCreateThread(&tid2, hilo_escritor, (ULONG)&e2, CREATE_READY | STACK_COMMITTED, PILA));
    t0 = ms();
    while ((!e1.listo || !e2.listo) && ms() - t0 < LIMITE_MS)
        DosSleep(1);
    /* Start barrier: every writer spins on its flag with DosSleep(0). */
    ya = 1;
    DosWaitThread(&tid1, DCWW_WAIT);
    DosWaitThread(&tid2, DCWW_WAIT);
    e1.pos = posicion(e1.h);
    e2.pos = posicion(e2.h);
    escritor_informe(caso, "w1", &e1);
    escritor_informe(caso, "w2", &e2);
    if (tipo == MISMO)
        DosClose(h);
    else {
        if (e1.rc_open == 0)
            DosClose(e1.h);
        if (e2.rc_open == 0)
            DosClose(e2.h);
    }
    bytes = leer_todo(caso, ruta);
    s0_hex(caso, "tam_final", bytes);
    segmentos(caso, bytes, MAX_SEG);
    s0_dec(caso, "vaciar", vaciar(ruta));
}

static void concurrencia(void)
{
    static const ULONG tams[] = {0x10000u, MITAD};
    static const char *const tam_nombre[] = {"_64k", "_mitad"};
    static const char *const fases[] = {"mismo", "propios_cero"};
    char base[32];
    ULONG f, t;

    for (f = 0; f < 2; f++)
        for (t = 0; t < 2; t++)
            fase(nombre2(base, fases[f], tam_nombre[t], 0, 0), f == 0 ? MISMO : PROPIOS, tams[t]);
}

/* --- Measurements (D-253, 2; D-256, 4) ------------------------------------------ */

static ULONG h_grande;
static const char grande[] = "GRANDE.TMP";

/* Cycles of lote rounds of DosSetFilePtr to 0 and DosRead of tam bytes. */
static ULONG lote_leer(ULONG tam, ULONG lote)
{
    ULONG i, n, p, ini = sk_rdtsc();

    for (i = 0; i < lote; i++) {
        if (DosSetFilePtr(h_grande, 0, FILE_BEGIN, &p) != 0)
            fallas++;
        if (DosRead(h_grande, lectura, tam, &n) != 0 || n != tam)
            fallas++;
    }
    return sk_rdtsc() - ini;
}

/* Cycles of lote calls of DosSetFilePtr to 0, the part of lote_leer that is not the read. */
static ULONG lote_mover(ULONG tam, ULONG lote)
{
    ULONG i, p, ini = sk_rdtsc();

    (void)tam;
    for (i = 0; i < lote; i++) {
        if (DosSetFilePtr(h_grande, 0, FILE_BEGIN, &p) != 0)
            fallas++;
    }
    return sk_rdtsc() - ini;
}

/* Cycles of lote rounds of DosOpen of the existing file and DosClose. */
static ULONG lote_abrir(ULONG tam, ULONG lote)
{
    ULONG i, h, a, ini = sk_rdtsc();

    (void)tam;
    for (i = 0; i < lote; i++) {
        if (abrir(grande, &h, &a, OPEN_ACTION_OPEN_IF_EXISTS, OPEN_SHARE_DENYNONE | OPEN_ACCESS_READONLY) != 0) {
            fallas++;
            continue;
        }
        if (DosClose(h) != 0)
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

/* MUESTRAS batches of at least UMBRAL_C cycles; median and p95 per call. */
static void serie(const char *caso, ULONG tam, ULONG (*lote_c)(ULONG, ULONG))
{
    ULONG lote = 1, i;

    while (lote < LOTE_MAX && lote_c(tam, lote) < UMBRAL_C)
        lote *= 2;
    for (i = 0; i < MUESTRAS; i++)
        muestra[i] = lote_c(tam, lote) / lote;
    ordenar(muestra, MUESTRAS);
    s0_dec(caso, "tam", tam);
    s0_dec(caso, "lote", lote);
    s0_dec(caso, "muestras", MUESTRAS);
    s0_dec(caso, "mediana_c", muestra[MUESTRAS / 2]);
    s0_dec(caso, "p95_c", muestra[P95]);
}

/* GRANDE.TMP with the whole limit in one DosWrite, read back and compared. */
static int preparar_grande(void)
{
    ULONG a, n = NADA, i, distintas = 0;
    APIRET rc;

    for (i = 0; i < LIMITE / 4; i++)
        bloque[i] = i * 2654435761u + 1u;
    rc = abrir(grande, &h_grande, &a, OPEN_ACTION_CREATE_IF_NEW | OPEN_ACTION_REPLACE_IF_EXISTS,
               OPEN_SHARE_DENYNONE | OPEN_ACCESS_READWRITE | OPEN_FLAGS_NOINHERIT);
    s0_dec("grande", "abrir", rc);
    if (rc != 0)
        return 0;
    rc = DosWrite(h_grande, bloque, LIMITE, &n);
    s0_dec("grande", "escribir", rc);
    s0_hex("grande", "pcb", n);
    s0_llenar(lectura, 0, LIMITE);
    lote_leer(LIMITE, 1);
    for (i = 0; i < LIMITE / 4; i++)
        if (lectura[i] != bloque[i])
            distintas++;
    s0_dec("grande", "distintas", distintas);
    return rc == 0 && n == LIMITE;
}

static void medir(void)
{
    serie("l64k", 0x10000u, lote_leer);
    serie("llim", LIMITE, lote_leer);
    serie("mover", 0, lote_mover);
    serie("abrir", 0, lote_abrir);
}

/* --- Case 6: the limit full (as ARCHIVOS LLENO) ------------------------------------- */

/* GRANDE.TMP replaced with size 0, then filled in writes of 64 KB, 4 KB, 512
 * bytes and 1 byte; the first write of each size that does not complete. */
static void lleno(void)
{
    static const ULONG tams[] = {0x10000u, 0x1000u, 512u, 1u};
    ULONG h, a, t, n, cb, antes, despues, tam, total = 0;
    APIRET rc;

    rc = abrir(grande, &h, &a, OPEN_ACTION_CREATE_IF_NEW | OPEN_ACTION_REPLACE_IF_EXISTS,
               OPEN_SHARE_DENYNONE | OPEN_ACCESS_READWRITE | OPEN_FLAGS_NOINHERIT);
    s0_dec("lleno", "abrir", rc);
    s0_hex("lleno", "accion", a);
    if (rc != 0)
        return;
    for (t = 0; t < 4; t++) {
        nombre2(nombre, "lleno_", "", tams[t], 1);
        for (n = 0;; n++) {
            antes = posicion(h);
            cb = NADA;
            rc = DosWrite(h, bloque, tams[t], &cb);
            if (rc == 0 && cb == tams[t]) {
                total += cb;
                if (total > 2 * LIMITE)
                    break;
                continue;
            }
            despues = posicion(h);
            tam = NADA;
            DosSetFilePtr(h, 0, FILE_END, &tam);
            s0_dec(nombre, "escrituras", n);
            s0_dec(nombre, "apiret", rc);
            s0_hex(nombre, "pcb", cb);
            s0_hex(nombre, "pos_antes", antes);
            s0_hex(nombre, "pos", despues);
            s0_hex(nombre, "tam", tam);
            DosSetFilePtr(h, (long)despues, FILE_BEGIN, &tam);
            break;
        }
        if (total > 2 * LIMITE) {
            s0_dec("lleno", "limite", 1);
            break;
        }
    }
    s0_dec("lleno", "cerrar", DosClose(h));
    s0_dec("lleno", "vaciar", vaciar(grande));
}

/* --- Entry ----------------------------------------------------------------------- */

ULONG __syscall sonda(const S0_ENTRADA *e)
{
    (void)e;
    s0_ini("S12ARCH");
    if (DosAllocMem((void **)&bloque, LIMITE, PAG_READ | PAG_WRITE | PAG_COMMIT) != 0 ||
        DosAllocMem((void **)&lectura, TAM_LECTURA, PAG_READ | PAG_WRITE | PAG_COMMIT) != 0) {
        s0_dec("memoria", "apiret", 8);
        return 1;
    }
    basicos();
    compartir();
    concurrencia();
    if (preparar_grande())
        medir();
    else
        fallas++;
    s0_dec("grande", "cerrar", DosClose(h_grande));
    lleno();
    s0_dec("fin", "fallas", fallas);
    return fallas == 0 ? 0u : 1u;
}
