/*
 * Generated dispatch of the real DOSCALLS map (amendment S8, R2; D-126 to
 * D-129), with fake transport, guest memory and route cache. The same APIs
 * and values that cases 8 to 16 of test-s4.sh check in the guest, and the
 * private ordinals of Spec S6b (R1).
 */

#include <string.h>

#include "falso_guest.h"
#include "falso_objclient.h"
#include "falso_transporte.h"
#include "gen_dispatch.h"
#include "gen_errors.h"
#include "gen_guest.h"
#include "gen_files_const.h"
#include "gen_objref_const.h"
#include "os2name.h"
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

/* Local action monitor.yield (Spec ST, D-191): DosSleep(0). */
static unsigned n_yield;

void gen_monitor_yield(void)
{
    n_yield++;
}

/* Hooks of the LDT (Spec H6b, R3): the calls and their arguments. */
static unsigned n_ldt_alloc, n_ldt_free, n_ldt_exit;
static uint32_t ldt_args[3];

void gen_monitor_ldt_alloc(uint32_t addr, uint32_t size, uint32_t flags)
{
    n_ldt_alloc++;
    ldt_args[0] = addr;
    ldt_args[1] = size;
    ldt_args[2] = flags;
}

void gen_monitor_ldt_free(uint32_t addr, uint32_t size)
{
    n_ldt_free++;
    ldt_args[0] = addr;
    ldt_args[1] = size;
}

void gen_monitor_ldt_exit(uint32_t action)
{
    n_ldt_exit++;
    ldt_args[0] = action;
}

/* Action monitor.context (Spec H7b, R1, decision 2): its argument and what it returns. */
static unsigned n_contexto;
static uint32_t contexto_pctx, contexto_ret;

uint32_t gen_monitor_context(uint32_t pctx)
{
    n_contexto++;
    contexto_pctx = pctx;
    return contexto_ret;
}
/* Spec H10, H10d, d2, part 2 c: the return of a signal handler, not used here. */
uint32_t gen_monitor_signal_return(uint32_t pctx, uint32_t signal)
{
    (void)pctx;
    (void)signal;
    return 0;
}

/* Spec H6b, R6: the 16-bit maps are tested in test_viokbd16.c. */
uint32_t gen_monitor_ptr16(uint32_t selofs, int escribe, uint32_t *lineal)
{
    (void)selofs;
    (void)escribe;
    (void)lineal;
    return 0;
}

/* Conversion monitor.tick_deadline (ST amendment E1, D-215): simulated. */
static unsigned n_plazo;
static uint32_t plazo_msec;
static bool plazo_ok;
static gen_word_t plazo_valor;

bool gen_monitor_tick_deadline(uint32_t msec, gen_word_t *out)
{
    n_plazo++;
    plazo_msec = msec;
    if (plazo_ok)
        *out = plazo_valor;
    return plazo_ok;
}

/* monitor.sem_deadline (Spec SM, R3): the same recording as the tick one, in its own counters. */
static unsigned n_sem;
static uint32_t sem_ms;
static bool sem_ok;
static gen_word_t sem_valor;

bool gen_monitor_sem_deadline(uint32_t ms, gen_word_t *out)
{
    n_sem++;
    sem_ms = ms;
    if (sem_ok)
        *out = sem_valor;
    return sem_ok;
}

/* monitor.file_name (Spec S12, R4): the same hook as monitor.c, with lib/os2name
 * on the fake guest memory. */
static unsigned n_nombre;

/* monitor.open_mode (Spec H7, R1; D-281): the conversion of the monitor, lib/os2name. */
bool gen_monitor_open_mode(uint32_t fs_open_mode, gen_word_t *out)
{
    *out = os2name_modo(fs_open_mode);
    return true;
}
bool gen_monitor_replace_refusal(uint32_t a, gen_word_t *out) { *out = os2name_replace_refusal(a); return true; }

/* Spec H7, R3: the conversion of the target of DosDupHandle, as in the monitor. */
bool gen_monitor_dup_target(uint32_t destino, gen_word_t *out)
{
    *out = os2name_destino_dup(destino);
    return true;
}

bool gen_monitor_pipe_size(uint32_t cb, gen_word_t *out)
{
    *out = os2name_tam_pipe(cb);
    return true;
}

uint32_t gen_monitor_file_name(uint32_t addr, uint8_t *buf, uint32_t cap, uint32_t *len)
{
    char canon[OS2NAME_CANON_MAX];
    uint32_t largo = 0, i;
    enum os2name_motivo m = os2name_leer(gen_guest_read, addr, canon, &largo);

    n_nombre++;
    if (m != OS2NAME_OK)
        return (uint32_t)m;
    *len = largo;
    for (i = 0; i < largo && largo <= cap; i++)
        buf[i] = (uint8_t)canon[i];
    return GEN_MONITOR_FILE_NAME_OK;
}

/* Spec H7, R2: DosExecPgm is tested in test_execpgm.c; here the block cannot be read. */
uint32_t gen_monitor_exec_block(uint32_t addr, uint32_t addr2, uint32_t addr3, uint8_t *buf, uint32_t cap,
                                uint32_t *len)
{
    (void)addr;
    (void)addr2;
    (void)addr3;
    (void)buf;
    (void)cap;
    (void)len;
    return GEN_MONITOR_EXEC_BLOCK_FALLA;
}

static unsigned n_excepciones;
static uint32_t exc_ordinal, exc_addr;

