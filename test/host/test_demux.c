/*
 * Pruebas de los demultiplexores y los stubs cliente generados (Spec S2, R5
 * y R7). El transporte falso entrega cada mensaje del stub cliente al
 * demultiplexor de su servicio, con el llamador que daría el badge (D-13),
 * incluido su tipo (enmienda S3, E3).
 */

#include <string.h>

#include "falso_transporte.h"
#include "gen_console_client.h"
#include "gen_console_demux.h"
#include "gen_errors.h"
#include "gen_handle_client.h"
#include "gen_handle_demux.h"
#include "gen_mem_client.h"
#include "gen_mem_demux.h"
#include "gen_memctl_client.h"
#include "gen_memctl_demux.h"
#include "gen_process_client.h"
#include "gen_process_demux.h"
#include "gen_sysinfo_client.h"
#include "gen_sysinfo_demux.h"
#include "gen_task_client.h"
#include "gen_task_demux.h"
#include "prueba.h"

int prueba_fallas;
int prueba_checks;

static const struct gen_caller badge = { GEN_KIND_OS2, 7, 3 };

/* --- Registro de la última operación que llamó un demultiplexor ------------- */

static struct {
    int n;                      /* llamadas a operaciones */
    const char *op;
    struct gen_caller caller;
    uint32_t a[3];
    int32_t i;
    uint8_t bytes[512];
    uint32_t len, cap;
} ult;

static void registrar(const char *op, const struct gen_caller *c)
{
    ult.n++;
    ult.op = op;
    ult.caller = *c;
}

uint32_t handle_write(const struct gen_caller *caller, uint32_t h, const uint8_t *buf, uint32_t buf_len,
                      uint32_t *written)
{
    registrar("handle.write", caller);
    ult.a[0] = h;
    ult.len = buf_len;
    memcpy(ult.bytes, buf, buf_len < sizeof ult.bytes ? buf_len : sizeof ult.bytes);
    *written = buf_len - 1;
    return 0;
}

uint32_t handle_close(const struct gen_caller *caller, uint32_t h)
{
    registrar("handle.close", caller);
    ult.a[0] = h;
    return 6;
}

uint32_t handle_reset(const struct gen_caller *caller, uint32_t h)
{
    registrar("handle.reset", caller);
    ult.a[0] = h;
    return 0;
}

uint32_t handle_seek(const struct gen_caller *caller, uint32_t h, int32_t offset, uint32_t method,
                     uint32_t *actual)
{
    registrar("handle.seek", caller);
    ult.a[0] = h;
    ult.i = offset;
    ult.a[1] = method;
    *actual = 100;
    return 0;
}

uint32_t handle_query_type(const struct gen_caller *caller, uint32_t h, uint32_t *type, uint32_t *attr)
{
    registrar("handle.query_type", caller);
    ult.a[0] = h;
    *type = 1;
    *attr = 2;
    return 0;
}

uint32_t sysinfo_query_cp(const struct gen_caller *caller, uint8_t *cps, uint32_t cps_cap, uint32_t *cps_len,
                          uint32_t *len)
{
    static const uint32_t valores[2] = { 437, 850 };

    registrar("sysinfo.query_cp", caller);
    ult.cap = cps_cap;
    memcpy(cps, valores, 8);
    *cps_len = 8;
    *len = 8;
    return 0;
}

uint32_t sysinfo_query_sysinfo(const struct gen_caller *caller, uint32_t first, uint32_t last, uint8_t *buf,
                               uint32_t buf_cap, uint32_t *buf_len)
{
    uint32_t i;

    registrar("sysinfo.query_sysinfo", caller);
    ult.a[0] = first;
    ult.a[1] = last;
    ult.cap = buf_cap;
    /* Devuelve más de lo que cabe: el demultiplexor acota a la capacidad. */
    for (i = 0; i < buf_cap; i++)
        buf[i] = (uint8_t)(first + i);
    *buf_len = buf_cap + 100;
    return 0;
}

void process_exit(const struct gen_caller *caller, uint32_t action, uint32_t result)
{
    registrar("process.exit", caller);
    ult.a[0] = action;
    ult.a[1] = result;
}

uint32_t mem_alloc(const struct gen_caller *caller, uint32_t size, uint32_t flags, uint32_t *addr)
{
    registrar("mem.alloc", caller);
    ult.a[0] = size;
    ult.a[1] = flags;
    *addr = 0x00300000u;
    return 0;
}

