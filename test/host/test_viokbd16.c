/*
 * Generated dispatch of the real 16-bit maps VIOCALLS and KBDCALLS (Spec H6b,
 * R6; D-274, D-279), with fake transport, guest memory and LDT: gen_id16 and
 * gen_frame16, the arguments in _Pascal order from the frame, the 16:16
 * pointers through gen_monitor_ptr16 (segment limit, a selector without a
 * descriptor, a read-only segment as an output and size 0, D-172), the
 * 16-bit structures with their length rules and the USHORT outputs. The
 * values expected are those of «Lo observado en R1» of docs/specs/H6.md.
 */

#define _GNU_SOURCE
#include <string.h>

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

#define VIOCALLS 3u
#define KBDCALLS 4u
#define MARCO 0x00100000u   /* linear address of the frame (SS.base + SP + 4) */
#define LLENO 0xEEu

/* Fake LDT: three segments and a selector without a descriptor. */
#define SEL_DATOS 0x0107u   /* data, write, limit 0xFFFF */
#define SEL_LECTURA 0x010Fu /* data, read only, limit 0x0FFF */
#define SEL_CORTO 0x0117u   /* data, write, limit 0x00FF */
#define SEL_NADA 0x011Fu    /* no descriptor */
#define BASE_DATOS 0x00200000u
#define BASE_LECTURA 0x00300000u
#define BASE_CORTO 0x00310000u

static const struct gen_caller llamador = { GEN_KIND_OS2, 7, 1 };
static unsigned n_excepciones, n_internos, n_ptr16;
static uint32_t exc_addr;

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

/* The descriptor rules themselves are tested with ldt_alcance in test/monitor. */
uint32_t gen_monitor_ptr16(uint32_t selofs, int escribe, uint32_t *lineal)
{
    uint32_t sel = selofs >> 16, off = selofs & 0xFFFFu, base, limite;

    n_ptr16++;
    switch (sel) {
    case SEL_DATOS: base = BASE_DATOS; limite = 0xFFFF; break;
    case SEL_LECTURA: base = BASE_LECTURA; limite = 0x0FFF; if (escribe) return 0; break;
    case SEL_CORTO: base = BASE_CORTO; limite = 0x00FF; break;
    default: return 0;
    }
    if (off > limite)
        return 0;
    *lineal = base + off;
    return limite - off + 1;
}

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

/* tty goes in chunks (decision B of R5 of H6): the reply counts the bytes of the chunk. */
static void responder_tty(enum gen_server s, const struct gen_msg *req, struct gen_msg *rep)
{
    (void)s;
    rep->nwords = 2;
    rep->w[0] = OS_OK;
    rep->w[1] = req->w[0] != 0 && req->nwords == 1 ? req->w[0] : req->seg_len[0];
}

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
    fg_mapear(MARCO, 0x1000, 0);
    fg_mapear(BASE_DATOS, 0x10000, 1);
    fg_mapear(BASE_LECTURA, 0x1000, 0);
    fg_mapear(BASE_CORTO, 0x1000, 1);
    memset(fg_ptr(BASE_DATOS), LLENO, 0x10000);
    memset(fg_ptr(BASE_CORTO), LLENO, 0x1000);
    gen_set_guest_limit(GEN_GUEST_LIMIT_DEFAULT);
    n_excepciones = n_internos = n_ptr16 = 0;
    exc_addr = 0;
    RESPUESTA(OS_OK);
}

static uint32_t far16(uint32_t sel, uint32_t off)
{
    return sel << 16 | off;
}

/*
 * Writes the frame of a _Pascal call: the arguments in signature order, the
 * first at the highest address; anchos[i] is 2 (u16) or 4 (ptr16).
 */
static uint32_t llamar(uint32_t dll, uint32_t ordinal, const uint32_t *v, const uint8_t *anchos, unsigned n)
{
    uint8_t *m = fg_ptr(MARCO);
    unsigned i, j, off = 0;

    for (i = n; i-- > 0;) {
        for (j = 0; j < anchos[i]; j++)
            m[off + j] = (uint8_t)(v[i] >> (8 * j));
        off += anchos[i];
    }
    return gen_dispatch(&llamador, dll << 16 | ordinal, MARCO);
}

