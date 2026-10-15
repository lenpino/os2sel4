/*
 * Pruebas del despacho generado del monitor (Spec S2, R4 y R7), con
 * transporte y memoria del invitado falsos.
 */

#include <string.h>

#include "falso_guest.h"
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

#define DOSCALLS 1u
#define NLS 2u

static const struct gen_caller llamador = { GEN_KIND_OS2, 7, 3 };

/* Ganchos que implementa S4; aquí registran sus llamadas. */
static int n_desconocidas, n_tardias, n_excepciones;
static uint32_t ultima_dll, ultimo_ordinal;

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

static void preparar(void)
{
    fg_reiniciar();
    ft_reiniciar();
    fg_mapear(ARGS, 0x1000, 0);
    fg_mapear(DATOS, DATOS_TAM, 1);
    fg_mapear(SOLO_LECTURA, 0x1000, 0);
    fg_mapear(SALIDA, 0x1000, 1);
    gen_set_guest_limit(GEN_GUEST_LIMIT_DEFAULT);
    n_desconocidas = n_tardias = n_excepciones = 0;
    ultima_dll = ultimo_ordinal = 0;
}

/* Escribe los argumentos en ARGS y despacha (dll << 16) | ordinal. */
static uint32_t llamar(uint32_t dll, uint32_t ordinal, const uint32_t *args, unsigned n)
{
    memcpy(fg_ptr(ARGS), args, n * 4);
    return gen_dispatch(&llamador, (dll << 16) | ordinal, ARGS);
}

#define LLAMAR(dll, ord, ...)                                                 \
    llamar(dll, ord, (const uint32_t[]){ __VA_ARGS__ },                       \
           sizeof((const uint32_t[]){ __VA_ARGS__ }) / 4)

/* Comprueba la etiqueta, el servidor y las palabras del registro i. */
static void verificar_msg(int i, int envio, enum gen_server srv, uint32_t label,
                          unsigned nwords, const uint32_t *w, unsigned nsegs)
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
                  sizeof((const uint32_t[]){ __VA_ARGS__ }) / 4,              \
                  (const uint32_t[]){ __VA_ARGS__ }, nsegs)

/* --- Respuestas de los servidores falsos ------------------------------------ */

static uint32_t resp_estado;
static uint32_t resp_w[GEN_MSG_WORDS];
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

static void respuesta(uint32_t estado, unsigned nw, const uint32_t *w, const void *bytes, uint32_t len)
{
    resp_estado = estado;
    resp_nw = nw;
    if (nw)
        memcpy(resp_w, w, nw * 4);
    resp_bytes = bytes;
    resp_len = len;
    ft_responder = responder_fijo;
}

#define RESPUESTA(estado, ...)                                                \
    respuesta(estado, sizeof((const uint32_t[]){ __VA_ARGS__ }) / 4,          \
              (const uint32_t[]){ __VA_ARGS__ }, NULL, 0)

/* write: escribe todo lo recibido. */
static void responder_write(enum gen_server s, const struct gen_msg *req, struct gen_msg *rep)
{
    (void)s;
    rep->nwords = 2;
    rep->w[0] = 0;
    rep->w[1] = req->seg_len[0];
}

/* --- Una llamada correcta por API remota -------------------------------------- */

static void dos_query_htype(void)
{
    preparar();
    RESPUESTA(0, 7, 9);
    CHECK_EQ(LLAMAR(DOSCALLS, 224, 5, SALIDA, SALIDA + 4), 0);
    CHECK_EQ(ft_n_call, 1);
    MSG(0, 0, GEN_SERVER_OS2, 0x0105, 0, 5);
    CHECK_EQ(fg_leer32(SALIDA), 7);
    CHECK_EQ(fg_leer32(SALIDA + 4), 9);
}

static void dos_exit(void)
{
    preparar();
    RESPUESTA(99, 0);
    CHECK_EQ(LLAMAR(DOSCALLS, 234, 1, 42), 0);
    CHECK_EQ(ft_n, 1);
    CHECK_EQ(ft_n_call, 0);  /* gen_send, sin esperar respuesta */
    MSG(0, 1, GEN_SERVER_OS2, 0x0301, 0, 1, 42);
}

static void dos_reset_buffer(void)
{
    preparar();
    RESPUESTA(6, 0);
    CHECK_EQ(LLAMAR(DOSCALLS, 254, 3), 6);  /* el estado es el APIRET */
    CHECK_EQ(ft_n_call, 1);
    MSG(0, 0, GEN_SERVER_OS2, 0x0103, 0, 3);
}

