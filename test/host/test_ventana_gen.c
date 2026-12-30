/*
 * Tests of the code generated for the transfer window (Spec S11, R3; D-224):
 * monitor dispatch, demultiplexer and native client, with the fixtures of
 * test/host/ventana/ and fake transport and guest memory. The window of the
 * task and of the server are real memory at their fixed addresses. Spec S12,
 * R4: fixed_server and the bytes conversion monitor.file_name (VenAbrir).
 */

#include <pthread.h>
#include <string.h>
#include <sys/mman.h>

#include "falso_guest.h"
#include "falso_objclient.h"
#include "falso_transporte.h"
#include "gen_cspace.h"
#include "gen_dispatch.h"
#include "gen_errors.h"
#include "gen_proclife_demux.h"
#include "gen_ven_client.h"
#include "gen_ven_demux.h"
#include "gen_xfer_demux.h"
#include "prueba.h"

int prueba_fallas;
int prueba_checks;

#define VEN 30u
#define ARGS 0x00100000u
#define DATOS 0x00200000u
#define DATOS_TAM 0x200000u
#define SOLO_LECTURA 0x00500000u
#define SALIDA 0x00600000u
#define ARGS_B 0x00700000u

static const struct gen_caller llamador = { GEN_KIND_OS2, 7, 3 };
static const uint32_t PID = 7, K = 3;

static int n_tardias, n_internos, n_excepciones;
static uint32_t ultimo_interno;

void gen_log_unknown(uint32_t a, uint32_t b) { (void)a; (void)b; }
void gen_log_late_fault(uint32_t a, uint32_t b) { (void)a; (void)b; n_tardias++; }
uint32_t gen_raise_exception(uint32_t a, uint32_t b, uint32_t c, uint32_t e, uint32_t f) { (void)a; (void)b; (void)c; (void)e; (void)f; n_excepciones++; return 0x4000; }
uint32_t gen_internal_error(uint32_t a, uint32_t b, uint32_t st) { (void)a; (void)b; ultimo_interno = st; n_internos++; return 0x5000; }
void gen_monitor_yield(void) {}
bool gen_monitor_tick_deadline(uint32_t m, gen_word_t *o) { (void)m; (void)o; return true; }
bool gen_monitor_sem_deadline(uint32_t m, gen_word_t *o) { (void)m; (void)o; return true; }

/* Fake of the conversion monitor.file_name (Spec S12, R4): the reason the test
 * sets and, with OK, the name «\X» (or len_nombre bytes). */
static uint32_t motivo_nombre, len_nombre, addr_nombre, cap_nombre, n_nombre;
/* monitor.open_mode (Spec H7, R1): not reached by these tests. */
bool gen_monitor_open_mode(uint32_t fs_open_mode, gen_word_t *out)
{
    *out = fs_open_mode;
    return false;
}
bool gen_monitor_replace_refusal(uint32_t a, gen_word_t *out) { *out = a; return true; }

bool gen_monitor_dup_target(uint32_t destino, gen_word_t *out)
{
    *out = destino;
    return false;
}

bool gen_monitor_pipe_size(uint32_t cb, gen_word_t *out)
{
    *out = cb;
    return false;
}

uint32_t gen_monitor_file_name(uint32_t addr, uint8_t *buf, uint32_t cap, uint32_t *len)
{
    n_nombre++;
    addr_nombre = addr;
    cap_nombre = cap;
    if (motivo_nombre == GEN_MONITOR_FILE_NAME_OK) {
        buf[0] = '\\';
        buf[1] = 'X';
        *len = len_nombre;
    }
    return motivo_nombre;
}

static uint8_t *ventana_tarea(void) { return (uint8_t *)GEN_WINDOW_TASK(K); }
static uint8_t *ventana_servidor(void) { return (uint8_t *)GEN_WINDOW_SERVER(PID, K); }

static uint8_t ven_nativa[GEN_WINDOW_BYTES];
uint8_t *gen_client_window(void) { return ven_nativa; }

/* --- Responders of the fake transport ---------------------------------------- */

#define MAX_TROZOS 64
static struct { uint32_t por_ventana, en_mensaje; uint64_t suma; } trozo[MAX_TROZOS];
static unsigned n_trozos;
static int falla_en = -1;         /* chunk that answers IO_ERROR */
static int responde_de_mas = -1;  /* chunk that returns n + 1 */
static int responde_corto = -1;   /* chunk that returns n / 2 */
static int proteger_en = -1;      /* chunk whose answer leaves DATOS read-only */
static int seg_respuesta = -1;    /* bytes the reply carries in the message (-1: all of them) */
static int sin_segmentos;         /* the reply carries no segment */
static uint32_t patron_pos;

/* The word of the window is the last of the request. */
static uint64_t palabra_ventana(const struct gen_msg *req)
{
    return req->w[req->nwords - 1];
}

static void anotar(const struct gen_msg *req)
{
    trozo[n_trozos].por_ventana = (uint32_t)palabra_ventana(req);
    trozo[n_trozos].en_mensaje = req->seg_len[0];
    n_trozos++;
}

