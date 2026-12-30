/*
 * Generated dispatch of DosExecPgm in the real DOSCALLS map (Spec H7, R2;
 * D-290, D-291), with fake transport and guest memory and the hook of the
 * monitor over lib/os2bloque: the block in the message and by the window, the
 * pointers read and checked before any IPC, LARGO and FALLA, the APIRET that
 * the operation carries (D-291, 4), pObjname complete up to cbObjname and
 * not beyond with an APIRET other than 0, and pRes only with 0. UBSan only,
 * like test_text32: the window is at a fixed address.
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
#include "os2bloque.h"
#include "os2name.h"
#include "prueba.h"

int prueba_fallas;
int prueba_checks;

#define ARGS 0x00100000u
#define DATOS 0x00200000u
#define DATOS_TAM 0x10000u
#define SALIDA 0x00290000u
#define DOSCALLS 1u
#define LLENO 0xEEu

static const struct gen_caller llamador = { GEN_KIND_OS2, 7, 1 };
static int n_internos, n_conversiones;
static uint32_t ultimo_interno;
static uint32_t entorno_padre;   /* what thread_start gives the monitor (D-291, 1) */

void gen_log_unknown(uint32_t a, uint32_t b) { (void)a; (void)b; }
void gen_log_late_fault(uint32_t a, uint32_t b) { (void)a; (void)b; }
void gen_monitor_yield(void) {}
void gen_monitor_ldt_alloc(uint32_t a, uint32_t s, uint32_t f) { (void)a; (void)s; (void)f; }
void gen_monitor_ldt_free(uint32_t a, uint32_t s) { (void)a; (void)s; }
void gen_monitor_ldt_exit(uint32_t a) { (void)a; }
uint32_t gen_monitor_context(uint32_t p) { (void)p; return 0; }   /* Spec H7b, R1 */
/* Spec H10, H10d, d2, part 2 c: the return of a signal handler, not used here. */
uint32_t gen_monitor_signal_return(uint32_t pctx, uint32_t signal)
{
    (void)pctx;
    (void)signal;
    return 0;
}
uint32_t gen_monitor_ptr16(uint32_t s, int e, uint32_t *l) { (void)s; (void)e; (void)l; return 0; }
bool gen_monitor_tick_deadline(uint32_t m, gen_word_t *o) { (void)m; (void)o; return true; }
bool gen_monitor_sem_deadline(uint32_t m, gen_word_t *o) { (void)m; (void)o; return true; }
bool gen_monitor_open_mode(uint32_t m, gen_word_t *o) { *o = os2name_modo(m); return true; }
bool gen_monitor_replace_refusal(uint32_t a, gen_word_t *out) { *out = os2name_replace_refusal(a); return true; }
bool gen_monitor_dup_target(uint32_t d, gen_word_t *o) { *o = os2name_destino_dup(d); return true; }
bool gen_monitor_pipe_size(uint32_t c, gen_word_t *o) { *o = os2name_tam_pipe(c); return true; }
uint32_t gen_monitor_file_name(uint32_t a, uint8_t *b, uint32_t c, uint32_t *l) { (void)a; (void)b; (void)c; (void)l; return 0; }
uint32_t gen_raise_exception(uint32_t a, uint32_t b, uint32_t c, uint32_t e, uint32_t f) { (void)a; (void)b; (void)c; (void)e; (void)f; return 0x4000; }

uint32_t gen_internal_error(uint32_t a, uint32_t b, uint32_t st)
{
    (void)a;
    (void)b;
    n_internos++;
    ultimo_interno = st;
    return 0x5000;
}

/* The hook of monitor.c over the fake guest memory. */
uint32_t gen_monitor_exec_block(uint32_t addr, uint32_t addr2, uint32_t addr3, uint8_t *buf, uint32_t cap,
                                uint32_t *len)
{
    n_conversiones++;
    return (uint32_t)os2bloque_armar(gen_guest_read, addr, addr2, addr3, entorno_padre, buf, cap, len);
}