static void dos_set_file_ptr(void)
{
    preparar();
    RESPUESTA(0, 1234);
    CHECK_EQ(LLAMAR(DOSCALLS, 256, 4, (uint32_t)-10, 1, SALIDA), 0);
    MSG(0, 0, GEN_SERVER_OS2, 0x0104, 0, 4, (uint32_t)-10, 1);
    CHECK_EQ(fg_leer32(SALIDA), 1234);
}

static void dos_set_file_ptr_salida_con_error(void)
{
    /* Las salidas se escriben si el servidor respondió, sea cual sea el APIRET. */
    preparar();
    fg_escribir32(SALIDA, 0xEEEEEEEEu);
    RESPUESTA(131, 0);
    CHECK_EQ(LLAMAR(DOSCALLS, 256, 4, (uint32_t)-10, 1, SALIDA), 131);
    CHECK_EQ(fg_leer32(SALIDA), 0);
}

static void dos_close(void)
{
    preparar();
    RESPUESTA(0, 0);
    CHECK_EQ(LLAMAR(DOSCALLS, 257, 9), 0);
    MSG(0, 0, GEN_SERVER_OS2, 0x0102, 0, 9);
}

static void dos_write(void)
{
    static const char texto[] = "Hola, mundo\r\n";

    preparar();
    memcpy(fg_ptr(DATOS), texto, 13);
    ft_responder = responder_write;
    CHECK_EQ(LLAMAR(DOSCALLS, 282, 1, DATOS, 13, SALIDA), 0);
    CHECK_EQ(ft_n_call, 1);
    MSG(0, 0, GEN_SERVER_OS2, 0x0101, 1, 1);
    CHECK_EQ(ft_registros[0].msg.seg_len[0], 13);
    CHECK(memcmp(ft_registros[0].datos[0], texto, 13) == 0);
    CHECK_EQ(fg_leer32(SALIDA), 13);
}

static void dos_query_cp(void)
{
    static const uint32_t cps[2] = { 437, 850 };

    preparar();
    memset(fg_ptr(DATOS), 0xEE, 16);
    respuesta(0, 1, (const uint32_t[]){ 8 }, cps, 8);
    CHECK_EQ(LLAMAR(DOSCALLS, 291, 12, DATOS, SALIDA), 0);
    verificar_msg(0, 0, GEN_SERVER_OS2, 0x0201, 0, NULL, 1);  /* sin palabras */
    CHECK_EQ(ft_registros[0].msg.seg_len[0], 12);  /* capacidad enviada */
    CHECK_EQ(fg_leer32(DATOS), 437);
    CHECK_EQ(fg_leer32(DATOS + 4), 850);
    CHECK_EQ(fg_leer32(DATOS + 8), 0xEEEEEEEEu);   /* solo lo devuelto */
    CHECK_EQ(fg_leer32(SALIDA), 8);
}

static void dos_query_cp_bufer_grande(void)
{
    static const uint32_t cps[2] = { 437, 850 };

    /* cb = 65536 no se rechaza: la capacidad efectiva es min(cb, 64, ...). */
    preparar();
    memset(fg_ptr(DATOS), 0xEE, 128);
    respuesta(0, 1, (const uint32_t[]){ 8 }, cps, 8);
    CHECK_EQ(LLAMAR(DOSCALLS, 291, 65536, DATOS, SALIDA), 0);
    CHECK_EQ(ft_n_call, 1);
    CHECK_EQ(ft_registros[0].msg.seg_len[0], 64);
    CHECK_EQ(fg_leer32(DATOS), 437);
    CHECK_EQ(fg_leer32(DATOS + 4), 850);
    CHECK_EQ(fg_leer32(DATOS + 8), 0xEEEEEEEEu);
    CHECK_EQ(fg_leer32(DATOS + 64), 0xEEEEEEEEu);
    CHECK_EQ(fg_leer32(SALIDA), 8);
}

static void dos_alloc_mem(void)
{
    preparar();
    RESPUESTA(0, 0x00300000u);
    CHECK_EQ(LLAMAR(DOSCALLS, 299, SALIDA, 4096, 0x13), 0);
    MSG(0, 0, GEN_SERVER_MEMORY, 0x0401, 0, 4096, 0x13);
    CHECK_EQ(fg_leer32(SALIDA), 0x00300000u);
}

static void dos_free_mem(void)
{
    preparar();
    RESPUESTA(0, 0);
    /* addr no se lee ni se valida: llega tal cual al servidor. */
    CHECK_EQ(LLAMAR(DOSCALLS, 304, NO_MAPEADA), 0);
    MSG(0, 0, GEN_SERVER_MEMORY, 0x0402, 0, NO_MAPEADA);
}

