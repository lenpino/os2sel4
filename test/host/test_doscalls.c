/*
 * Despacho generado del mapa real de DOSCALLS (enmienda S8, R2; D-126 a
 * D-129), con transporte, memoria del invitado y caché de rutas falsos. Las
 * mismas APIs y valores que comprueban en el invitado los casos 8 a 16 de
 * test-s4.sh.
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

#define ARGS 0x00100000u
#define DATOS 0x00200000u
#define SALIDA 0x00290000u
#define DOSCALLS 1u

static const struct gen_caller llamador = { GEN_KIND_OS2, 7, 1 };
static int n_internos;
static uint32_t ultimo_estado;

void gen_log_unknown(uint32_t id_dll, uint32_t ordinal)
{
    (void)id_dll;
    (void)ordinal;
}

void gen_log_late_fault(uint32_t id_dll, uint32_t ordinal)
{
    (void)id_dll;
    (void)ordinal;
}

uint32_t gen_raise_exception(uint32_t id_dll, uint32_t ordinal, uint32_t addr)
{
    (void)id_dll;
    (void)ordinal;
    (void)addr;
    return 0xDEADu;
}

uint32_t gen_internal_error(uint32_t id_dll, uint32_t ordinal, uint32_t status)
{
    (void)id_dll;
    (void)ordinal;
    n_internos++;
    ultimo_estado = status;
    return 0xBEEFu;
}

static uint64_t resp_w[GEN_MSG_WORDS];
static unsigned resp_nw;

static void responder_fijo(enum gen_server s, const struct gen_msg *req, struct gen_msg *rep)
{
    unsigned k;

    (void)s;
    (void)req;
    rep->nwords = resp_nw;
    for (k = 0; k < resp_nw; k++)
        rep->w[k] = resp_w[k];
}

/* Respuesta: estado y salidas escalares. */
#define RESPUESTA(...)                                                        \
    do {                                                                      \
        const uint64_t w_[] = { __VA_ARGS__ };                                \
        resp_nw = sizeof w_ / 8;                                              \
        memcpy(resp_w, w_, sizeof w_);                                        \
        ft_responder = responder_fijo;                                        \
    } while (0)

/* io.write de la consola: escribe todo lo recibido. */
static void responder_write(enum gen_server s, const struct gen_msg *req, struct gen_msg *rep)
{
    (void)s;
    rep->nwords = 2;
    rep->w[0] = OS_OK;
    rep->w[1] = req->seg_len[0];
}

static void preparar(void)
{
    fg_reiniciar();
    ft_reiniciar();
    fo_reiniciar();
    fg_mapear(ARGS, 0x1000, 0);
    fg_mapear(DATOS, 0x10000, 1);
    fg_mapear(SALIDA, 0x1000, 1);
    gen_set_guest_limit(GEN_GUEST_LIMIT_DEFAULT);
    n_internos = 0;
    ultimo_estado = 0;
    /* Índices 0, 1 y 2 instalados hacia la consola (D-126). */
    fo_instalar(0, GEN_SERVER_CONSOLE, 1);
    fo_instalar(1, GEN_SERVER_CONSOLE, 1);
    fo_instalar(2, GEN_SERVER_CONSOLE, 1);
}

static uint32_t llamar(uint32_t ordinal, const uint32_t *args, unsigned n)
{
    memcpy(fg_ptr(ARGS), args, n * 4);
    return gen_dispatch(&llamador, (DOSCALLS << 16) | ordinal, ARGS);
}

#define LLAMAR(ord, ...)                                                      \
    llamar(ord, (const uint32_t[]){ __VA_ARGS__ }, sizeof((const uint32_t[]){ __VA_ARGS__ }) / 4)