#define LLAMAR(dll, ord, anchos, ...)                                         \
    llamar(dll, ord, (const uint32_t[]){ __VA_ARGS__ }, (const uint8_t *)(anchos), \
           sizeof((const uint32_t[]){ __VA_ARGS__ }) / 4)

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

/* First byte from dir that is not LLENO, as an offset, or tope. */
static uint32_t primer_escrito(uint32_t dir, uint32_t desde, uint32_t tope)
{
    uint32_t i = desde;

    while (i < tope && fg_ptr(dir)[i] == LLENO)
        i++;
    return i;
}

/* --- Identifiers and frames (D-279, 3; D-274, A) ------------------------------------- */

static void identificadores(void)
{
    static const struct {
        uint32_t eax, n;
    } marcos[] = {
        { 0x00030015u, 6 },  { 0x00030009u, 10 }, { 0x0003000Fu, 6 },  { 0x00030013u, 8 },
        { 0x0003000Du, 12 }, { 0x0003000Au, 12 }, { 0x00030018u, 14 }, { 0x00030007u, 16 },
        { 0x00030003u, 6 },  { 0x00030005u, 4 },  { 0x00040004u, 8 },  { 0x00040016u, 6 },
        { 0x0004000Du, 2 },  { 0x0004000Au, 6 },
    };
    unsigned i;

    CHECK(gen_id16(0x00030015u));
    CHECK(gen_id16(0x00040004u));
    CHECK(gen_id16(0x0003FFFFu));       /* the mask is per DLL, not per entry */
    CHECK(!gen_id16(0x0005000Fu));      /* TEXT32 */
    CHECK(!gen_id16(0x0001011Au));      /* DOSCALLS */
    CHECK(!gen_id16(0x00020005u));      /* NLS */
    CHECK(!gen_id16(0));
    CHECK(!gen_id16(0x00430015u));      /* 0x43: same bit as 3 in the next word */
    CHECK(!gen_id16(0xFFFF0003u));
    /* The n of retf n: 4 per ptr16 and 2 per u16 (fuentes.md, «Firmas de 16 bits del subconjunto»). */
    for (i = 0; i < sizeof marcos / sizeof marcos[0]; i++)
        CHECK_EQ(gen_frame16(marcos[i].eax), marcos[i].n);
    CHECK_EQ(gen_frame16(0x0005000Fu), 0);
    CHECK_EQ(gen_frame16(0x00030016u), 0);   /* not an entry of the map */
}

/* --- Order and values of the arguments (D-274, B) ---------------------------------- */

static const uint8_t A_SET_CUR_POS[] = { 2, 2, 2 };
static const uint8_t A_WRT[] = { 4, 2, 2, 2, 2 };
static const uint8_t A_TTY[] = { 4, 2, 2 };
static const uint8_t A_SCROLL[] = { 2, 2, 2, 2, 2, 4, 2 };
static const uint8_t A_CUR_POS[] = { 4, 4, 2 };
static const uint8_t A_PTR_H[] = { 4, 2 };
static const uint8_t A_H[] = { 2 };
static const uint8_t A_HH[] = { 2, 2 };
static const uint8_t A_CHAR_IN[] = { 4, 2, 2 };
static const uint8_t A_READ[] = { 4, 4, 2, 2, 2 };

