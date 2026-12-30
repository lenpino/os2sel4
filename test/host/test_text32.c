/*
 * Generated dispatch of the real TEXT32 map (Spec H6, R7), with fake
 * transport and guest memory: the handle check, the structures VIOMODEINFO,
 * KBDKEYINFO and KBDINFO with their length rules (E1 to E3), pcb of
 * VioReadCellStr (E4), the cut of VioWrtCharStr and VioWrtCellStr to the
 * window (E5) and the translation of Flag of KbdCharIn. The values expected
 * are those of «Lo observado en R1» of docs/specs/H6.md.
 */

#define _GNU_SOURCE
#include <string.h>
#include <sys/mman.h>

#include "falso_guest.h"
#include "falso_objclient.h"
#include "falso_transporte.h"
#include "gen_cspace.h"
#include "gen_dispatch.h"
#include "gen_errors.h"
#include "gen_guest.h"
#include "prueba.h"

int prueba_fallas;
int prueba_checks;

#define ARGS 0x00100000u
#define DATOS 0x00200000u
#define SALIDA 0x00290000u
#define CB 0x00298000u
#define TEXT32 5u
#define LLENO 0xEEu

static const struct gen_caller llamador = { GEN_KIND_OS2, 7, 1 };
static int n_internos;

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

void gen_monitor_yield(void)
{
}

/* Hooks of the LDT (Spec H6b, R3): not exercised here. */
void gen_monitor_ldt_alloc(uint32_t addr, uint32_t size, uint32_t flags)
{
    (void)addr;
    (void)size;
    (void)flags;
}

void gen_monitor_ldt_free(uint32_t addr, uint32_t size)
{
    (void)addr;
    (void)size;
}

void gen_monitor_ldt_exit(uint32_t action)
{
    (void)action;
}

