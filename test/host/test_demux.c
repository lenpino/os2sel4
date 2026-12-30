/*
 * Tests of the generated demultiplexers and client stubs (Spec S2, R5 and R7;
 * amendment S8, R1) with the IDL of test/host/ejemplo/. The fake transport
 * hands every message of the client stub to the demultiplexer of its service,
 * with the caller the badge would give (D-13). Compiled with
 * GEN_CHECK_STATUS: an undeclared status counts as a failure (D-128).
 */

#include <string.h>

#include "falso_objclient.h"
#include "falso_transporte.h"
#include "gen_almacen_client.h"
#include "gen_almacen_demux.h"
#include "gen_console_client.h"
#include "gen_console_demux.h"
#include "gen_errors.h"
#include "gen_io_client.h"
#include "gen_io_demux.h"
#include "gen_objects_client.h"
#include "gen_objects_demux.h"
#include "gen_objref_client.h"
#include "gen_objref_demux.h"
#include "gen_os2mem_client.h"
#include "gen_os2mem_demux.h"
#include "gen_os2proc_client.h"
#include "gen_os2proc_demux.h"
#include "gen_os2sys_client.h"
#include "gen_os2sys_demux.h"
#include "gen_proc_table.h"
#include "gen_proclife_demux.h"
#include "gen_turno_demux.h"
#include "prueba.h"

int prueba_fallas;
int prueba_checks;

static const struct gen_caller badge = { GEN_KIND_NATIVE, 7, 3 };

/* --- Undeclared statuses (GEN_CHECK_STATUS) ------------------------------------ */

static int n_no_declarados;
static uint32_t ultimo_no_declarado;

void gen_status_undeclared(uint32_t label, uint32_t status)
{
    n_no_declarados++;
    ultimo_no_declarado = label << 16 | status;
}

/* --- Record of the last operation a demultiplexer called -------------------- */

static struct {
    int n;                      /* calls to operations */
    const char *op;
    struct gen_caller caller;
    uint64_t a[8];
    uint8_t bytes[512];
    uint32_t len, cap;
} ult;

static enum os_status estado_forzado;  /* OK unless the test changes it */
static uint32_t apiret_alloc;           /* APIRET of os2mem.alloc */

static void registrar(const char *op, const struct gen_caller *c)
{
    ult.n++;
    ult.op = op;
    ult.caller = *c;
}

enum os_status kal42_ipc_almacen_reserve(const struct gen_caller *caller, os_vaddr_t addr, os_size_t size,
                                         uint32_t prot, os_vaddr_t *base)
{
    registrar("almacen.reserve", caller);
    ult.a[0] = os_vaddr_v(addr);
    ult.a[1] = os_size_v(size);
    ult.a[2] = prot;
    *base = os_vaddr(0x5000000000ull);
    return estado_forzado;
}

enum os_status kal42_ipc_almacen_release(const struct gen_caller *caller, os_vaddr_t addr)
{
    registrar("almacen.release", caller);
    ult.a[0] = os_vaddr_v(addr);
    return estado_forzado;
}

enum os_status kal42_ipc_almacen_echo(const struct gen_caller *caller, os_procid_t p, os_objid_t o, uint64_t u,
                                      os_offset_t d, os_instant_t t, os_duration_t l, int32_t i, enum os_status s,
                                      os_procid_t *p2, os_objid_t *o2, uint64_t *u2, os_offset_t *d2, os_instant_t *t2,
                                      os_duration_t *l2, int32_t *i2)
{
    registrar("almacen.echo", caller);
    ult.a[0] = (uint64_t)s;
    *p2 = p;
    *o2 = o;
    *u2 = u;
    *d2 = d;
    *t2 = t;
    *l2 = l;
    *i2 = i;
    return estado_forzado;
}

void kal42_ipc_almacen_touch(const struct gen_caller *caller, os_vaddr_t addr)
{
    registrar("almacen.touch", caller);
    ult.a[0] = os_vaddr_v(addr);
}

enum os_status kal42_ipc_objects_query(const struct gen_caller *caller, uint32_t index, os_handle_t *h, uint32_t *owner,
                                       uint32_t *rights)
{
    registrar("objects.query", caller);
    ult.a[0] = index;
    *h = os_handle_make(index, 5);
    *owner = GEN_SERVER_CONSOLE;
    *rights = 0xA;
    return estado_forzado;
}

enum os_status kal42_ipc_objects_close(const struct gen_caller *caller, os_handle_t h)
{
    registrar("objects.close", caller);
    ult.a[0] = os_handle_v(h);
    return estado_forzado;
}

