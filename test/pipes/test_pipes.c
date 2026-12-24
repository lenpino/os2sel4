/*
 * Host tests of lib/pipes (Spec H7, R4; D-295, D-296). One group per
 * guarantee of D-295 (2), plus the semantics observed by PIPES (R0) and the
 * provisional rules of D-295 (5). The functions of the server are faked:
 * every token handed out is recorded, and each one must end exactly once,
 * answered or dropped.
 */

#include <string.h>

#include "pipes.h"
#include "prueba.h"

int prueba_fallas;
int prueba_checks;

/* --- Storage and fakes ------------------------------------------------------------ */

#define MAX_PIPES 4u
#define MAX_REFS 16u
#define MAX_OPS 8u
#define BLOQUES 32u   /* 16 KB */
#define MAX_FICHAS 256u

static struct pipes_pipe pipes_v[MAX_PIPES];
static struct pipes_ref refs_v[MAX_REFS];
static struct pipes_op ops_v[MAX_OPS];
static uint8_t espacio[BLOQUES * PIPES_BLOQUE];
static uint8_t usado[BLOQUES];
static struct pipes P;

enum { EMITIDA = 1, RESPONDIDA, DESCARTADA, INTERRUMPIDA };

static struct {
    uint32_t estado;      /* EMITIDA, RESPONDIDA or DESCARTADA */
    uint32_t veces;       /* answers plus drops: must end in 1 */
    enum os_status st;
    uint32_t n;           /* bytes written or read */
    uint8_t datos[PIPES_EN_LINEA];
    int con_datos;
} fichas[MAX_FICHAS];
static uint32_t n_fichas;
static int sin_fichas;    /* diferir answers 0: bank full */

static uint64_t f_diferir(void *ctx)
{
    (void)ctx;
    if (sin_fichas || n_fichas + 1 >= MAX_FICHAS)
        return 0;
    n_fichas++;
    fichas[n_fichas].estado = EMITIDA;
    return n_fichas;
}

static void f_escritura(void *ctx, uint64_t ficha, enum os_status st, uint32_t escritos)
{
    (void)ctx;
    CHECK(ficha >= 1 && ficha <= n_fichas);
    fichas[ficha].veces++;
    fichas[ficha].estado = RESPONDIDA;
    fichas[ficha].st = st;
    fichas[ficha].n = escritos;
}

static void f_lectura(void *ctx, uint64_t ficha, const uint8_t *datos, uint32_t n)
{
    (void)ctx;
    CHECK(ficha >= 1 && ficha <= n_fichas);
    fichas[ficha].veces++;
    fichas[ficha].estado = RESPONDIDA;
    fichas[ficha].st = OS_OK;
    fichas[ficha].n = n;
    fichas[ficha].con_datos = datos != 0;
    if (datos != 0 && n <= PIPES_EN_LINEA)
        memcpy(fichas[ficha].datos, datos, n);
}

static void f_descartar(void *ctx, uint64_t ficha)
{
    (void)ctx;
    CHECK(ficha >= 1 && ficha <= n_fichas);
    fichas[ficha].veces++;
    fichas[ficha].estado = DESCARTADA;
}

/* Spec H10, H10d: INTERRUPTED, with the bytes a write already copied. */
static void f_interrumpida(void *ctx, uint64_t ficha, uint32_t lado, uint32_t escritos)
{
    (void)ctx;
    (void)lado;
    CHECK(ficha >= 1 && ficha <= n_fichas);
    fichas[ficha].veces++;
    fichas[ficha].estado = INTERRUMPIDA;
    fichas[ficha].st = OS_INTERRUPTED;
    fichas[ficha].n = escritos;
}

static const struct pipes_fn FN = { 0, f_diferir, f_escritura, f_lectura, f_descartar, f_interrumpida };
static uint8_t marks_mem[8 * 16];
static struct marks marks;

static os_procid_t pa, pb;   /* PID index 3 and 4 */

static void preparar(void)
{
    marks_init(&marks, marks_mem, 8, 16);
    pipes_init(&P, pipes_v, MAX_PIPES, refs_v, MAX_REFS, ops_v, MAX_OPS, espacio, usado, BLOQUES, &FN, &marks);
    memset(fichas, 0, sizeof fichas);
    n_fichas = 0;
    sin_fichas = 0;
    pa = os_procid_make(3, 1);
    pb = os_procid_make(4, 1);
}

/* Every token handed out ended exactly once, and nothing is left in the core. */
static void todo_cerrado(void)
{
    uint32_t i, np, nr, no, nb;

    for (i = 1; i <= n_fichas; i++)
        CHECK_EQ(fichas[i].veces, 1);
    pipes_cuentas(&P, &np, &nr, &no, &nb);
    CHECK_EQ(no, 0);
}

static os_handle_t H(uint32_t i)
{
    return os_handle_make(i, 1);
}