/* escribir: the server receives the bytes by window or in the message and sums them. */
static void responder_escribir(enum gen_server s, const struct gen_msg *req, struct gen_msg *rep)
{
    uint32_t n = palabra_ventana(req) != 0 ? (uint32_t)palabra_ventana(req) : req->seg_len[0], i;
    const uint8_t *d = palabra_ventana(req) != 0 ? ventana_tarea() : req->seg[0];
    uint64_t sum = 0;

    (void)s;
    anotar(req);
    for (i = 0; i < n; i++)
        sum += d[i];
    trozo[n_trozos - 1].suma = sum;
    rep->label = req->label;
    if ((int)n_trozos - 1 == falla_en) {
        rep->nwords = 1;
        rep->w[0] = OS_IO_ERROR;
        return;
    }
    rep->nwords = 2;
    rep->w[0] = OS_OK;
    rep->w[1] = n;
}

/* leer: a pattern into the window or the message, the amount the test says. */
static void responder_leer(enum gen_server s, const struct gen_msg *req, struct gen_msg *rep)
{
    uint32_t n = palabra_ventana(req) != 0 ? (uint32_t)palabra_ventana(req) : req->seg_len[0], c = n, i, k = n_trozos;
    uint8_t *d = palabra_ventana(req) != 0 ? ventana_tarea() : req->seg[0];

    (void)s;
    anotar(req);
    if ((int)k == responde_corto)
        c = n / 2;
    if ((int)k == falla_en) {
        rep->nwords = 1;
        rep->label = req->label;
        rep->w[0] = OS_IO_ERROR;
        return;
    }
    if ((int)k == proteger_en)
        fg_escribible(DATOS, 0);
    for (i = 0; i < c; i++)
        d[i] = (uint8_t)(patron_pos++ * 3u + 7u);
    /* In the message, like the generated demultiplexer: the bytes go in the segment. */
    if (palabra_ventana(req) == 0)
        rep->seg_len[0] = seg_respuesta >= 0 ? (uint32_t)seg_respuesta : c;
    if (sin_segmentos)
        rep->nsegs = 0;
    rep->label = req->label;
    rep->nwords = 2;
    rep->w[0] = OS_OK;
    rep->w[1] = (int)k == responde_de_mas ? (uint64_t)n + 1 : c;
}

static void preparar(void)
{
    ft_reiniciar();
    fg_reiniciar();
    fo_reiniciar();
    n_trozos = 0;
    falla_en = responde_de_mas = responde_corto = proteger_en = seg_respuesta = -1;
    sin_segmentos = 0;
    patron_pos = 0;
    n_tardias = n_internos = n_excepciones = 0;
    memset(ventana_tarea(), 0xEE, GEN_WINDOW_BYTES);
    fg_mapear(ARGS, 0x1000, 1);
    {
        uint8_t *d = fg_mapear(DATOS, DATOS_TAM, 1);
        uint32_t i;

        for (i = 0; i < DATOS_TAM; i++)
            d[i] = (uint8_t)(i * 5u + 1u);
    }
    fg_mapear(SOLO_LECTURA, 0x20000, 0);
    fg_mapear(SALIDA, 0x1000, 1);
}

static void args4(uint32_t a, uint32_t b, uint32_t c, uint32_t d)
{
    fg_escribir32(ARGS, a);
    fg_escribir32(ARGS + 4, b);
    fg_escribir32(ARGS + 8, c);
    fg_escribir32(ARGS + 12, d);
}

static uint32_t llamar(uint32_t ordinal)
{
    return gen_dispatch(&llamador, (VEN << 16) | ordinal, ARGS);
}

static uint64_t suma_guest(uint32_t tam)
{
    uint64_t s = 0;
    uint32_t i;

    for (i = 0; i < tam; i++)
        s += (uint8_t)(i * 5u + 1u);
    return s;
}

/* --- Monitor: inputs --------------------------------------------------------- */

static void umbral_entrada(void)
{
    preparar();
    ft_responder = responder_escribir;
    args4(1, DATOS, GEN_WINDOW_THRESHOLD, SALIDA);
    CHECK_EQ(llamar(1), 0);
    CHECK_EQ(n_trozos, 1);
    CHECK_EQ(trozo[0].por_ventana, 0);
    CHECK_EQ(trozo[0].en_mensaje, GEN_WINDOW_THRESHOLD);
    CHECK_EQ(fg_leer32(SALIDA), GEN_WINDOW_THRESHOLD);

    preparar();
    ft_responder = responder_escribir;
    args4(1, DATOS, GEN_WINDOW_THRESHOLD + 1, SALIDA);
    CHECK_EQ(llamar(1), 0);
    CHECK_EQ(n_trozos, 1);
    CHECK_EQ(trozo[0].por_ventana, GEN_WINDOW_THRESHOLD + 1);
    CHECK_EQ(trozo[0].en_mensaje, 0);
    CHECK_EQ(trozo[0].suma, suma_guest(GEN_WINDOW_THRESHOLD + 1));
}