static void orden_pascal(void)
{
    /* VioSetCurPos(usRow, usColumn, hvio): distinct values in their words. */
    preparar();
    CHECK_EQ(LLAMAR(VIOCALLS, 15, A_SET_CUR_POS, 0x0102, 0x0304, 0), 0);
    CHECK_EQ(ft_n_call, 1);
    CHECK_EQ(ft_registros[0].msg.w[0], 0x0102);
    CHECK_EQ(ft_registros[0].msg.w[1], 0x0304);
    /* The frame is exactly n bytes: the bytes above it do not count. */
    CHECK_EQ(leer16(MARCO + 4), 0x0102);
    /* VioScrollUp(top, left, bottom, right, lines, pCell, hvio): six values in order. */
    preparar();
    memcpy(fg_ptr(BASE_DATOS + 0x40), "x\x1F", 2);
    CHECK_EQ(LLAMAR(VIOCALLS, 7, A_SCROLL, 1, 2, 3, 4, 5, far16(SEL_DATOS, 0x40), 0), 0);
    CHECK_EQ(ft_registros[0].msg.w[0], 1);
    CHECK_EQ(ft_registros[0].msg.w[1], 2);
    CHECK_EQ(ft_registros[0].msg.w[2], 3);
    CHECK_EQ(ft_registros[0].msg.w[3], 4);
    CHECK_EQ(ft_registros[0].msg.w[4], 5);
    CHECK_EQ(ft_registros[0].msg.seg_len[0], 2);
    CHECK_EQ(ft_registros[0].datos[0][0], 'x');
    CHECK_EQ(ft_registros[0].datos[0][1], 0x1F);
    /* VioWrtCharStr(pchStr, cb, usRow, usColumn, hvio): the pointer converted with the LDT. */
    preparar();
    memcpy(fg_ptr(BASE_DATOS + 0x1234), "abc", 3);
    CHECK_EQ(LLAMAR(VIOCALLS, 13, A_WRT, far16(SEL_DATOS, 0x1234), 3, 7, 9, 0), 0);
    CHECK_EQ(n_ptr16, 1);
    CHECK_EQ(ft_registros[0].msg.w[0], 7);
    CHECK_EQ(ft_registros[0].msg.w[1], 9);
    CHECK_EQ(ft_registros[0].msg.seg_len[0], 3);
    CHECK_EQ(memcmp(ft_registros[0].datos[0], "abc", 3), 0);
    /* Two segments with different bases: the same offset gives different bytes. */
    preparar();
    memcpy(fg_ptr(BASE_DATOS + 0x10), "AB", 2);
    memcpy(fg_ptr(BASE_LECTURA + 0x10), "CD", 2);
    ft_responder = responder_tty;
    CHECK_EQ(LLAMAR(VIOCALLS, 19, A_TTY, far16(SEL_LECTURA, 0x10), 2, 0), 0);
    CHECK_EQ(memcmp(ft_registros[0].datos[0], "CD", 2), 0);
    /* A frame that cannot be read: an exception at the frame address. */
    preparar();
    CHECK_EQ(gen_dispatch(&llamador, VIOCALLS << 16 | 15, 0x00500000u), 0xDEADu);
    CHECK_EQ(exc_addr, 0x00500000u);
    CHECK_EQ(ft_n_call, 0);
}

/* --- 16:16 pointers (Spec H6b, section 5; D-279, 2) ------------------------------- */