/* A pipe of cap bytes for pa: read end H(10), write end H(11). */
static os_objid_t crear(uint32_t cap)
{
    os_objid_t obj = os_objid(0);
    uint32_t rr, rw;

    CHECK_EQ(pipes_crear(&P, pa, H(10), H(11), cap, &obj, &rr, &rw), OS_OK);
    CHECK_EQ(rr, PIPES_DERECHOS_LECTURA);
    CHECK_EQ(rw, PIPES_DERECHOS_ESCRITURA);
    return obj;
}

static enum os_status escribir(uint32_t pid, uint32_t tid, uint32_t h, const char *s, uint32_t len, int ventana,
                               uint32_t *n, int *dif)
{
    return pipes_escribir(&P, pid, tid, H(h), (const uint8_t *)s, len, ventana, n, dif);
}

/* --- Creation (D-295, 1) ------------------------------------------------------------- */

static void creacion(void)
{
    os_objid_t obj;
    uint32_t rr, rw, np, nr, no, nb, i;

    preparar();
    obj = crear(4096);
    pipes_cuentas(&P, &np, &nr, &no, &nb);
    CHECK_EQ(np, 1);
    CHECK_EQ(nr, 2);
    CHECK_EQ(nb, 8);
    CHECK_EQ((uint32_t)os_objid_v(obj), 0);
    CHECK_EQ(os_objid_v(obj) >> 32, 1);
    /* size 0, no room for the buffer, no free pipe. */
    CHECK_EQ(pipes_crear(&P, pa, H(1), H(2), 0, &obj, &rr, &rw), OS_INVALID_ARGUMENT);
    CHECK_EQ(pipes_crear(&P, pa, H(1), H(2), BLOQUES * PIPES_BLOQUE, &obj, &rr, &rw), OS_NO_MEMORY);
    for (i = 1; i < MAX_PIPES; i++)
        CHECK_EQ(pipes_crear(&P, pa, H(20 + 2 * i), H(21 + 2 * i), 1, &obj, &rr, &rw), OS_OK);
    CHECK_EQ(pipes_crear(&P, pa, H(1), H(2), 1, &obj, &rr, &rw), OS_NO_MEMORY);
    pipes_cuentas(&P, &np, &nr, &no, &nb);
    CHECK_EQ(np, MAX_PIPES);
    CHECK_EQ(nb, 8 + MAX_PIPES - 1);

    /* A failure on the second end (D-295, 1): one free reference left. Nothing is kept. */
    preparar();
    for (i = 0; i + 1 < MAX_REFS; i++)
        refs_v[i].usada = 1;   /* taken by references of other pipes */
    CHECK_EQ(pipes_crear(&P, pa, H(1), H(2), 100, &obj, &rr, &rw), OS_QUOTA_EXCEEDED);
    for (i = 0; i + 1 < MAX_REFS; i++)
        refs_v[i].usada = 0;
    pipes_cuentas(&P, &np, &nr, &no, &nb);
    CHECK_EQ(np, 0);
    CHECK_EQ(nr, 0);
    CHECK_EQ(nb, 0);
    /* The freed pipe has a new generation: an old object is not found. */
    obj = crear(100);
    CHECK_EQ(os_objid_v(obj) >> 32, 2);
    CHECK_EQ(pipes_agregar(&P, pb, H(1), os_objid(1ull << 32), PIPES_DERECHOS_LECTURA), OS_NOT_FOUND);
}

static void referencias(void)
{
    os_objid_t obj;
    uint32_t rights, lado, n;
    int dif;

    preparar();
    obj = crear(100);
    /* The end follows from the rights; both, none or extra rights are refused. */
    CHECK_EQ(pipes_agregar(&P, pb, H(5), obj, PIPES_DERECHOS_LECTURA | PIPES_DERECHO_ESCRIBIR), OS_ACCESS_DENIED);
    CHECK_EQ(pipes_agregar(&P, pb, H(5), obj, PIPES_DERECHO_CONSULTAR), OS_ACCESS_DENIED);
    CHECK_EQ(pipes_agregar(&P, pb, H(5), obj, PIPES_DERECHOS_LECTURA | 0x4u), OS_ACCESS_DENIED);
    CHECK_EQ(pipes_agregar(&P, pb, H(5), os_objid(os_objid_v(obj) + 1), PIPES_DERECHOS_LECTURA), OS_NOT_FOUND);
    CHECK_EQ(pipes_agregar(&P, pb, H(5), obj, PIPES_DERECHOS_ESCRITURA), OS_OK);
    CHECK_EQ(pipes_ref_de(&P, 4, H(5), &rights, &lado), OS_OK);
    CHECK_EQ(lado, PIPES_ESCRITURA);
    CHECK_EQ(pipes_ref_de(&P, 4, os_handle_make(5, 2), &rights, &lado), OS_INVALID_HANDLE);
    CHECK_EQ(pipes_ref_de(&P, 3, H(5), &rights, &lado), OS_INVALID_HANDLE);
    /* BUG-013 (maintenance after H9): the drop of a reference that was never
     * added changes nothing; objref.drop answers OK to objects. */
    pipes_soltar(&P, pb, H(9));
    CHECK_EQ(pipes_ref_de(&P, 4, H(5), &rights, &lado), OS_OK);
    /* Rights: a read on the write end and a write on the read end. */
    CHECK_EQ(pipes_leer(&P, 4, 1, H(5), espacio, 1, 0, 0, &n, &dif), OS_ACCESS_DENIED);
    CHECK_EQ(escribir(3, 1, 10, "x", 1, 0, &n, &dif), OS_ACCESS_DENIED);
    CHECK_EQ(escribir(3, 1, 99, "x", 1, 0, &n, &dif), OS_INVALID_HANDLE);
    /* The read end closed for good: a later add of it is refused. */
    pipes_soltar(&P, pa, H(10));
    CHECK_EQ(pipes_agregar(&P, pb, H(6), obj, PIPES_DERECHOS_LECTURA), OS_NOT_FOUND);
    todo_cerrado();
}