enum os_status kal42_ipc_io_write(const struct gen_caller *caller, os_handle_t h, const uint8_t *buf, uint32_t buf_len,
                                  os_size_t *written)
{
    registrar("io.write", caller);
    ult.a[0] = os_handle_v(h);
    ult.len = buf_len;
    memcpy(ult.bytes, buf, buf_len < sizeof ult.bytes ? buf_len : sizeof ult.bytes);
    *written = os_size(buf_len);
    return estado_forzado;
}

enum os_status kal42_ipc_io_flush(const struct gen_caller *caller, os_handle_t h)
{
    registrar("io.flush", caller);
    ult.a[0] = os_handle_v(h);
    return estado_forzado;
}

enum os_status kal42_ipc_io_seek(const struct gen_caller *caller, os_handle_t h, os_offset_t off, uint32_t whence,
                                 os_offset_t *pos)
{
    registrar("io.seek", caller);
    ult.a[0] = os_handle_v(h);
    ult.a[1] = (uint64_t)os_offset_v(off);
    ult.a[2] = whence;
    *pos = os_offset(os_offset_v(off) - 1);
    return estado_forzado;
}

enum os_status kal42_ipc_io_query(const struct gen_caller *caller, os_handle_t h, uint32_t *class, uint32_t *flags)
{
    registrar("io.query", caller);
    ult.a[0] = os_handle_v(h);
    *class = 2;
    *flags = 0x3;
    return estado_forzado;
}

enum os_status kal42_ipc_io_stat(const struct gen_caller *caller, os_handle_t h, uint32_t *attr, uint32_t *valid,
                                 uint64_t *size, uint64_t *allocated, uint64_t *created, uint64_t *accessed,
                                 uint64_t *written)
{
    registrar("io.stat", caller);
    ult.a[0] = os_handle_v(h);
    *attr = 0x9;
    *valid = 0x5;
    *size = 1;
    *allocated = 2;
    *created = 3;
    *accessed = 4;
    *written = 0x123456789ABCDEF0ull;
    return estado_forzado;
}

enum os_status kal42_ipc_io_set_stat(const struct gen_caller *caller, os_handle_t h, uint32_t mask, uint32_t attr,
                                     uint64_t created, uint64_t accessed, uint64_t written)
{
    registrar("io.set_stat", caller);
    ult.a[0] = os_handle_v(h);
    ult.a[1] = mask;
    ult.a[2] = attr;
    ult.a[3] = created ^ accessed ^ written;
    return estado_forzado;
}

enum os_status kal42_ipc_objref_add(const struct gen_caller *caller, os_procid_t proc, os_handle_t h, os_objid_t obj,
                                    uint32_t rights)
{
    registrar("objref.add", caller);
    ult.a[0] = os_procid_v(proc);
    ult.a[1] = os_handle_v(h);
    ult.a[2] = os_objid_v(obj);
    ult.a[3] = rights;
    return estado_forzado;
}

enum os_status kal42_ipc_objref_drop_all(const struct gen_caller *caller, os_procid_t proc)
{
    registrar("objref.drop_all", caller);
    ult.a[0] = os_procid_v(proc);
    return estado_forzado;
}

enum os_status kal42_ipc_console_write(const struct gen_caller *caller, const uint8_t *buf, uint32_t buf_len,
                                       os_size_t *written)
{
    registrar("console.write", caller);
    ult.len = buf_len;
    memcpy(ult.bytes, buf, buf_len < sizeof ult.bytes ? buf_len : sizeof ult.bytes);
    *written = os_size(buf_len);
    return estado_forzado;
}

void os2proc_exit(const struct gen_caller *caller, uint32_t action, uint32_t result)
{
    registrar("os2proc.exit", caller);
    ult.a[0] = action;
    ult.a[1] = result;
}

uint32_t os2proc_flush_all(const struct gen_caller *caller)
{
    registrar("os2proc.flush_all", caller);
    return 0;
}

uint32_t os2mem_alloc(const struct gen_caller *caller, uint32_t size, uint32_t flags, uint32_t *addr)
{
    registrar("os2mem.alloc", caller);
    ult.a[0] = size;
    ult.a[1] = flags;
    *addr = 0x00300000u;
    return apiret_alloc;  /* an APIRET passes through unchanged */
}

uint32_t os2sys_query_cp(const struct gen_caller *caller, uint8_t *cps, uint32_t cps_cap, uint32_t *cps_len,
                         uint32_t *len)
{
    static const uint32_t valores[2] = { 437, 850 };

    registrar("os2sys.query_cp", caller);
    ult.cap = cps_cap;
    memcpy(cps, valores, 8);
    *cps_len = 8;
    *len = 8;
    return 0;
}