/* What the fake personality saw and what it answers. */
static uint8_t bloque_visto[GEN_WINDOW_BYTES];
static uint32_t bloque_len, bloque_por_ventana, flag_visto;
static uint32_t resp_apiret, resp_term, resp_res, resp_st;
static const char *resp_obj;
static uint32_t resp_obj_len;

static void personalidad(enum gen_server s, const struct gen_msg *req, struct gen_msg *rep)
{
    uint32_t i;

    (void)s;
    flag_visto = (uint32_t)req->w[0];
    bloque_por_ventana = req->w[1] != 0;
    bloque_len = bloque_por_ventana ? (uint32_t)req->w[1] : req->seg_len[0];
    for (i = 0; i < bloque_len && i < sizeof bloque_visto; i++)
        bloque_visto[i] = bloque_por_ventana ? GEN_WINDOW_TASK_PTR(1)[i] : ((const uint8_t *)req->seg[0])[i];
    rep->nwords = 4;
    rep->w[0] = resp_st;
    rep->w[1] = resp_apiret;
    rep->w[2] = resp_term;
    rep->w[3] = resp_res;
    rep->nsegs = 2;
    rep->seg_len[0] = 0;
    rep->seg_len[1] = resp_obj_len < req->seg_len[1] ? resp_obj_len : req->seg_len[1];
    memcpy(rep->seg[1], resp_obj, rep->seg_len[1]);
}

static void preparar(void)
{
    fg_reiniciar();
    ft_reiniciar();
    fo_reiniciar();
    fg_mapear(ARGS, 0x1000, 0);
    fg_mapear(DATOS, DATOS_TAM, 1);
    fg_mapear(SALIDA, 0x1000, 1);
    memset(fg_ptr(SALIDA), LLENO, 0x1000);
    gen_set_guest_limit(GEN_GUEST_LIMIT_DEFAULT);
    n_internos = n_conversiones = 0;
    ft_responder = personalidad;
    resp_st = 0;
    resp_apiret = resp_term = resp_res = 0;
    resp_obj = "";
    resp_obj_len = 0;
    memset(bloque_visto, 0, sizeof bloque_visto);
    /* The parent's environment: «PATH=D:\», then the path and the arguments (D-38). */
    entorno_padre = DATOS + 0x800;
    memcpy(fg_ptr(entorno_padre), "PATH=D:\\\0\0D:\\P.EXE\0P\0\0", 22);
}

static uint32_t exec(uint32_t obj, uint32_t cb, uint32_t flag, uint32_t arg, uint32_t env, uint32_t res,
                     uint32_t nombre)
{
    const uint32_t a[7] = { obj, cb, flag, arg, env, res, nombre };

    memcpy(fg_ptr(ARGS), a, sizeof a);
    return gen_dispatch(&llamador, (DOSCALLS << 16) | 283u, ARGS);
}

static uint32_t poner(uint32_t dir, const char *s, uint32_t n)
{
    memcpy(fg_ptr(dir), s, n);
    return dir;
}

static void en_el_mensaje(void)
{
    static const char esperado[] = "\1\0\0\0HIJOS.EXE\0HIJOS.EXE\0H X 42\0\0A=1\0\0PATH=D:\\\0\0";
    uint32_t nombre, arg, env;

    preparar();
    nombre = poner(DATOS, "HIJOS.EXE", 10);
    arg = poner(DATOS + 0x40, "HIJOS.EXE\0H X 42\0\0", 19);
    env = poner(DATOS + 0x80, "A=1\0\0", 5);
    resp_term = 5;
    resp_res = 42;
    CHECK_EQ(exec(SALIDA, 64, 0, arg, env, SALIDA + 0x100, nombre), 0);
    CHECK_EQ(ft_n_call, 1);
    CHECK_EQ(flag_visto, 0);
    CHECK_EQ(bloque_por_ventana, 0);   /* 52 bytes: in the message (D-224) */
    CHECK(bloque_len == sizeof esperado - 1u && memcmp(bloque_visto, esperado, bloque_len) == 0);
    /* With 0: pRes holds both codes; objname of 0 bytes writes nothing. */
    CHECK_EQ(fg_leer32(SALIDA + 0x100), 5);
    CHECK_EQ(fg_leer32(SALIDA + 0x104), 42);
    CHECK_EQ(fg_ptr(SALIDA)[0], LLENO);
    CHECK_EQ(n_internos, 0);
}