/* --- Semantics observed by PIPES (R0) ------------------------------------------------ */

static void parcial_y_cero(void)
{
    uint8_t b[100];
    uint32_t n;
    int dif;

    preparar();
    crear(4096);
    CHECK_EQ(escribir(3, 1, 11, "0123456789", 10, 0, &n, &dif), OS_OK);
    CHECK_EQ(n, 10);
    CHECK_EQ(dif, 0);
    CHECK_EQ(pipes_leer(&P, 3, 1, H(10), b, 4, 0, 0, &n, &dif), OS_OK);
    CHECK_EQ(n, 4);
    CHECK(memcmp(b, "0123", 4) == 0);
    CHECK_EQ(pipes_leer(&P, 3, 1, H(10), b, 100, 0, 0, &n, &dif), OS_OK);
    CHECK_EQ(n, 6);
    CHECK(memcmp(b, "456789", 6) == 0);
    /* 0 bytes: OK and 0, with data in the pipe and without. */
    CHECK_EQ(escribir(3, 1, 11, "abc", 3, 0, &n, &dif), OS_OK);
    CHECK_EQ(escribir(3, 1, 11, "z", 0, 0, &n, &dif), OS_OK);
    CHECK_EQ(n, 0);
    CHECK_EQ(pipes_leer(&P, 3, 1, H(10), b, 0, 0, 0, &n, &dif), OS_OK);
    CHECK_EQ(n, 0);
    CHECK_EQ(dif, 0);
    CHECK_EQ(pipes_leer(&P, 3, 1, H(10), b, 100, 0, 0, &n, &dif), OS_OK);
    CHECK_EQ(n, 3);
    /* The ring wraps around: a capacity of 7, three rounds. */
    preparar();
    crear(7);
    for (n = 0; n < 3; n++) {
        uint32_t m;

        CHECK_EQ(escribir(3, 1, 11, "abcde", 5, 0, &m, &dif), OS_OK);
        CHECK_EQ(pipes_leer(&P, 3, 1, H(10), b, 100, 0, 0, &m, &dif), OS_OK);
        CHECK_EQ(m, 5);
        CHECK(memcmp(b, "abcde", 5) == 0);
    }
    todo_cerrado();
}

