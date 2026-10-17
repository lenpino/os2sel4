/*
 * Pruebas del despacho generado del monitor (Spec S2, R4 y R7; enmienda S8,
 * R1), con el mapa de test/host/ejemplo/ y transporte, memoria del invitado y
 * caché de rutas falsos.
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

/* Distribución de la memoria falsa del invitado. */
#define ARGS 0x00100000u   /* bloque de argumentos (EDX) */
#define DATOS 0x00200000u  /* 256 KB escribibles */
#define DATOS_TAM 0x40000u
#define SOLO_LECTURA 0x00280000u
#define SALIDA 0x00290000u /* región de salidas, 4 KB */
#define NO_MAPEADA 0x00500000u

#define EJEMPLO 9u

static const struct gen_caller llamador = { GEN_KIND_OS2, 7, 3 };

/* Ganchos que implementa el monitor; aquí registran sus llamadas. */
static int n_desconocidas, n_tardias, n_excepciones, n_internos;
static uint32_t ultima_dll, ultimo_ordinal, ultimo_estado;

void gen_log_unknown(uint32_t id_dll, uint32_t ordinal)
{
    n_desconocidas++;
    ultima_dll = id_dll;
    ultimo_ordinal = ordinal;
}

void gen_log_late_fault(uint32_t id_dll, uint32_t ordinal)
{
    n_tardias++;
    ultima_dll = id_dll;
    ultimo_ordinal = ordinal;
}

uint32_t gen_raise_exception(uint32_t id_dll, uint32_t ordinal, uint32_t addr)
{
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
    /* Handles 0, 1 y 2 hacia la consola, como los instala la personalidad. */
    fo_instalar(0, GEN_SERVER_CONSOLE, 1);
    fo_instalar(1, GEN_SERVER_CONSOLE, 1);
    fo_instalar(2, GEN_SERVER_CONSOLE, 1);
}

/* Escribe los argumentos en ARGS y despacha (dll << 16) | ordinal. */
static uint32_t llamar(uint32_t ordinal, const uint32_t *args, unsigned n)
{
    memcpy(fg_ptr(ARGS), args, n * 4);
    return gen_dispatch(&llamador, (EJEMPLO << 16) | ordinal, ARGS);
}

#define LLAMAR(ord, ...)                                                      \
    llamar(ord, (const uint32_t[]){ __VA_ARGS__ },                            \
           sizeof((const uint32_t[]){ __VA_ARGS__ }) / 4)

/* Comprueba la etiqueta, el servidor y las palabras (64 bits) del registro i. */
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

/* --- Respuestas de los servidores falsos ------------------------------------ */

static uint64_t resp_estado;
static uint64_t resp_w[GEN_MSG_WORDS];
static unsigned resp_nw;
static const uint8_t *resp_bytes;
static uint32_t resp_len;

/* Responde estado, palabras resp_w y, si hay, resp_bytes en el segmento 0. */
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

/* io.write: escribe todo lo recibido. */
static void responder_write(enum gen_server s, const struct gen_msg *req, struct gen_msg *rep)
{
    (void)s;
    rep->nwords = 2;
    rep->w[0] = OS_OK;
    rep->w[1] = req->seg_len[0];
}

/* Respuesta que el transporte no pudo entregar (nwords = 0). */
static void responder_roto(enum gen_server s, const struct gen_msg *req, struct gen_msg *rep)
{
    (void)s;
    (void)req;
    rep->nwords = 0;
}

/* --- Enrutamiento por handle (D-123) ----------------------------------------- */