static void dos_query_sys_info(void)
{
    static const uint32_t uno = 1;

    preparar();
    respuesta(0, 0, NULL, &uno, 4);
    CHECK_EQ(LLAMAR(DOSCALLS, 348, 26, 26, SALIDA, 4), 0);
    MSG(0, 0, GEN_SERVER_OS2, 0x0202, 1, 26, 26);
    CHECK_EQ(ft_registros[0].msg.seg_len[0], 4);
    CHECK_EQ(fg_leer32(SALIDA), 1);
}

/* --- Punteros inválidos -------------------------------------------------------- */

/* DosWrite con pBuffer = p y cbWrite = n: ERROR_INVALID_ADDRESS sin transporte. */
static void write_rechazado(uint32_t p, uint32_t n)
{
    preparar();
    ft_responder = responder_write;
    CHECK_EQ(LLAMAR(DOSCALLS, 282, 1, p, n, SALIDA), ERROR_INVALID_ADDRESS);
    CHECK_EQ(ft_n, 0);
}

/* DosQueryHType con pType = p: ERROR_INVALID_ADDRESS sin transporte. */
static void htype_rechazado(uint32_t p)
{
    preparar();
    RESPUESTA(0, 7, 9);
    CHECK_EQ(LLAMAR(DOSCALLS, 224, 5, p, SALIDA), ERROR_INVALID_ADDRESS);
    CHECK_EQ(ft_n, 0);
}

static void puntero_nulo(void)
{
    write_rechazado(0, 4);
    htype_rechazado(0);
}

static void puntero_bajo_64k(void)
{
    write_rechazado(0xFFFF, 1);
    htype_rechazado(0xFFFC);
}

static void puntero_con_desborde(void)
{
    write_rechazado(0xFFFFFFF0u, 0x20);
    htype_rechazado(0xFFFFFFFEu);
}

static void puntero_sobre_el_limite(void)
{
    write_rechazado(0x3FFFFFF0u, 0x20);
    htype_rechazado(0x3FFFFFFEu);
    /* El límite es un parámetro de tiempo de ejecución. */
    preparar();
    gen_set_guest_limit(DATOS + 0x10);
    ft_responder = responder_write;
    CHECK_EQ(LLAMAR(DOSCALLS, 282, 1, DATOS, 0x20, SALIDA), ERROR_INVALID_ADDRESS);
    CHECK_EQ(ft_n, 0);
}

static void argumentos_no_mapeados(void)
{
    preparar();
    RESPUESTA(0, 0);
    CHECK_EQ(gen_dispatch(&llamador, (DOSCALLS << 16) | 257, NO_MAPEADA), ERROR_INVALID_ADDRESS);
    CHECK_EQ(ft_n, 0);
}

static void entrada_no_mapeada(void)
{
    /* Pasa las reglas 1 a 3 pero no está mapeada: no se llama al transporte. */
    write_rechazado(NO_MAPEADA, 16);
}

static void salida_no_escribible(void)
{
    preparar();
    RESPUESTA(0, 7, 9);
    CHECK_EQ(LLAMAR(DOSCALLS, 224, 5, SOLO_LECTURA, SALIDA), ERROR_INVALID_ADDRESS);
    CHECK_EQ(ft_n, 0);
    preparar();
    RESPUESTA(0, 1, 8);
    CHECK_EQ(LLAMAR(DOSCALLS, 291, 12, SOLO_LECTURA, SALIDA), ERROR_INVALID_ADDRESS);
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
    RESPUESTA(0, 7, 9);
    ft_responder = responder_y_revocar;
    CHECK_EQ(LLAMAR(DOSCALLS, 224, 5, SALIDA, SALIDA + 4), ERROR_INVALID_ADDRESS);
    CHECK_EQ(ft_n_call, 1);
    CHECK_EQ(n_tardias, 1);
    CHECK_EQ(ultima_dll, DOSCALLS);
    CHECK_EQ(ultimo_ordinal, 224);
}

/* --- Ordinal desconocido ---------------------------------------------------------- */

static void ordinal_desconocido(void)
{
    preparar();
    CHECK_EQ(LLAMAR(DOSCALLS, 999, 0), ERROR_INVALID_FUNCTION);
    CHECK_EQ(n_desconocidas, 1);
    CHECK_EQ(ultima_dll, DOSCALLS);
    CHECK_EQ(ultimo_ordinal, 999);
    CHECK_EQ(ft_n, 0);
    /* Una API local (NLS.6) no pasa por el monitor. */
    preparar();
    CHECK_EQ(LLAMAR(NLS, 6, 0), ERROR_INVALID_FUNCTION);
    CHECK_EQ(n_desconocidas, 1);
    CHECK_EQ(ultima_dll, NLS);
    CHECK_EQ(ultimo_ordinal, 6);
}