static void bloquea_y_lleno(void)
{
    uint8_t ventana[64], b[100];
    char grande[12];
    uint32_t n, f;
    int dif;

    /* A read on an empty pipe waits; a write answers it, and only then the window is written. */
    preparar();
    crear(4096);
    memset(ventana, 0xEE, sizeof ventana);
    CHECK_EQ(pipes_leer(&P, 3, 1, H(10), ventana, 64, 1, 0, &n, &dif), OS_OK);
    CHECK_EQ(dif, 1);
    f = n_fichas;
    CHECK_EQ(ventana[0], 0xEE);
    CHECK_EQ(escribir(3, 2, 11, "bbbbb", 5, 0, &n, &dif), OS_OK);
    CHECK_EQ(n, 5);
    CHECK_EQ(dif, 0);
    CHECK_EQ(fichas[f].estado, RESPONDIDA);
    CHECK_EQ(fichas[f].n, 5);
    CHECK_EQ(fichas[f].con_datos, 0);
    CHECK(memcmp(ventana, "bbbbb", 5) == 0);
    CHECK_EQ(ventana[5], 0xEE);
    /* A read that came in the message waits and gets its bytes in the reply. */
    CHECK_EQ(pipes_leer(&P, 3, 1, H(10), b, 3, 0, 0, &n, &dif), OS_OK);
    CHECK_EQ(dif, 1);
    f = n_fichas;
    CHECK_EQ(escribir(3, 2, 11, "xyzw", 4, 0, &n, &dif), OS_OK);
    CHECK_EQ(fichas[f].n, 3);
    CHECK_EQ(fichas[f].con_datos, 1);
    CHECK(memcmp(fichas[f].datos, "xyz", 3) == 0);
    CHECK_EQ(pipes_leer(&P, 3, 1, H(10), b, 100, 0, 0, &n, &dif), OS_OK);
    CHECK_EQ(n, 1);

    /* A write larger than the capacity: what fits, then it waits; it ends once all is written. */
    preparar();
    crear(8);
    memcpy(grande, "ABCDEFGHIJKL", 12);
    CHECK_EQ(escribir(3, 2, 11, grande, 12, 1, &n, &dif), OS_OK);
    CHECK_EQ(dif, 1);
    f = n_fichas;
    CHECK_EQ(pipes_leer(&P, 3, 1, H(10), b, 100, 0, 0, &n, &dif), OS_OK);
    CHECK_EQ(n, 8);
    CHECK(memcmp(b, "ABCDEFGH", 8) == 0);
    CHECK_EQ(fichas[f].estado, RESPONDIDA);
    CHECK_EQ(fichas[f].st, OS_OK);
    CHECK_EQ(fichas[f].n, 12);
    CHECK_EQ(pipes_leer(&P, 3, 1, H(10), b, 100, 0, 0, &n, &dif), OS_OK);
    CHECK_EQ(n, 4);
    CHECK(memcmp(b, "IJKL", 4) == 0);

    /* Provisional (D-295, 5): a write within the capacity that does not fit goes in part. */
    preparar();
    crear(10);
    CHECK_EQ(escribir(3, 1, 11, "AAAAAA", 6, 0, &n, &dif), OS_OK);
    CHECK_EQ(escribir(3, 2, 11, "BBBBBB", 6, 0, &n, &dif), OS_OK);
    CHECK_EQ(dif, 1);
    CHECK_EQ(pipes_leer(&P, 3, 1, H(10), b, 100, 0, 0, &n, &dif), OS_OK);
    CHECK_EQ(n, 10);
    CHECK(memcmp(b, "AAAAAABBBB", 10) == 0);
    CHECK_EQ(pipes_leer(&P, 3, 1, H(10), b, 100, 0, 0, &n, &dif), OS_OK);
    CHECK_EQ(n, 2);

    /* Writers in their order: the second waits behind the first even if it would fit. */
    preparar();
    crear(4);
    CHECK_EQ(escribir(3, 1, 11, "111111", 6, 0, &n, &dif), OS_OK);
    CHECK_EQ(dif, 1);
    CHECK_EQ(escribir(3, 2, 11, "2", 1, 0, &n, &dif), OS_OK);
    CHECK_EQ(dif, 1);
    CHECK_EQ(pipes_leer(&P, 3, 3, H(10), b, 100, 0, 0, &n, &dif), OS_OK);
    CHECK_EQ(n, 4);
    CHECK_EQ(pipes_leer(&P, 3, 3, H(10), b, 100, 0, 0, &n, &dif), OS_OK);
    CHECK_EQ(n, 3);
    CHECK(memcmp(b, "112", 3) == 0);
    todo_cerrado();
}

static void continuacion(void)
{
    uint8_t b[16];
    uint32_t n;
    int dif;

    /* D-296 (2): a chunk that is not the first never waits. */
    preparar();
    crear(100);
    CHECK_EQ(pipes_leer(&P, 3, 1, H(10), b, 16, 1, 1, &n, &dif), OS_OK);
    CHECK_EQ(n, 0);
    CHECK_EQ(dif, 0);
    CHECK_EQ(n_fichas, 0);
    todo_cerrado();
}

static void fin_de_datos(void)
{
    os_objid_t obj;
    uint8_t b[100];
    uint32_t n, f;
    int dif;

    /* Only when every copy of the write end is closed (PIPES, eof). */
    preparar();
    obj = crear(4096);
    CHECK_EQ(pipes_agregar(&P, pa, H(12), obj, PIPES_DERECHOS_ESCRITURA), OS_OK);
    CHECK_EQ(escribir(3, 1, 11, "abc", 3, 0, &n, &dif), OS_OK);
    pipes_soltar(&P, pa, H(11));
    CHECK_EQ(pipes_leer(&P, 3, 1, H(10), b, 100, 0, 0, &n, &dif), OS_OK);
    CHECK_EQ(n, 3);
    CHECK_EQ(escribir(3, 1, 12, "de", 2, 0, &n, &dif), OS_OK);
    CHECK_EQ(pipes_leer(&P, 3, 1, H(10), b, 100, 0, 0, &n, &dif), OS_OK);
    CHECK_EQ(n, 2);
    /* A waiting read gets the end of data, once, when the last writer goes. */
    CHECK_EQ(pipes_leer(&P, 3, 1, H(10), b, 100, 0, 0, &n, &dif), OS_OK);
    CHECK_EQ(dif, 1);
    f = n_fichas;
    pipes_soltar(&P, pa, H(12));
    CHECK_EQ(fichas[f].estado, RESPONDIDA);
    CHECK_EQ(fichas[f].n, 0);
    CHECK_EQ(pipes_leer(&P, 3, 1, H(10), b, 100, 0, 0, &n, &dif), OS_OK);
    CHECK_EQ(n, 0);
    CHECK_EQ(dif, 0);
    /* The last reference: the pipe and its blocks are freed. */
    pipes_soltar(&P, pa, H(10));
    pipes_cuentas(&P, &f, &n, &n, &n);
    CHECK_EQ(f, 0);
    CHECK_EQ(n, 0);
    todo_cerrado();
}