/* --- Loopback transport ------------------------------------------------------------ */

static enum gen_server ultimo_servidor;
static int ultimo_demux;  /* value returned by the demultiplexer */

static int demux(const struct gen_msg *req, struct gen_msg *rep)
{
    switch (req->label >> 8) {
    case 2: return gen_os2sys_demux(&badge, req, rep);
    case 3: return gen_os2proc_demux(&badge, req, rep);
    case 4: return gen_almacen_demux(&badge, req, rep);
    case 6: return gen_console_demux(&badge, req, rep);
    case 8: return gen_objects_demux(&badge, req, rep);
    case 9: return gen_io_demux(&badge, req, rep);
    case 10: return gen_objref_demux(&badge, req, rep);
    case 11: return gen_os2mem_demux(&badge, req, rep);
    }
    return -1;
}

static void en_lazo(enum gen_server s, const struct gen_msg *req, struct gen_msg *rep)
{
    ultimo_servidor = s;
    ultimo_demux = demux(req, rep);
}

static void en_lazo_envio(enum gen_server s, const struct gen_msg *msg)
{
    struct gen_msg rep;

    ultimo_servidor = s;
    ultimo_demux = demux(msg, &rep);
}

static void preparar(void)
{
    ft_reiniciar();
    fo_reiniciar();
    ft_responder = en_lazo;
    ft_al_enviar = en_lazo_envio;
    memset(&ult, 0, sizeof ult);
    ultimo_demux = -2;
    ultimo_servidor = 0;
    estado_forzado = OS_OK;
    apiret_alloc = 8;
    n_no_declarados = 0;
    fo_instalar(1, GEN_SERVER_CONSOLE, 1);
}

/* Operation op was called once in srv, with the caller of the badge. */
static void verificar_llamada(const char *op, enum gen_server srv)
{
    CHECK_EQ(ult.n, 1);
    CHECK(ult.op && strcmp(ult.op, op) == 0);
    CHECK_EQ(ult.caller.kind, GEN_KIND_NATIVE);
    CHECK_EQ(ult.caller.pid, 7);
    CHECK_EQ(ult.caller.tid, 3);
    CHECK_EQ(ultimo_servidor, srv);
}

/* --- Types and 64-bit words (D-127) ------------------------------------------- */

static void echo_todos_los_tipos(void)
{
    os_procid_t p2;
    os_objid_t o2;
    uint64_t u2;
    os_offset_t d2;
    os_instant_t t2;
    os_duration_t l2;
    int32_t i2;

    preparar();
    CHECK_EQ(gen_almacen_echo(os_procid_make(0xABCDEF, 0x87654321u), os_objid(0xFEDCBA9876543210ull),
                              0x123456789ABCDEF0ull, os_offset(-5), os_instant(0x0102030405060708ull),
                              os_duration(0xFFFFFFFFFFFFFFFFull), -10, OS_BUSY, &p2, &o2, &u2, &d2, &t2, &l2, &i2),
             OS_OK);
    verificar_llamada("almacen.echo", GEN_SERVER_MEMORY);
    /* One 64-bit word per field, without lo/hi pairs. */
    CHECK_EQ(ft_registros[0].msg.nwords, 8);
    CHECK_EQ(ft_registros[0].msg.w[0], 0x8765432100ABCDEFull);
    CHECK_EQ(ft_registros[0].msg.w[2], 0x123456789ABCDEF0ull);
    CHECK_EQ(ft_registros[0].msg.w[3], 0xFFFFFFFFFFFFFFFBull);   /* offset -5 */
    CHECK_EQ(ft_registros[0].msg.w[6], 0xFFFFFFF6ull);           /* i32 -10 in 32 bits */
    CHECK_EQ(ult.a[0], OS_BUSY);
    CHECK_EQ(os_procid_index(p2), 0xABCDEF);
    CHECK_EQ(os_procid_gen(p2), 0x87654321u);
    CHECK_EQ(os_objid_v(o2), 0xFEDCBA9876543210ull);
    CHECK_EQ(u2, 0x123456789ABCDEF0ull);
    CHECK_EQ(os_offset_v(d2), -5);
    CHECK_EQ(os_instant_v(t2), 0x0102030405060708ull);
    CHECK_EQ(os_duration_v(l2), 0xFFFFFFFFFFFFFFFFull);
    CHECK_EQ(i2, -10);
}

