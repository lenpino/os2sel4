/*
 * Pruebas de los demultiplexores y los stubs cliente generados (Spec S2, R5
 * y R7). El transporte falso entrega cada mensaje del stub cliente al
 * demultiplexor de su servicio, con el llamador que daría el badge (D-13).
 */

#include <string.h>

#include "falso_transporte.h"
#include "gen_errors.h"
#include "gen_handle_client.h"
#include "gen_handle_demux.h"
#include "gen_mem_client.h"
#include "gen_mem_demux.h"
#include "gen_process_client.h"
#include "gen_process_demux.h"
#include "gen_sysinfo_client.h"
#include "gen_sysinfo_demux.h"
#include "prueba.h"

int prueba_fallas;
int prueba_checks;

static const struct gen_caller badge = { 7, 3 };

/* --- Registro de la última operación que llamó un demultiplexor ------------- */

static struct {
    int n;                      /* llamadas a operaciones */
    const char *op;
    struct gen_caller caller;
    uint32_t a[3];
    int32_t i;
    uint8_t bytes[256];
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

/* --- Transporte en lazo ----------------------------------------------------------- */

static enum gen_server servidor_esperado[5] = {
    0, GEN_SERVER_OS2, GEN_SERVER_OS2, GEN_SERVER_OS2, GEN_SERVER_MEMORY,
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
    }
    return -1;
}

static void en_lazo(enum gen_server s, const struct gen_msg *req, struct gen_msg *rep)
{
    servidor_ok = (req->label >> 8) < 5 && s == servidor_esperado[req->label >> 8];
    ultimo_demux = demux(req, rep);
}

static void en_lazo_envio(enum gen_server s, const struct gen_msg *msg)
{
    struct gen_msg rep;

    servidor_ok = (msg->label >> 8) < 5 && s == servidor_esperado[msg->label >> 8];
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
    PRUEBA(mem_alloc_ok);
    PRUEBA(mem_free_ok);
    PRUEBA(etiqueta_desconocida);
    PRUEBA(mensaje_mal_formado);
    PRUEBA(cliente_bytes_demasiado_grandes);
    return PRUEBA_FIN();
}