/* Spec H7b, R1: the action monitor.context of DOSCALLS, not used here. */
uint32_t gen_monitor_context(uint32_t pctx)
{
    (void)pctx;
    return 0;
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
    (void)addr;
    (void)buf;
    (void)cap;
    (void)len;
    return GEN_MONITOR_FILE_NAME_FALLA;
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
static uint32_t exc_addr;

uint32_t gen_raise_exception(uint32_t id_dll, uint32_t ordinal, uint32_t addr, uint32_t escribe, uint32_t selofs)
{
    (void)escribe;
    (void)selofs;
    (void)id_dll;
    (void)ordinal;
    n_excepciones++;
    exc_addr = addr;
    return 0xDEADu;
}

uint32_t gen_internal_error(uint32_t id_dll, uint32_t ordinal, uint32_t status)
{
    (void)id_dll;
    (void)ordinal;
    (void)status;
    n_internos++;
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

static void preparar(void)
{
    fg_reiniciar();
    ft_reiniciar();
    fo_reiniciar();
    fg_mapear(ARGS, 0x1000, 0);
    fg_mapear(DATOS, 0x10000, 1);
    fg_mapear(SALIDA, 0x1000, 1);
    fg_mapear(CB, 0x1000, 1);
    memset(fg_ptr(SALIDA), LLENO, 0x1000);
    gen_set_guest_limit(GEN_GUEST_LIMIT_DEFAULT);
    n_internos = 0;
    n_excepciones = 0;
    exc_addr = 0;
    RESPUESTA(OS_OK);
}

static uint32_t llamar(uint32_t ordinal, const uint32_t *args, unsigned n)
{
    memcpy(fg_ptr(ARGS), args, n * 4);
    return gen_dispatch(&llamador, (TEXT32 << 16) | ordinal, ARGS);
}

#define LLAMAR(ord, ...)                                                      \
    llamar(ord, (const uint32_t[]){ __VA_ARGS__ }, sizeof((const uint32_t[]){ __VA_ARGS__ }) / 4)

static uint32_t leer16(uint32_t dir)
{
    const uint8_t *p = fg_ptr(dir);

    return (uint32_t)p[0] | (uint32_t)p[1] << 8;
}

static void escribir16(uint32_t dir, uint32_t v)
{
    uint8_t *p = fg_ptr(dir);

    p[0] = (uint8_t)v;
    p[1] = (uint8_t)(v >> 8);
}

/* First byte of SALIDA from desde that is not LLENO (written), or 0x1000. */
static uint32_t primer_escrito(uint32_t desde)
{
    uint32_t i = desde;

    while (i < 0x1000 && fg_ptr(SALIDA)[i] == LLENO)
        i++;
    return i;
}

/* VioGetMode(pvioModeInfo, hvio) with cb = l: returns the APIRET. */
static uint32_t modo(uint32_t l)
{
    preparar();
    RESPUESTA(OS_OK, 25, 80, 4000);
    escribir16(SALIDA, l);
    return LLAMAR(15, SALIDA, 0);
}

/* VIOMODEINFO of 32 bits: offsets of fuentes.md (D-267); values observed in a
 * window, buf_addr provisional. */
static void vio_get_mode(void)
{
    static const struct {
        uint32_t pedido, devuelto;
    } casos[] = {
        { 3, 3 }, { 4, 4 }, { 5, 4 }, { 7, 6 }, { 12, 12 }, { 13, 13 }, { 15, 14 }, { 16, 16 },
        { 19, 16 }, { 23, 20 }, { 35, 32 }, { 36, 36 }, { 37, 12 }, { 40, 12 }, { 0xFFFF, 12 },
    };
    unsigned i;

    CHECK_EQ(modo(36), 0);
    CHECK_EQ(ft_n_call, 1);
    CHECK_EQ(ft_registros[0].msg.label, 0x120A);
    CHECK_EQ(leer16(SALIDA + 0), 36);
    CHECK_EQ(fg_ptr(SALIDA)[2], 1);          /* fbType */
    CHECK_EQ(fg_ptr(SALIDA)[3], 4);          /* color */
    CHECK_EQ(leer16(SALIDA + 4), 80);        /* col */
    CHECK_EQ(leer16(SALIDA + 6), 25);        /* row */
    CHECK_EQ(leer16(SALIDA + 8), 640);       /* hres */
    CHECK_EQ(leer16(SALIDA + 10), 400);      /* vres */
    CHECK_EQ(fg_ptr(SALIDA)[12], 0);         /* fmt_ID */
    CHECK_EQ(fg_ptr(SALIDA)[13], 1);         /* attrib */
    CHECK_EQ(leer16(SALIDA + 14), 0);        /* resvd */
    CHECK_EQ(fg_leer32(SALIDA + 16), 0xB8000u);
    CHECK_EQ(fg_leer32(SALIDA + 20), 4000);
    CHECK_EQ(fg_leer32(SALIDA + 24), 4000);
    CHECK_EQ(fg_leer32(SALIDA + 28), 4000);
    CHECK_EQ(fg_leer32(SALIDA + 32), 0);
    CHECK_EQ(primer_escrito(36), 0x1000);

    /* cb 0 and 1: nothing is written, cb included. */
    CHECK_EQ(modo(0), 0);
    CHECK_EQ(leer16(SALIDA), 0);
    CHECK_EQ(primer_escrito(2), 0x1000);
    CHECK_EQ(fg_ptr(SALIDA)[2], LLENO);
    CHECK_EQ(modo(1), 0);
    CHECK_EQ(leer16(SALIDA), 1);
    CHECK_EQ(fg_ptr(SALIDA)[2], LLENO);
    /* cb 2: only the size. */
    CHECK_EQ(modo(2), 0);
    CHECK_EQ(leer16(SALIDA), 36);
    CHECK_EQ(fg_ptr(SALIDA)[2], LLENO);
    /* Rounded down to the end of the last complete field; above 36, 12. */
    for (i = 0; i < sizeof casos / sizeof casos[0]; i++) {
        CHECK_EQ(modo(casos[i].pedido), 0);
        CHECK_EQ(leer16(SALIDA), casos[i].devuelto);
        CHECK_EQ(fg_ptr(SALIDA)[casos[i].devuelto], LLENO);
        CHECK(fg_ptr(SALIDA)[casos[i].devuelto - 1] != LLENO);
    }
    CHECK_EQ(n_excepciones, 0);

    /* Handle other than 0: 436, without a request. */
    preparar();
    escribir16(SALIDA, 36);
    CHECK_EQ(LLAMAR(15, SALIDA, 1), ERROR_VIO_INVALID_HANDLE);
    CHECK_EQ(ERROR_VIO_INVALID_HANDLE, 436);
    CHECK_EQ(ft_n_call, 0);
    CHECK_EQ(fg_ptr(SALIDA)[2], LLENO);
    /* NULL: an exception, provisional (decision 4 of the R7 stop). */
    preparar();
    CHECK_EQ(LLAMAR(15, 0, 0), 0xDEADu);
    CHECK_EQ(ft_n_call, 0);
    /* The structure ends past the guest memory: only the bytes to write count. */
    preparar();
    escribir16(SALIDA + 0xFFC, 4);
    CHECK_EQ(LLAMAR(15, SALIDA + 0xFFC, 0), 0);
    CHECK_EQ(leer16(SALIDA + 0xFFC), 4);
    preparar();
    escribir16(SALIDA + 0xFFC, 36);
    CHECK_EQ(LLAMAR(15, SALIDA + 0xFFC, 0), 0xDEADu);
    CHECK_EQ(ft_n_call, 0);
    /* rows that do not fit in a USHORT break the contract of text.mode. */
    preparar();
    RESPUESTA(OS_OK, 0x10000, 80, 4000);
    escribir16(SALIDA, 36);
    CHECK_EQ(LLAMAR(15, SALIDA, 0), 0xBEEFu);
    CHECK_EQ(n_internos, 1);
}

/* KBDINFO with rule minimum: cb below 10 gives 376 without a request. */
static void kbd_get_status(void)
{
    static const uint32_t validos[] = { 10, 12, 100 }, cortos[] = { 0, 8, 9 };
    unsigned i;

    for (i = 0; i < 3; i++) {
        preparar();
        RESPUESTA(OS_OK, 0);
        escribir16(SALIDA, validos[i]);
        CHECK_EQ(LLAMAR(64, SALIDA, 0), 0);
        CHECK_EQ(leer16(SALIDA + 0), 10);
        CHECK_EQ(leer16(SALIDA + 2), 0x0009);
        CHECK_EQ(leer16(SALIDA + 4), 0x000D);
        CHECK_EQ(leer16(SALIDA + 6), 0);
        CHECK_EQ(leer16(SALIDA + 8), 0);
        CHECK_EQ(primer_escrito(10), 0x1000);
    }
    for (i = 0; i < 3; i++) {
        preparar();
        escribir16(SALIDA, cortos[i]);
        CHECK_EQ(LLAMAR(64, SALIDA, 0), ERROR_KBD_INVALID_LENGTH);
        CHECK_EQ(ft_n_call, 0);
        CHECK_EQ(leer16(SALIDA), cortos[i]);
        CHECK_EQ(fg_ptr(SALIDA)[2], LLENO);
    }
    CHECK_EQ(ERROR_KBD_INVALID_LENGTH, 376);
    preparar();
    escribir16(SALIDA, 10);
    CHECK_EQ(LLAMAR(64, SALIDA, 1), ERROR_KBD_INVALID_HANDLE);
    CHECK_EQ(ERROR_KBD_INVALID_HANDLE, 439);
    CHECK_EQ(ft_n_call, 0);
}

/* key_read and key_peek reply: present, character, unicode, scan, state, ext, ms. */
static void comprobar_tecla(uint32_t chr, uint32_t uni, uint32_t scan, uint32_t fb, uint32_t estado, uint32_t ms,
                            uint32_t vkey)
{
    CHECK_EQ(leer16(SALIDA + 0), uni);       /* ucUniChar */
    CHECK_EQ(leer16(SALIDA + 2), chr);       /* chChar */
    CHECK_EQ(fg_ptr(SALIDA)[4], scan);       /* chScan */
    CHECK_EQ(fg_ptr(SALIDA)[5], fb);         /* fbStatus */
    CHECK_EQ(leer16(SALIDA + 6), estado);    /* fsState */
    CHECK_EQ(leer16(SALIDA + 8), vkey);      /* VKey, by scan code (D-272, 2) */
    CHECK_EQ(fg_ptr(SALIDA)[10], 0);         /* bNlsShift */
    CHECK_EQ(fg_ptr(SALIDA)[11], 0);         /* resv */
    CHECK_EQ(fg_leer32(SALIDA + 12), ms);    /* time */
    CHECK_EQ(primer_escrito(16), 0x1000);
}

static void kbd_char_in(void)
{
    static const uint32_t flag[3] = { 1, 0, 2 };   /* IO_WAIT, IO_NOWAIT, IO_PEEK -> how */
    unsigned i;

    preparar();
    RESPUESTA(OS_OK, 1, 'A', 'A', 0x1E, 1, 0, 1234);
    CHECK_EQ(LLAMAR(60, SALIDA, 0, 0), 0);
    CHECK_EQ(ft_registros[0].msg.label, 0x120B);
    comprobar_tecla('A', 'A', 0x1E, 0x40, 1, 1234, 0);
    /* An arrow: 0xE0, fbStatus 0x42, ucUniChar 0 and VKey 0x16 (VIOKBD32). */
    preparar();
    RESPUESTA(OS_OK, 1, 0xE0, 0, 0x48, 0, 1, 99);
    CHECK_EQ(LLAMAR(60, SALIDA, 1, 0), 0);
    comprobar_tecla(0xE0, 0, 0x48, 0x42, 0, 99, 0x16);
    /* F1: 0x00, VKey 0x20. */
    preparar();
    RESPUESTA(OS_OK, 1, 0, 0, 0x3B, 0, 1, 5);
    CHECK_EQ(LLAMAR(60, SALIDA, 0, 0), 0);
    comprobar_tecla(0, 0, 0x3B, 0x42, 0, 5, 0x20);
    /* Without a key: only fbStatus = 0. */
    preparar();
    RESPUESTA(OS_OK, 0, 0, 0, 0, 0, 0, 0);
    CHECK_EQ(LLAMAR(60, SALIDA, 1, 0), 0);
    CHECK_EQ(fg_ptr(SALIDA)[5], 0);
    CHECK_EQ(primer_escrito(0), 5);
    CHECK_EQ(primer_escrito(6), 0x1000);
    /* Flag. */
    for (i = 0; i < 3; i++) {
        preparar();
        RESPUESTA(OS_OK, 0, 0, 0, 0, 0, 0, 0);
        CHECK_EQ(LLAMAR(60, SALIDA, i, 0), 0);
        CHECK_EQ(ft_registros[0].msg.w[0], flag[i]);
    }
    preparar();
    CHECK_EQ(LLAMAR(60, SALIDA, 3, 0), ERROR_KBD_INVALID_IOWAIT);
    CHECK_EQ(ERROR_KBD_INVALID_IOWAIT, 375);
    CHECK_EQ(ft_n_call, 0);
    preparar();
    CHECK_EQ(LLAMAR(60, SALIDA, 0, 1), ERROR_KBD_INVALID_HANDLE);
    CHECK_EQ(ft_n_call, 0);
    /* ext outside the table and a scan code above 0xFF break the contract. */
    preparar();
    RESPUESTA(OS_OK, 1, 'A', 'A', 0x1E, 0, 2, 0);
    CHECK_EQ(LLAMAR(60, SALIDA, 1, 0), 0xBEEFu);
    preparar();
    RESPUESTA(OS_OK, 1, 'A', 'A', 0x100, 0, 0, 0);
    CHECK_EQ(LLAMAR(60, SALIDA, 1, 0), 0xBEEFu);
    CHECK_EQ(n_internos, 1);
    /* A pointer that is not writable: an exception before the request. */
    preparar();
    fg_escribible(SALIDA, 0);
    CHECK_EQ(LLAMAR(60, SALIDA, 1, 0), 0xDEADu);
    CHECK_EQ(ft_n_call, 0);
}

static void kbd_peek(void)
{
    preparar();
    RESPUESTA(OS_OK, 1, 0x0D, 0x0D, 0x1C, 0, 0, 7);
    CHECK_EQ(LLAMAR(65, SALIDA, 0), 0);
    CHECK_EQ(ft_registros[0].msg.label, 0x120C);
    comprobar_tecla(0x0D, 0x0D, 0x1C, 0x40, 0, 7, 0x08);
    preparar();
    RESPUESTA(OS_OK, 0, 0, 0, 0, 0, 0, 0);
    CHECK_EQ(LLAMAR(65, SALIDA, 0), 0);
    CHECK_EQ(fg_ptr(SALIDA)[5], 0);
    CHECK_EQ(primer_escrito(0), 5);
    CHECK_EQ(primer_escrito(6), 0x1000);
    preparar();
    CHECK_EQ(LLAMAR(65, SALIDA, 2), ERROR_KBD_INVALID_HANDLE);
}

/* read_cells: the capacity asked for is *pcb (E4); n goes back to *pcb. */
static void responder_celdas(enum gen_server s, const struct gen_msg *req, struct gen_msg *rep)
{
    (void)s;
    rep->nwords = 2;
    rep->w[0] = OS_OK;
    rep->w[1] = req->seg_len[0] & ~1u;
    memset(rep->seg[0], 'c', rep->w[1]);
    rep->seg_len[0] = (uint32_t)rep->w[1];
}

static void vio_read_cell_str(void)
{
    preparar();
    ft_responder = responder_celdas;
    fg_escribir32(CB, 7);
    CHECK_EQ(LLAMAR(25, SALIDA, CB, 3, 4, 0), 0);
    CHECK_EQ(ft_registros[0].msg.w[0], 3);
    CHECK_EQ(ft_registros[0].msg.w[1], 4);
    CHECK_EQ(ft_registros[0].msg.seg_len[0], 7);
    CHECK_EQ(fg_leer32(CB), 6);
    CHECK_EQ(fg_ptr(SALIDA)[5], 'c');
    CHECK_EQ(fg_ptr(SALIDA)[6], LLENO);
    /* pcb NULL: an exception before the request. */
    preparar();
    CHECK_EQ(LLAMAR(25, SALIDA, 0, 3, 4, 0), 0xDEADu);
    CHECK_EQ(exc_addr, 0);
    CHECK_EQ(ft_n_call, 0);
    /* A length beyond the window is cut to it, without an error. */
    preparar();
    RESPUESTA(OS_OK, 0);
    fg_escribir32(CB, 20000);
    fg_mapear(0x00300000u, 0x8000, 1);
    CHECK_EQ(LLAMAR(25, 0x00300000u, CB, 0, 0, 0), 0);
    CHECK_EQ(ft_registros[0].msg.w[2], GEN_WINDOW_BYTES);
    CHECK_EQ(fg_leer32(CB), 0);
    preparar();
    fg_escribir32(CB, 2);
    CHECK_EQ(LLAMAR(25, SALIDA, CB, 0, 0, 5), ERROR_VIO_INVALID_HANDLE);
    CHECK_EQ(ft_n_call, 0);
}

/* write_chars and write_cells beyond the window send only the window (E5);
 * VioWrtTTY goes in chunks (decision B of R5). */
static void responder_ventana(enum gen_server s, const struct gen_msg *req, struct gen_msg *rep)
{
    (void)s;
    rep->nwords = 2;
    rep->w[0] = OS_OK;
    rep->w[1] = req->w[0] != 0 && req->nwords == 1 ? req->w[0] : req->seg_len[0];
}

static void vio_wrt(void)
{
    preparar();
    ft_responder = responder_ventana;
    CHECK_EQ(LLAMAR(46, DATOS, 20000, 1, 2, 0), 0);
    CHECK_EQ(ft_n_call, 1);
    CHECK_EQ(ft_registros[0].msg.w[0], 1);
    CHECK_EQ(ft_registros[0].msg.w[1], 2);
    CHECK_EQ(ft_registros[0].msg.w[2], GEN_WINDOW_BYTES);
    preparar();
    ft_responder = responder_ventana;
    CHECK_EQ(LLAMAR(47, DATOS, 0xFFFFFFFFu, 0, 0, 0), 0);
    CHECK_EQ(ft_registros[0].msg.w[2], GEN_WINDOW_BYTES);
    /* In the message below the threshold. */
    preparar();
    ft_responder = responder_ventana;
    memcpy(fg_ptr(DATOS), "abc", 3);
    CHECK_EQ(LLAMAR(47, DATOS, 3, 4, 5, 0), 0);
    CHECK_EQ(ft_registros[0].msg.seg_len[0], 3);
    CHECK_EQ(memcmp(ft_registros[0].datos[0], "abc", 3), 0);
    /* VioWrtTTY: 20000 bytes in two chunks. */
    preparar();
    ft_responder = responder_ventana;
    CHECK_EQ(LLAMAR(52, DATOS, 20000, 0), 0);
    CHECK_EQ(ft_n_call, 2);
    CHECK_EQ(ft_registros[0].msg.w[0], GEN_WINDOW_BYTES);
    CHECK_EQ(ft_registros[1].msg.w[0], 20000 - GEN_WINDOW_BYTES);
    /* Handles. */
    preparar();
    CHECK_EQ(LLAMAR(46, DATOS, 4, 0, 0, 1), ERROR_VIO_INVALID_HANDLE);
    CHECK_EQ(LLAMAR(47, DATOS, 4, 0, 0, 1), ERROR_VIO_INVALID_HANDLE);
    CHECK_EQ(LLAMAR(52, DATOS, 4, 1), ERROR_VIO_INVALID_HANDLE);
    CHECK_EQ(ft_n_call, 0);
}

/* The functions with only scalars and the row and column statuses. */
static void escalares(void)
{
    preparar();
    RESPUESTA(OS_OK, 7, 9);
    CHECK_EQ(LLAMAR(12, SALIDA, SALIDA + 4, 0), 0);
    CHECK_EQ(fg_leer32(SALIDA), 7);
    CHECK_EQ(fg_leer32(SALIDA + 4), 9);
    preparar();
    RESPUESTA(OS_INVALID_ROW);
    CHECK_EQ(LLAMAR(38, 25, 0, 0), ERROR_VIO_ROW);
    CHECK_EQ(ft_registros[0].msg.w[0], 25);
    preparar();
    RESPUESTA(OS_INVALID_COLUMN);
    CHECK_EQ(LLAMAR(38, 0, 80, 0), ERROR_VIO_COL);
    preparar();
    RESPUESTA(OS_OK, 1);
    CHECK_EQ(LLAMAR(8, SALIDA, 0), 0);
    CHECK_EQ(fg_leer32(SALIDA), 1);
    /* VioSetAnsi: 0 and 1; another value 421 without a request. */
    preparar();
    CHECK_EQ(LLAMAR(36, 1, 0), 0);
    CHECK_EQ(ft_registros[0].msg.w[0], 1);
    preparar();
    CHECK_EQ(LLAMAR(36, 2, 0), ERROR_VIO_INVALID_PARMS);
    CHECK_EQ(ERROR_VIO_INVALID_PARMS, 421);
    CHECK_EQ(ft_n_call, 0);
    /* VioScrollUp: pCell of 2 bytes in the message. */
    preparar();
    memcpy(fg_ptr(DATOS), " \x07", 2);
    CHECK_EQ(LLAMAR(34, 1, 2, 3, 4, 5, DATOS, 0), 0);
    CHECK_EQ(ft_registros[0].msg.w[4], 5);
    CHECK_EQ(ft_registros[0].msg.seg_len[0], 2);
    CHECK_EQ(memcmp(ft_registros[0].datos[0], " \x07", 2), 0);
    preparar();
    CHECK_EQ(LLAMAR(61, 0), 0);
    CHECK_EQ(ft_registros[0].msg.label, 0x120D);
    /* Handle other than 0 in the rest of the functions. */
    preparar();
    CHECK_EQ(LLAMAR(12, SALIDA, SALIDA + 4, 3), ERROR_VIO_INVALID_HANDLE);
    CHECK_EQ(LLAMAR(38, 0, 0, 3), ERROR_VIO_INVALID_HANDLE);
    CHECK_EQ(LLAMAR(8, SALIDA, 3), ERROR_VIO_INVALID_HANDLE);
    CHECK_EQ(LLAMAR(36, 1, 3), ERROR_VIO_INVALID_HANDLE);
    CHECK_EQ(LLAMAR(34, 0, 0, 0, 0, 0, DATOS, 3), ERROR_VIO_INVALID_HANDLE);
    CHECK_EQ(LLAMAR(61, 3), ERROR_KBD_INVALID_HANDLE);
    CHECK_EQ(ft_n_call, 0);
}

int main(void)
{
    const void *v = mmap((void *)GEN_WINDOW_TASK_BASE, 0x1000000, PROT_READ | PROT_WRITE,
                         MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0);

    if (v != (void *)GEN_WINDOW_TASK_BASE) {
        perror("mmap de la ventana");
        return 2;
    }
    PRUEBA(vio_get_mode);
    PRUEBA(kbd_get_status);
    PRUEBA(kbd_char_in);
    PRUEBA(kbd_peek);
    PRUEBA(vio_read_cell_str);
    PRUEBA(vio_wrt);
    PRUEBA(escalares);
    return PRUEBA_FIN();
}