static void reserve_vaddr(void)
{
    os_vaddr_t base = os_vaddr(0);

    preparar();
    CHECK_EQ(gen_almacen_reserve(os_vaddr(0x5000000000ull), os_size(0x3000), 0x3, &base), OS_OK);
    verificar_llamada("almacen.reserve", GEN_SERVER_MEMORY);
    CHECK_EQ(ult.a[0], 0x5000000000ull);
    CHECK_EQ(ult.a[1], 0x3000);
    CHECK_EQ(ult.a[2], 0x3);
    CHECK_EQ(os_vaddr_v(base), 0x5000000000ull);

    /* A declared status goes back to the client unchanged. */
    preparar();
    estado_forzado = OS_ALREADY_EXISTS;
    CHECK_EQ(gen_almacen_reserve(os_vaddr(0), os_size(0x1000), 0, &base), OS_ALREADY_EXISTS);
    CHECK_EQ(n_no_declarados, 0);
}

static void touch_sin_respuesta(void)
{
    preparar();
    gen_almacen_touch(os_vaddr(0x7000));
    verificar_llamada("almacen.touch", GEN_SERVER_MEMORY);
    CHECK_EQ(ult.a[0], 0x7000);
    CHECK_EQ(ft_n_call, 0);
    CHECK_EQ(ultimo_demux, GEN_DEMUX_NO_REPLY);
}

/* --- Statuses (D-128) ----------------------------------------------------------- */

static void estado_no_declarado(void)
{
    /* release only declares INVALID_ADDRESS: NO_MEMORY is a test error. */
    preparar();
    estado_forzado = OS_NO_MEMORY;
    CHECK_EQ(gen_almacen_release(os_vaddr(0x1000)), OS_NO_MEMORY);
    CHECK_EQ(n_no_declarados, 1);
    CHECK_EQ(ultimo_no_declarado, 0x0402u << 16 | OS_NO_MEMORY);

    preparar();
    estado_forzado = OS_INVALID_ADDRESS;
    CHECK_EQ(gen_almacen_release(os_vaddr(0x1000)), OS_INVALID_ADDRESS);
    CHECK_EQ(n_no_declarados, 0);

    /* INTERNAL is not declared either: the operation must not return it. */
    preparar();
    estado_forzado = OS_INTERNAL;
    CHECK_EQ(gen_almacen_release(os_vaddr(0x1000)), OS_INTERNAL);
    CHECK_EQ(n_no_declarados, 1);
}

static void mensaje_mal_formado_core(void)
{
    struct gen_msg req, rep;

    preparar();
    memset(&req, 0, sizeof req);
    req.label = 0x0402;  /* almacen.release expects one word */
    CHECK_EQ(gen_almacen_demux(&badge, &req, &rep), GEN_DEMUX_REPLY);
    CHECK_EQ(rep.w[0], OS_INVALID_ARGUMENT);
    CHECK_EQ(rep.nwords, 1);
    CHECK_EQ(ult.n, 0);

    /* A u32 with high bits is not a u32: malformed. */
    memset(&req, 0, sizeof req);
    req.label = 0x0401;
    req.nwords = 3;
    req.w[2] = 0x100000000ull;
    CHECK_EQ(gen_almacen_demux(&badge, &req, &rep), GEN_DEMUX_REPLY);
    CHECK_EQ(rep.w[0], OS_INVALID_ARGUMENT);
    CHECK_EQ(ult.n, 0);

    /* Likewise a status above 0x7FFFFFFF. */
    memset(&req, 0, sizeof req);
    req.label = 0x0403;
    req.nwords = 8;
    req.w[7] = 0x80000000ull;
    CHECK_EQ(gen_almacen_demux(&badge, &req, &rep), GEN_DEMUX_REPLY);
    CHECK_EQ(rep.w[0], OS_INVALID_ARGUMENT);
    CHECK_EQ(ult.n, 0);

    /* Unknown label: NOT_SUPPORTED. */
    memset(&req, 0, sizeof req);
    req.label = 0x0463;
    CHECK_EQ(gen_almacen_demux(&badge, &req, &rep), GEN_DEMUX_REPLY);
    CHECK_EQ(rep.w[0], OS_NOT_SUPPORTED);
}

static void mensaje_mal_formado_os2(void)
{
    struct gen_msg req, rep;

    /* The os2/ services answer APIRETs, as in S2. */
    preparar();
    memset(&req, 0, sizeof req);
    req.label = 0x0B01;
    CHECK_EQ(gen_os2mem_demux(&badge, &req, &rep), GEN_DEMUX_REPLY);
    CHECK_EQ(rep.w[0], ERROR_INVALID_PARAMETER);
    memset(&req, 0, sizeof req);
    req.label = 0x0B63;
    CHECK_EQ(gen_os2mem_demux(&badge, &req, &rep), GEN_DEMUX_REPLY);
    CHECK_EQ(rep.w[0], ERROR_INVALID_FUNCTION);
    CHECK_EQ(ult.n, 0);
}

