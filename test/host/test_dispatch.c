/*
 * Tests of the generated monitor dispatch (Spec S2, R4 and R7; amendment S8,
 * R1), with the map of test/host/ejemplo/ and fake transport, guest memory
 * and route cache.
 */

#include <string.h>

#include "falso_guest.h"
#include "falso_objclient.h"
#include "falso_transporte.h"
#include "gen_dispatch.h"
#include "gen_errors.h"
#include "prueba.h"

int prueba_fallas;
int prueba_checks;

/* Layout of the fake guest memory. */
#define ARGS 0x00100000u   /* argument block (EDX) */
#define DATOS 0x00200000u  /* 256 KB writable */
#define DATOS_TAM 0x40000u
#define SOLO_LECTURA 0x00280000u
#define SALIDA 0x00290000u /* output region, 4 KB */
#define NO_MAPEADA 0x00500000u

#define EJEMPLO 9u

static const struct gen_caller llamador = { GEN_KIND_OS2, 7, 3 };

/* Hooks the monitor implements; here they record their calls. */
static int n_desconocidas, n_tardias, n_excepciones, n_internos;
static uint32_t ultima_dll, ultimo_ordinal, ultimo_estado;

void gen_log_unknown(uint32_t id_dll, uint32_t ordinal)
{
    n_desconocidas++;
    ultima_dll = id_dll;
    ultimo_ordinal = ordinal;
}

/* Local action monitor.yield (Spec ST); this map does not use it. */
void gen_monitor_yield(void)
{
}

bool gen_monitor_tick_deadline(uint32_t msec, gen_word_t *out)
{
    (void)msec;
    (void)out;
    return false;
}

bool gen_monitor_sem_deadline(uint32_t ms, gen_word_t *out)
{
    (void)ms;
    (void)out;
    return false;
}

void gen_log_late_fault(uint32_t id_dll, uint32_t ordinal)
{
    n_tardias++;
    ultima_dll = id_dll;
    ultimo_ordinal = ordinal;
}

uint32_t gen_raise_exception(uint32_t id_dll, uint32_t ordinal, uint32_t addr, uint32_t escribe, uint32_t selofs)
{
    (void)escribe;
    (void)selofs;
    (void)id_dll;
    (void)ordinal;
    (void)addr;
    n_excepciones++;
    return 0xDEADu;
}

uint32_t gen_internal_error(uint32_t id_dll, uint32_t ordinal, uint32_t status)
{
    n_internos++;
    ultima_dll = id_dll;
    ultimo_ordinal = ordinal;
    ultimo_estado = status;
    return 0xBEEFu;
}

static void preparar(void)
{
    fg_reiniciar();
    ft_reiniciar();
    fo_reiniciar();
    fg_mapear(ARGS, 0x1000, 0);
    fg_mapear(DATOS, DATOS_TAM, 1);
    fg_mapear(SOLO_LECTURA, 0x1000, 0);
    fg_mapear(SALIDA, 0x1000, 1);
    gen_set_guest_limit(GEN_GUEST_LIMIT_DEFAULT);
    n_desconocidas = n_tardias = n_excepciones = n_internos = 0;
    ultima_dll = ultimo_ordinal = ultimo_estado = 0;
    /* Handles 0, 1 and 2 towards the console, as the personality installs them. */
    fo_instalar(0, GEN_SERVER_CONSOLE, 1);
    fo_instalar(1, GEN_SERVER_CONSOLE, 1);
    fo_instalar(2, GEN_SERVER_CONSOLE, 1);
}

/* Writes the arguments in ARGS and dispatches (dll << 16) | ordinal. */
static uint32_t llamar(uint32_t ordinal, const uint32_t *args, unsigned n)
{
    memcpy(fg_ptr(ARGS), args, n * 4);
    return gen_dispatch(&llamador, (EJEMPLO << 16) | ordinal, ARGS);
}

#define LLAMAR(ord, ...)                                                      \
    llamar(ord, (const uint32_t[]){ __VA_ARGS__ },                            \
           sizeof((const uint32_t[]){ __VA_ARGS__ }) / 4)