static void sin_lector(void)
{
    uint8_t b[16];
    uint32_t n, f;
    int dif;

    /* No reader: PEER_CLOSED with 0 bytes (PIPES, sin_lector; D-296, 1). */
    preparar();
    crear(4096);
    pipes_soltar(&P, pa, H(10));
    n = 77;
    CHECK_EQ(escribir(3, 1, 11, "abcd", 4, 0, &n, &dif), OS_PEER_CLOSED);
    CHECK_EQ(n, 0);
    CHECK_EQ(dif, 0);
    /* The reader closes while a write waits: PEER_CLOSED once, and the buffer is emptied. */
    preparar();
    crear(4);
    CHECK_EQ(escribir(3, 2, 11, "abcdefgh", 8, 0, &n, &dif), OS_OK);
    CHECK_EQ(dif, 1);
    f = n_fichas;
    pipes_soltar(&P, pa, H(10));
    CHECK_EQ(fichas[f].estado, RESPONDIDA);
    CHECK_EQ(fichas[f].st, OS_PEER_CLOSED);
    CHECK_EQ(fichas[f].n, 0);
    CHECK_EQ(P.pipes[0].n, 0);
    (void)b;
    todo_cerrado();
}

/* --- Guarantees of D-295 (2) ---------------------------------------------------------- */

static void drenaje(void)
{
    uint8_t ventana[16], b[100];
    uint32_t n, f1, f2;
    int dif;

    /* drain drops the read of (pid, tid) without answering; the window is never written after. */
    preparar();
    crear(100);
    memset(ventana, 0xEE, sizeof ventana);
    CHECK_EQ(pipes_leer(&P, 3, 5, H(10), ventana, 16, 1, 0, &n, &dif), OS_OK);
    f1 = n_fichas;
    CHECK_EQ(pipes_leer(&P, 3, 6, H(10), b, 16, 0, 0, &n, &dif), OS_OK);
    f2 = n_fichas;
    pipes_drenar(&P, 3, 5);
    CHECK_EQ(fichas[f1].estado, DESCARTADA);
    CHECK_EQ(fichas[f2].estado, EMITIDA);   /* another thread: untouched */
    CHECK_EQ(escribir(3, 1, 11, "hola", 4, 0, &n, &dif), OS_OK);
    CHECK_EQ(ventana[0], 0xEE);
    CHECK_EQ(fichas[f2].n, 4);
    /* Another process with the same tid is not drained. */
    pipes_drenar(&P, 4, 6);

    /* A write that waits is dropped: the bytes it already wrote stay in the pipe (D-295, 2). */
    preparar();
    crear(4);
    CHECK_EQ(escribir(3, 5, 11, "ABCDEFG", 7, 1, &n, &dif), OS_OK);
    f1 = n_fichas;
    CHECK_EQ(escribir(3, 6, 11, "xy", 2, 0, &n, &dif), OS_OK);
    f2 = n_fichas;
    pipes_drenar(&P, 3, 5);
    CHECK_EQ(fichas[f1].estado, DESCARTADA);
    CHECK_EQ(pipes_leer(&P, 3, 1, H(10), b, 100, 0, 0, &n, &dif), OS_OK);
    CHECK_EQ(n, 4);
    CHECK(memcmp(b, "ABCD", 4) == 0);
    /* The next write goes on once the dropped one is out of the queue. */
    CHECK_EQ(fichas[f2].estado, RESPONDIDA);
    CHECK_EQ(fichas[f2].n, 2);
    CHECK_EQ(pipes_leer(&P, 3, 1, H(10), b, 100, 0, 0, &n, &dif), OS_OK);
    CHECK_EQ(n, 2);
    /* A second drain of the same slot changes nothing (no second drop). */
    pipes_drenar(&P, 3, 5);
    todo_cerrado();
}

static void cancelar_y_cerrar(void)
{
    uint8_t b[16];
    uint32_t n, f;
    int dif;

    /* A read dropped by drain, then its end closed: no reply at all, the drop counted once. */
    preparar();
    crear(100);
    CHECK_EQ(pipes_leer(&P, 3, 5, H(10), b, 16, 0, 0, &n, &dif), OS_OK);
    f = n_fichas;
    pipes_drenar(&P, 3, 5);
    pipes_soltar(&P, pa, H(11));
    pipes_soltar(&P, pa, H(10));
    CHECK_EQ(fichas[f].veces, 1);
    CHECK_EQ(fichas[f].estado, DESCARTADA);
    /* The end closed first, then the drain: one answer (end of data), no drop after it. */
    preparar();
    crear(100);
    CHECK_EQ(pipes_leer(&P, 3, 5, H(10), b, 16, 0, 0, &n, &dif), OS_OK);
    f = n_fichas;
    pipes_soltar(&P, pa, H(11));
    pipes_drenar(&P, 3, 5);
    CHECK_EQ(fichas[f].veces, 1);
    CHECK_EQ(fichas[f].estado, RESPONDIDA);
    todo_cerrado();
}