/* Malformed replies the client must reject. */
static int modo_roto;

static void responder_roto(enum gen_server s, const struct gen_msg *req, struct gen_msg *rep)
{
    en_lazo(s, req, rep);
    switch (modo_roto) {
    case 0: rep->nwords = 0; break;                     /* the transport did not deliver it */
    case 1: rep->nwords = 1; break;                     /* OK without outputs */
    case 2: rep->w[2] = 0x100000000ull; break;          /* u32 with high bits */
    case 3: rep->w[0] = 0x80000000ull; break;           /* status out of range */
    }
}

static void respuesta_mal_formada(void)
{
    os_handle_t h;
    uint32_t owner = 0, rights = 0, addr = 0;
    int i;

    for (i = 0; i < 4; i++) {
        preparar();
        modo_roto = i;
        ft_responder = responder_roto;
        CHECK_EQ(gen_objects_query(3, &h, &owner, &rights), OS_INTERNAL);
    }
    preparar();
    modo_roto = 0;
    ft_responder = responder_roto;
    CHECK_EQ(gen_os2mem_alloc(4096, 0, &addr), ERROR_INVALID_PARAMETER);
}

/* --- Protocols and routing (D-123, D-125) -------------------------------------- */

static void io_enrutado(void)
{
    os_size_t escritos = os_size(0);
    os_offset_t pos;
    uint32_t clase = 0, flags = 0;

    preparar();
    CHECK_EQ(gen_io_write(1, "abc", 3, &escritos), OS_OK);
    verificar_llamada("io.write", GEN_SERVER_CONSOLE);
    CHECK_EQ(ult.a[0], 0x100000001ull);  /* full handle from the cache */
    CHECK_EQ(ult.len, 3);
    CHECK_EQ(os_size_v(escritos), 3);

    /* Another owner in the cache: the same stub calls disk. */
    preparar();
    fo_instalar(4, GEN_SERVER_DISCO, 9);
    CHECK_EQ(gen_io_seek(4, os_offset(-7), 2, &pos), OS_OK);
    verificar_llamada("io.seek", GEN_SERVER_DISCO);
    CHECK_EQ(ult.a[0], 0x900000004ull);
    CHECK_EQ(ult.a[1], (uint64_t)-7);
    CHECK_EQ(ult.a[2], 2);
    CHECK_EQ(os_offset_v(pos), -8);

    preparar();
    CHECK_EQ(gen_io_query(1, &clase, &flags), OS_OK);
    CHECK_EQ(clase, 2);
    CHECK_EQ(flags, 0x3);

    /* Index without entry: INVALID_HANDLE without transport. */
    preparar();
    CHECK_EQ(gen_io_flush(7), OS_INVALID_HANDLE);
    CHECK_EQ(ft_n, 0);
}

static void io_reintento(void)
{
    preparar();
    estado_forzado = OS_INVALID_HANDLE;
    CHECK_EQ(gen_io_flush(1), OS_INVALID_HANDLE);
    CHECK_EQ(ft_n_call, 2);
    CHECK_EQ(fo_olvidos, 2);
    CHECK_EQ(fo_consultas, 2);
}

static void objref_con_servidor(void)
{
    preparar();
    CHECK_EQ(gen_objref_add(GEN_SERVER_DISCO, os_procid_make(3, 2), os_handle_make(1, 1), os_objid(1), 0xA),
             OS_OK);
    verificar_llamada("objref.add", GEN_SERVER_DISCO);
    CHECK_EQ(ult.a[0], 0x200000003ull);
    CHECK_EQ(ult.a[1], 0x100000001ull);
    CHECK_EQ(ult.a[2], 1);
    CHECK_EQ(ult.a[3], 0xA);
    CHECK_EQ(fo_consultas, 0);  /* no route: the cache is not used */

    preparar();
    estado_forzado = OS_QUOTA_EXCEEDED;
    CHECK_EQ(gen_objref_add(GEN_SERVER_CONSOLE, os_procid_make(3, 2), os_handle_make(1, 1), os_objid(1), 0),
             OS_QUOTA_EXCEEDED);
    CHECK_EQ(ultimo_servidor, GEN_SERVER_CONSOLE);
}