/* Checks the label, the server and the (64-bit) words of record i. */
static void verificar_msg(int i, int envio, enum gen_server srv, uint32_t label,
                          unsigned nwords, const uint64_t *w, unsigned nsegs)
{
    const struct ft_registro *r = &ft_registros[i];
    unsigned k;

    CHECK_EQ(r->envio, envio);
    CHECK_EQ(r->servidor, srv);
    CHECK_EQ(r->msg.label, label);
    CHECK_EQ(r->msg.nwords, nwords);
    for (k = 0; k < nwords; k++)
        CHECK_EQ(r->msg.w[k], w[k]);
    CHECK_EQ(r->msg.nsegs, nsegs);
}

#define MSG(i, envio, srv, label, nsegs, ...)                                 \
    verificar_msg(i, envio, srv, label,                                       \
                  sizeof((const uint64_t[]){ __VA_ARGS__ }) / 8,              \
                  (const uint64_t[]){ __VA_ARGS__ }, nsegs)

/* --- Replies of the fake servers -------------------------------------------- */

static uint64_t resp_estado;
static uint64_t resp_w[GEN_MSG_WORDS];
static unsigned resp_nw;
static const uint8_t *resp_bytes;
static uint32_t resp_len;

/* Replies status, resp_w words and, if any, resp_bytes in segment 0. */
static void responder_fijo(enum gen_server s, const struct gen_msg *req, struct gen_msg *rep)
{
    unsigned k;

    (void)s;
    (void)req;
    rep->nwords = 1 + resp_nw;
    rep->w[0] = resp_estado;
    for (k = 0; k < resp_nw; k++)
        rep->w[1 + k] = resp_w[k];
    if (resp_bytes) {
        memcpy(rep->seg[0], resp_bytes, resp_len);
        rep->seg_len[0] = resp_len;
    }
}

static void respuesta(uint64_t estado, unsigned nw, const uint64_t *w, const void *bytes, uint32_t len)
{
    resp_estado = estado;
    resp_nw = nw;
    if (nw)
        memcpy(resp_w, w, nw * 8);
    resp_bytes = bytes;
    resp_len = len;
    ft_responder = responder_fijo;
}

#define RESPUESTA(estado, ...)                                                \
    respuesta(estado, sizeof((const uint64_t[]){ __VA_ARGS__ }) / 8,          \
              (const uint64_t[]){ __VA_ARGS__ }, NULL, 0)

/* io.write: writes everything received. */
static void responder_write(enum gen_server s, const struct gen_msg *req, struct gen_msg *rep)
{
    (void)s;
    rep->nwords = 2;
    rep->w[0] = OS_OK;
    rep->w[1] = req->seg_len[0];
}

/* Reply the transport could not deliver (nwords = 0). */
static void responder_roto(enum gen_server s, const struct gen_msg *req, struct gen_msg *rep)
{
    (void)s;
    (void)req;
    rep->nwords = 0;
}

/* --- Routing by handle (D-123) ----------------------------------------------- */

static void write_enrutado(void)
{
    static const char texto[] = "Hola, mundo\r\n";

    preparar();
    memcpy(fg_ptr(DATOS), texto, 13);
    ft_responder = responder_write;
    CHECK_EQ(LLAMAR(10, 1, DATOS, 13, SALIDA), 0);
    CHECK_EQ(ft_n_call, 1);
    /* To the cache owner, with the full handle (index 1, generation 1). */
    MSG(0, 0, GEN_SERVER_CONSOLE, 0x0901, 1, 0x100000001ull);
    CHECK_EQ(ft_registros[0].msg.seg_len[0], 13);
    CHECK(memcmp(ft_registros[0].datos[0], texto, 13) == 0);
    CHECK_EQ(fg_leer32(SALIDA), 13);
    CHECK_EQ(fo_consultas, 1);
    /* Second call: cache hit, without querying objects. */
    CHECK_EQ(LLAMAR(10, 1, DATOS, 13, SALIDA), 0);
    CHECK_EQ(fo_consultas, 1);
}

/* The owner answers INVALID_HANDLE once; meanwhile, the index moved to disk. */
static int n_invalidos;