uint32_t mem_free(const struct gen_caller *caller, uint32_t addr)
{
    registrar("mem.free", caller);
    ult.a[0] = addr;
    return 0;
}

/* Operaciones de process de S4 (D-90). */
uint32_t process_thread_start(const struct gen_caller *caller, uint32_t *eip, uint32_t *esp, uint32_t *tib)
{
    registrar("process.thread_start", caller);
    *eip = 0x10000u;
    *esp = 0x40000u;
    *tib = 0x20000u;
    return 0;
}

uint32_t process_exception(const struct gen_caller *caller, uint32_t kind, uint32_t vector, uint32_t error,
                           uint32_t eip, uint32_t addr, uint32_t eax, uint32_t ebx, uint32_t esp)
{
    registrar("process.exception", caller);
    ult.a[0] = kind;
    ult.a[1] = vector;
    ult.a[2] = error;
    ult.i = (int32_t)(eip ^ addr ^ eax ^ ebx ^ esp);
    return 0;
}

/* Servicio memctl (Spec S5, R2). */
uint32_t memctl_proc_create(const struct gen_caller *caller, uint32_t pid)
{
    registrar("memctl.proc_create", caller);
    ult.a[0] = pid;
    return 0;
}

uint32_t memctl_proc_destroy(const struct gen_caller *caller, uint32_t pid)
{
    registrar("memctl.proc_destroy", caller);
    ult.a[0] = pid;
    return 87;
}

uint32_t memctl_map(const struct gen_caller *caller, uint32_t pid, uint32_t addr, uint32_t size, uint32_t flags)
{
    registrar("memctl.map", caller);
    ult.a[0] = pid;
    ult.a[1] = addr;
    ult.a[2] = size;
    ult.i = (int32_t)flags;
    return 0;
}

uint32_t memctl_load_map(const struct gen_caller *caller, uint32_t pid, uint32_t addr, uint32_t size, uint32_t *off)
{
    registrar("memctl.load_map", caller);
    ult.a[0] = pid;
    ult.a[1] = addr;
    ult.a[2] = size;
    *off = 0x5000u;
    return 0;
}

uint32_t memctl_load_unmap(const struct gen_caller *caller, uint32_t pid)
{
    registrar("memctl.load_unmap", caller);
    ult.a[0] = pid;
    return 0;
}

uint32_t memctl_stats(const struct gen_caller *caller, uint32_t *free_frames, uint32_t *used_frames, uint32_t *procs)
{
    registrar("memctl.stats", caller);
    *free_frames = 1000;
    *used_frames = 33;
    *procs = 1;
    return 0;
}

uint32_t task_ready(const struct gen_caller *caller)
{
    registrar("task.ready", caller);
    return 0;
}

uint32_t task_create(const struct gen_caller *caller, uint32_t kind, const uint8_t *image, uint32_t image_len,
                     uint32_t *pid)
{
    registrar("task.create", caller);
    ult.a[0] = kind;
    ult.len = image_len;
    memcpy(ult.bytes, image, image_len < sizeof ult.bytes ? image_len : sizeof ult.bytes);
    *pid = 12;
    return 0;
}

uint32_t task_create_thread(const struct gen_caller *caller, uint32_t pid, uint32_t tid, uint32_t prio)
{
    registrar("task.create_thread", caller);
    ult.a[0] = pid;
    ult.a[1] = tid;
    ult.a[2] = prio;
    return 0;
}

uint32_t task_start_thread(const struct gen_caller *caller, uint32_t pid, uint32_t tid)
{
    registrar("task.start_thread", caller);
    ult.a[0] = pid;
    ult.a[1] = tid;
    return 0;
}

uint32_t task_quiesce(const struct gen_caller *caller, uint32_t pid)
{
    registrar("task.quiesce", caller);
    ult.a[0] = pid;
    return 0;
}

uint32_t task_destroy(const struct gen_caller *caller, uint32_t pid)
{
    registrar("task.destroy", caller);
    ult.a[0] = pid;
    return 87;
}

uint32_t task_fault_info(const struct gen_caller *caller, uint32_t *pid, uint32_t *tid, uint32_t *type,
                         uint32_t *ip_lo, uint32_t *ip_hi, uint32_t *addr_lo, uint32_t *addr_hi)
{
    registrar("task.fault_info", caller);
    *pid = 12;
    *tid = 1;
    *type = 5;
    *ip_lo = 0x00401234u;
    *ip_hi = 0;
    *addr_lo = 0;
    *addr_hi = 0x10u;
    return 0;
}