static void objects_close_invalida(void)
{
    os_handle_t h;
    uint32_t owner = 0, rights = 0;

    preparar();
    CHECK_EQ(gen_objects_query(3, &h, &owner, &rights), OS_OK);
    verificar_llamada("objects.query", GEN_SERVER_OBJECTS);
    CHECK_EQ(os_handle_v(h), 0x500000003ull);
    CHECK_EQ(owner, GEN_SERVER_CONSOLE);
    CHECK_EQ(rights, 0xA);

    preparar();
    CHECK_EQ(gen_objects_close(os_handle_make(3, 5)), OS_OK);
    verificar_llamada("objects.close", GEN_SERVER_OBJECTS);
    CHECK_EQ(fo_olvidos, 1);
    CHECK_EQ(fo_ultimo_olvido, 3);

    preparar();
    estado_forzado = OS_INVALID_HANDLE;
    CHECK_EQ(gen_objects_close(os_handle_make(3, 5)), OS_INVALID_HANDLE);
    CHECK_EQ(fo_olvidos, 0);
}

static void implementadores(void)
{
    CHECK_EQ(GEN_IMPLEMENTS_IO, (1u << GEN_SERVER_CONSOLE) | (1u << GEN_SERVER_DISCO));
    CHECK_EQ(GEN_IMPLEMENTS_OBJREF, (1u << GEN_SERVER_CONSOLE) | (1u << GEN_SERVER_DISCO));
    CHECK_EQ(GEN_IMPLEMENTS_IO & (1u << GEN_SERVER_MEMORY), 0);
}

/* --- Callers and deferred reply (Spec S9, R1; D-200, D-201) ------------------------ */

static gen_token_t ficha_tomar;   /* token of the last deferred tomar */

/* n = 1: defers (QUOTA_EXCEEDED if the bank is full); otherwise answers at once. */
enum os_status kal42_ipc_turno_tomar(const struct gen_caller *caller, uint32_t n, uint32_t *valor, os_procid_t *proc)
{
    registrar("turno.tomar", caller);
    ult.a[0] = n;
    if (n == 1) {
        ficha_tomar = gen_turno_tomar_defer(caller);
        return ficha_tomar == 0 ? OS_QUOTA_EXCEEDED : OS_OK;
    }
    *valor = 10 + n;
    *proc = os_procid_make(n, 2);
    return OS_OK;
}

enum os_status kal42_ipc_turno_soltar(const struct gen_caller *caller, uint32_t n)
{
    registrar("turno.soltar", caller);
    ult.a[0] = n;
    return OS_OK;
}

void kal42_ipc_turno_avisar(const struct gen_caller *caller, uint32_t n)
{
    registrar("turno.avisar", caller);
    ult.a[0] = n;
}

/* proclife of memory (the disco one is only compiled). */
enum os_status kal42_ipc_proclife_exit(const struct gen_caller *caller, os_procid_t proc)
{
    registrar("proclife.exit", caller);
    ult.a[0] = os_procid_v(proc);
    return OS_OK;
}

static void pedir(struct gen_msg *req, uint32_t label, uint64_t w0)
{
    memset(req, 0, sizeof *req);
    req->label = label;
    req->nwords = 1;
    req->w[0] = w0;
}