uint32_t gen_raise_exception(uint32_t id_dll, uint32_t ordinal, uint32_t addr, uint32_t escribe, uint32_t selofs)
{
    (void)escribe;
    (void)selofs;
    (void)id_dll;
    n_excepciones++;
    exc_ordinal = ordinal;
    exc_addr = addr;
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

/* Reply: status and scalar outputs. */
#define RESPUESTA(...)                                                        \
    do {                                                                      \
        const uint64_t w_[] = { __VA_ARGS__ };                                \
        resp_nw = sizeof w_ / 8;                                              \
        memcpy(resp_w, w_, sizeof w_);                                        \
        ft_responder = responder_fijo;                                        \
    } while (0)

/* Console io.write: writes everything received. */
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
    n_excepciones = 0;
    exc_ordinal = exc_addr = 0;
    /* Indices 0, 1 and 2 installed towards the console (D-126). */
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

/* Cases 10 and 11: DosWrite through io.write routed to the console. */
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

    /* Device failure: IO_ERROR -> 29 (decision 22). */
    preparar();
    fg_escribir32(SALIDA, 0xEEEEEEEEu);
    RESPUESTA(OS_IO_ERROR, 4);
    CHECK_EQ(LLAMAR(282, 1, DATOS, 9, SALIDA), ERROR_WRITE_FAULT);
    CHECK_EQ(fg_leer32(SALIDA), 0xEEEEEEEEu);   /* no partial write (D-128) */
    CHECK_EQ(ERROR_WRITE_FAULT, 29);

    /* A read-only handle: 5 with pcbActual = 0 (on_error, precision of D-128;
     * ArcaOS, escribir_solo_lectura). */
    preparar();
    fg_escribir32(SALIDA, 0xEEEEEEEEu);
    RESPUESTA(OS_ACCESS_DENIED);
    CHECK_EQ(LLAMAR(282, 1, DATOS, 9, SALIDA), ERROR_ACCESS_DENIED);
    CHECK_EQ(ERROR_ACCESS_DENIED, 5);
    CHECK_EQ(fg_leer32(SALIDA), 0);
    /* 6 (an unknown handle) is not in the list: pcbActual untouched. */
    preparar();
    fg_escribir32(SALIDA, 0xEEEEEEEEu);
    CHECK_EQ(LLAMAR(282, 7, DATOS, 9, SALIDA), ERROR_INVALID_HANDLE);
    CHECK_EQ(fg_leer32(SALIDA), 0xEEEEEEEEu);

    /* written > cbWrite breaks the io.write contract (decision 18). */
    preparar();
    RESPUESTA(OS_OK, 0x100000000ull);
    CHECK_EQ(LLAMAR(282, 1, DATOS, 9, SALIDA), 0xBEEFu);
    CHECK_EQ(n_internos, 1);
}

/* D-172: DosWrite and DosQuerySysInfo raise an exception on an invalid
 * pointer; a range of size 0 is not validated; other APIs keep 487. */
static void punteros_excepcion(void)
{
    /* DosWrite(1, NULL, 0, &n): 0 with n = 0, through the console. */
    preparar();
    fg_escribir32(SALIDA, 0xEEEEEEEEu);
    ft_responder = responder_write;
    CHECK_EQ(LLAMAR(282, 1, 0, 0, SALIDA), 0);
    CHECK_EQ(ft_n_call, 1);
    CHECK_EQ(ft_registros[0].msg.seg_len[0], 0);
    CHECK_EQ(fg_leer32(SALIDA), 0);
    CHECK_EQ(n_excepciones, 0);

    /* NULL with 5 bytes, a buffer at 0x1000 and pcbActual NULL. */
    preparar();
    ft_responder = responder_write;
    CHECK_EQ(LLAMAR(282, 1, 0, 5, SALIDA), 0xDEADu);
    CHECK_EQ(n_excepciones, 1);
    CHECK_EQ(exc_ordinal, 282);
    CHECK_EQ(exc_addr, 0);
    CHECK_EQ(ft_n, 0);
    preparar();
    CHECK_EQ(LLAMAR(282, 1, 0x1000, 5, SALIDA), 0xDEADu);
    CHECK_EQ(exc_addr, 0x1000);
    preparar();
    CHECK_EQ(LLAMAR(282, 1, DATOS, 9, 0), 0xDEADu);
    CHECK_EQ(n_excepciones, 1);
    CHECK_EQ(ft_n, 0);

    /* DosQuerySysInfo(1, 1, NULL, 4) and with a buffer at 0xFFFFF000. */
    preparar();
    CHECK_EQ(LLAMAR(348, 1, 1, 0, 4), 0xDEADu);
    CHECK_EQ(exc_ordinal, 348);
    CHECK_EQ(ft_n, 0);
    preparar();
    CHECK_EQ(LLAMAR(348, 1, 1, 0xFFFFF000u, 4), 0xDEADu);
    CHECK_EQ(exc_addr, 0xFFFFF000u);

    /* DosQueryCp keeps on_bad_pointer = "error" (D-51). */
    preparar();
    CHECK_EQ(LLAMAR(291, 12, 0, SALIDA), ERROR_INVALID_ADDRESS);
    CHECK_EQ(n_excepciones, 0);
}