uint32_t task_stats(const struct gen_caller *caller, uint32_t *free_lo, uint32_t *free_hi, uint32_t *tasks)
{
    registrar("task.stats", caller);
    *free_lo = 0x89ABCDEFu;
    *free_hi = 1;
    *tasks = 4;
    return 0;
}

/* Servicio console (Spec S7, R1). */
uint32_t console_write(const struct gen_caller *caller, const uint8_t *buf, uint32_t buf_len, uint32_t *written)
{
    registrar("console.write", caller);
    ult.len = buf_len;
    memcpy(ult.bytes, buf, buf_len < sizeof ult.bytes ? buf_len : sizeof ult.bytes);
    *written = buf_len;
    return 0;
}

uint32_t console_query(const struct gen_caller *caller, uint32_t *flags)
{
    registrar("console.query", caller);
    *flags = 0x3;
    return 0;
}

/* --- Transporte en lazo ----------------------------------------------------------- */

static enum gen_server servidor_esperado[8] = {
    0, GEN_SERVER_OS2, GEN_SERVER_OS2, GEN_SERVER_OS2, GEN_SERVER_MEMORY, GEN_SERVER_ROOT, GEN_SERVER_CONSOLE,
    GEN_SERVER_MEMORY,
};
static int ultimo_demux;  /* valor devuelto por el demultiplexor */
static int servidor_ok;

static int demux(const struct gen_msg *req, struct gen_msg *rep)
{
    switch (req->label >> 8) {
    case 1: return gen_handle_demux(&badge, req, rep);
    case 2: return gen_sysinfo_demux(&badge, req, rep);
    case 3: return gen_process_demux(&badge, req, rep);
    case 4: return gen_mem_demux(&badge, req, rep);
    case 5: return gen_task_demux(&badge, req, rep);
    case 6: return gen_console_demux(&badge, req, rep);
    case 7: return gen_memctl_demux(&badge, req, rep);
    }
    return -1;
}

static void en_lazo(enum gen_server s, const struct gen_msg *req, struct gen_msg *rep)
{
    servidor_ok = (req->label >> 8) < 8 && s == servidor_esperado[req->label >> 8];
    ultimo_demux = demux(req, rep);
}

static void en_lazo_envio(enum gen_server s, const struct gen_msg *msg)
{
    struct gen_msg rep;

    servidor_ok = (msg->label >> 8) < 8 && s == servidor_esperado[msg->label >> 8];
    ultimo_demux = demux(msg, &rep);
}

static void preparar(void)
{
    ft_reiniciar();
    ft_responder = en_lazo;
    ft_al_enviar = en_lazo_envio;
    memset(&ult, 0, sizeof ult);
    ultimo_demux = -2;
    servidor_ok = 0;
}

/* La operación op se llamó una vez, con el llamador del badge. */
static void verificar_llamada(const char *op)
{
    CHECK_EQ(ult.n, 1);
    CHECK(ult.op && strcmp(ult.op, op) == 0);
    CHECK_EQ(ult.caller.kind, GEN_KIND_OS2);  /* enmienda S3, E3 */
    CHECK_EQ(ult.caller.pid, 7);
    CHECK_EQ(ult.caller.tid, 3);
    CHECK(servidor_ok);
}

/* --- Pruebas ------------------------------------------------------------------------ */

static void handle_write_ok(void)
{
    uint32_t escritos = 0;

    preparar();
    CHECK_EQ(gen_handle_write(1, "abc", 3, &escritos), 0);
    verificar_llamada("handle.write");
    CHECK_EQ(ult.a[0], 1);
    CHECK_EQ(ult.len, 3);
    CHECK(memcmp(ult.bytes, "abc", 3) == 0);
    CHECK_EQ(escritos, 2);
    CHECK_EQ(ultimo_demux, GEN_DEMUX_REPLY);
}

static void handle_close_ok(void)
{
    preparar();
    CHECK_EQ(gen_handle_close(9), 6);
    verificar_llamada("handle.close");
    CHECK_EQ(ult.a[0], 9);
}

static void handle_reset_ok(void)
{
    preparar();
    CHECK_EQ(gen_handle_reset(4), 0);
    verificar_llamada("handle.reset");
    CHECK_EQ(ult.a[0], 4);
}