static void por_la_ventana(void)
{
    uint32_t nombre, arg, i;

    /* A pArg of 2000 bytes: the block goes by the window, whole (D-290). */
    preparar();
    nombre = poner(DATOS, "P.EXE", 6);
    arg = DATOS + 0x1000;
    memset(fg_ptr(arg), 'a', 2000);
    fg_ptr(arg)[1998] = 0;
    fg_ptr(arg)[1999] = 0;
    CHECK_EQ(exec(SALIDA, 0, 2, arg, 0, SALIDA + 0x100, nombre), 0);
    CHECK_EQ(bloque_por_ventana, 1);
    CHECK_EQ(bloque_len, 4u + 6u + 2000u + 10u);
    CHECK_EQ(bloque_visto[0], 0);   /* no flag: pEnv = 0 */
    for (i = 0; i < 1998 && bloque_visto[10 + i] == 'a'; i++)
        ;
    CHECK_EQ(i, 1998);
    CHECK_EQ(flag_visto, 2);
}

static void limites(void)
{
    uint32_t nombre, arg;

    /* LARGO: more than 16 KB, 8 without any IPC (D-290, 5; provisional). */
    preparar();
    nombre = poner(DATOS, "P.EXE", 6);
    arg = DATOS + 0x1000;
    memset(fg_ptr(arg), 'a', 0x5000);
    CHECK_EQ(exec(SALIDA, 0, 0, arg, 0, SALIDA + 0x100, nombre), ERROR_NOT_ENOUGH_MEMORY);
    CHECK_EQ(ft_n_call, 0);
    /* FALLA: pName without its zero before the end of the readable memory, 487 without IPC. */
    preparar();
    memset(fg_ptr(DATOS + DATOS_TAM - 4), 'x', 4);
    CHECK_EQ(exec(SALIDA, 0, 0, 0, 0, SALIDA + 0x100, DATOS + DATOS_TAM - 4), ERROR_INVALID_ADDRESS);
    CHECK_EQ(ft_n_call, 0);
    /* pRes not writable: 487 before the conversion and any IPC. */
    preparar();
    nombre = poner(DATOS, "P.EXE", 6);
    CHECK_EQ(exec(SALIDA, 0, 0, 0, 0, ARGS, nombre), ERROR_INVALID_ADDRESS);
    CHECK_EQ(n_conversiones, 0);
    CHECK_EQ(ft_n_call, 0);
}