static void lectura_conserva_extremo(void)
{
    uint8_t b[16];
    uint32_t n, f;
    int dif;

    /* D-295 (5): a read in progress keeps its end if another thread closes the handle. */
    preparar();
    crear(100);
    CHECK_EQ(pipes_leer(&P, 3, 5, H(10), b, 16, 0, 0, &n, &dif), OS_OK);
    f = n_fichas;
    pipes_soltar(&P, pa, H(10));
    CHECK_EQ(fichas[f].estado, EMITIDA);
    CHECK_EQ(escribir(3, 1, 11, "ok", 2, 0, &n, &dif), OS_OK);
    CHECK_EQ(n, 2);
    CHECK_EQ(fichas[f].n, 2);
    /* Now the read end is gone for good. */
    CHECK_EQ(escribir(3, 1, 11, "x", 1, 0, &n, &dif), OS_PEER_CLOSED);
    todo_cerrado();
}

static void salida(void)
{
    os_objid_t obj;
    uint8_t b[16];
    uint32_t n, fa, fb, np, nr, no, nb;
    int dif;

    /* proclife.exit of pb: its waiting read is dropped, then its references go; pa sees 109. */
    preparar();
    obj = crear(4);
    CHECK_EQ(pipes_agregar(&P, pb, H(3), obj, PIPES_DERECHOS_LECTURA), OS_OK);
    pipes_soltar(&P, pa, H(10));   /* pb is the only reader */
    CHECK_EQ(pipes_leer(&P, 4, 1, H(3), b, 16, 0, 0, &n, &dif), OS_OK);
    fb = n_fichas;
    pipes_salir(&P, pb);
    CHECK_EQ(fichas[fb].estado, DESCARTADA);
    CHECK_EQ(escribir(3, 1, 11, "x", 1, 0, &n, &dif), OS_PEER_CLOSED);
    /* A writer of pa waits on a full pipe; the exit of the reader answers it PEER_CLOSED. */
    preparar();
    obj = crear(4);
    CHECK_EQ(pipes_agregar(&P, pb, H(3), obj, PIPES_DERECHOS_LECTURA), OS_OK);
    pipes_soltar(&P, pa, H(10));
    CHECK_EQ(escribir(3, 1, 11, "abcdefgh", 8, 0, &n, &dif), OS_OK);
    fa = n_fichas;
    pipes_salir(&P, pb);
    CHECK_EQ(fichas[fa].st, OS_PEER_CLOSED);
    pipes_salir(&P, pa);
    pipes_salir(&P, pa);   /* idempotent */
    pipes_cuentas(&P, &np, &nr, &no, &nb);
    CHECK_EQ(np, 0);
    CHECK_EQ(nr, 0);
    CHECK_EQ(nb, 0);
    todo_cerrado();
}

static void banco_lleno(void)
{
    uint8_t b[16];
    uint32_t n;
    int dif;

    /* No token: IO_ERROR, and nothing was copied into the pipe. */
    preparar();
    crear(4);
    sin_fichas = 1;
    CHECK_EQ(escribir(3, 1, 11, "abcdefgh", 8, 0, &n, &dif), OS_IO_ERROR);
    CHECK_EQ(P.pipes[0].n, 0);
    CHECK_EQ(pipes_leer(&P, 3, 1, H(10), b, 16, 0, 0, &n, &dif), OS_IO_ERROR);
    todo_cerrado();
}

static void bordes(void)
{
    static char linea[PIPES_EN_LINEA + 1];
    uint8_t b[16];
    uint32_t n, f1, f2, f3;
    int dif;

    /* Drain of an operation in the middle of the queue: the others keep their order. */
    preparar();
    crear(100);
    CHECK_EQ(pipes_leer(&P, 3, 1, H(10), b, 1, 0, 0, &n, &dif), OS_OK);
    f1 = n_fichas;
    CHECK_EQ(pipes_leer(&P, 3, 2, H(10), b, 1, 0, 0, &n, &dif), OS_OK);
    f2 = n_fichas;
    CHECK_EQ(pipes_leer(&P, 3, 3, H(10), b, 1, 0, 0, &n, &dif), OS_OK);
    f3 = n_fichas;
    pipes_drenar(&P, 3, 2);
    CHECK_EQ(escribir(3, 4, 11, "xy", 2, 0, &n, &dif), OS_OK);
    CHECK_EQ(fichas[f1].datos[0], 'x');
    CHECK_EQ(fichas[f2].estado, DESCARTADA);
    CHECK_EQ(fichas[f3].datos[0], 'y');
    /* The last one of the queue, then a new one behind it. */
    CHECK_EQ(pipes_leer(&P, 3, 1, H(10), b, 1, 0, 0, &n, &dif), OS_OK);
    CHECK_EQ(pipes_leer(&P, 3, 2, H(10), b, 1, 0, 0, &n, &dif), OS_OK);
    f2 = n_fichas;
    pipes_drenar(&P, 3, 2);
    CHECK_EQ(pipes_leer(&P, 3, 3, H(10), b, 1, 0, 0, &n, &dif), OS_OK);
    f3 = n_fichas;
    CHECK_EQ(escribir(3, 4, 11, "zw", 2, 0, &n, &dif), OS_OK);
    CHECK_EQ(fichas[f2].estado, DESCARTADA);
    CHECK_EQ(fichas[f3].datos[0], 'w');
    /* An object with the index just past the table. */
    CHECK_EQ(pipes_agregar(&P, pb, H(1), os_objid(1ull << 32 | MAX_PIPES), PIPES_DERECHOS_LECTURA), OS_NOT_FOUND);
    todo_cerrado();

    /* A message write waits with up to PIPES_EN_LINEA bytes; one more is an error. */
    preparar();
    crear(1);
    memset(linea, 'q', sizeof linea);
    CHECK_EQ(escribir(3, 1, 11, linea, PIPES_EN_LINEA, 0, &n, &dif), OS_OK);
    CHECK_EQ(dif, 1);
    CHECK_EQ(escribir(3, 2, 11, linea, PIPES_EN_LINEA + 1, 0, &n, &dif), OS_IO_ERROR);
    /* A message read waits with up to PIPES_EN_LINEA bytes, too. */
    {
        uint8_t grande[PIPES_EN_LINEA + 1];
        os_objid_t o2;
        uint32_t rr, rw;

        CHECK_EQ(pipes_crear(&P, pa, H(20), H(21), 4, &o2, &rr, &rw), OS_OK);
        CHECK_EQ(pipes_leer(&P, 3, 4, H(20), grande, PIPES_EN_LINEA, 0, 0, &n, &dif), OS_OK);
        CHECK_EQ(dif, 1);
        CHECK_EQ(pipes_leer(&P, 3, 5, H(20), grande, PIPES_EN_LINEA + 1, 0, 0, &n, &dif), OS_IO_ERROR);
    }
    CHECK_EQ(pipes_leer(&P, 3, 3, H(10), b, PIPES_EN_LINEA + 1, 0, 0, &n, &dif), OS_OK);
    CHECK_EQ(n, 1);
    pipes_salir(&P, pa);
    todo_cerrado();
}