static void trozos_entrada(void)
{
    uint32_t total = 2 * GEN_WINDOW_BYTES + 100;   /* three chunks; the last, small, goes in the message */

    preparar();
    ft_responder = responder_escribir;
    args4(1, DATOS, total, SALIDA);
    CHECK_EQ(llamar(1), 0);
    CHECK_EQ(n_trozos, 3);
    CHECK_EQ(trozo[0].por_ventana, GEN_WINDOW_BYTES);
    CHECK_EQ(trozo[1].por_ventana, GEN_WINDOW_BYTES);
    CHECK_EQ(trozo[2].por_ventana, 0);
    CHECK_EQ(trozo[2].en_mensaje, 100);
    CHECK_EQ(trozo[0].suma + trozo[1].suma + trozo[2].suma, suma_guest(total));
    CHECK_EQ(fg_leer32(SALIDA), total);
}

/* --- Monitor: total and offset of every chunk (Spec S12, R1; D-255, 2) ---------- */

/* Words of ven.partes: 0 h, 1 window length, 2 total, 3 offset. */
static struct { uint64_t total, desde, n; } parte[MAX_TROZOS];

static void responder_partes(enum gen_server s, const struct gen_msg *req, struct gen_msg *rep)
{
    uint32_t n = req->w[1] != 0 ? (uint32_t)req->w[1] : req->seg_len[0];

    (void)s;
    CHECK_EQ(req->nwords, 4);
    parte[n_trozos].total = req->w[2];
    parte[n_trozos].desde = req->w[3];
    parte[n_trozos].n = n;
    n_trozos++;
    rep->label = req->label;
    rep->nwords = 2;
    rep->w[0] = OS_OK;
    rep->w[1] = n;
}

static void partes_varias_ventanas(void)
{
    uint32_t total = 3 * GEN_WINDOW_BYTES + 100, k;   /* four chunks; the last goes in the message */

    preparar();
    ft_responder = responder_partes;
    args4(1, DATOS, total, SALIDA);
    CHECK_EQ(llamar(4), 0);
    CHECK_EQ(n_trozos, 4);
    for (k = 0; k < 4; k++) {
        CHECK_EQ(parte[k].total, total);
        CHECK_EQ(parte[k].desde, (uint64_t)k * GEN_WINDOW_BYTES);
    }
    CHECK_EQ(parte[3].n, 100);
    CHECK_EQ(fg_leer32(SALIDA), total);

    /* A single chunk in the message, and cbWrite = 0: one chunk, total 0. */
    preparar();
    ft_responder = responder_partes;
    args4(1, DATOS, 10, SALIDA);
    CHECK_EQ(llamar(4), 0);
    CHECK_EQ(n_trozos, 1);
    CHECK_EQ(parte[0].total, 10);
    CHECK_EQ(parte[0].desde, 0);
    preparar();
    ft_responder = responder_partes;
    args4(1, DATOS, 0, SALIDA);
    CHECK_EQ(llamar(4), 0);
    CHECK_EQ(n_trozos, 1);
    CHECK_EQ(parte[0].total, 0);
    CHECK_EQ(parte[0].desde, 0);
}

/* A short chunk ends the walk: the offsets seen are those of the chunks sent. */
static void responder_partes_corto(enum gen_server s, const struct gen_msg *req, struct gen_msg *rep)
{
    responder_partes(s, req, rep);
    if (n_trozos == 2)
        rep->w[1] = 7;
}

static void partes_corto(void)
{
    preparar();
    ft_responder = responder_partes_corto;
    args4(1, DATOS, 3 * GEN_WINDOW_BYTES, SALIDA);
    CHECK_EQ(llamar(4), 0);
    CHECK_EQ(n_trozos, 2);
    CHECK_EQ(parte[1].desde, GEN_WINDOW_BYTES);
    CHECK_EQ(fg_leer32(SALIDA), GEN_WINDOW_BYTES + 7);
}

/* A chunk after the first fails: the error and no output (D-128, provisional). */
static void falla_posterior(void)
{
    preparar();
    ft_responder = responder_escribir;
    falla_en = 1;
    fg_escribir32(SALIDA, 0xCAFE);
    args4(1, DATOS, 2 * GEN_WINDOW_BYTES, SALIDA);
    CHECK(llamar(1) != 0);
    CHECK_EQ(n_trozos, 2);
    CHECK_EQ(fg_leer32(SALIDA), 0xCAFE);
}

/* --- Monitor: outputs -------------------------------------------------------- */

static int igual_patron(uint32_t dir, uint32_t n)
{
    uint32_t i;
    const uint8_t *p = fg_ptr(dir);

    for (i = 0; i < n; i++) {
        if (p[i] != (uint8_t)(i * 3u + 7u))
            return 0;
    }
    return 1;
}

static void lectura(void)
{
    uint32_t total = 2 * GEN_WINDOW_BYTES + 1000;

    preparar();
    ft_responder = responder_leer;
    args4(0, DATOS, total, SALIDA);
    CHECK_EQ(llamar(2), 0);
    CHECK_EQ(n_trozos, 3);
    CHECK_EQ(trozo[0].por_ventana, GEN_WINDOW_BYTES);
    CHECK(igual_patron(DATOS, total));
    CHECK_EQ(fg_leer32(SALIDA), total);
}