static void responder_invalido_una_vez(enum gen_server s, const struct gen_msg *req, struct gen_msg *rep)
{
    if (n_invalidos-- > 0) {
        rep->nwords = 1;
        rep->w[0] = OS_INVALID_HANDLE;
        fo_instalar(1, GEN_SERVER_DISCO, 2);
        return;
    }
    responder_write(s, req, rep);
}

static void write_reintenta_una_vez(void)
{
    preparar();
    n_invalidos = 1;
    ft_responder = responder_invalido_una_vez;
    CHECK_EQ(LLAMAR(10, 1, DATOS, 5, SALIDA), 0);
    CHECK_EQ(ft_n_call, 2);
    MSG(0, 0, GEN_SERVER_CONSOLE, 0x0901, 1, 0x100000001ull);
    MSG(1, 0, GEN_SERVER_DISCO, 0x0901, 1, 0x200000001ull);
    CHECK_EQ(fo_olvidos, 1);
    CHECK_EQ(fo_consultas, 2);
    CHECK_EQ(fg_leer32(SALIDA), 5);
}

static void write_reintento_unico(void)
{
    preparar();
    n_invalidos = 5;
    ft_responder = responder_invalido_una_vez;
    CHECK_EQ(LLAMAR(10, 1, DATOS, 5, SALIDA), ERROR_INVALID_HANDLE);
    CHECK_EQ(ft_n_call, 2);  /* a single retry */
}

static void write_indice_sin_entrada(void)
{
    /* objects.query answers INVALID_HANDLE: no transport. */
    preparar();
    ft_responder = responder_write;
    CHECK_EQ(LLAMAR(10, 7, DATOS, 5, SALIDA), ERROR_INVALID_HANDLE);
    CHECK_EQ(ft_n, 0);
    CHECK_EQ(fo_consultas, 1);
}

static void write_suma_fuera_de_rango(void)
{
    /* written that does not fit in a ULONG breaks io.write: range_error = INTERNAL. */
    preparar();
    fg_escribir32(SALIDA, 0xEEEEEEEEu);
    RESPUESTA(OS_OK, 0x100000000ull);
    CHECK_EQ(LLAMAR(10, 1, DATOS, 5, SALIDA), 0xBEEFu);
    CHECK_EQ(n_internos, 1);
    CHECK_EQ(ultimo_estado, OS_INTERNAL);
    CHECK_EQ(fg_leer32(SALIDA), 0xEEEEEEEEu);  /* no output */
}

static void close_completa_e_invalida(void)
{
    preparar();
    fo_instalar(2, GEN_SERVER_CONSOLE, 4);
    RESPUESTA(OS_OK);
    CHECK_EQ(LLAMAR(13, 2), 0);
    /* To objects (fixed server), with the full handle from the cache. */
    MSG(0, 0, GEN_SERVER_OBJECTS, 0x0803, 0, 0x400000002ull);
    CHECK_EQ(fo_olvidos, 1);
    CHECK_EQ(fo_ultimo_olvido, 2);
    CHECK(!fo_cache[2].valida);

    /* On error, the entry is not dropped by invalidates. */
    preparar();
    RESPUESTA(OS_INVALID_HANDLE);
    CHECK_EQ(LLAMAR(13, 2), ERROR_INVALID_HANDLE);
    CHECK_EQ(ft_n_call, 2);  /* single retry of gen_call_route */
}

/* --- Status translation (D-128) ---------------------------------------------- */