static void write_enrutado(void)
{
    static const char texto[] = "Hola, mundo\r\n";

    preparar();
    memcpy(fg_ptr(DATOS), texto, 13);
    ft_responder = responder_write;
    CHECK_EQ(LLAMAR(10, 1, DATOS, 13, SALIDA), 0);
    CHECK_EQ(ft_n_call, 1);
    /* Al dueño de la caché, con el handle completo (índice 1, generación 1). */
    MSG(0, 0, GEN_SERVER_CONSOLE, 0x0901, 1, 0x100000001ull);
    CHECK_EQ(ft_registros[0].msg.seg_len[0], 13);
    CHECK(memcmp(ft_registros[0].datos[0], texto, 13) == 0);
    CHECK_EQ(fg_leer32(SALIDA), 13);
    CHECK_EQ(fo_consultas, 1);
    /* Segunda llamada: acierto en la caché, sin consultar a objects. */
    CHECK_EQ(LLAMAR(10, 1, DATOS, 13, SALIDA), 0);
    CHECK_EQ(fo_consultas, 1);
}

/* El dueño responde INVALID_HANDLE una vez; mientras, el índice pasó a disco. */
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
    CHECK_EQ(ft_n_call, 2);  /* un solo reintento */
}

static void write_indice_sin_entrada(void)
{
    /* objects.query responde INVALID_HANDLE: sin transporte. */
    preparar();
    ft_responder = responder_write;
    CHECK_EQ(LLAMAR(10, 7, DATOS, 5, SALIDA), ERROR_INVALID_HANDLE);
    CHECK_EQ(ft_n, 0);
    CHECK_EQ(fo_consultas, 1);
}

static void write_suma_fuera_de_rango(void)
{
    /* written que no cabe en ULONG contradice io.write: range_error = INTERNAL. */
    preparar();
    fg_escribir32(SALIDA, 0xEEEEEEEEu);
    RESPUESTA(OS_OK, 0x100000000ull);
    CHECK_EQ(LLAMAR(10, 1, DATOS, 5, SALIDA), 0xBEEFu);
    CHECK_EQ(n_internos, 1);
    CHECK_EQ(ultimo_estado, OS_INTERNAL);
    CHECK_EQ(fg_leer32(SALIDA), 0xEEEEEEEEu);  /* sin salida */
}

static void close_completa_e_invalida(void)
{
    preparar();
    fo_instalar(2, GEN_SERVER_CONSOLE, 4);
    RESPUESTA(OS_OK);
    CHECK_EQ(LLAMAR(13, 2), 0);
    /* A objects (servidor fijo), con el handle completo de la caché. */
    MSG(0, 0, GEN_SERVER_OBJECTS, 0x0803, 0, 0x400000002ull);
    CHECK_EQ(fo_olvidos, 1);
    CHECK_EQ(fo_ultimo_olvido, 2);
    CHECK(!fo_cache[2].valida);

    /* Con error, la entrada no se borra por invalidates. */
    preparar();
    RESPUESTA(OS_INVALID_HANDLE);
    CHECK_EQ(LLAMAR(13, 2), ERROR_INVALID_HANDLE);
    CHECK_EQ(ft_n_call, 2);  /* reintento único de gen_call_route */
}

/* --- Traducción de estados (D-128) ------------------------------------------- */

static void seek_traducciones(void)
{
    /* Con error no se escriben salidas (D-128). */
    preparar();
    fg_escribir32(SALIDA, 0xEEEEEEEEu);
    RESPUESTA(OS_ACCESS_DENIED, 77);
    CHECK_EQ(LLAMAR(11, 1, 0, 0, SALIDA), ERROR_ACCESS_DENIED);
    CHECK_EQ(fg_leer32(SALIDA), 0xEEEEEEEEu);

    preparar();
    RESPUESTA(OS_OK, 1234);
    CHECK_EQ(LLAMAR(11, 1, (uint32_t)-10, 1, SALIDA), 0);
    /* ib con signo a offset, method 1 a whence 1 por la tabla. */
    MSG(0, 0, GEN_SERVER_CONSOLE, 0x0903, 0, 0x100000001ull, 0xFFFFFFFFFFFFFFF6ull, 1);
    CHECK_EQ(fg_leer32(SALIDA), 1234);

    /* status_map de la API: NOT_SUPPORTED -> 132, INVALID_ARGUMENT -> 131. */
    preparar();
    RESPUESTA(OS_NOT_SUPPORTED, 0);
    CHECK_EQ(LLAMAR(11, 1, 0, 0, SALIDA), ERROR_SEEK_ON_DEVICE);
    preparar();
    RESPUESTA(OS_INVALID_ARGUMENT, 0);
    CHECK_EQ(LLAMAR(11, 1, 0, 0, SALIDA), ERROR_NEGATIVE_SEEK);
    /* Traducción por omisión. */
    preparar();
    RESPUESTA(OS_ACCESS_DENIED, 0);
    CHECK_EQ(LLAMAR(11, 1, 0, 0, SALIDA), ERROR_ACCESS_DENIED);
}