static void punteros(void)
{
    /* An offset near 0xFFFF: the range ends at the limit... */
    preparar();
    memcpy(fg_ptr(BASE_DATOS + 0xFFFD), "xyz", 3);
    ft_responder = responder_tty;
    CHECK_EQ(LLAMAR(VIOCALLS, 19, A_TTY, far16(SEL_DATOS, 0xFFFD), 3, 0), 0);
    CHECK_EQ(memcmp(ft_registros[0].datos[0], "xyz", 3), 0);
    /* ...and one byte more passes it: on_bad_pointer, before the request. */
    preparar();
    ft_responder = responder_tty;
    CHECK_EQ(LLAMAR(VIOCALLS, 19, A_TTY, far16(SEL_DATOS, 0xFFFD), 4, 0), 0xDEADu);
    CHECK_EQ(ft_n_call, 0);
    preparar();
    ft_responder = responder_tty;
    CHECK_EQ(LLAMAR(VIOCALLS, 19, A_TTY, far16(SEL_CORTO, 0xF0), 0x11, 0), 0xDEADu);
    CHECK_EQ(ft_n_call, 0);
    /* An offset past the limit, even for a short range. */
    preparar();
    ft_responder = responder_tty;
    CHECK_EQ(LLAMAR(VIOCALLS, 19, A_TTY, far16(SEL_CORTO, 0x100), 1, 0), 0xDEADu);
    /* A selector without a descriptor. */
    preparar();
    ft_responder = responder_tty;
    CHECK_EQ(LLAMAR(VIOCALLS, 19, A_TTY, far16(SEL_NADA, 0), 1, 0), 0xDEADu);
    CHECK_EQ(ft_n_call, 0);
    /* Size 0: the range is not validated (D-172), not even without a descriptor. */
    preparar();
    ft_responder = responder_tty;
    CHECK_EQ(LLAMAR(VIOCALLS, 19, A_TTY, far16(SEL_NADA, 0), 0, 0), 0);
    CHECK_EQ(ft_n_call, 1);
    CHECK_EQ(n_excepciones, 0);
    /* A read-only segment: an input yes, an output no (VioGetCurPos). */
    preparar();
    CHECK_EQ(LLAMAR(VIOCALLS, 9, A_CUR_POS, far16(SEL_LECTURA, 0), far16(SEL_DATOS, 0), 0), 0xDEADu);
    CHECK_EQ(ft_n_call, 0);
    /* The flat address of the pointer is the one checked and reported. */
    preparar();
    fg_escribible(BASE_DATOS, 0);
    CHECK_EQ(LLAMAR(VIOCALLS, 9, A_CUR_POS, far16(SEL_DATOS, 0x20), far16(SEL_DATOS, 0x30), 0), 0xDEADu);
    CHECK_EQ(exc_addr, BASE_DATOS + 0x20);
}

/* --- USHORT outputs ---------------------------------------------------------------- */

static void salidas_ushort(void)
{
    /* VioGetCurPos: two bytes each, the canaries around them intact. */
    preparar();
    RESPUESTA(OS_OK, 24, 79);
    CHECK_EQ(LLAMAR(VIOCALLS, 9, A_CUR_POS, far16(SEL_DATOS, 0x20), far16(SEL_DATOS, 0x30), 0), 0);
    CHECK_EQ(leer16(BASE_DATOS + 0x20), 24);
    CHECK_EQ(leer16(BASE_DATOS + 0x30), 79);
    CHECK_EQ(fg_ptr(BASE_DATOS)[0x1F], LLENO);
    CHECK_EQ(fg_ptr(BASE_DATOS)[0x22], LLENO);
    CHECK_EQ(fg_ptr(BASE_DATOS)[0x32], LLENO);
    /* A value that does not fit in a USHORT breaks the contract of text.cursor_get. */
    preparar();
    RESPUESTA(OS_OK, 0x10000, 0);
    CHECK_EQ(LLAMAR(VIOCALLS, 9, A_CUR_POS, far16(SEL_DATOS, 0x20), far16(SEL_DATOS, 0x30), 0), 0xBEEFu);
    CHECK_EQ(n_internos, 1);
    /* VioGetAnsi: 1 at start (ANSI active), two bytes. */
    preparar();
    RESPUESTA(OS_OK, 1);
    CHECK_EQ(LLAMAR(VIOCALLS, 3, A_PTR_H, far16(SEL_DATOS, 0x40), 0), 0);
    CHECK_EQ(leer16(BASE_DATOS + 0x40), 1);
    CHECK_EQ(fg_ptr(BASE_DATOS)[0x42], LLENO);
    /* Handles other than 0: 436 for VIO, without a request. */
    preparar();
    CHECK_EQ(LLAMAR(VIOCALLS, 3, A_PTR_H, far16(SEL_DATOS, 0x40), 1), ERROR_VIO_INVALID_HANDLE);
    CHECK_EQ(LLAMAR(VIOCALLS, 15, A_SET_CUR_POS, 0, 0, 0xFFFF), ERROR_VIO_INVALID_HANDLE);
    CHECK_EQ(ft_n_call, 0);
    /* VioSetAnsi: 0 and 1; another value 421, without a request. */
    preparar();
    CHECK_EQ(LLAMAR(VIOCALLS, 5, A_HH, 1, 0), 0);
    CHECK_EQ(ft_registros[0].msg.w[0], 1);
    preparar();
    CHECK_EQ(LLAMAR(VIOCALLS, 5, A_HH, 2, 0), ERROR_VIO_INVALID_PARMS);
    CHECK_EQ(ft_n_call, 0);
}