/* n < chunk ends the walk; only the bytes returned are written. */
static void lectura_corta(void)
{
    uint8_t centinela;

    preparar();
    ft_responder = responder_leer;
    responde_corto = 0;
    centinela = *fg_ptr(DATOS + GEN_WINDOW_BYTES / 2);
    args4(0, DATOS, 3 * GEN_WINDOW_BYTES, SALIDA);
    CHECK_EQ(llamar(2), 0);
    CHECK_EQ(n_trozos, 1);
    CHECK_EQ(fg_leer32(SALIDA), GEN_WINDOW_BYTES / 2);
    CHECK_EQ(*fg_ptr(DATOS + GEN_WINDOW_BYTES / 2), centinela);
}

/* n > asked: INTERNAL (D-92). */
static void lectura_de_mas(void)
{
    preparar();
    ft_responder = responder_leer;
    responde_de_mas = 0;
    args4(0, DATOS, GEN_WINDOW_BYTES, SALIDA);
    CHECK_EQ(llamar(2), 0x5000);
    CHECK_EQ(n_internos, 1);
}

/* A failure in a later chunk: error, no output count; earlier bytes already copied. */
static void lectura_falla_posterior(void)
{
    preparar();
    ft_responder = responder_leer;
    falla_en = 1;
    fg_escribir32(SALIDA, 0xCAFE);
    args4(0, DATOS, 2 * GEN_WINDOW_BYTES, SALIDA);
    CHECK(llamar(2) != 0);
    CHECK_EQ(n_trozos, 2);
    CHECK_EQ(fg_leer32(SALIDA), 0xCAFE);
}

/* Late failure copying to the guest after the reply: gen_log_late_fault and the map action. */
static void falla_tardia(void)
{
    preparar();
    ft_responder = responder_leer;
    proteger_en = 0;
    args4(0, DATOS, 2 * GEN_WINDOW_BYTES, SALIDA);
    CHECK_EQ(llamar(2), 0x4000);   /* on_bad_pointer = exception of VenLeer */
    CHECK_EQ(n_tardias, 1);
    CHECK_EQ(n_excepciones, 1);
    CHECK_EQ(n_trozos, 1);
}

/* --- Output without fragment --------------------------------------------------- */

static void una_sola(void)
{
    preparar();
    ft_responder = responder_leer;
    fg_escribir32(ARGS, DATOS);
    fg_escribir32(ARGS + 4, GEN_WINDOW_BYTES);
    fg_escribir32(ARGS + 8, SALIDA);
    CHECK_EQ(llamar(3), 0);
    CHECK_EQ(n_trozos, 1);
    CHECK_EQ(fg_leer32(SALIDA), GEN_WINDOW_BYTES);
    /* More than the window: the output is cut to the window (no fragment). */
    preparar();
    ft_responder = responder_leer;
    fg_escribir32(ARGS, DATOS);
    fg_escribir32(ARGS + 4, GEN_WINDOW_BYTES + 1);
    fg_escribir32(ARGS + 8, SALIDA);
    CHECK_EQ(llamar(3), 0);
    CHECK_EQ(n_trozos, 1);
    CHECK_EQ(fg_leer32(SALIDA), GEN_WINDOW_BYTES);
}

/* --- Two dispatching threads (BUG-004) ------------------------------------------ */

/*
 * Thread A (TID 1) writes by window and stops in gen_guest_check, after the
 * dispatch chose its slot and before it copies; thread B (TID 2) dispatches a
 * write of 0 bytes meanwhile. A's bytes must land in window 1 and window 2
 * must stay untouched: the slot belongs to the call (D-222, D-223).
 */
static pthread_mutex_t carrera_m = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t carrera_c = PTHREAD_COND_INITIALIZER;
static int carrera_pausado, carrera_sigue;
static _Thread_local int es_hilo_a;
static uint32_t ret_a;

static void pausar_a(uint32_t addr, uint32_t n, int write)
{
    (void)n;
    (void)write;
    if (!es_hilo_a || addr != DATOS)
        return;
    pthread_mutex_lock(&carrera_m);
    carrera_pausado = 1;
    pthread_cond_broadcast(&carrera_c);
    while (!carrera_sigue)
        pthread_cond_wait(&carrera_c, &carrera_m);
    pthread_mutex_unlock(&carrera_m);
}

static void *despachar_a(void *x)
{
    static const struct gen_caller tid1 = { GEN_KIND_OS2, 7, 1 };

    (void)x;
    es_hilo_a = 1;
    ret_a = gen_dispatch(&tid1, (VEN << 16) | 1, ARGS);
    return NULL;
}

static void responder_cantidad(enum gen_server s, const struct gen_msg *req, struct gen_msg *rep)
{
    (void)s;
    rep->label = req->label;
    rep->nwords = 2;
    rep->w[0] = OS_OK;
    rep->w[1] = palabra_ventana(req) != 0 ? palabra_ventana(req) : req->seg_len[0];
}