static void seek_traducciones(void)
{
    /* On error no outputs are written (D-128). */
    preparar();
    fg_escribir32(SALIDA, 0xEEEEEEEEu);
    RESPUESTA(OS_ACCESS_DENIED, 77);
    CHECK_EQ(LLAMAR(11, 1, 0, 0, SALIDA), ERROR_ACCESS_DENIED);
    CHECK_EQ(fg_leer32(SALIDA), 0xEEEEEEEEu);

    preparar();
    RESPUESTA(OS_OK, 1234);
    CHECK_EQ(LLAMAR(11, 1, (uint32_t)-10, 1, SALIDA), 0);
    /* Signed ib to offset, method 1 to whence 1 through the table. */
    MSG(0, 0, GEN_SERVER_CONSOLE, 0x0903, 0, 0x100000001ull, 0xFFFFFFFFFFFFFFF6ull, 1);
    CHECK_EQ(fg_leer32(SALIDA), 1234);

    /* status_map of the API: NOT_SUPPORTED -> 132, INVALID_ARGUMENT -> 131. */
    preparar();
    RESPUESTA(OS_NOT_SUPPORTED, 0);
    CHECK_EQ(LLAMAR(11, 1, 0, 0, SALIDA), ERROR_SEEK_ON_DEVICE);
    preparar();
    RESPUESTA(OS_INVALID_ARGUMENT, 0);
    CHECK_EQ(LLAMAR(11, 1, 0, 0, SALIDA), ERROR_NEGATIVE_SEEK);
    /* Default translation. */
    preparar();
    RESPUESTA(OS_ACCESS_DENIED, 0);
    CHECK_EQ(LLAMAR(11, 1, 0, 0, SALIDA), ERROR_ACCESS_DENIED);
}

static void seek_tabla_de_valores(void)
{
    /* method outside the table: the else, no transport. */
    preparar();
    RESPUESTA(OS_OK, 0);
    CHECK_EQ(LLAMAR(11, 1, 0, 3, SALIDA), ERROR_INVALID_FUNCTION);
    CHECK_EQ(ft_n, 0);
}

static void seek_rango(void)
{
    /* pos greater than 0xFFFFFFFF or negative: range_error. */
    preparar();
    RESPUESTA(OS_OK, 0x100000000ull);
    CHECK_EQ(LLAMAR(11, 1, 0, 2, SALIDA), ERROR_INVALID_PARAMETER);
    preparar();
    RESPUESTA(OS_OK, (uint64_t)-1);
    CHECK_EQ(LLAMAR(11, 1, 0, 2, SALIDA), ERROR_INVALID_PARAMETER);
    preparar();
    RESPUESTA(OS_OK, 0xFFFFFFFFull);
    CHECK_EQ(LLAMAR(11, 1, 0, 2, SALIDA), 0);
    CHECK_EQ(fg_leer32(SALIDA), 0xFFFFFFFFu);
}

static void interno(void)
{
    /* INTERNAL is not translated: gen_internal_error and its value as the APIRET. */
    preparar();
    RESPUESTA(OS_INTERNAL, 0);
    fg_escribir32(SALIDA, 0xEEEEEEEEu);
    CHECK_EQ(LLAMAR(11, 1, 0, 0, SALIDA), 0xBEEFu);
    CHECK_EQ(n_internos, 1);
    CHECK_EQ(ultima_dll, EJEMPLO);
    CHECK_EQ(ultimo_ordinal, 11);
    CHECK_EQ(ultimo_estado, OS_INTERNAL);
    CHECK_EQ(fg_leer32(SALIDA), 0xEEEEEEEEu);  /* no outputs */

    /* An undeclared status (BUSY) is handled the same way. */
    preparar();
    RESPUESTA(OS_BUSY, 0);
    CHECK_EQ(LLAMAR(11, 1, 0, 0, SALIDA), 0xBEEFu);
    CHECK_EQ(ultimo_estado, OS_BUSY);

    /* Reply the transport could not deliver. */
    preparar();
    ft_responder = responder_roto;
    CHECK_EQ(LLAMAR(11, 1, 0, 0, SALIDA), 0xBEEFu);
    CHECK_EQ(ultimo_estado, OS_INTERNAL);

    /* In an os2/ operation as well (D-92; R1 amendment). */
    preparar();
    ft_responder = responder_roto;
    CHECK_EQ(LLAMAR(15, SALIDA, 4096, 0x13), 0xBEEFu);
    CHECK_EQ(n_internos, 1);
    CHECK_EQ(ultimo_estado, OS_INTERNAL);
}