/* read_cells: the capacity asked for is *pcb, a USHORT (E4); n goes back to *pcb. */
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
    escribir16(BASE_DATOS + 0x100, 7);
    fg_ptr(BASE_DATOS)[0x102] = 0x55;   /* above the USHORT: neither read nor written */
    CHECK_EQ(LLAMAR(VIOCALLS, 24, A_READ, far16(SEL_DATOS, 0x200), far16(SEL_DATOS, 0x100), 3, 4, 0), 0);
    CHECK_EQ(ft_registros[0].msg.w[0], 3);
    CHECK_EQ(ft_registros[0].msg.w[1], 4);
    CHECK_EQ(ft_registros[0].msg.seg_len[0], 7);
    CHECK_EQ(leer16(BASE_DATOS + 0x100), 6);
    CHECK_EQ(fg_ptr(BASE_DATOS)[0x102], 0x55);
    CHECK_EQ(fg_ptr(BASE_DATOS)[0x205], 'c');
    CHECK_EQ(fg_ptr(BASE_DATOS)[0x206], LLENO);
    /* The buffer past the limit of its segment: before the request. */
    preparar();
    escribir16(BASE_CORTO + 0x10, 0x20);
    CHECK_EQ(LLAMAR(VIOCALLS, 24, A_READ, far16(SEL_CORTO, 0xF0), far16(SEL_CORTO, 0x10), 0, 0, 0), 0xDEADu);
    CHECK_EQ(ft_n_call, 0);
}

/* --- VIOMODEINFO of 16 bits (spec H6, «VioGetMode y cb») ------------------------- */

static uint32_t modo(uint32_t l)
{
    preparar();
    RESPUESTA(OS_OK, 25, 80, 4000);
    escribir16(BASE_DATOS, l);
    return LLAMAR(VIOCALLS, 21, A_PTR_H, far16(SEL_DATOS, 0), 0);
}

static void vio_get_mode(void)
{
    /* The bytes observed in a window with cb = 34 (fuentes.md, «VioGetMode en ventana»). */
    static const uint8_t observado[34] = {
        0x22, 0x00, 0x01, 0x04, 0x50, 0x00, 0x19, 0x00, 0x80, 0x02, 0x90, 0x01, 0x00, 0x01, 0x00, 0x80, 0x0B,
        0x00, 0xA0, 0x0F, 0x00, 0x00, 0xA0, 0x0F, 0x00, 0x00, 0xA0, 0x0F, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    };
    /* Rounded down to the end of the last whole field; 35 and more, 12. */
    static const struct {
        uint32_t pedido, devuelto;
    } casos[] = {
        { 3, 3 },   { 4, 4 },   { 5, 4 },   { 6, 6 },   { 7, 6 },   { 8, 8 },   { 9, 8 },   { 10, 10 },
        { 11, 10 }, { 12, 12 }, { 13, 13 }, { 14, 14 }, { 17, 14 }, { 18, 18 }, { 21, 18 }, { 22, 22 },
        { 25, 22 }, { 26, 26 }, { 29, 26 }, { 30, 30 }, { 33, 30 }, { 34, 34 }, { 35, 12 }, { 40, 12 },
        { 0xFFFF, 12 },
    };
    unsigned i;

    CHECK_EQ(modo(34), 0);
    CHECK_EQ(ft_registros[0].msg.label, 0x120A);
    CHECK_EQ(memcmp(fg_ptr(BASE_DATOS), observado, sizeof observado), 0);
    CHECK_EQ(primer_escrito(BASE_DATOS, 34, 0x100), 0x100);
    /* cb 0 and 1: the same cb, nothing written. */
    CHECK_EQ(modo(0), 0);
    CHECK_EQ(leer16(BASE_DATOS), 0);
    CHECK_EQ(fg_ptr(BASE_DATOS)[2], LLENO);
    CHECK_EQ(modo(1), 0);
    CHECK_EQ(leer16(BASE_DATOS), 1);
    CHECK_EQ(fg_ptr(BASE_DATOS)[2], LLENO);
    /* cb 2: the size, 34. */
    CHECK_EQ(modo(2), 0);
    CHECK_EQ(leer16(BASE_DATOS), 34);
    CHECK_EQ(fg_ptr(BASE_DATOS)[2], LLENO);
    for (i = 0; i < sizeof casos / sizeof casos[0]; i++) {
        CHECK_EQ(modo(casos[i].pedido), 0);
        CHECK_EQ(leer16(BASE_DATOS), casos[i].devuelto);
        CHECK_EQ(fg_ptr(BASE_DATOS)[casos[i].devuelto], LLENO);
        CHECK(fg_ptr(BASE_DATOS)[casos[i].devuelto - 1] != LLENO);
    }
    /* The structure at the end of a short segment: only the bytes to write count. */
    preparar();
    escribir16(BASE_CORTO + 0xFC, 4);
    CHECK_EQ(LLAMAR(VIOCALLS, 21, A_PTR_H, far16(SEL_CORTO, 0xFC), 0), 0);
    preparar();
    escribir16(BASE_CORTO + 0xFC, 34);
    CHECK_EQ(LLAMAR(VIOCALLS, 21, A_PTR_H, far16(SEL_CORTO, 0xFC), 0), 0xDEADu);
    CHECK_EQ(ft_n_call, 0);
    CHECK_EQ(n_excepciones, 1);
}