static void handle_seek_ok(void)
{
    uint32_t actual = 0;

    preparar();
    CHECK_EQ(gen_handle_seek(2, -10, 1, &actual), 0);
    verificar_llamada("handle.seek");
    CHECK_EQ(ult.a[0], 2);
    CHECK_EQ(ult.i, -10);
    CHECK_EQ(ult.a[1], 1);
    CHECK_EQ(actual, 100);
}

static void handle_query_type_ok(void)
{
    uint32_t tipo = 0, attr = 0;

    preparar();
    CHECK_EQ(gen_handle_query_type(5, &tipo, &attr), 0);
    verificar_llamada("handle.query_type");
    CHECK_EQ(ult.a[0], 5);
    CHECK_EQ(tipo, 1);
    CHECK_EQ(attr, 2);
}

static void sysinfo_query_cp_ok(void)
{
    uint32_t cps[4] = { 0, 0, 0xEEEEEEEEu, 0xEEEEEEEEu }, n = 0, len = 0;

    preparar();
    CHECK_EQ(gen_sysinfo_query_cp(cps, sizeof cps, &n, &len), 0);
    verificar_llamada("sysinfo.query_cp");
    CHECK_EQ(ult.cap, 16);
    CHECK_EQ(cps[0], 437);
    CHECK_EQ(cps[1], 850);
    CHECK_EQ(cps[2], 0xEEEEEEEEu);
    CHECK_EQ(n, 8);
    CHECK_EQ(len, 8);
}

static void sysinfo_query_sysinfo_ok(void)
{
    uint8_t buf[300];
    uint32_t n = 0;

    preparar();
    memset(buf, 0xEE, sizeof buf);
    CHECK_EQ(gen_sysinfo_query_sysinfo(26, 27, buf, sizeof buf, &n), 0);
    verificar_llamada("sysinfo.query_sysinfo");
    CHECK_EQ(ult.a[0], 26);
    CHECK_EQ(ult.a[1], 27);
    CHECK_EQ(ult.cap, 256);   /* max de la IDL */
    CHECK_EQ(n, 256);         /* acotado a la capacidad */
    CHECK_EQ(buf[0], 26);
    CHECK_EQ(buf[255], (uint8_t)(26 + 255));
    CHECK_EQ(buf[256], 0xEE);
}

static void process_exit_ok(void)
{
    preparar();
    gen_process_exit(1, 42);
    verificar_llamada("process.exit");
    CHECK_EQ(ult.a[0], 1);
    CHECK_EQ(ult.a[1], 42);
    CHECK_EQ(ft_n_call, 0);
    CHECK_EQ(ultimo_demux, GEN_DEMUX_NO_REPLY);
}

static void mem_alloc_ok(void)
{
    uint32_t dir = 0;

    preparar();
    CHECK_EQ(gen_mem_alloc(4096, 0x13, &dir), 0);
    verificar_llamada("mem.alloc");
    CHECK_EQ(ult.a[0], 4096);
    CHECK_EQ(ult.a[1], 0x13);
    CHECK_EQ(dir, 0x00300000u);
}

static void mem_free_ok(void)
{
    preparar();
    CHECK_EQ(gen_mem_free(0x00300000u), 0);
    verificar_llamada("mem.free");
    CHECK_EQ(ult.a[0], 0x00300000u);
}

/* process.thread_start y process.exception (Spec S4, R1; D-90). */
static void process_s4_ok(void)
{
    uint32_t eip = 0, esp = 0, tib = 0;

    preparar();
    CHECK_EQ(gen_process_thread_start(&eip, &esp, &tib), 0);
    verificar_llamada("process.thread_start");
    CHECK_EQ(eip, 0x10000u);
    CHECK_EQ(esp, 0x40000u);
    CHECK_EQ(tib, 0x20000u);
    CHECK_EQ(ultimo_demux, GEN_DEMUX_REPLY);

    preparar();
    CHECK_EQ(gen_process_exception(1, 6, 0, 0x10008u, 0x11u, 0x22u, 0x44u, 0x88u), 0);
    verificar_llamada("process.exception");
    CHECK_EQ(ult.a[0], 1);
    CHECK_EQ(ult.a[1], 6);
    CHECK_EQ(ult.a[2], 0);
    CHECK_EQ((uint32_t)ult.i, 0x10008u ^ 0x11u ^ 0x22u ^ 0x44u ^ 0x88u);
    CHECK_EQ(ultimo_demux, GEN_DEMUX_REPLY);
}