static void carrera(void)
{
    static const struct gen_caller tid2 = { GEN_KIND_OS2, 7, 2 };
    const uint8_t *uno = (const uint8_t *)GEN_WINDOW_TASK(1), *dos = (const uint8_t *)GEN_WINDOW_TASK(2);
    uint32_t n = GEN_WINDOW_THRESHOLD + 1, i, distintos = 0;
    pthread_t a;

    preparar();
    memset((void *)GEN_WINDOW_TASK(1), 0xEE, GEN_WINDOW_BYTES);
    memset((void *)GEN_WINDOW_TASK(2), 0xEE, GEN_WINDOW_BYTES);
    fg_mapear(ARGS_B, 0x1000, 1);
    ft_responder = responder_cantidad;
    args4(1, DATOS, n, SALIDA);
    fg_escribir32(ARGS_B, 1);
    fg_escribir32(ARGS_B + 4, DATOS);
    fg_escribir32(ARGS_B + 8, 0);
    fg_escribir32(ARGS_B + 12, SALIDA + 0x100);
    carrera_pausado = carrera_sigue = 0;
    fg_al_comprobar = pausar_a;
    CHECK_EQ(pthread_create(&a, NULL, despachar_a, NULL), 0);
    pthread_mutex_lock(&carrera_m);
    while (!carrera_pausado)
        pthread_cond_wait(&carrera_c, &carrera_m);
    pthread_mutex_unlock(&carrera_m);
    CHECK_EQ(gen_dispatch(&tid2, (VEN << 16) | 1, ARGS_B), 0);
    pthread_mutex_lock(&carrera_m);
    carrera_sigue = 1;
    pthread_cond_broadcast(&carrera_c);
    pthread_mutex_unlock(&carrera_m);
    CHECK_EQ(pthread_join(a, NULL), 0);
    fg_al_comprobar = NULL;
    CHECK_EQ(ret_a, 0);
    CHECK_EQ(fg_leer32(SALIDA), n);
    CHECK_EQ(fg_leer32(SALIDA + 0x100), 0);
    for (i = 0; i < n; i++)
        distintos += uno[i] != (uint8_t)(i * 5u + 1u);
    CHECK_EQ(distintos, 0);
    for (i = 0; i < GEN_WINDOW_BYTES; i++)
        distintos += dos[i] != 0xEE;
    CHECK_EQ(distintos, 0);
}

/* --- Reply without its outputs (BUG-005) ----------------------------------------- */

/* OK with only the status word: the count of the output is missing (D-128). */
static void responder_sin_salidas(enum gen_server s, const struct gen_msg *req, struct gen_msg *rep)
{
    (void)s;
    rep->label = req->label;
    rep->nwords = 1;
    rep->w[0] = OS_OK;
}

static void sin_salidas(void)
{
    static const uint32_t tam[] = { GEN_WINDOW_THRESHOLD + 1, 100 };   /* by window and in the message */
    static uint8_t datos[GEN_WINDOW_THRESHOLD + 1];
    unsigned i;

    for (i = 0; i < 2; i++) {
        os_size_t e = os_size(0xCAFE);

        preparar();
        ft_responder = responder_sin_salidas;
        fg_escribir32(SALIDA, 0xCAFE);
        args4(1, DATOS, tam[i], SALIDA);
        CHECK_EQ(llamar(1), 0x5000);
        CHECK_EQ(n_internos, 1);
        CHECK_EQ(ultimo_interno, OS_INTERNAL);
        CHECK_EQ(fg_leer32(SALIDA), 0xCAFE);
        CHECK_EQ(gen_ven_escribir(1, datos, tam[i], &e), OS_INTERNAL);
        CHECK_EQ(os_size_v(e), 0xCAFE);
    }
}

/* --- Small output without its bytes (BUG-006) ------------------------------------ */

/*
 * A read below the threshold travels in the message: the reply says 100 bytes
 * but carries no segment, or a shorter one. Nothing is copied, the count is
 * not written and the call is INTERNAL (D-224, 2; D-128).
 */
static void truncada(void)
{
    static const struct { int sin, seg; } casos[] = { { 1, 0 }, { 0, 0 }, { 0, 50 } };
    static uint8_t buf[100];
    unsigned i;

    for (i = 0; i < sizeof casos / sizeof casos[0]; i++) {
        os_size_t e = os_size(0xCAFE);
        uint8_t centinela;

        preparar();
        ft_responder = responder_leer;
        sin_segmentos = casos[i].sin;
        seg_respuesta = casos[i].seg;
        memset(gen_seg_buf(0), 0xEE, 100);
        centinela = *fg_ptr(DATOS);
        fg_escribir32(SALIDA, 0xCAFE);
        args4(0, DATOS, 100, SALIDA);
        CHECK_EQ(llamar(2), 0x5000);
        CHECK_EQ(ultimo_interno, OS_INTERNAL);
        CHECK_EQ(*fg_ptr(DATOS), centinela);
        CHECK_EQ(fg_leer32(SALIDA), 0xCAFE);
        memset(buf, 0xA1, sizeof buf);
        CHECK_EQ(gen_ven_leer(0, buf, sizeof buf, &e), OS_INTERNAL);
        CHECK_EQ(buf[0], 0xA1);
        CHECK_EQ(os_size_v(e), 0xCAFE);
    }
    /* Control: the reply carries the 100 bytes. */
    {
        os_size_t e = os_size(0xCAFE);

        preparar();
        ft_responder = responder_leer;
        args4(0, DATOS, 100, SALIDA);
        CHECK_EQ(llamar(2), 0);
        CHECK(igual_patron(DATOS, 100));
        CHECK_EQ(fg_leer32(SALIDA), 100);
        patron_pos = 0;
        CHECK_EQ(gen_ven_leer(0, buf, sizeof buf, &e), OS_OK);
        CHECK_EQ(buf[99], (uint8_t)(99u * 3u + 7u));
        CHECK_EQ(os_size_v(e), 100);
    }
}