static void seek_tabla_de_valores(void)
{
    /* method fuera de la tabla: el else, sin transporte. */
    preparar();
    RESPUESTA(OS_OK, 0);
    CHECK_EQ(LLAMAR(11, 1, 0, 3, SALIDA), ERROR_INVALID_FUNCTION);
    CHECK_EQ(ft_n, 0);
}

static void seek_rango(void)
{
    /* pos mayor que 0xFFFFFFFF o negativa: range_error. */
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
    /* INTERNAL no se traduce: gen_internal_error y su valor como APIRET. */
    preparar();
    RESPUESTA(OS_INTERNAL, 0);
    fg_escribir32(SALIDA, 0xEEEEEEEEu);
    CHECK_EQ(LLAMAR(11, 1, 0, 0, SALIDA), 0xBEEFu);
    CHECK_EQ(n_internos, 1);
    CHECK_EQ(ultima_dll, EJEMPLO);
    CHECK_EQ(ultimo_ordinal, 11);
    CHECK_EQ(ultimo_estado, OS_INTERNAL);
    CHECK_EQ(fg_leer32(SALIDA), 0xEEEEEEEEu);  /* sin salidas */

    /* Un estado no declarado (BUSY) se trata igual. */
    preparar();
    RESPUESTA(OS_BUSY, 0);
    CHECK_EQ(LLAMAR(11, 1, 0, 0, SALIDA), 0xBEEFu);
    CHECK_EQ(ultimo_estado, OS_BUSY);

    /* Respuesta que el transporte no pudo entregar. */
    preparar();
    ft_responder = responder_roto;
    CHECK_EQ(LLAMAR(11, 1, 0, 0, SALIDA), 0xBEEFu);
    CHECK_EQ(ultimo_estado, OS_INTERNAL);

    /* En una operación de os2/, también (D-92; enmienda de R1). */
    preparar();
    ft_responder = responder_roto;
    CHECK_EQ(LLAMAR(15, SALIDA, 4096, 0x13), 0xBEEFu);
    CHECK_EQ(n_internos, 1);
    CHECK_EQ(ultimo_estado, OS_INTERNAL);
}

static void implicitos_no_declarados(void)
{
    /*
     * El demultiplexor puede responder INVALID_ARGUMENT y NOT_SUPPORTED sin
     * declararlos, pero io.flush no los declara: para el despacho son un
     * error interno (enmienda de R1).
     */
    preparar();
    RESPUESTA(OS_NOT_SUPPORTED);
    CHECK_EQ(LLAMAR(12, 1), 0xBEEFu);
    CHECK_EQ(ultimo_estado, OS_NOT_SUPPORTED);
    preparar();
    RESPUESTA(OS_INVALID_ARGUMENT);
    CHECK_EQ(LLAMAR(12, 1), 0xBEEFu);
    CHECK_EQ(ultimo_estado, OS_INVALID_ARGUMENT);
    /* io.seek sí declara los dos: se traducen. */
    preparar();
    RESPUESTA(OS_INVALID_ARGUMENT, 0);
    CHECK_EQ(LLAMAR(11, 1, 0, 0, SALIDA), ERROR_NEGATIVE_SEEK);
    CHECK_EQ(n_internos, 0);
}