/* Servicio memctl (Spec S5, R2): server = "memory", id 7. */
static void memctl_ok(void)
{
    uint32_t off = 0, libres = 0, usados = 0, procs = 0;

    preparar();
    CHECK_EQ(gen_memctl_proc_create(5), 0);
    verificar_llamada("memctl.proc_create");
    CHECK_EQ(ult.a[0], 5);

    preparar();
    CHECK_EQ(gen_memctl_proc_destroy(5), 87);
    verificar_llamada("memctl.proc_destroy");
    CHECK_EQ(ult.a[0], 5);

    preparar();
    CHECK_EQ(gen_memctl_map(5, 0x10000u, 0x3000u, 0x13u), 0);
    verificar_llamada("memctl.map");
    CHECK_EQ(ult.a[0], 5);
    CHECK_EQ(ult.a[1], 0x10000u);
    CHECK_EQ(ult.a[2], 0x3000u);
    CHECK_EQ(ult.i, 0x13);

    preparar();
    CHECK_EQ(gen_memctl_load_map(5, 0x10000u, 0x3000u, &off), 0);
    verificar_llamada("memctl.load_map");
    CHECK_EQ(ult.a[2], 0x3000u);
    CHECK_EQ(off, 0x5000u);

    preparar();
    CHECK_EQ(gen_memctl_load_unmap(5), 0);
    verificar_llamada("memctl.load_unmap");
    CHECK_EQ(ult.a[0], 5);

    preparar();
    CHECK_EQ(gen_memctl_stats(&libres, &usados, &procs), 0);
    verificar_llamada("memctl.stats");
    CHECK_EQ(libres, 1000);
    CHECK_EQ(usados, 33);
    CHECK_EQ(procs, 1);
}

/* Servicio task de la root task (enmienda S3): server = "root". */
static void task_ok(void)
{
    uint32_t pid = 0, tid = 0, tipo = 0, ip_lo = 0, ip_hi = 9, dir_lo = 9, dir_hi = 0, libres_lo = 0,
             libres_hi = 0, tareas = 0;

    preparar();
    CHECK_EQ(gen_task_ready(), 0);
    verificar_llamada("task.ready");

    preparar();
    CHECK_EQ(gen_task_create(2, "s3child", 7, &pid), 0);
    verificar_llamada("task.create");
    CHECK_EQ(ult.a[0], 2);
    CHECK_EQ(ult.len, 7);
    CHECK(memcmp(ult.bytes, "s3child", 7) == 0);
    CHECK_EQ(pid, 12);

    preparar();
    CHECK_EQ(gen_task_create_thread(12, 2, 150), 0);
    verificar_llamada("task.create_thread");
    CHECK_EQ(ult.a[0], 12);
    CHECK_EQ(ult.a[1], 2);
    CHECK_EQ(ult.a[2], 150);

    preparar();
    CHECK_EQ(gen_task_start_thread(12, 1), 0);
    verificar_llamada("task.start_thread");
    CHECK_EQ(ult.a[1], 1);

    preparar();
    CHECK_EQ(gen_task_quiesce(12), 0);
    verificar_llamada("task.quiesce");

    preparar();
    CHECK_EQ(gen_task_destroy(12), 87);
    verificar_llamada("task.destroy");

    preparar();
    CHECK_EQ(gen_task_fault_info(&pid, &tid, &tipo, &ip_lo, &ip_hi, &dir_lo, &dir_hi), 0);
    verificar_llamada("task.fault_info");
    CHECK_EQ(pid, 12);
    CHECK_EQ(tid, 1);
    CHECK_EQ(tipo, 5);
    CHECK_EQ(ip_lo, 0x00401234u);
    CHECK_EQ(ip_hi, 0);
    CHECK_EQ(dir_lo, 0);
    CHECK_EQ(dir_hi, 0x10u);

    preparar();
    CHECK_EQ(gen_task_stats(&libres_lo, &libres_hi, &tareas), 0);
    verificar_llamada("task.stats");
    CHECK_EQ(libres_lo, 0x89ABCDEFu);
    CHECK_EQ(libres_hi, 1);
    CHECK_EQ(tareas, 4);
}