static void implicitos_no_declarados(void)
{
    /*
     * The demultiplexer may answer INVALID_ARGUMENT and NOT_SUPPORTED without
     * declaring them, but io.flush does not declare them: for the dispatch
     * they are an internal error (R1 amendment).
     */
    preparar();
    RESPUESTA(OS_NOT_SUPPORTED);
    CHECK_EQ(LLAMAR(12, 1), 0xBEEFu);
    CHECK_EQ(ultimo_estado, OS_NOT_SUPPORTED);
    preparar();
    RESPUESTA(OS_INVALID_ARGUMENT);
    CHECK_EQ(LLAMAR(12, 1), 0xBEEFu);
    CHECK_EQ(ultimo_estado, OS_INVALID_ARGUMENT);
    /* io.seek does declare both: they are translated. */
    preparar();
    RESPUESTA(OS_INVALID_ARGUMENT, 0);
    CHECK_EQ(LLAMAR(11, 1, 0, 0, SALIDA), ERROR_NEGATIVE_SEEK);
    CHECK_EQ(n_internos, 0);
}

/* --- Special value rule (D-129) ---------------------------------------------- */

static void flush_especial(void)
{
    preparar();
    RESPUESTA(0);
    CHECK_EQ(LLAMAR(12, 0xFFFF), 0);
    CHECK_EQ(ft_n_call, 1);
    verificar_msg(0, 0, GEN_SERVER_PERS, 0x0304, 0, NULL, 0);  /* no words */
    CHECK_EQ(fo_consultas, 0);  /* not routed */
    /* flush_all declares no APIRET: a non-zero one is an internal error. */
    preparar();
    RESPUESTA(6);
    CHECK_EQ(LLAMAR(12, 0xFFFF), 0xBEEFu);
    CHECK_EQ(ultimo_estado, 6);

    /* Another value: routed io.flush. */
    preparar();
    RESPUESTA(OS_OK);
    CHECK_EQ(LLAMAR(12, 2), 0);
    MSG(0, 0, GEN_SERVER_CONSOLE, 0x0902, 0, 0x100000002ull);
}

/* --- Output tables (D-129) --------------------------------------------------- */

static void query_type_tablas(void)
{
    preparar();
    RESPUESTA(OS_OK, 2, 0x7);
    CHECK_EQ(LLAMAR(14, 1, SALIDA, SALIDA + 4), 0);
    CHECK_EQ(fg_leer32(SALIDA), 1);            /* class 2 -> 1 */
    CHECK_EQ(fg_leer32(SALIDA + 4), 0x8001u);  /* bits 1 and 2 -> 0 and 15; 0 is dropped */

    /* class without a row breaks io.query: else = INTERNAL. */
    preparar();
    RESPUESTA(OS_OK, 9, 0);
    CHECK_EQ(LLAMAR(14, 1, SALIDA, SALIDA + 4), 0xBEEFu);
    CHECK_EQ(n_internos, 1);

    /* With an APIRET as else, the output stays 0 and the else is returned. */
    preparar();
    RESPUESTA(OS_OK, 9, 0);
    CHECK_EQ(LLAMAR(2, 1, SALIDA, SALIDA + 4), ERROR_INVALID_HANDLE);
    CHECK_EQ(fg_leer32(SALIDA), 0);
}

/* --- Input conversions (D-129) ----------------------------------------------- */

static void reserve_conversiones(void)
{
    preparar();
    RESPUESTA(OS_OK, 0x00300000u);
    CHECK_EQ(LLAMAR(16, SALIDA, 0x80000000u, 0x10000, 0x7), 0);
    /* base and cb zero-extended (not signed); flag through the bit table. */
    MSG(0, 0, GEN_SERVER_MEMORY, 0x0401, 0, 0x80000000ull, 0x10000, 0x7);
    CHECK_EQ(fg_leer32(SALIDA), 0x00300000u);

    /* Bit without a row in the input table: the else, no transport. */
    preparar();
    CHECK_EQ(LLAMAR(16, SALIDA, 0x10000, 0x10000, 0x8), ERROR_INVALID_PARAMETER);
    CHECK_EQ(ft_n, 0);

    /* 64-bit address that does not fit: range_error of the parameter. */
    preparar();
    RESPUESTA(OS_OK, 0x100000000ull);
    CHECK_EQ(LLAMAR(16, SALIDA, 0x10000, 0x10000, 0x3), ERROR_INVALID_ADDRESS);

    /* status_map of the API and default translation. */
    preparar();
    RESPUESTA(OS_QUOTA_EXCEEDED, 0);
    CHECK_EQ(LLAMAR(16, SALIDA, 0x10000, 0x10000, 0x3), ERROR_NOT_ENOUGH_MEMORY);
    preparar();
    RESPUESTA(OS_ALREADY_EXISTS, 0);
    CHECK_EQ(LLAMAR(16, SALIDA, 0x10000, 0x10000, 0x3), ERROR_ACCESS_DENIED);
    preparar();
    RESPUESTA(OS_NO_MEMORY, 0);
    CHECK_EQ(LLAMAR(16, SALIDA, 0x10000, 0x10000, 0x3), ERROR_NOT_ENOUGH_MEMORY);
}