/* --- KBDKEYINFO and KBDINFO of 16 bits ------------------------------------------- */

static void comprobar_tecla(uint32_t dir, uint32_t chr, uint32_t scan, uint32_t fb, uint32_t estado, uint32_t ms)
{
    CHECK_EQ(fg_ptr(dir)[0], chr);           /* chChar */
    CHECK_EQ(fg_ptr(dir)[1], scan);          /* chScan */
    CHECK_EQ(fg_ptr(dir)[2], fb);            /* fbStatus */
    CHECK_EQ(fg_ptr(dir)[3], 0);             /* bNlsShift */
    CHECK_EQ(leer16(dir + 4), estado);       /* fsState */
    CHECK_EQ(fg_leer32(dir + 6), ms);        /* time */
    CHECK_EQ(fg_ptr(dir)[10], LLENO);
}

static void kbd(void)
{
    static const uint32_t espera[2] = { 1, 0 };   /* IO_WAIT, IO_NOWAIT -> how */
    unsigned i;

    /* KbdCharIn: 'A' with Shift, and an arrow (0xE0, fbStatus 0x42). */
    preparar();
    RESPUESTA(OS_OK, 1, 'A', 'A', 0x1E, 1, 0, 1234);
    CHECK_EQ(LLAMAR(KBDCALLS, 4, A_CHAR_IN, far16(SEL_DATOS, 0x10), 0, 0), 0);
    CHECK_EQ(ft_registros[0].msg.label, 0x120B);
    comprobar_tecla(BASE_DATOS + 0x10, 'A', 0x1E, 0x40, 1, 1234);
    preparar();
    RESPUESTA(OS_OK, 1, 0xE0, 0, 0x48, 0, 1, 99);
    CHECK_EQ(LLAMAR(KBDCALLS, 4, A_CHAR_IN, far16(SEL_DATOS, 0x10), 1, 0), 0);
    comprobar_tecla(BASE_DATOS + 0x10, 0xE0, 0x48, 0x42, 0, 99);
    /* Without a key: only fbStatus = 0. */
    preparar();
    RESPUESTA(OS_OK, 0, 0, 0, 0, 0, 0, 0);
    CHECK_EQ(LLAMAR(KBDCALLS, 4, A_CHAR_IN, far16(SEL_DATOS, 0x10), 1, 0), 0);
    CHECK_EQ(fg_ptr(BASE_DATOS)[0x12], 0);
    CHECK_EQ(primer_escrito(BASE_DATOS + 0x10, 0, 0x100), 2);
    CHECK_EQ(primer_escrito(BASE_DATOS + 0x10, 3, 0x100), 0x100);
    /* fWait 0 and 1; 2 (IO_PEEK of 32 bits) and 5: 375 without a request. */
    for (i = 0; i < 2; i++) {
        preparar();
        RESPUESTA(OS_OK, 0, 0, 0, 0, 0, 0, 0);
        CHECK_EQ(LLAMAR(KBDCALLS, 4, A_CHAR_IN, far16(SEL_DATOS, 0x10), i, 0), 0);
        CHECK_EQ(ft_registros[0].msg.w[0], espera[i]);
    }
    preparar();
    CHECK_EQ(LLAMAR(KBDCALLS, 4, A_CHAR_IN, far16(SEL_DATOS, 0x10), 2, 0), ERROR_KBD_INVALID_IOWAIT);
    CHECK_EQ(LLAMAR(KBDCALLS, 4, A_CHAR_IN, far16(SEL_DATOS, 0x10), 5, 0), ERROR_KBD_INVALID_IOWAIT);
    CHECK_EQ(LLAMAR(KBDCALLS, 4, A_CHAR_IN, far16(SEL_DATOS, 0x10), 0, 1), ERROR_KBD_INVALID_HANDLE);
    CHECK_EQ(ft_n_call, 0);
    /* KbdPeek. */
    preparar();
    RESPUESTA(OS_OK, 1, 0x0D, 0x0D, 0x1C, 0, 0, 7);
    CHECK_EQ(LLAMAR(KBDCALLS, 22, A_PTR_H, far16(SEL_DATOS, 0x10), 0), 0);
    CHECK_EQ(ft_registros[0].msg.label, 0x120C);
    comprobar_tecla(BASE_DATOS + 0x10, 0x0D, 0x1C, 0x40, 0, 7);
    /* KbdGetStatus: cb below 10 gives 376 and writes nothing; otherwise cb = 10. */
    preparar();
    RESPUESTA(OS_OK, 0);
    escribir16(BASE_DATOS + 0x10, 12);
    CHECK_EQ(LLAMAR(KBDCALLS, 10, A_PTR_H, far16(SEL_DATOS, 0x10), 0), 0);
    CHECK_EQ(leer16(BASE_DATOS + 0x10), 10);
    CHECK_EQ(leer16(BASE_DATOS + 0x12), 0x0009);
    CHECK_EQ(leer16(BASE_DATOS + 0x14), 0x000D);
    CHECK_EQ(leer16(BASE_DATOS + 0x16), 0);
    CHECK_EQ(leer16(BASE_DATOS + 0x18), 0);
    CHECK_EQ(fg_ptr(BASE_DATOS)[0x1A], LLENO);
    preparar();
    escribir16(BASE_DATOS + 0x10, 8);
    CHECK_EQ(LLAMAR(KBDCALLS, 10, A_PTR_H, far16(SEL_DATOS, 0x10), 0), ERROR_KBD_INVALID_LENGTH);
    CHECK_EQ(ft_n_call, 0);
    /* KbdFlushBuffer(hkbd): the frame holds only the handle. */
    preparar();
    CHECK_EQ(LLAMAR(KBDCALLS, 13, A_H, 0), 0);
    CHECK_EQ(ft_n_call, 1);
    CHECK_EQ(LLAMAR(KBDCALLS, 13, A_H, 3), ERROR_KBD_INVALID_HANDLE);
    CHECK_EQ(ft_n_call, 1);
}

int main(void)
{
    PRUEBA(identificadores);
    PRUEBA(orden_pascal);
    PRUEBA(punteros);
    PRUEBA(salidas_ushort);
    PRUEBA(vio_read_cell_str);
    PRUEBA(vio_get_mode);
    PRUEBA(kbd);
    return PRUEBA_FIN();
}