static void apiret_y_objname(void)
{
    uint32_t nombre;

    /* apiret 2: pObjname complete up to cbObjname and not beyond; pRes untouched (D-203, D-291, 4). */
    preparar();
    nombre = poner(DATOS, "NADA.EXE", 9);
    resp_apiret = ERROR_FILE_NOT_FOUND;
    resp_obj = "NADA.EXE";
    resp_obj_len = 9;
    resp_term = 77;
    CHECK_EQ(exec(SALIDA, 64, 0, 0, 0, SALIDA + 0x100, nombre), ERROR_FILE_NOT_FOUND);
    CHECK(memcmp(fg_ptr(SALIDA), "NADA.EXE", 9) == 0);
    CHECK_EQ(fg_ptr(SALIDA)[9], LLENO);
    CHECK_EQ(fg_ptr(SALIDA + 0x100)[0], LLENO);
    /* cbObjname 4: exactly 4 bytes. */
    preparar();
    nombre = poner(DATOS, "NADA.EXE", 9);
    resp_apiret = ERROR_FILE_NOT_FOUND;
    resp_obj = "NADA.EXE";
    resp_obj_len = 9;
    CHECK_EQ(exec(SALIDA, 4, 0, 0, 0, SALIDA + 0x100, nombre), ERROR_FILE_NOT_FOUND);
    CHECK(memcmp(fg_ptr(SALIDA), "NADA", 4) == 0);
    CHECK_EQ(fg_ptr(SALIDA)[4], LLENO);
    /* 193 with the full path (D-203). */
    preparar();
    nombre = poner(DATOS, "X.EXE", 6);
    resp_apiret = ERROR_BAD_EXE_FORMAT;
    resp_obj = "D:\\X.EXE";
    resp_obj_len = 9;
    CHECK_EQ(exec(SALIDA, 64, 0, 0, 0, SALIDA + 0x100, nombre), ERROR_BAD_EXE_FORMAT);
    CHECK(memcmp(fg_ptr(SALIDA), "D:\\X.EXE", 9) == 0);
    /* 32 with the full path of the EXE (I-10, as ArcaOS in R1). */
    preparar();
    nombre = poner(DATOS, "E:\\H10\\Y.EXE", 13);
    resp_apiret = ERROR_SHARING_VIOLATION;
    resp_obj = "E:\\H10\\Y.EXE";
    resp_obj_len = 13;
    CHECK_EQ(exec(SALIDA, 64, 0, 0, 0, SALIDA + 0x100, nombre), ERROR_SHARING_VIOLATION);
    CHECK(memcmp(fg_ptr(SALIDA), "E:\\H10\\Y.EXE", 13) == 0);
    CHECK_EQ(fg_ptr(SALIDA)[13], LLENO);
    CHECK_EQ(fg_ptr(SALIDA + 0x100)[0], LLENO);
    /* An APIRET the operation does not declare, or a transport status other than OK: internal (D-92). */
    preparar();
    nombre = poner(DATOS, "P.EXE", 6);
    resp_apiret = 99;
    CHECK_EQ(exec(SALIDA, 64, 0, 0, 0, SALIDA + 0x100, nombre), 0x5000);
    CHECK_EQ(ultimo_interno, 99);
    preparar();
    nombre = poner(DATOS, "P.EXE", 6);
    resp_st = ERROR_INVALID_PARAMETER;
    CHECK_EQ(exec(SALIDA, 64, 0, 0, 0, SALIDA + 0x100, nombre), 0x5000);
    CHECK_EQ(fg_ptr(SALIDA)[0], LLENO);
}

static void entorno_vigente(void)
{
    uint32_t nombre;

    /* pEnv = 0: the parent's environment as it is now, read at every call (D-290, 2; D-291, 1). */
    preparar();
    nombre = poner(DATOS, "P.EXE", 6);
    CHECK_EQ(exec(SALIDA, 0, 0, 0, 0, SALIDA + 0x100, nombre), 0);
    CHECK(memcmp(bloque_visto + 4 + 6 + 2, "PATH=D:\\\0\0", 10) == 0);
    fg_ptr(entorno_padre)[0] = 'Q';
    CHECK_EQ(exec(SALIDA, 0, 0, 0, 0, SALIDA + 0x100, nombre), 0);
    CHECK(memcmp(bloque_visto + 4 + 6 + 2, "QATH=D:\\\0\0", 10) == 0);
}

int main(void)
{
    const void *v = mmap((void *)GEN_WINDOW_TASK_BASE, 0x1000000, PROT_READ | PROT_WRITE,
                         MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0);

    if (v != (void *)GEN_WINDOW_TASK_BASE) {
        perror("mmap de la ventana");
        return 2;
    }
    PRUEBA(en_el_mensaje);
    PRUEBA(por_la_ventana);
    PRUEBA(limites);
    PRUEBA(apiret_y_objname);
    PRUEBA(entorno_vigente);
    return PRUEBA_FIN();
}
