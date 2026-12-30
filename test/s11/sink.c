/*
 * Test server sink (Spec S11, R0; D-224). Owner of object 1 of the s11 image,
 * which the personality installs as handle 3 (OS2_HANDLE_SINK): io.write
 * discards the data and returns the length, so the measurements do not depend
 * on the console. It is not part of production.
 *
 * io.seek is its control channel, reachable from the guest as DosSetFilePtr;
 * off selects the action (CTL_*) and the result is returned as the position.
 * The references objects registers are kept with lib/objref/, as in the
 * console (D-122).
 */

#include <sel4/sel4.h>

#include "gen_cspace.h"
#include "gen_io_demux.h"
#include "gen_objref_demux.h"
#include "gen_proclife_demux.h"
#include "gen_sinkctl_demux.h"
#include "gen_xfer_demux.h"
#include "gen_task_client.h"
#include "kal42_boot.h"
#include "objref.h"
#include "srvloop.h"

#define OBJ_SINK 1u
#define MAX_REFS 256u

/* Actions of io.seek (test/s11/README.md). */
#define CTL_RESET 0
#define CTL_ESCRITURAS 1
#define CTL_SUMA 2
#define CTL_SUMA_SI 3
#define CTL_SUMA_NO 4
#define CTL_UNIFORME_SI 5
#define CTL_UNIFORME_NO 6
#define CTL_MEZCLAS 7
#define CTL_DD 8
#define CTL_VENTANA 9   /* the size of a window, GEN_WINDOW_BYTES (D-253, 3) */
#define MARCA_RUTINA 0xDDu   /* the exit routine of SKTERM.DLL */

static struct objref_ent refs[MAX_REFS];
static uint32_t vigente[GEN_MAX_TASKS];
static struct objref_tabla tabla;

static uint32_t posicion;     /* next byte of the read pattern */
static uint32_t escrituras;   /* io.write calls since the last CTL_RESET */
static uint32_t suma;         /* sum of the bytes received, with CTL_SUMA_SI */
static int con_suma, uniforme;
static uint32_t mezclas, dd;   /* requests of mixed bytes and of the exit routine (R4; D-223) */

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
    if (os_objid_v(obj) != OBJ_SINK)
        return OS_NOT_FOUND;
    st = objref_alta(&tabla, proc, h, obj, rights);
    return st == OS_INVALID_ARGUMENT ? OS_ACCESS_DENIED : st;
}

enum os_status kal42_ipc_objref_drop(const struct gen_caller *caller, os_procid_t proc, os_handle_t h)
{
    if (es_objects(caller))
        objref_baja(&tabla, proc, h);
    return OS_OK;
}

enum os_status kal42_ipc_objref_drop_all(const struct gen_caller *caller, os_procid_t proc)
{
    if (es_objects(caller))
        objref_baja_total(&tabla, proc);
    return OS_OK;
}

/* Spec S12, R2 (D-256): there is nothing to open here. */
enum os_status kal42_ipc_objref_open(const struct gen_caller *caller, os_procid_t proc, os_handle_t h, uint32_t flags,
                                     uint32_t mode, os_size_t cbfile, uint32_t refuse_attrs, const uint8_t *name,
                                     uint32_t name_len, os_objid_t *obj, uint32_t *rights, uint32_t *action)
{
    (void)caller;
    (void)proc;
    (void)h;
    (void)flags;
    (void)mode;
    (void)cbfile;
    (void)refuse_attrs;
    (void)name;
    (void)name_len;
    (void)obj;
    (void)rights;
    (void)action;
    return OS_NOT_SUPPORTED;
}

/* Spec H7, R4 (D-295, 1): no object with two ends here. */
enum os_status kal42_ipc_objref_create_pair(const struct gen_caller *caller, os_procid_t proc, os_handle_t h_r,
                                            os_handle_t h_w, os_size_t size, os_objid_t *obj, uint32_t *rights_r,
                                            uint32_t *rights_w)
{
    (void)caller;
    (void)proc;
    (void)h_r;
    (void)h_w;
    (void)size;
    (void)obj;
    (void)rights_r;
    (void)rights_w;
    return OS_NOT_SUPPORTED;
}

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
    uint32_t i;

    (void)total;       /* accepted and not used (Spec S12, R1; D-255, 2) */
    (void)chunk_off;
    if (st != OS_OK)
        return st;
    escrituras++;
    if (con_suma) {
        for (i = 0; i < buf_len; i++)
            suma += buf[i];
    }
    if (uniforme && buf_len > 0) {
        for (i = 1; i < buf_len && buf[i] == buf[0]; i++)
            ;
        if (i < buf_len)
            mezclas++;
        dd += buf[0] == MARCA_RUTINA;
    }
    *written = os_size(buf_len);
    return OS_OK;
}

/*
 * Test read with an output by window (Spec S11, R3; D-224): writes up to
 * buf_cap bytes of the pattern, continuing where the last call stopped (from
 * byte 0 after CTL_RESET); with corte != 0, never past position corte, which
 * tests the short read. The amount is in *n.
 */