/* --- Regla de valor especial (D-129) ----------------------------------------- */

static void flush_especial(void)
{
    preparar();
    RESPUESTA(0);
    CHECK_EQ(LLAMAR(12, 0xFFFF), 0);
    CHECK_EQ(ft_n_call, 1);
    verificar_msg(0, 0, GEN_SERVER_PERS, 0x0304, 0, NULL, 0);  /* sin palabras */
    CHECK_EQ(fo_consultas, 0);  /* sin enrutar */
    /* flush_all no declara APIRET: uno distinto de 0 es un error interno. */
    preparar();
    RESPUESTA(6);
    CHECK_EQ(LLAMAR(12, 0xFFFF), 0xBEEFu);
    CHECK_EQ(ultimo_estado, 6);

    /* Otro valor: io.flush enrutado. */
    preparar();
    RESPUESTA(OS_OK);
    CHECK_EQ(LLAMAR(12, 2), 0);
    MSG(0, 0, GEN_SERVER_CONSOLE, 0x0902, 0, 0x100000002ull);
}

/* --- Tablas de salida (D-129) ------------------------------------------------ */

static void query_type_tablas(void)
{
    preparar();
    RESPUESTA(OS_OK, 2, 0x7);
    CHECK_EQ(LLAMAR(14, 1, SALIDA, SALIDA + 4), 0);
    CHECK_EQ(fg_leer32(SALIDA), 1);            /* class 2 -> 1 */
    CHECK_EQ(fg_leer32(SALIDA + 4), 0x8001u);  /* bits 1 y 2 -> 0 y 15; el 0 se descarta */

    /* class sin fila contradice io.query: else = INTERNAL. */
    preparar();
    RESPUESTA(OS_OK, 9, 0);
    CHECK_EQ(LLAMAR(14, 1, SALIDA, SALIDA + 4), 0xBEEFu);
    CHECK_EQ(n_internos, 1);

    /* Con un APIRET de else, la salida queda en 0 y se devuelve el else. */
    preparar();
    RESPUESTA(OS_OK, 9, 0);
    CHECK_EQ(LLAMAR(2, 1, SALIDA, SALIDA + 4), ERROR_INVALID_HANDLE);
    CHECK_EQ(fg_leer32(SALIDA), 0);
}

/* --- Conversiones de entrada (D-129) ----------------------------------------- */

static void reserve_conversiones(void)
{
    preparar();
    RESPUESTA(OS_OK, 0x00300000u);
    CHECK_EQ(LLAMAR(16, SALIDA, 0x80000000u, 0x10000, 0x7), 0);
    /* base y cb con ceros (no con signo); flag por la tabla de bits. */
    MSG(0, 0, GEN_SERVER_MEMORY, 0x0401, 0, 0x80000000ull, 0x10000, 0x7);
    CHECK_EQ(fg_leer32(SALIDA), 0x00300000u);

    /* Bit sin fila en la tabla de entrada: el else, sin transporte. */
    preparar();
    CHECK_EQ(LLAMAR(16, SALIDA, 0x10000, 0x10000, 0x8), ERROR_INVALID_PARAMETER);
    CHECK_EQ(ft_n, 0);

    /* Dirección de 64 bits que no cabe: range_error del parámetro. */
    preparar();
    RESPUESTA(OS_OK, 0x100000000ull);
    CHECK_EQ(LLAMAR(16, SALIDA, 0x10000, 0x10000, 0x3), ERROR_INVALID_ADDRESS);

    /* status_map de la API y traducción por omisión. */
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
    /* addr no se lee ni se valida: llega con ceros al servidor. */
    CHECK_EQ(LLAMAR(17, 0xF0000000u), 0);
    MSG(0, 0, GEN_SERVER_MEMORY, 0x0402, 0, 0xF0000000ull);
}

/* --- Operaciones de os2/ ------------------------------------------------------ */