/* --- Demultiplexer -------------------------------------------------------------- */

static const uint8_t *visto;
static uint32_t visto_n;

enum os_status kal42_ipc_ven_escribir(const struct gen_caller *c, uint32_t h, const uint8_t *buf, uint32_t n, os_size_t *e)
{
    (void)c;
    (void)h;
    visto = buf;
    visto_n = n;
    *e = os_size(n);
    return OS_OK;
}

enum os_status kal42_ipc_ven_leer(const struct gen_caller *c, uint32_t corte, uint8_t *buf, uint32_t cap, os_size_t *n)
{
    (void)c;
    (void)corte;
    visto = buf;
    visto_n = cap;
    *n = os_size(cap);
    return OS_OK;
}

enum os_status kal42_ipc_ven_una(const struct gen_caller *c, uint8_t *buf, uint32_t cap, uint32_t *m)
{
    (void)c;
    (void)buf;
    *m = cap;
    return OS_OK;
}

static uint64_t visto_total, visto_desde;

enum os_status kal42_ipc_ven_abrir(const struct gen_caller *c, uint32_t dueno, uint32_t modo, const uint8_t *name,
                                   uint32_t name_len, uint32_t *h)
{
    (void)c;
    (void)dueno;
    (void)modo;
    (void)name;
    (void)name_len;
    *h = 0;
    return OS_IO_ERROR;
}

enum os_status kal42_ipc_ven_partes(const struct gen_caller *c, uint32_t h, const uint8_t *buf, uint32_t n,
                                    os_size_t total, os_size_t desde, os_size_t *e)
{
    (void)c;
    (void)h;
    visto = buf;
    visto_n = n;
    visto_total = os_size_v(total);
    visto_desde = os_size_v(desde);
    *e = os_size(n);
    return OS_OK;
}

enum os_status kal42_ipc_xfer_drain(const struct gen_caller *c, os_procid_t p, uint32_t s)
{
    (void)c;
    (void)p;
    (void)s;
    return OS_OK;
}

enum os_status kal42_ipc_proclife_exit(const struct gen_caller *c, os_procid_t p)
{
    (void)c;
    (void)p;
    return OS_OK;
}

void gen_status_undeclared(uint32_t l, uint32_t s)
{
    printf("estado no declarado %x %x\n", l, s);
    prueba_fallas++;
}

static int demux(const struct gen_caller *c, uint32_t label, uint64_t win, uint32_t seg_len, struct gen_msg *rep)
{
    static struct gen_msg req;

    memset(&req, 0, sizeof req);
    req.label = label;
    req.nwords = 2;
    req.nsegs = 1;
    req.seg[0] = gen_seg_buf(0);
    req.seg_len[0] = seg_len;
    req.w[0] = 1;
    req.w[1] = win;
    return gen_ven_demux(c, &req, rep);
}

static void demultiplexor(void)
{
    static const struct gen_caller servidor = { GEN_KIND_SERVER, 3, 0 }, sin_ranura = { GEN_KIND_OS2, 7, 0 };
    static const struct gen_caller nativo = { GEN_KIND_NATIVE, 7, 3 };
    struct gen_msg rep;

    ft_reiniciar();
    /* The window comes from the badge. */
    demux(&llamador, 0x1401, 5000, 0, &rep);
    CHECK_EQ(rep.w[0], OS_OK);
    CHECK(visto == ventana_servidor());
    CHECK_EQ(visto_n, 5000);
    demux(&nativo, 0x1401, 5000, 0, &rep);
    CHECK(visto == ventana_servidor());
    /* A small one, in the message. */
    demux(&llamador, 0x1401, 0, 100, &rep);
    CHECK(visto == gen_seg_buf(0));
    CHECK_EQ(visto_n, 100);
    /* Over the window: INVALID_ARGUMENT. */
    demux(&llamador, 0x1401, GEN_WINDOW_BYTES + 1, 0, &rep);
    CHECK_EQ(rep.w[0], OS_INVALID_ARGUMENT);
    /* A window and a message segment at once. */
    demux(&llamador, 0x1401, 5000, 10, &rep);
    CHECK_EQ(rep.w[0], OS_INVALID_ARGUMENT);
    /* A server, or a thread without a slot, has no window. */
    demux(&servidor, 0x1401, 5000, 0, &rep);
    CHECK_EQ(rep.w[0], OS_INVALID_ARGUMENT);
    demux(&sin_ranura, 0x1401, 5000, 0, &rep);
    CHECK_EQ(rep.w[0], OS_INVALID_ARGUMENT);
    /* An output by window: no bytes in the reply. */
    {
        static struct gen_msg req;

        memset(&req, 0, sizeof req);
        req.label = 0x1402;
        req.nwords = 2;
        req.nsegs = 1;
        req.seg[0] = gen_seg_buf(0);
        req.w[1] = 4096;
        gen_ven_demux(&llamador, &req, &rep);
        CHECK(visto == ventana_servidor());
        CHECK_EQ(rep.seg_len[0], 0);
        CHECK_EQ(rep.w[1], 4096);
    }
}