static void bloques_y_justos(void)
{
    os_objid_t obj;
    uint32_t rr, rw, np, nr, no, nb, n;
    uint8_t b[8];
    int dif;

    /* Freeing a pipe frees only its blocks: the neighbour keeps its own. */
    preparar();
    CHECK_EQ(pipes_crear(&P, pa, H(1), H(2), PIPES_BLOQUE, &obj, &rr, &rw), OS_OK);
    CHECK_EQ(pipes_crear(&P, pa, H(3), H(4), PIPES_BLOQUE, &obj, &rr, &rw), OS_OK);
    pipes_soltar(&P, pa, H(1));
    pipes_soltar(&P, pa, H(2));
    pipes_cuentas(&P, &np, &nr, &no, &nb);
    CHECK_EQ(nb, 1);
    CHECK_EQ(usado[1], 1);
    /* A buffer of the whole space fits once the neighbour is gone. */
    pipes_soltar_todo(&P, pa);
    CHECK_EQ(pipes_crear(&P, pa, H(1), H(2), BLOQUES * PIPES_BLOQUE, &obj, &rr, &rw), OS_OK);
    pipes_soltar_todo(&P, pa);
    /* A write that fills the pipe exactly does not wait. */
    preparar();
    crear(8);
    CHECK_EQ(escribir(3, 1, 11, "12345678", 8, 0, &n, &dif), OS_OK);
    CHECK_EQ(dif, 0);
    CHECK_EQ(n, 8);
    CHECK_EQ(pipes_leer(&P, 3, 1, H(10), b, 8, 0, 0, &n, &dif), OS_OK);
    CHECK_EQ(n, 8);
    todo_cerrado();
}

/* --- Interruption (Spec H10, H10d, section 3; D-348, 4) ------------------------------ */

static void interrupt_waiting(void)
{
    uint8_t dst[8];
    uint32_t n;
    int dif;

    /* A waiting read: INTERRUPTED with 0 bytes, once; it leaves the queue. */
    preparar();
    crear(4);
    CHECK_EQ(pipes_leer(&P, 3, 1, H(10), dst, 4, 0, 0, &n, &dif), OS_OK);
    CHECK_EQ(dif, 1);
    pipes_raise(&P, 3, 1);
    CHECK_EQ(fichas[1].estado, INTERRUMPIDA);
    CHECK_EQ(fichas[1].n, 0);
    pipes_raise(&P, 3, 1);
    todo_cerrado();
    /* Data written after it stays for the next read (guarantee 4). */
    CHECK_EQ(escribir(3, 2, 11, "ab", 2, 0, &n, &dif), OS_OK);
    pipes_clear(&P, 3, 1);
    CHECK_EQ(pipes_leer(&P, 3, 1, H(10), dst, 4, 0, 0, &n, &dif), OS_OK);
    CHECK_EQ(n, 2);
    /* A write that waits: INTERRUPTED with the bytes it copied, which stay. */
    preparar();
    crear(4);
    CHECK_EQ(escribir(3, 1, 11, "abcdef", 6, 0, &n, &dif), OS_OK);
    CHECK_EQ(dif, 1);
    pipes_raise(&P, 3, 1);
    CHECK_EQ(fichas[1].estado, INTERRUMPIDA);
    CHECK_EQ(fichas[1].n, 4);
    todo_cerrado();
    CHECK_EQ(pipes_leer(&P, 3, 2, H(10), dst, 8, 0, 0, &n, &dif), OS_OK);
    CHECK_EQ(n, 4);
    CHECK(memcmp(dst, "abcd", 4) == 0);
    /* The operation of another thread stays. */
    preparar();
    crear(4);
    CHECK_EQ(pipes_leer(&P, 3, 2, H(10), dst, 4, 0, 0, &n, &dif), OS_OK);
    pipes_raise(&P, 3, 1);
    CHECK_EQ(fichas[1].estado, EMITIDA);
}

