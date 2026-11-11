/*
 * Console server on COM1 (Spec S7, R4; amendment S8, R5; D-61 to D-65,
 * D-122, D-125). Programs the UART at startup, writes «S7 consola», notifies
 * the root task and serves console (servers and native processes), io (the
 * console object by handle) and objref (objects only). A single thread and
 * one message at a time: every write goes out whole, without interleaving
 * with another (D-63). No byte translation. The references objects registers
 * are kept with lib/objref/ and validate every io operation (D-122).
 */

#include <sel4/sel4.h>

#include "gen_console_demux.h"
#include "gen_cspace.h"
#include "gen_io_demux.h"
#include "gen_objref_demux.h"
#include "gen_proclife_demux.h"
#include "gen_xfer_demux.h"
#include "gen_task_client.h"
#include "objref.h"
#include "kal42_boot.h"
#include "srvloop.h"
#include "uart.h"

/* Neutral properties of console.query (D-60). */
#define FLAG_CARACTERES 0x1u
#define FLAG_SALIDA 0x2u
#define FLAG_ENTRADA 0x4u  /* no input in the MVP (D-64) */

/* Single object: the console (objid 1), with WRITE and QUERY rights. */
#define OBJ_CONSOLA 1u
#define DERECHOS_ADMITIDOS (OBJREF_WRITE | OBJREF_QUERY)
#define CLASE_DISPOSITIVO 2u   /* io.query: character device */
#define MAX_REFS 256u

/* COM1 with the I/O port cap of servers.toml (D-61). */
static const struct uart_dev uart = { GEN_SLOT_IOPORT, UART_COM1 };

static struct objref_ent refs[MAX_REFS];
static uint32_t vigente[GEN_MAX_TASKS];
static struct objref_tabla tabla;

/* Writes n bytes to COM1. Returns those written before the first error. */
static uint32_t escribir(const uint8_t *buf, uint32_t n, seL4_Error *err)
{
    uint32_t i;

    *err = seL4_NoError;
    for (i = 0; i < n; i++) {
        *err = uart_putc(&uart, buf[i]);
        if (*err != seL4_NoError)
            break;
    }
    return i;
}

/* The UART error is logged on COM2 (seL4_DebugPutChar). */
static void registrar_error(const char *donde, seL4_Error err)
{
    kal42_puts("consola: error de seL4 ");
    kal42_put_dec(err);
    kal42_puts(" en ");
    kal42_puts(donde);
    kal42_puts("\n");
}

/* Writes the whole buf; IO_ERROR if the UART fails (S8 decision 22). */
static enum os_status escribir_todo(const uint8_t *buf, uint32_t n, uint32_t *escritos, const char *donde)
{
    seL4_Error err;

    *escritos = escribir(buf, n, &err);
    if (err != seL4_NoError) {
        registrar_error(donde, err);
        return OS_IO_ERROR;
    }
    return OS_OK;
}

/* --- console: servers and native processes (D-125; S8 decision 42) ------------------- */

static int puede_console(const struct gen_caller *c)
{
    return c->kind == GEN_KIND_NATIVE || c->kind == GEN_KIND_SERVER;
}

enum os_status kal42_ipc_console_write(const struct gen_caller *caller, const uint8_t *buf, uint32_t buf_len,
                                       uint32_t *written)
{
    if (!puede_console(caller))
        return OS_ACCESS_DENIED;
    return escribir_todo(buf, buf_len, written, "console.write");
}

enum os_status kal42_ipc_console_query(const struct gen_caller *caller, uint32_t *flags)
{
    if (!puede_console(caller))
        return OS_ACCESS_DENIED;
    *flags = FLAG_CARACTERES | FLAG_SALIDA;
    return OS_OK;
}

enum os_status kal42_ipc_console_stats(const struct gen_caller *caller, uint32_t *n)
{
    if (!puede_console(caller))
        return OS_ACCESS_DENIED;
    *n = tabla.n;
    return OS_OK;
}

/* --- objref: objects only (D-122) ------------------------------------------------------ */

static int es_objects(const struct gen_caller *c)
{
    return c->kind == GEN_KIND_SERVER && c->tid == 0 && c->pid == GEN_SERVER_OBJECTS;
}

enum os_status kal42_ipc_objref_add(const struct gen_caller *caller, os_procid_t proc, os_handle_t h, os_objid_t obj,
                                    uint32_t rights)
{
    enum os_status st;

    if (!es_objects(caller))
        return OS_ACCESS_DENIED;
    if (os_objid_v(obj) != OBJ_CONSOLA)
        return OS_NOT_FOUND;
    if ((rights & ~DERECHOS_ADMITIDOS) != 0)
        return OS_ACCESS_DENIED;
    st = objref_alta(&tabla, proc, h, obj, rights);
    return st == OS_INVALID_ARGUMENT ? OS_ACCESS_DENIED : st;   /* PID out of range: not admitted */
}

enum os_status kal42_ipc_objref_drop(const struct gen_caller *caller, os_procid_t proc, os_handle_t h)
{
    if (es_objects(caller))
        objref_baja(&tabla, proc, h);
    return OS_OK;   /* drop declares no statuses: another caller changes nothing */
}