/* ven.partes: the demultiplexer passes total and offset, and rejects a chunk
 * outside the call (Spec S12, R1; D-255, 2). */
static void demux_partes_uno(uint64_t win, uint32_t seg_len, uint64_t total, uint64_t desde, struct gen_msg *rep)
{
    static struct gen_msg req;

    memset(&req, 0, sizeof req);
    req.label = 0x1404;
    req.nwords = 4;
    req.nsegs = 1;
    req.seg[0] = gen_seg_buf(0);
    req.seg_len[0] = seg_len;
    req.w[0] = 1;
    req.w[1] = win;
    req.w[2] = total;
    req.w[3] = desde;
    gen_ven_demux(&llamador, &req, rep);
}

static void demux_partes(void)
{
    struct gen_msg rep;

    ft_reiniciar();
    visto_total = visto_desde = 0;
    demux_partes_uno(5000, 0, 20000, 15000, &rep);   /* the last chunk, by the window */
    CHECK_EQ(rep.w[0], OS_OK);
    CHECK_EQ(visto_total, 20000);
    CHECK_EQ(visto_desde, 15000);
    CHECK_EQ(visto_n, 5000);
    demux_partes_uno(0, 100, 100, 0, &rep);           /* a single chunk, in the message */
    CHECK_EQ(rep.w[0], OS_OK);
    CHECK_EQ(visto_total, 100);
    CHECK_EQ(visto_desde, 0);
    demux_partes_uno(0, 0, 0, 0, &rep);               /* cbWrite = 0 */
    CHECK_EQ(rep.w[0], OS_OK);
    /* Offset past the total, or a chunk that ends past it: INVALID_ARGUMENT. */
    visto_total = 0;
    demux_partes_uno(5000, 0, 20000, 20001, &rep);
    CHECK_EQ(rep.w[0], OS_INVALID_ARGUMENT);
    demux_partes_uno(5000, 0, 20000, 15001, &rep);
    CHECK_EQ(rep.w[0], OS_INVALID_ARGUMENT);
    demux_partes_uno(0, 100, 99, 0, &rep);
    CHECK_EQ(rep.w[0], OS_INVALID_ARGUMENT);
    demux_partes_uno(5000, 0, 0xFFFFFFFFFFFFFFFFull, 0xFFFFFFFFFFFFFFFFull, &rep);
    CHECK_EQ(rep.w[0], OS_INVALID_ARGUMENT);
    CHECK_EQ(visto_total, 0);   /* the handler did not run */
    /* Without the two words: INVALID_ARGUMENT, as any wrong word count. */
    {
        static struct gen_msg req;

        memset(&req, 0, sizeof req);
        req.label = 0x1404;
        req.nwords = 2;
        req.nsegs = 1;
        req.seg[0] = gen_seg_buf(0);
        req.w[1] = 5000;
        gen_ven_demux(&llamador, &req, &rep);
        CHECK_EQ(rep.w[0], OS_INVALID_ARGUMENT);
    }
}

/* --- Native client ------------------------------------------------------------- */

static uint32_t cliente_suma;

static void responder_cliente(enum gen_server s, const struct gen_msg *req, struct gen_msg *rep)
{
    uint32_t n = req->w[1] != 0 ? (uint32_t)req->w[1] : req->seg_len[0], i;
    const uint8_t *d = req->w[1] != 0 ? ven_nativa : req->seg[0];

    (void)s;
    n_trozos++;
    for (i = 0; i < n; i++)
        cliente_suma += d[i];
    rep->nwords = 2;
    rep->w[0] = OS_OK;
    rep->w[1] = n;
}

static void cliente(void)
{
    static uint8_t datos[2 * GEN_WINDOW_BYTES + 3];
    os_size_t e = os_size(0);
    uint32_t i, s = 0;

    for (i = 0; i < sizeof datos; i++) {
        datos[i] = (uint8_t)(i + 1u);
        s += datos[i];
    }
    ft_reiniciar();
    ft_responder = responder_cliente;
    n_trozos = 0;
    cliente_suma = 0;
    CHECK_EQ(gen_ven_escribir(1, datos, sizeof datos, &e), OS_OK);
    CHECK_EQ(n_trozos, 3);
    CHECK_EQ(cliente_suma, s);
    CHECK_EQ(os_size_v(e), sizeof datos);

    /* ven.partes: total and offset in every chunk (Spec S12, R1; D-255, 2). */
    ft_reiniciar();
    ft_responder = responder_partes;
    n_trozos = 0;
    CHECK_EQ(gen_ven_partes(1, datos, sizeof datos, &e), OS_OK);
    CHECK_EQ(n_trozos, 3);
    for (i = 0; i < 3; i++) {
        CHECK_EQ(parte[i].total, sizeof datos);
        CHECK_EQ(parte[i].desde, (uint64_t)i * GEN_WINDOW_BYTES);
    }
    CHECK_EQ(os_size_v(e), sizeof datos);
}