/* Case 12: DosSetFilePtr on the console (D-173). */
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
    /* D-173: an invalid method goes to the owner as whence 3; the console
     * answers NOT_SUPPORTED -> 132. */
    preparar();
    RESPUESTA(OS_NOT_SUPPORTED, 0);
    CHECK_EQ(LLAMAR(256, 1, 0, 3, SALIDA), ERROR_SEEK_ON_DEVICE);
    CHECK_EQ(ft_registros[0].msg.w[2], 3);
    preparar();
    RESPUESTA(OS_NOT_SUPPORTED, 0);
    CHECK_EQ(LLAMAR(256, 1, 0, 0xFFFFFFFFu, SALIDA), ERROR_SEEK_ON_DEVICE);
    CHECK_EQ(ft_registros[0].msg.w[2], 3);
    /* A resulting position above 0x7FFFFFFF -> 25 (D-173); 0x7FFFFFFF is valid. */
    preparar();
    fg_escribir32(SALIDA, 0xEEEEEEEEu);
    RESPUESTA(OS_OK, 0x80000000ull);
    CHECK_EQ(LLAMAR(256, 1, 0, 2, SALIDA), ERROR_SEEK);
    CHECK_EQ(fg_leer32(SALIDA), 0);
    CHECK_EQ(ERROR_SEEK, 25);
    preparar();
    RESPUESTA(OS_OK, 0x100000000ull);
    CHECK_EQ(LLAMAR(256, 1, 0, 2, SALIDA), ERROR_SEEK);
    preparar();
    RESPUESTA(OS_OK, 0x7FFFFFFFull);
    CHECK_EQ(LLAMAR(256, 1, 0, 2, SALIDA), 0);
    CHECK_EQ(fg_leer32(SALIDA), 0x7FFFFFFFu);
    preparar();
    RESPUESTA(OS_OK, 77);
    CHECK_EQ(LLAMAR(256, 1, 77, 0, SALIDA), 0);
    CHECK_EQ(fg_leer32(SALIDA), 77);
}

/* Case 13: DosQueryHType: class 2 -> 1; pulFlagWord through the generated map,
 * one case per row (I-12, maintenance after H10c): a file (0) gives 0, the
 * console (characters, output and input, 0x7) gives 0x8083 (D-168), the read
 * end of a pipe (input, 4) gives 3 and its write end (output, 2) gives 5; any
 * other value breaks the io.query contract, 3 (the console before I-12), 1, 5
 * and 6 included, and so does an unknown class. */
static void htype_atributo(uint32_t clase, uint32_t flags, uint32_t esperado)
{
    preparar();
    fg_escribir32(SALIDA + 4, 0xEEEEEEEEu);
    RESPUESTA(OS_OK, clase, flags);
    CHECK_EQ(LLAMAR(224, 1, SALIDA, SALIDA + 4), 0);
    CHECK_EQ(ft_registros[0].msg.label, 0x0904);
    CHECK_EQ(fg_leer32(SALIDA + 4), esperado);
}

static void htype_invalido(uint32_t clase, uint32_t flags)
{
    preparar();
    fg_escribir32(SALIDA + 4, 0xEEEEEEEEu);
    RESPUESTA(OS_OK, clase, flags);
    CHECK_EQ(LLAMAR(224, 1, SALIDA, SALIDA + 4), 0xBEEFu);
}

static void dos_query_htype(void)
{
    static const uint32_t invalidos[] = { 3, 1, 5, 6 };
    uint32_t i;

    htype_atributo(2, 0x7, 0x8083);
    CHECK_EQ(fg_leer32(SALIDA) & 0xFF, 1);
    htype_atributo(1, 0, 0);
    CHECK_EQ(fg_leer32(SALIDA), 0);
    htype_atributo(3, 4, 3);
    CHECK_EQ(fg_leer32(SALIDA) & 0xFF, 2);
    htype_atributo(3, 2, 5);
    CHECK_EQ(fg_leer32(SALIDA) & 0xFF, 2);
    for (i = 0; i < sizeof invalidos / sizeof invalidos[0]; i++)
        htype_invalido(2, invalidos[i]);
    htype_invalido(4, 0);
}