/* Casos 10 y 11: DosWrite por io.write enrutado a la consola. */
static void dos_write(void)
{
    preparar();
    memcpy(fg_ptr(DATOS), "S4 hola\r\n", 9);
    ft_responder = responder_write;
    CHECK_EQ(LLAMAR(282, 1, DATOS, 9, SALIDA), 0);
    CHECK_EQ(ft_n_call, 1);
    CHECK_EQ(ft_registros[0].servidor, GEN_SERVER_CONSOLE);
    CHECK_EQ(ft_registros[0].msg.label, 0x0901);
    CHECK_EQ(ft_registros[0].msg.w[0], 0x100000001ull);
    CHECK_EQ(fg_leer32(SALIDA), 9);

    preparar();
    ft_responder = responder_write;
    CHECK_EQ(LLAMAR(282, 7, DATOS, 9, SALIDA), ERROR_INVALID_HANDLE);
    CHECK_EQ(ft_n, 0);

    /* Falla del dispositivo: IO_ERROR -> 29 (decisión 22). */
    preparar();
    fg_escribir32(SALIDA, 0xEEEEEEEEu);
    RESPUESTA(OS_IO_ERROR, 4);
    CHECK_EQ(LLAMAR(282, 1, DATOS, 9, SALIDA), ERROR_WRITE_FAULT);
    CHECK_EQ(fg_leer32(SALIDA), 0xEEEEEEEEu);   /* sin escritura parcial (D-128) */
    CHECK_EQ(ERROR_WRITE_FAULT, 29);

    /* written > cbWrite contradice io.write (decisión 18). */
    preparar();
    RESPUESTA(OS_OK, 0x100000000ull);
    CHECK_EQ(LLAMAR(282, 1, DATOS, 9, SALIDA), 0xBEEFu);
    CHECK_EQ(n_internos, 1);
}

/* Caso 12: DosSetFilePtr sobre la consola. */
static void dos_set_file_ptr(void)
{
    preparar();
    RESPUESTA(OS_NOT_SUPPORTED, 0);
    CHECK_EQ(LLAMAR(256, 1, 0, 0, SALIDA), ERROR_SEEK_ON_DEVICE);
    CHECK_EQ(ft_registros[0].msg.label, 0x0903);
    preparar();
    RESPUESTA(OS_INVALID_ARGUMENT, 0);
    CHECK_EQ(LLAMAR(256, 1, (uint32_t)-1, 0, SALIDA), ERROR_NEGATIVE_SEEK);
    CHECK_EQ(ft_registros[0].msg.w[1], 0xFFFFFFFFFFFFFFFFull);
    preparar();
    CHECK_EQ(LLAMAR(256, 1, 0, 3, SALIDA), ERROR_INVALID_FUNCTION);   /* provisional */
    CHECK_EQ(ft_n, 0);
    preparar();
    RESPUESTA(OS_OK, 0x100000000ull);
    CHECK_EQ(LLAMAR(256, 1, 0, 2, SALIDA), ERROR_INVALID_PARAMETER);  /* provisional */
    preparar();
    RESPUESTA(OS_OK, 77);
    CHECK_EQ(LLAMAR(256, 1, 77, 0, SALIDA), 0);
    CHECK_EQ(fg_leer32(SALIDA), 77);
}

/* Caso 13: DosQueryHType: class 2 -> 1; pulFlagWord = 0. */
static void dos_query_htype(void)
{
    preparar();
    fg_escribir32(SALIDA + 4, 0xEEEEEEEEu);
    RESPUESTA(OS_OK, 2, 0x3);
    CHECK_EQ(LLAMAR(224, 1, SALIDA, SALIDA + 4), 0);
    CHECK_EQ(ft_registros[0].msg.label, 0x0904);
    CHECK_EQ(fg_leer32(SALIDA) & 0xFF, 1);
    CHECK_EQ(fg_leer32(SALIDA + 4), 0);
    preparar();
    RESPUESTA(OS_OK, 1, 0);
    CHECK_EQ(LLAMAR(224, 1, SALIDA, SALIDA + 4), 0);
    CHECK_EQ(fg_leer32(SALIDA), 0);
    preparar();
    RESPUESTA(OS_OK, 4, 0);
    CHECK_EQ(LLAMAR(224, 1, SALIDA, SALIDA + 4), 0xBEEFu);
}