static void release_addr(void)
{
    preparar();
    RESPUESTA(OS_OK);
    /* addr is neither read nor validated: it reaches the server zero-extended. */
    CHECK_EQ(LLAMAR(17, 0xF0000000u), 0);
    MSG(0, 0, GEN_SERVER_MEMORY, 0x0402, 0, 0xF0000000ull);
}

/* --- os2/ operations ---------------------------------------------------------- */

static void alloc_os2(void)
{
    preparar();
    RESPUESTA(0, 0x00300000u);
    CHECK_EQ(LLAMAR(15, SALIDA, 4096, 0x13), 0);
    MSG(0, 0, GEN_SERVER_PERS, 0x0B01, 0, 4096, 0x13);
    CHECK_EQ(fg_leer32(SALIDA), 0x00300000u);
    /* A declared APIRET of the facade passes untranslated. */
    preparar();
    RESPUESTA(8, 0);
    CHECK_EQ(LLAMAR(15, SALIDA, 4096, 0x13), 8);
    CHECK_EQ(n_internos, 0);
    /* An undeclared one is an internal error (refinement of D-128). */
    preparar();
    RESPUESTA(5, 0);
    CHECK_EQ(LLAMAR(15, SALIDA, 4096, 0x13), 0xBEEFu);
    CHECK_EQ(ultimo_estado, 5);
}

static void exit_send(void)
{
    preparar();
    RESPUESTA(99);
    CHECK_EQ(LLAMAR(18, 1, 42), 0);
    CHECK_EQ(ft_n, 1);
    CHECK_EQ(ft_n_call, 0);  /* gen_send, without waiting for a reply */
    MSG(0, 1, GEN_SERVER_PERS, 0x0301, 0, 1, 42);
}

static void query_cp_bytes(void)
{
    static const uint32_t cps[2] = { 437, 850 };

    preparar();
    memset(fg_ptr(DATOS), 0xEE, 128);
    respuesta(0, 1, (const uint64_t[]){ 8 }, cps, 8);
    CHECK_EQ(LLAMAR(19, 65536, DATOS, SALIDA), 0);
    CHECK_EQ(ft_registros[0].msg.seg_len[0], 64);  /* min(cb, max) */
    CHECK_EQ(fg_leer32(DATOS), 437);
    CHECK_EQ(fg_leer32(DATOS + 4), 850);
    CHECK_EQ(fg_leer32(DATOS + 8), 0xEEEEEEEEu);
    CHECK_EQ(fg_leer32(SALIDA), 8);
}

/* --- Invalid pointers (S2) ----------------------------------------------------- */

/* EjWrite with pBuffer = p and cbWrite = n: ERROR_INVALID_ADDRESS without transport. */
static void write_rechazado(uint32_t p, uint32_t n)
{
    preparar();
    ft_responder = responder_write;
    CHECK_EQ(LLAMAR(10, 1, p, n, SALIDA), ERROR_INVALID_ADDRESS);
    CHECK_EQ(ft_n, 0);
}