enum os_status kal42_ipc_sinkctl_read(const struct gen_caller *caller, uint32_t corte, uint8_t *buf, uint32_t buf_cap,
                                      os_size_t *n)
{
    uint32_t c = buf_cap, i;

    (void)caller;
    if (corte != 0) {
        uint32_t resto = corte > posicion ? corte - posicion : 0;

        if (c > resto)
            c = resto;
    }
    for (i = 0; i < c; i++)
        buf[i] = (uint8_t)((posicion + i) * 13u + 1u);
    posicion += c;
    *n = os_size(c);
    return OS_OK;
}

/* Spec S11, R4 (D-221): 1 if the window of the caller is all zero. */
enum os_status kal42_ipc_sinkctl_cero(const struct gen_caller *caller, uint32_t *es_cero)
{
    const uint8_t *v = (const uint8_t *)GEN_WINDOW_SERVER(caller->pid, caller->tid);
    uint32_t i;

    *es_cero = 1;
    for (i = 0; i < GEN_WINDOW_BYTES; i++) {
        if (v[i] != 0) {
            *es_cero = 0;
            break;
        }
    }
    return OS_OK;
}

enum os_status kal42_ipc_io_read(const struct gen_caller *caller, os_handle_t h, os_size_t total, os_size_t chunk_off,
                                 uint8_t *buf, uint32_t buf_cap, os_size_t *n)
{
    enum os_status st = validar(caller, h, 0);

    (void)total;       /* Spec H7, R4 (D-296, 2): every chunk is answered on its own */
    (void)chunk_off;
    (void)buf;
    (void)buf_cap;
    (void)n;
    /* Its read is sinkctl.read; io.read is not for sink (Spec S12, R1). */
    return st != OS_OK ? st : OS_NOT_SUPPORTED;
}

enum os_status kal42_ipc_io_flush(const struct gen_caller *caller, os_handle_t h)
{
    return validar(caller, h, OBJREF_WRITE);
}

enum os_status kal42_ipc_io_seek(const struct gen_caller *caller, os_handle_t h, os_offset_t off, uint32_t whence,
                                 os_offset_t *pos)
{
    enum os_status st = validar(caller, h, 0);
    uint32_t r = 0;

    (void)whence;
    if (st != OS_OK)
        return st;
    switch (os_offset_v(off)) {
    case CTL_RESET:
        escrituras = 0;
        suma = 0;
        posicion = 0;
        mezclas = dd = 0;
        break;
    case CTL_ESCRITURAS:
        r = escrituras;
        break;
    case CTL_SUMA:
        r = suma;
        break;
    case CTL_SUMA_SI:
        con_suma = 1;
        break;
    case CTL_SUMA_NO:
        con_suma = 0;
        break;
    case CTL_UNIFORME_SI:
        uniforme = 1;
        break;
    case CTL_UNIFORME_NO:
        uniforme = 0;
        break;
    case CTL_MEZCLAS:
        r = mezclas;
        break;
    case CTL_DD:
        r = dd;
        break;
    case CTL_VENTANA:
        r = GEN_WINDOW_BYTES;
        break;
    default:
        return OS_INVALID_ARGUMENT;
    }
    *pos = os_offset((int64_t)r);
    return OS_OK;
}

enum os_status kal42_ipc_io_query(const struct gen_caller *caller, os_handle_t h, uint32_t *class, uint32_t *flags)
{
    enum os_status st = validar(caller, h, OBJREF_QUERY);

    if (st != OS_OK)
        return st;
    *class = 2u;
    *flags = 2u;
    return OS_OK;
}

/* Spec SG, R2 (D-352): the sink has no metadata of a file. */
enum os_status kal42_ipc_io_stat(const struct gen_caller *caller, os_handle_t h, uint32_t *attr, uint32_t *valid,
                                 uint64_t *size, uint64_t *allocated, uint64_t *created, uint64_t *accessed,
                                 uint64_t *written)
{
    enum os_status st = validar(caller, h, 0);

    *attr = *valid = 0;
    *size = *allocated = *created = *accessed = *written = 0;
    return st != OS_OK ? st : OS_NOT_SUPPORTED;
}

enum os_status kal42_ipc_io_set_stat(const struct gen_caller *caller, os_handle_t h, uint32_t mask, uint32_t attr,
                                     uint64_t created, uint64_t accessed, uint64_t written)
{
    enum os_status st = validar(caller, h, 0);

    (void)mask;
    (void)attr;
    (void)created;
    (void)accessed;
    (void)written;
    return st != OS_OK ? st : OS_NOT_SUPPORTED;
}

/* --- xfer and proclife (Spec S11, R2; D-223): the message itself is the drain (a single-loop server). */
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

#ifdef GEN_CHECK_STATUS
/* An undeclared status is a test failure (D-128): «sink: » on COM2. */
void gen_status_undeclared(uint32_t label, uint32_t status)
{
    kal42_puts("sink: estado no declarado etiqueta=");
    kal42_put_hex(label);
    kal42_puts(" estado=");
    kal42_put_dec(status);
    kal42_puts("\n");
}
#endif

static const struct srv_service servicios[] = {
    { 9, gen_io_demux },
    { 10, gen_objref_demux },
    { 16, gen_xfer_demux },
    { 17, gen_sinkctl_demux },
    { 13, gen_proclife_demux },
};

int main(void)
{
    objref_init(&tabla, refs, MAX_REFS, vigente, GEN_MAX_TASKS);
    gen_task_ready();
    srv_loop(servicios, sizeof servicios / sizeof servicios[0]);
}