static void alloc_os2(void)
{
    preparar();
    RESPUESTA(0, 0x00300000u);
    CHECK_EQ(LLAMAR(15, SALIDA, 4096, 0x13), 0);
    MSG(0, 0, GEN_SERVER_PERS, 0x0B01, 0, 4096, 0x13);
    CHECK_EQ(fg_leer32(SALIDA), 0x00300000u);
    /* Un APIRET declarado de la fachada pasa sin traducción. */
    preparar();
    RESPUESTA(8, 0);
    CHECK_EQ(LLAMAR(15, SALIDA, 4096, 0x13), 8);
    CHECK_EQ(n_internos, 0);
    /* Uno no declarado es un error interno (precisión de D-128). */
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
    CHECK_EQ(ft_n_call, 0);  /* gen_send, sin esperar respuesta */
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

/* --- Punteros inválidos (S2) -------------------------------------------------- */

/* EjWrite con pBuffer = p y cbWrite = n: ERROR_INVALID_ADDRESS sin transporte. */
static void write_rechazado(uint32_t p, uint32_t n)
{
    preparar();
    ft_responder = responder_write;
    CHECK_EQ(LLAMAR(10, 1, p, n, SALIDA), ERROR_INVALID_ADDRESS);
    CHECK_EQ(ft_n, 0);
}

static void punteros_invalidos(void)
{
    write_rechazado(0, 4);                    /* nulo */
    write_rechazado(0xFFFF, 1);               /* bajo 64 KB */
    write_rechazado(0xFFFFFFF0u, 0x20);       /* desborde */
    write_rechazado(0x3FFFFFF0u, 0x20);       /* sobre el límite */
    write_rechazado(NO_MAPEADA, 16);          /* no mapeado */
    preparar();
    gen_set_guest_limit(DATOS + 0x10);
    ft_responder = responder_write;
    CHECK_EQ(LLAMAR(10, 1, DATOS, 0x20, SALIDA), ERROR_INVALID_ADDRESS);
    CHECK_EQ(ft_n, 0);
    /* Argumentos no mapeados. */
    preparar();
    CHECK_EQ(gen_dispatch(&llamador, (EJEMPLO << 16) | 13, NO_MAPEADA), ERROR_INVALID_ADDRESS);
    CHECK_EQ(ft_n, 0);
    /* Salida no escribible. */
    preparar();
    RESPUESTA(OS_OK, 2, 0);
    CHECK_EQ(LLAMAR(14, 1, SOLO_LECTURA, SALIDA), ERROR_INVALID_ADDRESS);
    CHECK_EQ(ft_n, 0);
}

/* El servidor responde, pero entre medio la salida dejó de ser escribible. */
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

/* --- Ordinal desconocido ---------------------------------------------------------- */

static void ordinal_desconocido(void)
{
    preparar();
    CHECK_EQ(LLAMAR(999, 0), ERROR_INVALID_FUNCTION);
    CHECK_EQ(n_desconocidas, 1);
    CHECK_EQ(ultima_dll, EJEMPLO);
    CHECK_EQ(ultimo_ordinal, 999);
    CHECK_EQ(ft_n, 0);
    /* Una constante no pasa por el monitor. */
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

/* --- Fragmentación (D-24) ------------------------------------------------------------ */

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

/* Con el límite del transporte de seL4: trozos de 440 bytes. */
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

/* Escribe la mitad en la segunda llamada: el despacho se detiene. */
static int n_write;

static void responder_write_parcial(enum gen_server s, const struct gen_msg *req, struct gen_msg *rep)
{
    responder_write(s, req, rep);
    if (++n_write == 2)
        rep->w[1] = req->seg_len[0] / 2;
}

/* Error en el segundo trozo: no se informa la escritura parcial (D-128). */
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
    CHECK_EQ(LLAMAR(10, 1, DATOS, GRANDE, SALIDA), 0xBEEFu);  /* BUSY no declarado: error interno */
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
    CHECK_EQ(fg_leer32(SALIDA), 0xEEEEEEEEu);  /* sin salidas con error (D-128) */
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