static void punteros_invalidos(void)
{
    write_rechazado(0, 4);                    /* null */
    write_rechazado(0xFFFF, 1);               /* below 64 KB */
    write_rechazado(0xFFFFFFF0u, 0x20);       /* overflow */
    write_rechazado(0x3FFFFFF0u, 0x20);       /* above the limit */
    write_rechazado(NO_MAPEADA, 16);          /* unmapped */
    preparar();
    gen_set_guest_limit(DATOS + 0x10);
    ft_responder = responder_write;
    CHECK_EQ(LLAMAR(10, 1, DATOS, 0x20, SALIDA), ERROR_INVALID_ADDRESS);
    CHECK_EQ(ft_n, 0);
    /* Unmapped arguments. */
    preparar();
    CHECK_EQ(gen_dispatch(&llamador, (EJEMPLO << 16) | 13, NO_MAPEADA), ERROR_INVALID_ADDRESS);
    CHECK_EQ(ft_n, 0);
    /* Non-writable output. */
    preparar();
    RESPUESTA(OS_OK, 2, 0);
    CHECK_EQ(LLAMAR(14, 1, SOLO_LECTURA, SALIDA), ERROR_INVALID_ADDRESS);
    CHECK_EQ(ft_n, 0);
}

/* The server replies, but in between the output stopped being writable. */
static void responder_y_revocar(enum gen_server s, const struct gen_msg *req, struct gen_msg *rep)
{
    responder_fijo(s, req, rep);
    fg_escribible(SALIDA, 0);
}

static void falla_tardia(void)
{
    preparar();
    RESPUESTA(OS_OK, 2, 0);
    ft_responder = responder_y_revocar;
    CHECK_EQ(LLAMAR(14, 1, SALIDA, SALIDA + 4), ERROR_INVALID_ADDRESS);
    CHECK_EQ(ft_n_call, 1);
    CHECK_EQ(n_tardias, 1);
    CHECK_EQ(ultima_dll, EJEMPLO);
    CHECK_EQ(ultimo_ordinal, 14);
}

/* --- Unknown ordinal -------------------------------------------------------------- */

static void ordinal_desconocido(void)
{
    preparar();
    CHECK_EQ(LLAMAR(999, 0), ERROR_INVALID_FUNCTION);
    CHECK_EQ(n_desconocidas, 1);
    CHECK_EQ(ultima_dll, EJEMPLO);
    CHECK_EQ(ultimo_ordinal, 999);
    CHECK_EQ(ft_n, 0);
    /* A constant does not go through the monitor. */
    preparar();
    CHECK_EQ(LLAMAR(1, 0), ERROR_INVALID_FUNCTION);
    CHECK_EQ(n_desconocidas, 1);
}

static void dispatch_known(void)
{
    static const uint32_t remotas[] = { 2, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19 };
    unsigned i;

    for (i = 0; i < sizeof remotas / sizeof remotas[0]; i++)
        CHECK_EQ(gen_dispatch_known((EJEMPLO << 16) | remotas[i]), 1);
    CHECK_EQ(gen_dispatch_known((EJEMPLO << 16) | 1), 0);   /* const */
    CHECK_EQ(gen_dispatch_known((EJEMPLO << 16) | 999), 0);
    CHECK_EQ(gen_dispatch_known(0), 0);
}

/* --- Fragmentation (D-24) ------------------------------------------------------------ */

#define GRANDE (200u * 1024u)

static void llenar_patron(void)
{
    uint32_t i;
    uint8_t *p = fg_ptr(DATOS);

    for (i = 0; i < GRANDE; i++)
        p[i] = (uint8_t)(i * 7 + (i >> 8));
}

static void write_200k(void)
{
    static const uint32_t esperado[4] = { 65536, 65536, 65536, GRANDE - 3 * 65536 };
    uint32_t desde = 0;
    int i;

    preparar();
    llenar_patron();
    ft_responder = responder_write;
    CHECK_EQ(LLAMAR(10, 1, DATOS, GRANDE, SALIDA), 0);
    CHECK_EQ(ft_n_call, 4);
    for (i = 0; i < 4; i++) {
        MSG(i, 0, GEN_SERVER_CONSOLE, 0x0901, 1, 0x100000001ull);
        CHECK_EQ(ft_registros[i].msg.seg_len[0], esperado[i]);
        CHECK(memcmp(ft_registros[i].datos[0], fg_ptr(DATOS) + desde, esperado[i]) == 0);
        desde += esperado[i];
    }
    CHECK_EQ(fg_leer32(SALIDA), GRANDE);
    CHECK_EQ(fo_consultas, 1);
}