/* Servicio console (Spec S7, R1): write hasta 440 bytes sin fragmentar. */
static void console_ok(void)
{
    static uint8_t linea[441];
    uint32_t escritos = 99, flags = 0;

    preparar();
    CHECK_EQ(gen_console_query(&flags), 0);
    verificar_llamada("console.query");
    CHECK_EQ(flags, 0x3);

    preparar();
    CHECK_EQ(gen_console_write("S7 hola\r\n", 9, &escritos), 0);
    verificar_llamada("console.write");
    CHECK_EQ(ult.len, 9);
    CHECK(memcmp(ult.bytes, "S7 hola\r\n", 9) == 0);
    CHECK_EQ(escritos, 9);
    CHECK_EQ(ultimo_demux, GEN_DEMUX_REPLY);

    preparar();
    escritos = 99;
    CHECK_EQ(gen_console_write("", 0, &escritos), 0);
    verificar_llamada("console.write");
    CHECK_EQ(ult.len, 0);
    CHECK_EQ(escritos, 0);

    /* Con el límite del transporte de seL4 (gen_max_bytes() = 440). */
    memset(linea, 'x', sizeof linea);
    preparar();
    ft_max_bytes = 440;
    CHECK_EQ(gen_console_write(linea, 440, &escritos), 0);
    verificar_llamada("console.write");
    CHECK_EQ(ult.len, 440);
    CHECK_EQ(ft_n, 1);  /* una sola llamada: sin fragment */

    preparar();
    ft_max_bytes = 440;
    CHECK_EQ(gen_console_write(linea, 441, &escritos), ERROR_INVALID_PARAMETER);
    CHECK_EQ(ft_n, 0);
    CHECK_EQ(ult.n, 0);
}

/* Un segmento de más de 440 bytes que llega al servidor se rechaza con 87. */
static void console_mal_formado(void)
{
    static uint8_t datos[441];
    struct gen_msg req, rep;

    preparar();
    memset(&req, 0, sizeof req);
    req.label = 0x0601;
    req.nsegs = 1;
    req.seg[0] = datos;
    req.seg_len[0] = sizeof datos;
    CHECK_EQ(gen_console_demux(&badge, &req, &rep), GEN_DEMUX_REPLY);
    CHECK_EQ(rep.w[0], ERROR_INVALID_PARAMETER);
    CHECK_EQ(ult.n, 0);

    memset(&req, 0, sizeof req);
    req.label = 0x0603;  /* id 3 reservado para la lectura (D-64) */
    CHECK_EQ(gen_console_demux(&badge, &req, &rep), GEN_DEMUX_REPLY);
    CHECK_EQ(rep.w[0], ERROR_INVALID_FUNCTION);
    CHECK_EQ(ult.n, 0);
}

static void etiqueta_desconocida(void)
{
    struct gen_msg req, rep;

    preparar();
    memset(&req, 0, sizeof req);
    req.label = 0x0163;
    CHECK_EQ(gen_handle_demux(&badge, &req, &rep), GEN_DEMUX_REPLY);
    CHECK_EQ(rep.w[0], ERROR_INVALID_FUNCTION);
    CHECK_EQ(ult.n, 0);
}

static void mensaje_mal_formado(void)
{
    struct gen_msg req, rep;

    preparar();
    memset(&req, 0, sizeof req);
    req.label = 0x0102;  /* handle.close espera una palabra */
    CHECK_EQ(gen_handle_demux(&badge, &req, &rep), GEN_DEMUX_REPLY);
    CHECK_EQ(rep.w[0], ERROR_INVALID_PARAMETER);
    CHECK_EQ(ult.n, 0);
}

static void cliente_bytes_demasiado_grandes(void)
{
    static uint8_t grande[65537];
    uint32_t escritos = 0;

    preparar();
    CHECK_EQ(gen_handle_write(1, grande, sizeof grande, &escritos), ERROR_INVALID_PARAMETER);
    CHECK_EQ(ft_n, 0);
}

int main(void)
{
    PRUEBA(handle_write_ok);
    PRUEBA(handle_close_ok);
    PRUEBA(handle_reset_ok);
    PRUEBA(handle_seek_ok);
    PRUEBA(handle_query_type_ok);
    PRUEBA(sysinfo_query_cp_ok);
    PRUEBA(sysinfo_query_sysinfo_ok);
    PRUEBA(process_exit_ok);
    PRUEBA(process_s4_ok);
    PRUEBA(mem_alloc_ok);
    PRUEBA(mem_free_ok);
    PRUEBA(memctl_ok);
    PRUEBA(task_ok);
    PRUEBA(console_ok);
    PRUEBA(console_mal_formado);
    PRUEBA(etiqueta_desconocida);
    PRUEBA(mensaje_mal_formado);
    PRUEBA(cliente_bytes_demasiado_grandes);
    return PRUEBA_FIN();
}