/* --- Spec S12, R4: fixed_server and monitor.file_name ------------------------ */

static void responder_abrir(enum gen_server s, const struct gen_msg *req, struct gen_msg *rep)
{
    (void)s;
    (void)req;
    rep->label = req->label;
    rep->nwords = 2;
    rep->w[0] = OS_OK;
    rep->w[1] = 0x1234;
}

static void abrir_con(uint32_t motivo)
{
    preparar();
    ft_responder = responder_abrir;
    motivo_nombre = motivo;
    len_nombre = 2;
    n_nombre = 0;
    fg_escribir32(SALIDA, 0);
    args4(0x00123456u, SALIDA, 0x42, 0);
}

static void abrir_nombre(void)
{
    static const struct { uint32_t motivo, apiret; } motivos[] = {
        { GEN_MONITOR_FILE_NAME_VACIO, ERROR_FILE_NOT_FOUND },
        { GEN_MONITOR_FILE_NAME_UNIDAD, ERROR_ACCESS_DENIED },
        { GEN_MONITOR_FILE_NAME_RUTA, ERROR_INVALID_HANDLE },
        { GEN_MONITOR_FILE_NAME_COMODIN, ERROR_NOT_ENOUGH_MEMORY },
        { GEN_MONITOR_FILE_NAME_CARACTER, ERROR_SEEK },
        { GEN_MONITOR_FILE_NAME_LARGO, ERROR_WRITE_FAULT },
        { GEN_MONITOR_FILE_NAME_DIRECTORIO, ERROR_INVALID_FUNCTION },
        { GEN_MONITOR_FILE_NAME_FALLA, ERROR_INVALID_ADDRESS },
    };
    unsigned i;

    /* OK: the owner is the id of the fixed server, the name goes in the message. */
    abrir_con(GEN_MONITOR_FILE_NAME_OK);
    CHECK_EQ(llamar(5), 0);
    CHECK_EQ(n_nombre, 1);
    CHECK_EQ(addr_nombre, 0x00123456u);
    CHECK_EQ(cap_nombre, 260);
    CHECK_EQ(ft_n_call, 1);
    CHECK_EQ(ft_registros[0].msg.nwords, 2);
    CHECK_EQ(ft_registros[0].msg.w[0], GEN_SERVER_PERS);
    CHECK_EQ(ft_registros[0].msg.w[1], 0x42);
    CHECK_EQ(ft_registros[0].msg.seg_len[0], 2);
    CHECK(memcmp(ft_registros[0].datos[0], "\\X", 2) == 0);
    CHECK_EQ(fg_leer32(SALIDA), 0x1234);
    /* Every other reason: its APIRET of the map, without IPC nor outputs. */
    for (i = 0; i < sizeof motivos / sizeof motivos[0]; i++) {
        abrir_con(motivos[i].motivo);
        CHECK_EQ(llamar(5), motivos[i].apiret);
        CHECK_EQ(ft_n_call, 0);
        CHECK_EQ(fg_leer32(SALIDA), 0);
    }
    /* A reason outside the list, or a length over the capacity: internal error. */
    abrir_con(GEN_MONITOR_FILE_NAME_FALLA + 1u);
    CHECK_EQ(llamar(5), 0x5000);
    CHECK_EQ(ultimo_interno, OS_INTERNAL);
    CHECK_EQ(ft_n_call, 0);
    abrir_con(GEN_MONITOR_FILE_NAME_OK);
    len_nombre = 261;
    CHECK_EQ(llamar(5), 0x5000);
    CHECK_EQ(ft_n_call, 0);
    /* The output pointer is checked before reading the name. */
    abrir_con(GEN_MONITOR_FILE_NAME_OK);
    args4(0x00123456u, 0, 0x42, 0);
    CHECK_EQ(llamar(5), ERROR_INVALID_ADDRESS);
    CHECK_EQ(n_nombre, 0);
}

int main(void)
{
    const void *v = mmap((void *)GEN_WINDOW_TASK_BASE, 0x1000000, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0);
    const void *w = mmap((void *)GEN_WINDOW_SERVER_BASE, 0x4000000, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0);

    if (v != (void *)GEN_WINDOW_TASK_BASE || w != (void *)GEN_WINDOW_SERVER_BASE) {
        perror("mmap de las ventanas");
        return 2;
    }
    PRUEBA(umbral_entrada);
    PRUEBA(trozos_entrada);
    PRUEBA(falla_posterior);
    PRUEBA(partes_varias_ventanas);
    PRUEBA(partes_corto);
    PRUEBA(lectura);
    PRUEBA(lectura_corta);
    PRUEBA(lectura_de_mas);
    PRUEBA(lectura_falla_posterior);
    PRUEBA(falla_tardia);
    PRUEBA(una_sola);
    PRUEBA(carrera);
    PRUEBA(sin_salidas);
    PRUEBA(truncada);
    PRUEBA(demultiplexor);
    PRUEBA(demux_partes);
    PRUEBA(cliente);
    PRUEBA(abrir_nombre);
    return PRUEBA_FIN();
}