static void interrupt_on_arrival(void)
{
    uint8_t dst[8];
    uint32_t n;
    int dif;

    /* With the mark: a read or a write that would wait answers INTERRUPTED
     * at once with nothing done; one that can finish gives its result. */
    preparar();
    crear(4);
    pipes_raise(&P, 3, 1);
    CHECK_EQ(pipes_leer(&P, 3, 1, H(10), dst, 4, 0, 0, &n, &dif), OS_INTERRUPTED);
    CHECK_EQ(dif, 0);
    CHECK_EQ(n_fichas, 0);
    CHECK_EQ(escribir(3, 1, 11, "ab", 2, 0, &n, &dif), OS_OK);
    CHECK_EQ(n, 2);
    CHECK_EQ(escribir(3, 1, 11, "cdef", 4, 0, &n, &dif), OS_INTERRUPTED);
    CHECK_EQ(n, 0);
    CHECK_EQ(pipes_leer(&P, 3, 1, H(10), dst, 8, 0, 0, &n, &dif), OS_OK);
    CHECK_EQ(n, 2);   /* the interrupted write copied nothing */
    /* A continuation never waits; another thread is not marked. */
    CHECK_EQ(pipes_leer(&P, 3, 1, H(10), dst, 4, 0, 1, &n, &dif), OS_OK);
    CHECK_EQ(pipes_leer(&P, 3, 2, H(10), dst, 4, 0, 0, &n, &dif), OS_OK);
    CHECK_EQ(dif, 1);
    /* D-128, precision of 24 December 2026 (pcbActual = 0 with 95): with the
     * mark set, a continuation chunk takes what the pipe holds, or ends the
     * call with 0 bytes on an empty pipe with a writer; never INTERRUPTED,
     * never a wait, and the mark stays. */
    preparar();
    crear(8);
    pipes_raise(&P, 3, 1);
    CHECK_EQ(escribir(3, 2, 11, "xyz", 3, 0, &n, &dif), OS_OK);
    CHECK_EQ(pipes_leer(&P, 3, 1, H(10), dst, 8, 0, 1, &n, &dif), OS_OK);
    CHECK_EQ(n, 3);
    CHECK(memcmp(dst, "xyz", 3) == 0);
    CHECK_EQ(pipes_leer(&P, 3, 1, H(10), dst, 8, 0, 1, &n, &dif), OS_OK);
    CHECK_EQ(n, 0);
    CHECK_EQ(dif, 0);
    CHECK_EQ(n_fichas, 0);
    CHECK_EQ(marks_test(&marks, 3, 1), 1);
}

static void interrupt_life_of_the_mark(void)
{
    uint8_t dst[8];
    uint32_t n;
    int dif;

    preparar();
    crear(4);
    pipes_raise(&P, 3, 1);
    pipes_raise(&P, 3, 2);
    pipes_clear(&P, 3, 1);
    CHECK_EQ(marks_count(&marks), 1);
    pipes_drenar(&P, 3, 2);
    CHECK_EQ(marks_count(&marks), 0);
    pipes_raise(&P, 3, 1);
    pipes_salir(&P, pa);
    CHECK_EQ(marks_count(&marks), 0);
    /* raise against xfer.drain, in both orders. */
    preparar();
    crear(4);
    pipes_leer(&P, 3, 1, H(10), dst, 4, 0, 0, &n, &dif);
    pipes_raise(&P, 3, 1);
    pipes_drenar(&P, 3, 1);
    CHECK_EQ(fichas[1].estado, INTERRUMPIDA);
    CHECK_EQ(marks_count(&marks), 0);
    todo_cerrado();
    preparar();
    crear(4);
    pipes_leer(&P, 3, 1, H(10), dst, 4, 0, 0, &n, &dif);
    pipes_drenar(&P, 3, 1);
    pipes_raise(&P, 3, 1);
    CHECK_EQ(fichas[1].estado, DESCARTADA);
    CHECK_EQ(marks_count(&marks), 1);
    todo_cerrado();
}

int main(void)
{
    creacion();
    referencias();
    parcial_y_cero();
    bloquea_y_lleno();
    continuacion();
    fin_de_datos();
    sin_lector();
    drenaje();
    cancelar_y_cerrar();
    lectura_conserva_extremo();
    salida();
    banco_lleno();
    bordes();
    bloques_y_justos();
    interrupt_waiting();
    interrupt_on_arrival();
    interrupt_life_of_the_mark();
    printf("%d comprobaciones, %d fallas\n", prueba_checks, prueba_fallas);
    return prueba_fallas != 0;
}