/* Caso 14: DosClose(2) y luego DosWrite(2). */
static void responder_close_y_write(enum gen_server s, const struct gen_msg *req, struct gen_msg *rep)
{
    if (req->label == 0x0803) {
        rep->nwords = 1;
        rep->w[0] = OS_OK;
        fo_objects[2].valida = 0;   /* objects liberó la entrada */
        return;
    }
    responder_write(s, req, rep);
}

static void dos_close(void)
{
    preparar();
    ft_responder = responder_close_y_write;
    CHECK_EQ(LLAMAR(257, 2), 0);
    CHECK_EQ(ft_registros[0].servidor, GEN_SERVER_OBJECTS);
    CHECK_EQ(ft_registros[0].msg.w[0], 0x100000002ull);
    CHECK_EQ(fo_ultimo_olvido, 2);
    CHECK_EQ(LLAMAR(282, 2, DATOS, 3, SALIDA), ERROR_INVALID_HANDLE);
    CHECK_EQ(ft_n_call, 1);
}

/* Caso 15: DosResetBuffer(0xFFFF) -> os2proc.flush_all. */
static void dos_reset_buffer(void)
{
    preparar();
    RESPUESTA(0);
    CHECK_EQ(LLAMAR(254, 0xFFFF), 0);
    CHECK_EQ(ft_registros[0].servidor, GEN_SERVER_OS2);
    CHECK_EQ(ft_registros[0].msg.label, 0x0304);
    preparar();
    RESPUESTA(OS_OK);
    CHECK_EQ(LLAMAR(254, 1), 0);
    CHECK_EQ(ft_registros[0].msg.label, 0x0902);
    preparar();
    RESPUESTA(OS_IO_ERROR);
    CHECK_EQ(LLAMAR(254, 1), ERROR_WRITE_FAULT);
}

/* Casos 8, 9 y 16: DosAllocMem y DosFreeMem por os2mem. */
static void dos_alloc_free(void)
{
    preparar();
    RESPUESTA(0, 0x00010000u);
    CHECK_EQ(LLAMAR(299, SALIDA, 0x10000, 0x13), 0);
    CHECK_EQ(ft_registros[0].servidor, GEN_SERVER_OS2);
    CHECK_EQ(ft_registros[0].msg.label, 0x0B01);
    CHECK_EQ(fg_leer32(SALIDA), 0x00010000u);
    preparar();
    CHECK_EQ(LLAMAR(299, 0, 0x10000, 0x13), ERROR_INVALID_ADDRESS);
    CHECK_EQ(ft_n, 0);
    preparar();
    RESPUESTA(ERROR_NOT_ENOUGH_MEMORY, 0);
    CHECK_EQ(LLAMAR(299, SALIDA, 0x10000, 0x13), ERROR_NOT_ENOUGH_MEMORY);
    preparar();
    RESPUESTA(ERROR_INVALID_HANDLE, 0);   /* no declarado por os2mem.alloc */
    CHECK_EQ(LLAMAR(299, SALIDA, 0x10000, 0x13), 0xBEEFu);
    CHECK_EQ(ultimo_estado, ERROR_INVALID_HANDLE);
    preparar();
    RESPUESTA(0);
    CHECK_EQ(LLAMAR(304, 0x00010000u), 0);
    CHECK_EQ(ft_registros[0].msg.label, 0x0B02);
    CHECK_EQ(ft_registros[0].msg.w[0], 0x00010000u);
}

static void dos_exit(void)
{
    preparar();
    CHECK_EQ(LLAMAR(234, 1, 42), 0);
    CHECK_EQ(ft_n_call, 0);
    CHECK_EQ(ft_registros[0].envio, 1);
    CHECK_EQ(ft_registros[0].servidor, GEN_SERVER_OS2);
    CHECK_EQ(ft_registros[0].msg.label, 0x0301);
}

int main(void)
{
    PRUEBA(dos_write);
    PRUEBA(dos_set_file_ptr);
    PRUEBA(dos_query_htype);
    PRUEBA(dos_close);
    PRUEBA(dos_reset_buffer);
    PRUEBA(dos_alloc_free);
    PRUEBA(dos_exit);
    return PRUEBA_FIN();
}