enum os_status kal42_ipc_objref_drop_all(const struct gen_caller *caller, os_procid_t proc)
{
    if (es_objects(caller))
        objref_baja_total(&tabla, proc);
    return OS_OK;
}

/* Spec S12, R2 (D-256): there is nothing to open here. */
enum os_status kal42_ipc_objref_open(const struct gen_caller *caller, os_procid_t proc, os_handle_t h, uint32_t flags,
                                     uint32_t mode, os_size_t cbfile, const uint8_t *name, uint32_t name_len,
                                     os_objid_t *obj, uint32_t *rights, uint32_t *action)
{
    (void)caller;
    (void)proc;
    (void)h;
    (void)flags;
    (void)mode;
    (void)cbfile;
    (void)name;
    (void)name_len;
    (void)obj;
    (void)rights;
    (void)action;
    return OS_NOT_SUPPORTED;
}

/*
 * --- xfer and proclife (Spec S11, R2; D-223): a single-loop server, with only
 * synchronous operations: receiving the message is the drain (no operation of
 * the caller can still access its window).
 */
enum os_status kal42_ipc_xfer_drain(const struct gen_caller *caller, os_procid_t proc, uint32_t slot)
{
    (void)caller;
    (void)proc;
    (void)slot;
    return OS_OK;
}

enum os_status kal42_ipc_proclife_exit(const struct gen_caller *caller, os_procid_t proc)
{
    (void)caller;
    (void)proc;
    return OS_OK;
}

/* --- io: by handle, validated with the references (D-122) ------------------------------ */

/* The badge gives the PID index; a server has no references. */
static enum os_status validar(const struct gen_caller *c, os_handle_t h, uint32_t derecho)
{
    os_objid_t obj;

    if (c->kind != GEN_KIND_OS2 && c->kind != GEN_KIND_NATIVE)
        return OS_INVALID_HANDLE;
    return objref_validar(&tabla, c->pid, h, derecho, &obj);
}

enum os_status kal42_ipc_io_write(const struct gen_caller *caller, os_handle_t h, const uint8_t *buf, uint32_t buf_len,
                                  os_size_t total, os_size_t chunk_off, os_size_t *written)
{
    enum os_status st = validar(caller, h, OBJREF_WRITE);
    uint32_t n = 0;

    /* Every chunk goes out as it comes: the console has no space to reserve
     * (Spec S12, R1; D-255, 2). */
    (void)total;
    (void)chunk_off;
    if (st != OS_OK)
        return st;
    st = escribir_todo(buf, buf_len, &n, "io.write");
    *written = os_size(n);
    return st;
}

enum os_status kal42_ipc_io_read(const struct gen_caller *caller, os_handle_t h, uint8_t *buf, uint32_t buf_cap,
                                 os_size_t *n)
{
    enum os_status st = validar(caller, h, 0);

    (void)buf;
    (void)buf_cap;
    (void)n;
    /* Keyboard input is milestone 6 (D-141): NOT_SUPPORTED with any right
     * (Spec S12, R1). */
    return st != OS_OK ? st : OS_NOT_SUPPORTED;
}

enum os_status kal42_ipc_io_flush(const struct gen_caller *caller, os_handle_t h)
{
    return validar(caller, h, OBJREF_WRITE);   /* no buffer: nothing to flush */
}

enum os_status kal42_ipc_io_seek(const struct gen_caller *caller, os_handle_t h, os_offset_t off, uint32_t whence,
                                 os_offset_t *pos)
{
    enum os_status st = validar(caller, h, 0);

    (void)off;
    (void)whence;
    (void)pos;
    /* A character device has no position: NOT_SUPPORTED with any right and
     * any whence, also 3 «invalid» (D-173). */
    return st != OS_OK ? st : OS_NOT_SUPPORTED;
}

enum os_status kal42_ipc_io_query(const struct gen_caller *caller, os_handle_t h, uint32_t *class, uint32_t *flags)
{
    enum os_status st = validar(caller, h, OBJREF_QUERY);

    if (st != OS_OK)
        return st;
    *class = CLASE_DISPOSITIVO;
    *flags = FLAG_CARACTERES | FLAG_SALIDA;
    return OS_OK;
}

#ifdef GEN_CHECK_STATUS
/* An undeclared status is a test failure (D-128): «consola: » on COM2. */
void gen_status_undeclared(uint32_t label, uint32_t status)
{
    kal42_puts("consola: estado no declarado etiqueta=");
    kal42_put_hex(label);
    kal42_puts(" estado=");
    kal42_put_dec(status);
    kal42_puts("\n");
}
#endif

static const struct srv_service servicios[] = {
    { 6, gen_console_demux },
    { 9, gen_io_demux },
    { 10, gen_objref_demux },
    { 16, gen_xfer_demux },
    { 13, gen_proclife_demux },
};

int main(void)
{
    static const char saludo[] = "S7 consola\r\n";
    seL4_Error err;

    err = uart_init(&uart);
    if (err != seL4_NoError)
        registrar_error("uart_init", err);
    escribir((const uint8_t *)saludo, sizeof saludo - 1, &err);
    if (err != seL4_NoError)
        registrar_error("saludo", err);
    objref_init(&tabla, refs, MAX_REFS, vigente, GEN_MAX_TASKS);
    gen_task_ready();
    srv_loop(servicios, sizeof servicios / sizeof servicios[0]);
}