static void callers(void)
{
    const struct gen_caller pers = { GEN_KIND_SERVER, GEN_SERVER_PERS, 0 };
    const struct gen_caller pers_hilo = { GEN_KIND_SERVER, GEN_SERVER_PERS, 1 };
    const struct gen_caller objects = { GEN_KIND_SERVER, GEN_SERVER_OBJECTS, 0 };
    const struct gen_caller proc = { GEN_KIND_SERVER, GEN_SERVER_PROC, 0 };
    const struct gen_caller os2 = { GEN_KIND_OS2, GEN_SERVER_PERS, 0 };
    struct gen_msg req, rep;

    /* Service default: pers only, as a server (tid 0). */
    preparar();
    pedir(&req, 0x1401, 2);
    CHECK_EQ(gen_turno_demux(&pers, &req, &rep), GEN_DEMUX_REPLY);
    CHECK_EQ(rep.w[0], OS_OK);
    CHECK_EQ(rep.w[1], 12);
    CHECK_EQ(rep.w[2], 2ull << 32 | 2);
    CHECK_EQ(ult.n, 1);
    const struct gen_caller *negados[] = { &badge, &pers_hilo, &objects, &proc, &os2 };
    for (unsigned i = 0; i < sizeof negados / sizeof negados[0]; i++) {
        preparar();
        pedir(&req, 0x1401, 2);
        CHECK_EQ(gen_turno_demux(negados[i], &req, &rep), GEN_DEMUX_REPLY);
        CHECK_EQ(rep.w[0], OS_ACCESS_DENIED);
        CHECK_EQ(rep.nwords, 1);
        CHECK_EQ(ult.n, 0);
    }
    /* The check comes before the message: a malformed one is also denied. */
    preparar();
    pedir(&req, 0x1401, 0x100000000ull);
    CHECK_EQ(gen_turno_demux(&badge, &req, &rep), GEN_DEMUX_REPLY);
    CHECK_EQ(rep.w[0], OS_ACCESS_DENIED);

    /* Redefinition per operation: soltar admits pers and objects. */
    preparar();
    pedir(&req, 0x1402, 5);
    CHECK_EQ(gen_turno_demux(&objects, &req, &rep), GEN_DEMUX_REPLY);
    CHECK_EQ(rep.w[0], OS_OK);
    CHECK_EQ(ult.n, 1);
    preparar();
    pedir(&req, 0x1402, 5);
    CHECK_EQ(gen_turno_demux(&proc, &req, &rep), GEN_DEMUX_REPLY);
    CHECK_EQ(rep.w[0], OS_ACCESS_DENIED);
    CHECK_EQ(ult.n, 0);

    /* Without reply: another caller is ignored without calling the operation. */
    preparar();
    pedir(&req, 0x1403, 3);
    CHECK_EQ(gen_turno_demux(&badge, &req, &rep), GEN_DEMUX_NO_REPLY);
    CHECK_EQ(ult.n, 0);
    preparar();
    pedir(&req, 0x1403, 3);
    CHECK_EQ(gen_turno_demux(&pers, &req, &rep), GEN_DEMUX_NO_REPLY);
    CHECK_EQ(ult.n, 1);

    /* Protocol: proclife only from proc, in every implementer. */
    preparar();
    pedir(&req, 0x1501, 9);
    CHECK_EQ(gen_proclife_demux(&proc, &req, &rep), GEN_DEMUX_REPLY);
    CHECK_EQ(rep.w[0], OS_OK);
    CHECK_EQ(ult.a[0], 9);
    preparar();
    pedir(&req, 0x1501, 9);
    CHECK_EQ(gen_proclife_demux(&pers, &req, &rep), GEN_DEMUX_REPLY);
    CHECK_EQ(rep.w[0], OS_ACCESS_DENIED);
    CHECK_EQ(ult.n, 0);
    CHECK_EQ(n_no_declarados, 0);
}

static void respuesta_diferida(void)
{
    const struct gen_caller pers = { GEN_KIND_SERVER, GEN_SERVER_PERS, 0 };
    struct gen_msg req, rep;

    /* The handler defers: the demultiplexer does not answer. */
    preparar();
    ft_ficha_siguiente = 0x0000000300000002ull;
    pedir(&req, 0x1401, 1);
    CHECK_EQ(gen_turno_demux(&pers, &req, &rep), GEN_DEMUX_NO_REPLY);
    CHECK_EQ(ft_n_diferidas, 1);
    CHECK_EQ(ficha_tomar, 0x0000000300000002ull);
    CHECK_EQ(ft_guardado.kind, GEN_KIND_SERVER);
    CHECK_EQ(ft_guardado.pid, GEN_SERVER_PERS);
    CHECK_EQ(ft_n_respuestas_diferidas, 0);
    /* The next request that does not defer answers normally. */
    pedir(&req, 0x1401, 4);
    CHECK_EQ(gen_turno_demux(&pers, &req, &rep), GEN_DEMUX_REPLY);
    CHECK_EQ(rep.w[1], 14);

    /* _reply answers later with the token and every word of the reply. */
    gen_turno_tomar_reply(ficha_tomar, OS_OK, 77, os_procid_make(5, 1));
    CHECK_EQ(ft_n_respuestas_diferidas, 1);
    CHECK_EQ(ft_ficha_respondida, 0x0000000300000002ull);
    CHECK_EQ(ft_respuesta_diferida.label, 0x1401);
    CHECK_EQ(ft_respuesta_diferida.nwords, 3);
    CHECK_EQ(ft_respuesta_diferida.nsegs, 0);
    CHECK_EQ(ft_respuesta_diferida.w[0], OS_OK);
    CHECK_EQ(ft_respuesta_diferida.w[1], 77);
    CHECK_EQ(ft_respuesta_diferida.w[2], 1ull << 32 | 5);
    gen_turno_tomar_reply(9, OS_INTERRUPTED, 0, os_procid(0));
    CHECK_EQ(ft_ficha_respondida, 9);
    CHECK_EQ(ft_respuesta_diferida.w[0], OS_INTERRUPTED);
    CHECK_EQ(ft_respuesta_diferida.nwords, 3);

    /* Bank full: token 0, the handler answers QUOTA_EXCEEDED at once. */
    preparar();
    ft_ficha_siguiente = 0;
    pedir(&req, 0x1401, 1);
    CHECK_EQ(gen_turno_demux(&pers, &req, &rep), GEN_DEMUX_REPLY);
    CHECK_EQ(rep.w[0], OS_QUOTA_EXCEEDED);
    CHECK_EQ(ft_n_diferidas, 0);
    CHECK_EQ(n_no_declarados, 0);
}