/* gen_dispatch_known (enmienda S4; D-23): coincide con lo que despacha gen_dispatch. */
static void dispatch_known(void)
{
    static const uint32_t remotas[] = { 224, 234, 254, 256, 257, 282, 291, 299, 304, 348 };
    unsigned i;

    for (i = 0; i < sizeof remotas / sizeof remotas[0]; i++)
        CHECK_EQ(gen_dispatch_known((DOSCALLS << 16) | remotas[i]), 1);
    CHECK_EQ(gen_dispatch_known((DOSCALLS << 16) | 999), 0);
    CHECK_EQ(gen_dispatch_known((NLS << 16) | 6), 0);   /* local */
    CHECK_EQ(gen_dispatch_known(0xFFFF0001u), 0);       /* caso 1 de S4 */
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

static void dos_write_200k(void)
{
    static const uint32_t esperado[4] = { 65536, 65536, 65536, GRANDE - 3 * 65536 };
    uint32_t desde = 0;
    int i;

    preparar();
    llenar_patron();
    ft_responder = responder_write;
    CHECK_EQ(LLAMAR(DOSCALLS, 282, 1, DATOS, GRANDE, SALIDA), 0);
    CHECK_EQ(ft_n_call, 4);
    for (i = 0; i < 4; i++) {
        MSG(i, 0, GEN_SERVER_OS2, 0x0101, 1, 1);
        CHECK_EQ(ft_registros[i].msg.seg_len[0], esperado[i]);
        CHECK(memcmp(ft_registros[i].datos[0], fg_ptr(DATOS) + desde, esperado[i]) == 0);
        desde += esperado[i];
    }
    CHECK_EQ(fg_leer32(SALIDA), GRANDE);
}

/* Escribe la mitad en la segunda llamada: el despacho se detiene. */
static int n_write;

static void responder_write_parcial(enum gen_server s, const struct gen_msg *req, struct gen_msg *rep)
{
    responder_write(s, req, rep);
    if (++n_write == 2)
        rep->w[1] = req->seg_len[0] / 2;
}

static void dos_write_200k_parcial(void)
{
    preparar();
    llenar_patron();
    n_write = 0;
    ft_responder = responder_write_parcial;
    CHECK_EQ(LLAMAR(DOSCALLS, 282, 1, DATOS, GRANDE, SALIDA), 0);
    CHECK_EQ(ft_n_call, 2);
    CHECK_EQ(fg_leer32(SALIDA), 65536 + 32768);
}

/* Error en la primera llamada: el despacho se detiene y devuelve el estado. */
static void responder_write_error(enum gen_server s, const struct gen_msg *req, struct gen_msg *rep)
{
    (void)s;
    (void)req;
    rep->nwords = 2;
    rep->w[0] = 5;
    rep->w[1] = 0;
}

static void dos_write_200k_error(void)
{
    preparar();
    llenar_patron();
    fg_escribir32(SALIDA, 0xEEEEEEEEu);
    ft_responder = responder_write_error;
    CHECK_EQ(LLAMAR(DOSCALLS, 282, 1, DATOS, GRANDE, SALIDA), 5);
    CHECK_EQ(ft_n_call, 1);
    CHECK_EQ(fg_leer32(SALIDA), 0);
}

int main(void)
{
    PRUEBA(dos_query_htype);
    PRUEBA(dos_exit);
    PRUEBA(dos_reset_buffer);
    PRUEBA(dos_set_file_ptr);
    PRUEBA(dos_set_file_ptr_salida_con_error);
    PRUEBA(dos_close);
    PRUEBA(dos_write);
    PRUEBA(dos_query_cp);
    PRUEBA(dos_query_cp_bufer_grande);
    PRUEBA(dos_alloc_mem);
    PRUEBA(dos_free_mem);
    PRUEBA(dos_query_sys_info);
    PRUEBA(puntero_nulo);
    PRUEBA(puntero_bajo_64k);
    PRUEBA(puntero_con_desborde);
    PRUEBA(puntero_sobre_el_limite);
    PRUEBA(argumentos_no_mapeados);
    PRUEBA(entrada_no_mapeada);
    PRUEBA(salida_no_escribible);
    PRUEBA(falla_tardia);
    PRUEBA(ordinal_desconocido);
    PRUEBA(dispatch_known);
    PRUEBA(dos_write_200k);
    PRUEBA(dos_write_200k_parcial);
    PRUEBA(dos_write_200k_error);
    return PRUEBA_FIN();
}