/* Case 14: DosClose(2) and then DosWrite(2). */
static void responder_close_y_write(enum gen_server s, const struct gen_msg *req, struct gen_msg *rep)
{
    if (req->label == 0x0803) {
        rep->nwords = 1;
        rep->w[0] = OS_OK;
        fo_objects[2].valida = 0;   /* objects freed the entry */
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

/* Case 15: DosResetBuffer(0xFFFF) -> os2proc.flush_all. */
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

/* Cases 8, 9 and 16: DosAllocMem and DosFreeMem through os2mem. */
static void dos_alloc_free(void)
{
    /* Spec H6b, R3: the hook monitor.ldt_alloc only with APIRET 0, with addr, cb and flag. */
    n_ldt_alloc = n_ldt_free = 0;
    preparar();
    RESPUESTA(0, 0x00010000u);
    CHECK_EQ(LLAMAR(299, SALIDA, 0x10000, 0x13), 0);
    CHECK_EQ(ft_registros[0].servidor, GEN_SERVER_OS2);
    CHECK_EQ(ft_registros[0].msg.label, 0x0B01);
    CHECK_EQ(fg_leer32(SALIDA), 0x00010000u);
    CHECK_EQ(n_ldt_alloc, 1);
    CHECK_EQ(ldt_args[0], 0x00010000u);
    CHECK_EQ(ldt_args[1], 0x10000u);
    CHECK_EQ(ldt_args[2], 0x13u);
    preparar();
    CHECK_EQ(LLAMAR(299, 0, 0x10000, 0x13), ERROR_INVALID_ADDRESS);
    CHECK_EQ(ft_n, 0);
    preparar();
    RESPUESTA(ERROR_NOT_ENOUGH_MEMORY, 0);
    CHECK_EQ(LLAMAR(299, SALIDA, 0x10000, 0x13), ERROR_NOT_ENOUGH_MEMORY);
    preparar();
    RESPUESTA(ERROR_INVALID_HANDLE, 0);   /* not declared by os2mem.alloc */
    CHECK_EQ(LLAMAR(299, SALIDA, 0x10000, 0x13), 0xBEEFu);
    CHECK_EQ(ultimo_estado, ERROR_INVALID_HANDLE);
    CHECK_EQ(n_ldt_alloc, 1);
    /* monitor.ldt_free with the size of the reply, only with APIRET 0. */
    preparar();
    RESPUESTA(0, 0x5000u);
    CHECK_EQ(LLAMAR(304, 0x00010000u), 0);
    CHECK_EQ(ft_registros[0].msg.label, 0x0B02);
    CHECK_EQ(ft_registros[0].msg.w[0], 0x00010000u);
    CHECK_EQ(n_ldt_free, 1);
    CHECK_EQ(ldt_args[0], 0x00010000u);
    CHECK_EQ(ldt_args[1], 0x5000u);
    preparar();
    RESPUESTA(ERROR_INVALID_ADDRESS, 0);
    CHECK_EQ(LLAMAR(304, 0x00010000u), ERROR_INVALID_ADDRESS);
    CHECK_EQ(n_ldt_free, 1);
    /* A reply 0 without size is malformed: internal error, no hook. */
    preparar();
    RESPUESTA(0);
    CHECK_EQ(LLAMAR(304, 0x00010000u), 0xBEEFu);
    CHECK_EQ(n_ldt_free, 1);
}

static void dos_exit(void)
{
    /* Spec H6b, R3: monitor.ldt_exit with the action, before the request. */
    n_ldt_exit = 0;
    preparar();
    CHECK_EQ(LLAMAR(234, 1, 42), 0);
    CHECK_EQ(n_ldt_exit, 1);
    CHECK_EQ(ldt_args[0], 1);
    CHECK_EQ(ft_n_call, 0);
    CHECK_EQ(ft_registros[0].envio, 1);
    CHECK_EQ(ft_registros[0].servidor, GEN_SERVER_OS2);
    CHECK_EQ(ft_registros[0].msg.label, 0x0301);
}

/*
 * DosSleep (Spec ST, R5, and its amendment E1; D-191, D-215): the deadline
 * of monitor.tick_deadline to time.wait_until, computed once per request; 0
 * yields in the monitor without IPC nor deadline; a failure of the
 * conversion is an internal error without IPC (D-92); INTERRUPTED -> 95 and
 * QUOTA_EXCEEDED -> 8.
 */
static void dos_sleep(void)
{
    preparar();
    n_yield = n_plazo = 0;
    CHECK_EQ(LLAMAR(229, 0), 0);
    CHECK_EQ(n_yield, 1);
    CHECK_EQ(n_plazo, 0);
    CHECK_EQ(ft_n, 0);

    preparar();
    n_yield = n_plazo = 0;
    plazo_ok = true;
    plazo_valor = 93000000ull;
    RESPUESTA(OS_OK);
    CHECK_EQ(LLAMAR(229, 50), 0);
    CHECK_EQ(n_yield, 0);
    CHECK_EQ(n_plazo, 1);
    CHECK_EQ(plazo_msec, 50);
    CHECK_EQ(ft_n_call, 1);
    CHECK_EQ(ft_registros[0].servidor, GEN_SERVER_TIME);
    CHECK_EQ(ft_registros[0].msg.label, 0x0E02);
    CHECK_EQ(ft_registros[0].msg.nwords, 1);
    CHECK_EQ(ft_registros[0].msg.w[0], 93000000ull);

    /* The largest msec reaches the conversion whole. */
    preparar();
    n_plazo = 0;
    RESPUESTA(OS_OK);
    CHECK_EQ(LLAMAR(229, 0xFFFFFFFFu), 0);
    CHECK_EQ(plazo_msec, 0xFFFFFFFFu);
    CHECK_EQ(n_plazo, 1);

    /* Clock failure or overflow: internal error, no call to time. */
    preparar();
    n_plazo = 0;
    plazo_ok = false;
    CHECK_EQ(LLAMAR(229, 10), 0xBEEFu);
    CHECK_EQ(n_internos, 1);
    CHECK_EQ(ultimo_estado, OS_INTERNAL);
    CHECK_EQ(n_plazo, 1);
    CHECK_EQ(ft_n, 0);
    plazo_ok = true;

    preparar();
    RESPUESTA(OS_INTERRUPTED);
    CHECK_EQ(LLAMAR(229, 10), 322);   /* ERROR_TS_WAKEUP (Spec H10, H10d, rule 6); 95 before d2 */
    preparar();
    RESPUESTA(OS_QUOTA_EXCEEDED);
    CHECK_EQ(LLAMAR(229, 10), 8);
    CHECK(gen_dispatch_known((DOSCALLS << 16) | 229u));
}

/*
 * DosRequestMutexSem and DosReleaseMutexSem (Spec SM, R3; D-218): ulTimeout goes
 * through monitor.sem_deadline to the deadline of os2sem.request_mutex, computed
 * once; a failure of the conversion is an internal error without IPC (D-92); the
 * release has no conversion.
 */
static void dos_mutex(void)
{
    preparar();
    n_sem = 0;
    sem_ok = true;
    sem_valor = 0;
    RESPUESTA(0);
    CHECK_EQ(LLAMAR(334, 0x00010001u, 0), 0);
    CHECK_EQ(n_sem, 1);
    CHECK_EQ(sem_ms, 0);
    CHECK_EQ(ft_registros[0].servidor, GEN_SERVER_OS2);
    CHECK_EQ(ft_registros[0].msg.label, 0x0F04);
    CHECK_EQ(ft_registros[0].msg.nwords, 2);
    CHECK_EQ(ft_registros[0].msg.w[0], 0x00010001u);
    CHECK_EQ(ft_registros[0].msg.w[1], 0);

    /* The indefinite wait: the whole 32-bit value reaches the conversion, which gives UINT64_MAX. */
    preparar();
    n_sem = 0;
    sem_valor = UINT64_MAX;
    RESPUESTA(0);
    CHECK_EQ(LLAMAR(334, 0x00010001u, 0xFFFFFFFFu), 0);
    CHECK_EQ(sem_ms, 0xFFFFFFFFu);
    CHECK_EQ(ft_registros[0].msg.w[1], UINT64_MAX);

    /* Errors of the request: 103, 105, 6 and 640 come back as they are. */
    preparar();
    RESPUESTA(ERROR_TIMEOUT);
    CHECK_EQ(LLAMAR(334, 0x00010001u, 0), ERROR_TIMEOUT);
    preparar();
    RESPUESTA(ERROR_SEM_OWNER_DIED);
    CHECK_EQ(LLAMAR(334, 0x00010001u, 0), ERROR_SEM_OWNER_DIED);

    /* A conversion that fails: internal error, no call to the server. */
    preparar();
    n_sem = 0;
    sem_ok = false;
    CHECK_EQ(LLAMAR(334, 0x00010001u, 10), 0xBEEFu);
    CHECK_EQ(n_internos, 1);
    CHECK_EQ(ultimo_estado, OS_INTERNAL);
    CHECK_EQ(n_sem, 1);
    CHECK_EQ(ft_n, 0);
    sem_ok = true;

    /* The release: one word, no conversion. */
    preparar();
    n_sem = 0;
    RESPUESTA(0);
    CHECK_EQ(LLAMAR(335, 0x00010001u), 0);
    CHECK_EQ(n_sem, 0);
    CHECK_EQ(ft_registros[0].msg.label, 0x0F05);
    CHECK_EQ(ft_registros[0].msg.nwords, 1);
    preparar();
    RESPUESTA(ERROR_NOT_OWNER);
    CHECK_EQ(LLAMAR(335, 0x00010001u), ERROR_NOT_OWNER);
    CHECK(gen_dispatch_known((DOSCALLS << 16) | 334u));
    CHECK(gen_dispatch_known((DOSCALLS << 16) | 335u));
}

/* Private ordinals of the startup protocol (Spec S6b, R1). */
static void privadas(void)
{
    /* 0xFFF0 -> os2proc.start_fail(hmod, eax), without reply. */
    preparar();
    CHECK_EQ(LLAMAR(0xFFF0, 0x1234, 0), 0);
    CHECK_EQ(ft_n_call, 0);
    CHECK_EQ(ft_registros[0].envio, 1);
    CHECK_EQ(ft_registros[0].servidor, GEN_SERVER_OS2);
    CHECK_EQ(ft_registros[0].msg.label, 0x0305);
    CHECK_EQ(ft_registros[0].msg.nwords, 2);
    CHECK_EQ(ft_registros[0].msg.w[0], 0x1234);
    CHECK_EQ(ft_registros[0].msg.w[1], 0);
    CHECK(gen_dispatch_known((DOSCALLS << 16) | 0xFFF0u));

    /* 0xFFF1 -> os2proc.start_done, declares no APIRET. */
    preparar();
    RESPUESTA(0);
    CHECK_EQ(LLAMAR(0xFFF1, 0), 0);
    CHECK_EQ(ft_n_call, 1);
    CHECK_EQ(ft_registros[0].msg.label, 0x0306);
    CHECK_EQ(n_internos, 0);
    preparar();
    RESPUESTA(ERROR_INVALID_PARAMETER);
    CHECK_EQ(LLAMAR(0xFFF1, 0), 0xBEEFu);
    CHECK_EQ(n_internos, 1);

    /* 0xFFF2 (DOS_TRAMPOLINE) is not in the map: unknown ordinal. */
    CHECK(!gen_dispatch_known((DOSCALLS << 16) | 0xFFF2u));

    /*
     * Spec S13, R1 and R2: 0xFFF4 -> os2proc.term_next(hecha), its three
     * outputs (class, hmod and entry) written through the pointers of the
     * trampoline; 0xFFF5 -> os2proc.term_done, without reply.
     */
    preparar();
    RESPUESTA(0, 1, 0x12, 0x1C0F0040u);
    CHECK_EQ(LLAMAR(0xFFF4, 0x34, SALIDA, SALIDA + 4, SALIDA + 8), 0);
    CHECK_EQ(ft_n_call, 1);
    CHECK_EQ(ft_registros[0].servidor, GEN_SERVER_OS2);
    CHECK_EQ(ft_registros[0].msg.label, 0x030A);
    CHECK_EQ(ft_registros[0].msg.nwords, 1);
    CHECK_EQ(ft_registros[0].msg.w[0], 0x34);
    CHECK_EQ(fg_leer32(SALIDA), 1);
    CHECK_EQ(fg_leer32(SALIDA + 4), 0x12);
    CHECK_EQ(fg_leer32(SALIDA + 8), 0x1C0F0040u);
    CHECK(gen_dispatch_known((DOSCALLS << 16) | 0xFFF4u));
    preparar();
    CHECK_EQ(LLAMAR(0xFFF5, 0), 0);
    CHECK_EQ(ft_n_call, 0);
    CHECK_EQ(ft_registros[0].envio, 1);
    CHECK_EQ(ft_registros[0].msg.label, 0x030B);
    CHECK_EQ(ft_registros[0].msg.nwords, 0);
    CHECK(gen_dispatch_known((DOSCALLS << 16) | 0xFFF5u));
    /* 0xFFF6 (DOS_TERM_ENTRY) is not in the map either. */
    CHECK(!gen_dispatch_known((DOSCALLS << 16) | 0xFFF6u));

    /*
     * Spec H7b, R1: 0xFFF7 -> os2proc.xcpt_end(cause, number, eip), without
     * reply; 0xFFF8 -> monitor.context(pctx), without IPC, returning what the
     * hook returns.
     */
    preparar();
    CHECK_EQ(LLAMAR(0xFFF7, 1, 0xE0001234u, 0x10335), 0);
    CHECK_EQ(ft_n_call, 0);
    CHECK_EQ(ft_registros[0].envio, 1);
    CHECK_EQ(ft_registros[0].servidor, GEN_SERVER_OS2);
    CHECK_EQ(ft_registros[0].msg.label, 0x0312);
    CHECK_EQ(ft_registros[0].msg.nwords, 3);
    CHECK_EQ(ft_registros[0].msg.w[1], 0xE0001234u);
    CHECK(gen_dispatch_known((DOSCALLS << 16) | 0xFFF7u));
    preparar();
    n_contexto = 0;
    contexto_ret = ERROR_INVALID_PARAMETER;
    CHECK_EQ(LLAMAR(0xFFF8, DATOS), ERROR_INVALID_PARAMETER);
    CHECK_EQ(n_contexto, 1);
    CHECK_EQ(contexto_pctx, DATOS);
    CHECK_EQ(ft_n_call, 0);
    CHECK_EQ(ft_registros[0].envio, 0);
    CHECK(gen_dispatch_known((DOSCALLS << 16) | 0xFFF8u));
    /* An unreadable block of arguments does not reach the hook (on_bad_pointer = "error"). */
    preparar();
    n_contexto = 0;
    CHECK_EQ(gen_dispatch(&llamador, (DOSCALLS << 16) | 0xFFF8u, 0x10), ERROR_INVALID_ADDRESS);
    CHECK_EQ(n_contexto, 0);

    /* Spec H7b, R4: 378 is local to the guest (no dispatch); its private operation and 418 are remote. */
    CHECK(!gen_dispatch_known((DOSCALLS << 16) | 378u));
    CHECK(gen_dispatch_known((DOSCALLS << 16) | 418u));
    CHECK(gen_dispatch_known((DOSCALLS << 16) | 0xFFFAu));
}

/*
 * DosOpen (273) -> objects.open with files as the owner (Spec S12, R4; row
 * «Errores de DosOpen» of docs/fuentes.md). Arguments: pszFileName, phf,
 * pulAction, cbFile, ulAttribute, fsOpenFlags, fsOpenMode, peaop2.
 */
#define NOMBRE DATOS
#define PHF SALIDA
#define PACC (SALIDA + 4)

static uint32_t open_attribute = 0x27;   /* ulAttribute */

static uint32_t abrir(const char *nombre, uint32_t flags, uint32_t modo, uint32_t peaop2)
{
    memcpy(fg_ptr(NOMBRE), nombre, strlen(nombre) + 1);
    return LLAMAR(273, NOMBRE, PHF, PACC, 100, open_attribute, flags, modo, peaop2);
}

static void dos_open(void)
{
    static const struct { const char *nombre; uint32_t apiret; } nombres[] = {
        { "", ERROR_FILE_NOT_FOUND }, { "A*.TMP", ERROR_FILE_NOT_FOUND }, { "Q:\\X", ERROR_INVALID_DRIVE },
        { "DIR\\X", ERROR_PATH_NOT_FOUND }, { "A<B", ERROR_INVALID_NAME }, { "\x01", ERROR_INVALID_NAME },
        { ".", ERROR_ACCESS_DENIED }, { "..", ERROR_ACCESS_DENIED },
    };
    static const struct { uint64_t estado; uint32_t apiret; } estados[] = {
        { OS_INVALID_ARGUMENT, 12 }, { OS_ACCESS_DENIED, 5 }, { OS_NOT_FOUND, 110 }, { OS_ALREADY_EXISTS, 110 },
        { OS_BUSY, 32 }, { OS_NO_MEMORY, 112 }, { OS_QUOTA_EXCEEDED, 4 }, { OS_NOT_SUPPORTED, 3 },
        /* Spec H9, H9b R3 (D-332, precision of 12 December 2026): the error path
         * of files. 206 and 15 observed in ArcaOS (H9b R1, cases 3 and 6); 26
         * for CORRUPT and IO_ERROR provisional, without an observation
         * (IO_ERROR: review of H9b R3, 1, as in DosRead). */
        { OS_NAME_RANGE, 206 }, { OS_NO_VOLUME, 15 }, { OS_CORRUPT, 26 }, { OS_IO_ERROR, 26 },
    };
    static char largo[300];
    unsigned i;

    /* OK: owner files, the neutral disposition and mode of objref.open (Spec H7,
     * R1; D-281: 0x12 -> replace and create, 0x2042 -> read and write, deny
     * none), cbFile as given, the path «/ram/<name as written>» in the message
     * (D-282, D-288); the HFILE is the index of the handle (D-124). */
    preparar();
    RESPUESTA(OS_OK, 0x500000007ull, 2);
    CHECK_EQ(abrir("c:\\abc.tmp", 0x12, 0x2042, 0), 0);
    CHECK_EQ(ft_n_call, 1);
    CHECK_EQ(ft_registros[0].servidor, GEN_SERVER_OBJECTS);
    CHECK_EQ(ft_registros[0].msg.label, 0x0806);
    CHECK_EQ(ft_registros[0].msg.w[0], GEN_SERVER_FILES);
    CHECK_EQ(ft_registros[0].msg.w[1], GEN_OBJREF_OPEN_REPLACE | GEN_OBJREF_OPEN_CREATE);
    CHECK_EQ(ft_registros[0].msg.w[2], GEN_OBJREF_MODE_READ | GEN_OBJREF_MODE_WRITE | GEN_OBJREF_MODE_DENY_REMOVE);
    CHECK_EQ(ft_registros[0].msg.w[3], 100);
    CHECK_EQ(ft_registros[0].msg.seg_len[0], 12);
    CHECK(memcmp(ft_registros[0].datos[0], "/ram/abc.tmp", 12) == 0);
    CHECK_EQ(fg_leer32(PHF), 7);
    CHECK_EQ(fg_leer32(PACC), 2);
    CHECK_EQ(n_internos, 0);
    /* ulAttribute: the attributes that refuse the replacement (D-352, 12); any value is accepted. */
    CHECK_EQ(ft_registros[0].msg.w[4], 0);   /* 0x27 names hidden and system */
    for (i = 0; i < 4; i++) {
        static const uint32_t given[4] = { 0, 0x02, 0x04, 0xFFFFFFF9u };
        static const uint32_t refused[4] = { GEN_FILES_ATTR_HIDDEN | GEN_FILES_ATTR_SYSTEM, GEN_FILES_ATTR_SYSTEM,
                                             GEN_FILES_ATTR_HIDDEN, GEN_FILES_ATTR_HIDDEN | GEN_FILES_ATTR_SYSTEM };

        preparar();
        RESPUESTA(OS_OK, 0x500000007ull, 2);
        open_attribute = given[i];
        CHECK_EQ(abrir("X", 0x12, 0x2042, 0), 0);
        CHECK_EQ(ft_registros[0].msg.w[4], refused[i]);
    }
    open_attribute = 0x27;

    /* 87 before the name: fsOpenFlags, fsOpenMode and peaop2 (the name is invalid too).
     * 87 is not in the on_error list of phf: phf untouched. */
    preparar();
    fg_escribir32(PHF, 0xEEEEEEEEu);
    CHECK_EQ(abrir("X", 0x01, 0x42, 0x1000), ERROR_INVALID_PARAMETER);
    CHECK_EQ(fg_leer32(PHF), 0xEEEEEEEEu);
    for (i = 0; i < 32; i++) {
        uint32_t b = 1u << i;

        preparar();
        n_nombre = 0;
        CHECK_EQ(abrir("Q:\\X", 0x01 | b, 0x42, 0),
                 b == 0x01 || b == 0x10 ? ERROR_INVALID_DRIVE : ERROR_INVALID_PARAMETER);
        preparar();
        CHECK_EQ(abrir("Q:\\X", 0x01, 0x42 | b, 0),
                 (b & 0x5F3FFu) ? ERROR_INVALID_DRIVE : ERROR_INVALID_PARAMETER);
    }
    preparar();
    n_nombre = 0;
    CHECK_EQ(abrir("X", 0x00, 0x42, 0), ERROR_INVALID_PARAMETER);   /* inferred, not observed */
    CHECK_EQ(abrir("X", 0x01, 0x42, 0x1000), ERROR_INVALID_PARAMETER);
    CHECK_EQ(n_nombre, 0);
    CHECK_EQ(ft_n, 0);

    /* The reasons of the name, without calling objects; phf is 0 only with an
     * APIRET of its on_error list (5 for «.» and «..»), whatever the path. */
    for (i = 0; i < sizeof nombres / sizeof nombres[0]; i++) {
        preparar();
        fg_escribir32(PHF, 0xEEEEEEEEu);
        CHECK_EQ(abrir(nombres[i].nombre, 0x01, 0x42, 0), nombres[i].apiret);
        CHECK_EQ(ft_n, 0);
        CHECK_EQ(fg_leer32(PHF), nombres[i].apiret == ERROR_ACCESS_DENIED ? 0 : 0xEEEEEEEEu);
    }
    /* A component of 255 characters works; of 256, 206 (inferred). */
    memset(largo, 'N', sizeof largo);
    largo[255] = 0;
    preparar();
    RESPUESTA(OS_OK, 3, 1);
    CHECK_EQ(abrir(largo, 0x01, 0x42, 0), 0);
    CHECK_EQ(ft_registros[0].msg.seg_len[0], 5 + 255);   /* «/ram/» and the component (Spec H7, R1) */
    largo[255] = 'N';
    largo[256] = 0;
    preparar();
    CHECK_EQ(abrir(largo, 0x01, 0x42, 0), ERROR_FILENAME_EXCED_RANGE);
    /* An invalid pszFileName: 487 (provisional). */
    preparar();
    CHECK_EQ(LLAMAR(273, 0x1000, PHF, PACC, 0, 0, 0x01, 0x42, 0), ERROR_INVALID_ADDRESS);
    CHECK_EQ(ft_n, 0);

    /* The statuses of objects and files: phf is 0 with 5, 12 and 110 (on_error,
     * precision of D-128; observed in ArcaOS) and untouched with the others;
     * pulAction is never written on error. */
    for (i = 0; i < sizeof estados / sizeof estados[0]; i++) {
        uint32_t a = estados[i].apiret;

        preparar();
        fg_escribir32(PHF, 0xEEEEEEEEu);
        fg_escribir32(PACC, 0xEEEEEEEEu);
        RESPUESTA(estados[i].estado, 0, 0);
        CHECK_EQ(abrir("X", 0x01, 0x42, 0), a);
        CHECK_EQ(fg_leer32(PHF), a == 5 || a == 12 || a == 110 ? 0 : 0xEEEEEEEEu);
        CHECK_EQ(fg_leer32(PACC), 0xEEEEEEEEu);
        CHECK_EQ(n_internos, 0);   /* none ends in gen_internal_error (review of H9b R2, 1) */
    }
    /* E: is the volume disk (Spec H9, «H9b», «Model», 4; D-332, 7). */
    preparar();
    RESPUESTA(OS_NO_VOLUME);
    CHECK_EQ(abrir("E:\\H9A.TXT", 0x01, 0x42, 0), ERROR_INVALID_DRIVE);
    CHECK_EQ(ft_n_call, 1);
    CHECK_EQ(ft_registros[0].msg.seg_len[0], 13);
    CHECK(memcmp(ft_registros[0].datos[0], "/disk/H9A.TXT", 13) == 0);
    CHECK_EQ(n_internos, 0);
}

/*
 * DosRead (281) -> io.read (Spec S12, R4; Spec H9, H9b R3): every status of the
 * errors list of io.read reaches its APIRET, none through gen_internal_error.
 * Arguments: hFile, pBuffer, cbRead, pcbActual.
 */
static void dos_read(void)
{
    static const struct { uint64_t estado; uint32_t apiret; } estados[] = {
        { OS_INVALID_HANDLE, 6 }, { OS_ACCESS_DENIED, 5 }, { OS_NOT_SUPPORTED, 1 }, { OS_IO_ERROR, 26 },
        { OS_CORRUPT, 26 },   /* provisional, D-332 (precision of 12 December 2026) */
    };
    unsigned i;

    for (i = 0; i < sizeof estados / sizeof estados[0]; i++) {
        preparar();
        RESPUESTA(estados[i].estado, 0);
        CHECK_EQ(LLAMAR(281, 1, DATOS, 16, SALIDA), estados[i].apiret);
        /* INVALID_HANDLE makes the route cache ask objects again (D-123), so one call or more. */
        CHECK(ft_n_call >= 1);
        CHECK_EQ(ft_registros[0].servidor, GEN_SERVER_CONSOLE);
        CHECK_EQ(n_internos, 0);
    }
    CHECK_EQ(ERROR_NOT_DOS_DISK, 26);
    /* INTERRUPTED (Spec H10, H10d, rule 6) -> 95 with pcbActual = 0 (D-128,
     * precision of 24 December 2026), and the buffer is not touched. */
    preparar();
    fg_escribir32(SALIDA, 0xEEEEEEEEu);
    fg_escribir32(DATOS, 0xAAAAAAAAu);
    RESPUESTA(OS_INTERRUPTED, 0);
    CHECK_EQ(LLAMAR(281, 1, DATOS, 16, SALIDA), 95);
    CHECK_EQ(fg_leer32(SALIDA), 0);
    CHECK_EQ(fg_leer32(DATOS), 0xAAAAAAAAu);
    CHECK_EQ(n_internos, 0);
    /* Any other error status writes no output. */
    for (i = 0; i < sizeof estados / sizeof estados[0]; i++) {
        preparar();
        fg_escribir32(SALIDA, 0xEEEEEEEEu);
        RESPUESTA(estados[i].estado, 0);
        CHECK_EQ(LLAMAR(281, 1, DATOS, 16, SALIDA), estados[i].apiret);
        CHECK_EQ(fg_leer32(SALIDA), 0xEEEEEEEEu);
    }
    /* A status outside the list still goes to gen_internal_error. */
    preparar();
    RESPUESTA(OS_PEER_CLOSED, 0);
    CHECK_EQ(LLAMAR(281, 1, DATOS, 16, SALIDA), 0xBEEFu);
    CHECK_EQ(n_internos, 1);
    CHECK_EQ(ultimo_estado, OS_PEER_CLOSED);
}

int main(void)
{
    PRUEBA(dos_write);
    PRUEBA(punteros_excepcion);
    PRUEBA(dos_set_file_ptr);
    PRUEBA(dos_query_htype);
    PRUEBA(dos_close);
    PRUEBA(dos_reset_buffer);
    PRUEBA(dos_alloc_free);
    PRUEBA(dos_exit);
    PRUEBA(dos_sleep);
    PRUEBA(dos_mutex);
    PRUEBA(privadas);
    PRUEBA(dos_open);
    PRUEBA(dos_read);
    return PRUEBA_FIN();
}