static void tabla_proc(void)
{
    CHECK_EQ(GEN_PROC_NBOOT, 2);
    CHECK(strcmp(gen_proc_boot_tasks[0].name, "uno") == 0);
    CHECK_EQ(gen_proc_boot_tasks[1].priority, 90);
    CHECK(gen_proc_boot_tasks[2].name == 0);
    CHECK_EQ(GEN_PROCLIFE_N, 2);
    CHECK_EQ(gen_proclife_order[0], GEN_SERVER_DISCO);
    CHECK_EQ(gen_proclife_order[1], GEN_SERVER_MEMORY);
    CHECK_EQ(gen_proclife_order[2], 0);
    CHECK_EQ(GEN_IMPLEMENTS_PROCLIFE, (1u << GEN_SERVER_MEMORY) | (1u << GEN_SERVER_DISCO));
}

/* --- Unfragmented bytes (D-62) ------------------------------------------------------- */

static void console_440(void)
{
    static uint8_t linea[441];
    os_size_t escritos = os_size(99);

    memset(linea, 'x', sizeof linea);
    preparar();
    ft_max_bytes = GEN_MAX_BYTES;
    CHECK_EQ(gen_console_write(linea, 440, &escritos), OS_OK);
    verificar_llamada("console.write", GEN_SERVER_CONSOLE);
    CHECK_EQ(ult.len, 440);
    CHECK_EQ(os_size_v(escritos), 440);
    CHECK_EQ(ft_n, 1);

    preparar();
    ft_max_bytes = GEN_MAX_BYTES;
    CHECK_EQ(gen_console_write(linea, 441, &escritos), OS_INVALID_ARGUMENT);
    CHECK_EQ(ft_n, 0);
}

/* --- os2/ services --------------------------------------------------------------- */

static void os2_servicios(void)
{
    uint32_t addr = 0, cps[4] = { 0, 0, 0xEEEEEEEEu, 0xEEEEEEEEu }, n = 0, len = 0;

    preparar();
    CHECK_EQ(gen_os2mem_alloc(4096, 0x13, &addr), 8);
    verificar_llamada("os2mem.alloc", GEN_SERVER_PERS);
    CHECK_EQ(n_no_declarados, 0);  /* 8 is declared */
    CHECK_EQ(ult.a[0], 4096);
    CHECK_EQ(ult.a[1], 0x13);
    CHECK_EQ(addr, 0x00300000u);

    /* An undeclared APIRET is a test error (R1 amendment). */
    preparar();
    apiret_alloc = 5;
    CHECK_EQ(gen_os2mem_alloc(4096, 0x13, &addr), 5);
    CHECK_EQ(n_no_declarados, 1);
    CHECK_EQ(ultimo_no_declarado, 0x0B01u << 16 | 5);

    preparar();
    CHECK_EQ(gen_os2sys_query_cp(cps, sizeof cps, &n, &len), 0);
    verificar_llamada("os2sys.query_cp", GEN_SERVER_PERS);
    CHECK_EQ(ult.cap, 16);
    CHECK_EQ(cps[0], 437);
    CHECK_EQ(cps[1], 850);
    CHECK_EQ(cps[2], 0xEEEEEEEEu);
    CHECK_EQ(n, 8);

    preparar();
    gen_os2proc_exit(1, 42);
    verificar_llamada("os2proc.exit", GEN_SERVER_PERS);
    CHECK_EQ(ult.a[1], 42);
    CHECK_EQ(ft_n_call, 0);

    preparar();
    CHECK_EQ(gen_os2proc_flush_all(), 0);
    verificar_llamada("os2proc.flush_all", GEN_SERVER_PERS);
}

int main(void)
{
    PRUEBA(echo_todos_los_tipos);
    PRUEBA(reserve_vaddr);
    PRUEBA(touch_sin_respuesta);
    PRUEBA(estado_no_declarado);
    PRUEBA(mensaje_mal_formado_core);
    PRUEBA(mensaje_mal_formado_os2);
    PRUEBA(respuesta_mal_formada);
    PRUEBA(io_enrutado);
    PRUEBA(io_reintento);
    PRUEBA(objref_con_servidor);
    PRUEBA(objects_close_invalida);
    PRUEBA(implementadores);
    PRUEBA(console_440);
    PRUEBA(os2_servicios);
    PRUEBA(callers);
    PRUEBA(respuesta_diferida);
    PRUEBA(tabla_proc);
    return PRUEBA_FIN();
}