/* With the seL4 transport limit: 440-byte chunks. */
static void write_trozos_de_440(void)
{
    preparar();
    llenar_patron();
    ft_max_bytes = GEN_MAX_BYTES;
    ft_responder = responder_write;
    CHECK_EQ(LLAMAR(10, 1, DATOS, 1000, SALIDA), 0);
    CHECK_EQ(ft_n_call, 3);
    CHECK_EQ(ft_registros[2].msg.seg_len[0], 1000 - 2 * 440);
    CHECK_EQ(fg_leer32(SALIDA), 1000);
}

/* Writes half in the second call: the dispatch stops. */
static int n_write;

static void responder_write_parcial(enum gen_server s, const struct gen_msg *req, struct gen_msg *rep)
{
    responder_write(s, req, rep);
    if (++n_write == 2)
        rep->w[1] = req->seg_len[0] / 2;
}

/* Error in the second chunk: the partial write is not reported (D-128). */
static int n_write_error;

static void responder_write_y_fallar(enum gen_server s, const struct gen_msg *req, struct gen_msg *rep)
{
    responder_write(s, req, rep);
    if (++n_write_error == 2) {
        rep->w[0] = OS_BUSY;
        rep->w[1] = 0;
    }
}

static void write_200k_error_tardio(void)
{
    preparar();
    llenar_patron();
    n_write_error = 0;
    fg_escribir32(SALIDA, 0xEEEEEEEEu);
    ft_responder = responder_write_y_fallar;
    CHECK_EQ(LLAMAR(10, 1, DATOS, GRANDE, SALIDA), 0xBEEFu);  /* undeclared BUSY: internal error */
    CHECK_EQ(ft_n_call, 2);
    CHECK_EQ(fg_leer32(SALIDA), 0xEEEEEEEEu);
}

static void write_200k_parcial(void)
{
    preparar();
    llenar_patron();
    n_write = 0;
    ft_responder = responder_write_parcial;
    CHECK_EQ(LLAMAR(10, 1, DATOS, GRANDE, SALIDA), 0);
    CHECK_EQ(ft_n_call, 2);
    CHECK_EQ(fg_leer32(SALIDA), 65536 + 32768);
}

static void write_200k_error(void)
{
    preparar();
    llenar_patron();
    fg_escribir32(SALIDA, 0xEEEEEEEEu);
    RESPUESTA(OS_ACCESS_DENIED, 0);
    CHECK_EQ(LLAMAR(10, 1, DATOS, GRANDE, SALIDA), ERROR_ACCESS_DENIED);
    CHECK_EQ(ft_n_call, 1);
    CHECK_EQ(fg_leer32(SALIDA), 0xEEEEEEEEu);  /* no outputs on error (D-128) */
}

int main(void)
{
    PRUEBA(write_enrutado);
    PRUEBA(write_reintenta_una_vez);
    PRUEBA(write_reintento_unico);
    PRUEBA(write_indice_sin_entrada);
    PRUEBA(write_suma_fuera_de_rango);
    PRUEBA(close_completa_e_invalida);
    PRUEBA(seek_traducciones);
    PRUEBA(seek_tabla_de_valores);
    PRUEBA(seek_rango);
    PRUEBA(interno);
    PRUEBA(implicitos_no_declarados);
    PRUEBA(flush_especial);
    PRUEBA(query_type_tablas);
    PRUEBA(reserve_conversiones);
    PRUEBA(release_addr);
    PRUEBA(alloc_os2);
    PRUEBA(exit_send);
    PRUEBA(query_cp_bytes);
    PRUEBA(punteros_invalidos);
    PRUEBA(falla_tardia);
    PRUEBA(ordinal_desconocido);
    PRUEBA(dispatch_known);
    PRUEBA(write_200k);
    PRUEBA(write_trozos_de_440);
    PRUEBA(write_200k_parcial);
    PRUEBA(write_200k_error_tardio);
    PRUEBA(write_200k_error);
    return PRUEBA_FIN();
}
