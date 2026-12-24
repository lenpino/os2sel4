/*
 * Creation, startup and termination of an OS/2 process (Spec S6b, R4; D-38,
 * D-40, D-41, D-133, D-150 to D-152, D-155). See os2exec.h and arranque.h.
 */

#include "arranque.h"
#include "epoch.h"
#include "flags.h"
#include "gen_errors.h"
#include "gen_objref_const.h"
#include "os2exec.h"

#define PAGINA 0x1000u
#define KIND_OS2 1u
#define HANDLES_INICIALES 3u    /* 0, 1 and 2 towards the console (D-126), without a parent (D-287, 3) */
#define ORD_THREAD_ENTRY 0xFFF3u   /* DOS_THREAD_ENTRY, exported by DOSCALLS (Spec S10, R7) */
#define ORD_TERM_ENTRY 0xFFF6u     /* DOS_TERM_ENTRY, exported by DOSCALLS (Spec S13, R1) */
#define ORD_XCPT_ENTRY 0xFFF9u     /* DOS_XCPT_ENTRY, exported by DOSCALLS (Spec H7b, R2) */
#define ORD_SIGNAL_ENTRY 0xFFEFu   /* DOS_SIGNAL_ENTRY, exported by DOSCALLS (Spec H10, H10d) */
#define PILA_HILO 8u               /* [top - 8] = pfn, [top - 4] = param (DOS_THREAD_ENTRY) */

static enum os_status fallar(struct os2exec_error *e, enum os_status st, const char *detalle, uint32_t valor)
{
    e->estado = st;
    e->detalle = detalle;
    e->modulo[0] = 0;
    e->valor = valor;
    e->direccion = 0;
    return st;
}

static void poner32(uint8_t *d, uint32_t v)
{
    d[0] = (uint8_t)v;
    d[1] = (uint8_t)(v >> 8);
    d[2] = (uint8_t)(v >> 16);
    d[3] = (uint8_t)(v >> 24);
}

static void poner16(uint8_t *d, uint16_t v)
{
    d[0] = (uint8_t)v;
    d[1] = (uint8_t)(v >> 8);
}

/* Writes n bytes at addr of p through the load window. */
static enum os_status escribir(struct os2exec *x, struct os2exec_proc *p, uint32_t addr, const uint8_t *datos,
                               uint32_t n)
{
    uint32_t ini = addr & ~(PAGINA - 1), fin = (addr + n + PAGINA - 1) & ~(PAGINA - 1), i;
    enum os_status st, st2;
    uint8_t *win;

    if ((st = x->ops->load_map(x->ops->ctx, p->proc, ini, fin - ini, &win)) != OS_OK)
        return st;
    for (i = 0; i < n; i++)
        win[addr - ini + i] = datos[i];
    st2 = x->ops->load_unmap(x->ops->ctx, p->proc);
    return st2;
}

/* Facade object of size bytes in the first hole of the private arena, R and W. */
static enum os_status objeto(struct os2exec_proc *p, uint32_t size, uint32_t *addr, struct os2exec_error *e,
                             const char *detalle)
{
    uint32_t st = os2mem_objeto_hueco(&p->arena, &p->vm, size, PAG_READ | PAG_WRITE, addr);

    if (st == ERROR_NOT_ENOUGH_MEMORY)
        return fallar(e, OS_NO_MEMORY, detalle, size);
    if (st != 0)
        return fallar(e, OS_INTERNAL, detalle, st);
    return OS_OK;
}

/* Real address of the start (EIP) of registry entry mod, or 0. */
static uint32_t entrada_de(const struct os2exec *x, uint32_t mod)
{
    struct lx_ref eip, esp;
    uint32_t base;

    if (lx_start(&x->mod[mod].lx, &eip, &esp) != LX_OK || eip.obj == 0)
        return 0;
    base = os2exec_base_objeto(x, mod, eip.obj);
    return base == 0 || eip.off > 0xFFFFFFFFu - base ? 0 : base + eip.off;
}

/* --- Thread block (D-40, D-41, D-151, D-165) ----------------------------------------------- */

/*
 * Writes the TIB block of h at h->tib, with the stack of h, its TID and its
 * tib2_ulpri, and a new tib_ordinal; the TID written is kept in h->tid_tib.
 */
static enum os_status escribir_tib(struct os2exec *x, struct os2exec_proc *p, struct os2exec_hilo *h)
{
    uint8_t b[OS2EXEC_TIB_BLOQUE] = { 0 };

    poner32(b + 0x00, OS2EXEC_END_OF_CHAIN);   /* tib_pexchain */
    poner32(b + 0x04, h->pila);                /* tib_pstack */
    poner32(b + 0x08, h->tope);                /* tib_pstacklimit */
    poner32(b + 0x0C, h->tib + OS2EXEC_TIB2_OFF);
    poner32(b + 0x10, OS2EXEC_TIB_VERSION);
    poner32(b + 0x14, x->sig_ordinal++);       /* tib_ordinal, unique in the system */
    h->tid_tib = h->tid;
    poner32(b + 0x18, h->tid_tib);             /* tib2_ultid */
    poner32(b + 0x1C, h->ulpri);               /* tib2_ulpri */
    poner32(b + 0x20, OS2EXEC_TIB_VERSION);    /* tib2_version */
    poner16(b + 0x24, 0);                      /* usMCCount */
    poner16(b + 0x26, 0);                      /* fMCForceFlag */
    return escribir(x, p, h->tib, b, sizeof b);
}

/* TIB block of thread 1: the 64 KB reservation that also holds the blocks of the other threads (D-165). */
static enum os_status crear_tib(struct os2exec *x, struct os2exec_proc *p, uint32_t pila, uint32_t tope,
                                struct os2exec_error *e)
{
    struct os2exec_hilo *h = &p->hilos[0];
    enum os_status st;

    if ((st = objeto(p, OS2EXEC_TIB_RESERVA, &p->tib, e, "bloque TIB")) != OS_OK)
        return st;
    /* Spec H6b, R3: the TIB blocks of every thread share this reservation, so
     * it is an object of the process, never retired with one thread. */
    if ((st = os2exec_ldt_agregar(x, p, p->tib, OS2EXEC_TIB_RESERVA, OS2EXEC_LDT_DATOS, 0)) != OS_OK)
        return fallar(e, st, "LDT", p->tib);
    h->tib = p->tib;
    h->pila = pila;
    h->tope = tope;
    if ((st = escribir_tib(x, p, h)) != OS_OK)
        return fallar(e, st, "bloque TIB", 0);
    return OS_OK;
}

/* --- Environment block (D-38, D-152) -------------------------------------------------- */

/* Appends n bytes to b (capacity cap) at *len; returns 0 if they do not fit. */
static int poner(uint8_t *b, uint32_t cap, uint32_t *len, const char *s, uint32_t n)
{
    uint32_t i;

    if (n > cap - *len)
        return 0;
    for (i = 0; i < n; i++)
        b[(*len)++] = (uint8_t)s[i];
    return 1;
}

static uint32_t largo(const char *s)
{
    uint32_t n = 0;

    while (s[n] != 0)
        n++;
    return n;
}

/*
 * entorno\0\0 + ruta\0 + argv0\0args\0\0, with the full path <drive>:\<NAME>
 * (D-288; the drive of the volume of the EXE since Spec H10, H10a). A process of the startup list: the strings of startup_env,
 * argv0 = the name of the entry as invoked (D-169) and no arguments. A child
 * of DosExecPgm (Spec H7, R2; D-290, D-291): the lists of the block, copied
 * as they are (pArg without fabricating argv0; the path after the
 * environment is the resolved one, provisional, Spec H7). Leaves in *linea
 * the offset of argv0.
 */
static int armar_entorno(uint8_t *b, uint32_t cap, const struct os2exec_config *cfg,
                         const struct os2exec_modulo *exe, const char *argv0, size_t argv0_len, uint32_t *len,
                         uint32_t *linea)
{
    static const char ceros[3] = { 0, 0, 0 };
    const char *const *entorno = cfg->entorno;
    char ruta[OS2EXEC_MAX_RUTA];
    uint32_t i, rlen = os2exec_ruta_completa(exe, ruta, sizeof ruta);

    *len = 0;
    if (cfg->lista_entorno != 0) {
        if (!poner(b, cap, len, (const char *)cfg->lista_entorno, cfg->lista_entorno_len))
            return 0;
    } else {
        for (i = 0; entorno != 0 && entorno[i] != 0; i++) {
            if (!poner(b, cap, len, entorno[i], largo(entorno[i])) || !poner(b, cap, len, ceros, 1))
                return 0;
        }
        if (!poner(b, cap, len, ceros, i == 0 ? 2 : 1))
            return 0;
    }
    if (rlen == 0 || !poner(b, cap, len, ruta, rlen) || !poner(b, cap, len, ceros, 1))
        return 0;
    *linea = *len;
    if (cfg->lista_args != 0)
        return poner(b, cap, len, (const char *)cfg->lista_args, cfg->lista_args_len);
    if (argv0_len > cap || !poner(b, cap, len, argv0, (uint32_t)argv0_len) || !poner(b, cap, len, ceros, 1))
        return 0;
    return poner(b, cap, len, ceros, 2);
}

/*
 * Room for the largest block: the lists of a block of DosExecPgm (at most
 * 16 KB, D-290, 5) and the path. Static: the personality is a single loop
 * (D-201) and the block is written before the next request.
 */
static uint8_t bloque_entorno[16384u + OS2EXEC_MAX_RUTA + 8u];

static enum os_status crear_entorno(struct os2exec *x, struct os2exec_proc *p, const struct os2exec_config *cfg,
                                    const char *argv0, size_t argv0_len, uint32_t *linea, struct os2exec_error *e)
{
    uint8_t *b = bloque_entorno;
    uint32_t len, off = 0;
    enum os_status st;

    if (!armar_entorno(b, sizeof bloque_entorno, cfg, &x->mod[p->inst[0].mod], argv0, argv0_len, &len, &off))
        return fallar(e, OS_INVALID_ARGUMENT, "entorno", 0);
    if ((st = objeto(p, len, &p->entorno, e, "bloque de entorno")) != OS_OK)
        return st;
    /* Spec H6b, R3; D-278 (1): the limit is exact to the byte, like a module object. */
    if ((st = os2exec_ldt_agregar(x, p, p->entorno, len, OS2EXEC_LDT_DATOS, 0)) != OS_OK)
        return fallar(e, st, "LDT", p->entorno);
    if ((st = escribir(x, p, p->entorno, b, len)) != OS_OK)
        return fallar(e, st, "bloque de entorno", 0);
    *linea = p->entorno + off;
    return OS_OK;
}

/* --- Startup block (D-150) ------------------------------------------------------------ */

static enum os_status crear_bloque(struct os2exec *x, struct os2exec_proc *p, uint32_t esp, uint32_t linea,
                                   struct os2exec_error *e)
{
    uint8_t b[sizeof(struct os2exec_arranque)] = { 0 };
    uint32_t i, n = 0, exe = p->inst[0].mod, entrada;
    uint8_t dir[4];
    enum os_status st;

    /* Initialization order: the reverse of the load order (p. 10); DLLs with entry only. */
    for (i = p->n; i-- > 1;) {
        uint32_t mod = p->inst[i].mod;

        if ((entrada = entrada_de(x, mod)) == 0)
            continue;
        p->orden[n] = os2exec_hmod(mod);
        poner32(b + offsetof(struct os2exec_arranque, init) + n * 8, p->orden[n]);
        poner32(b + offsetof(struct os2exec_arranque, init) + n * 8 + 4, entrada);
        n++;
    }
    p->n_init = n;
    if ((entrada = entrada_de(x, exe)) == 0)
        return fallar(e, OS_INVALID_ARGUMENT, "entrada del EXE", 0);
    poner32(b + offsetof(struct os2exec_arranque, magia), OS2EXEC_ARR_MAGIA);
    poner32(b + offsetof(struct os2exec_arranque, version), OS2EXEC_ARR_VERSION);
    poner32(b + offsetof(struct os2exec_arranque, n_init), n);
    poner32(b + offsetof(struct os2exec_arranque, exe_hmod), os2exec_hmod(exe));
    poner32(b + offsetof(struct os2exec_arranque, exe_entrada), entrada);
    poner32(b + offsetof(struct os2exec_arranque, exe_esp), esp);
    poner32(b + offsetof(struct os2exec_arranque, entorno), p->entorno);
    poner32(b + offsetof(struct os2exec_arranque, linea), linea);
    if ((st = objeto(p, OS2EXEC_ARR_RESERVA, &p->bloque, e, "bloque de arranque")) != OS_OK)
        return st;
    if ((st = escribir(x, p, p->bloque, b, sizeof b)) != OS_OK)
        return fallar(e, st, "bloque de arranque", 0);
    /* [ESP] = address of the block, just below the top of the stack. */
    poner32(dir, p->bloque);
    if ((st = escribir(x, p, esp - 4, dir, 4)) != OS_OK)
        return fallar(e, st, "pila", esp);
    return OS_OK;
}

/* Stack of the EXE (D-151): object and offset of ESP in the LX header. */
static enum os_status pila_exe(const struct os2exec *x, const struct os2exec_proc *p, uint32_t *base,
                               uint32_t *tope, uint32_t *esp, struct os2exec_error *e)
{
    uint32_t exe = p->inst[0].mod;
    struct lx_ref eip, sp;
    struct lx_object o;

    if (lx_start(&x->mod[exe].lx, &eip, &sp) != LX_OK || lx_object(&x->mod[exe].lx, sp.obj, &o) != LX_OK)
        return fallar(e, OS_INVALID_ARGUMENT, "pila", 0);
    *base = os2exec_base_objeto(x, exe, sp.obj);
    /* ESP inside the committed object, with room for the word of the block. */
    if (sp.off < 4 || sp.off > ((o.vsize + PAGINA - 1) & ~(PAGINA - 1)) || o.vsize > 0xFFFFFFFFu - *base)
        return fallar(e, OS_INVALID_ARGUMENT, "pila", sp.off);
    *tope = *base + o.vsize;
    *esp = *base + sp.off;
    return OS_OK;
}

static int es_doscalls(const struct os2exec_modulo *m)
{
    static const char dos[] = OS2EXEC_DOSCALLS;
    uint32_t i;

    if (m->ruta_len != sizeof dos - 1)
        return 0;
    for (i = 0; i < m->ruta_len; i++) {
        if (m->ruta[i] != dos[i])
            return 0;
    }
    return 1;
}

/* Address of the private entry ord of the DOSCALLS instance of p, or 0. */
static uint32_t entrada_privada(const struct os2exec *x, const struct os2exec_proc *p, uint32_t ord)
{
    struct lx_entry en;
    uint32_t i, base;

    for (i = 0; i < p->n; i++) {
        const struct os2exec_modulo *m = &x->mod[p->inst[i].mod];

        if (!es_doscalls(m))
            continue;
        if (lx_entry(&m->lx, ord, &en) != LX_OK || en.type != LX_ENTRY_32 || en.obj == 0)
            return 0;
        base = os2exec_base_objeto(x, p->inst[i].mod, en.obj);
        return base == 0 ? 0 : base + en.off;
    }
    return 0;
}

/*
 * DOS_TRAMPOLINE: entry 0xFFF2 of the DOSCALLS instance of p; and, since
 * Spec S10 (R7), DOS_THREAD_ENTRY (0xFFF3) for the threads of
 * DosCreateThread, in p->eip_hilo (0 if that DOSCALLS lacks it: then no
 * created thread can start); and, since Spec S13 (R1), DOS_TERM_ENTRY
 * (0xFFF6), the entry of thread 1 for the exit routines, in p->eip_term (0
 * if that DOSCALLS lacks it); and, since Spec H7b (R2), DOS_XCPT_ENTRY
 * (0xFFF9), where the monitor delivers an exception, in p->eip_xcpt (0 if that
 * DOSCALLS lacks it: then no exception is delivered); and, since Spec H10
 * (H10d), DOS_SIGNAL_ENTRY (0xFFEF), where the monitor delivers a signal, in
 * p->eip_signal (0 if that DOSCALLS lacks it: then no signal is delivered).
 */
static enum os_status trampolin(const struct os2exec *x, struct os2exec_proc *p, uint32_t *eip,
                                struct os2exec_error *e)
{
    if ((*eip = entrada_privada(x, p, OS2EXEC_ORD_TRAMPOLINE)) == 0)
        return fallar(e, OS_NOT_FOUND, "DOS_TRAMPOLINE", OS2EXEC_ORD_TRAMPOLINE);
    p->eip_hilo = entrada_privada(x, p, ORD_THREAD_ENTRY);
    p->eip_term = entrada_privada(x, p, ORD_TERM_ENTRY);
    p->eip_xcpt = entrada_privada(x, p, ORD_XCPT_ENTRY);
    p->eip_signal = entrada_privada(x, p, ORD_SIGNAL_ENTRY);
    return OS_OK;
}

/* --- Sequences ------------------------------------------------------------------------ */

enum os_status os2exec_terminar(struct os2exec *x, struct os2exec_proc *p, uint32_t reason, uint32_t code)
{
    const struct os2exec_ops *o = x->ops;
    enum os_status st = o->proc_terminate(o->ctx, p->proc, reason, code);

    if (st == OS_OK)
        os2exec_descargar(x, p);
    else
        p->liberando = 1;   /* entry, instance counters and slot stay (BUG-001) */
    return st;
}

void os2exec_liberar_pendientes(struct os2exec *x)
{
    const struct os2exec_ops *o = x->ops;
    uint32_t i, estado;

    for (i = 0; i < OS2EXEC_MAX_PROCS; i++) {
        struct os2exec_proc *p = &x->procs[i];
        enum os_status st;

        if (!p->vivo || !p->liberando)
            continue;
        estado = 0;
        st = o->proc_query(o->ctx, p->proc, &estado);
        if ((st == OS_OK && estado == OS2EXEC_PROC_EXITED) || st == OS_NOT_FOUND) {
            o->aviso(o->ctx, "os2: liberacion completada pid=", os_procid_index(p->proc));
            os2exec_descargar(x, p);
        } else if (st == OS_OK && estado == OS2EXEC_PROC_RUNNING) {
            o->aviso(o->ctx, "os2: liberacion pendiente con proc RUNNING pid=", os_procid_index(p->proc));
        }
    }
}

_Static_assert(OS2EXEC_INTERNA_R == OS2EXEC_PROT_R, "derechos de internas.h");
_Static_assert(OS2EXEC_INTERNA_RW == (OS2EXEC_PROT_R | OS2EXEC_PROT_W), "derechos de internas.h");

static const struct {
    uint32_t base, paso, tam, prot;
    const char *nombre;
} internas[] = {
#define INTERNA(base, paso, tam, prot, nombre) { base, paso, tam, prot, nombre },
    OS2EXEC_INTERNAS(INTERNA)
#undef INTERNA
};
#define NINTERNAS (sizeof internas / sizeof internas[0])

/* Releases the first n internal regions of TCB index tid, in reverse order. */
static void liberar_internas(struct os2exec *x, struct os2exec_proc *p, uint32_t tid, uint32_t n)
{
    const struct os2exec_ops *o = x->ops;

    while (n-- > 0)
        o->release(o->ctx, p->proc, internas[n].base + tid * internas[n].paso, OS2EXEC_INTERNAL);
}

enum os_status os2exec_reservar_hilo(struct os2exec *x, struct os2exec_proc *p, uint32_t tid,
                                     struct os2exec_error *e)
{
    const struct os2exec_ops *o = x->ops;
    const uint32_t flags = OS2EXEC_INTERNAL | OS2EXEC_EXACT | OS2EXEC_COMMIT;
    enum os_status st;
    uint32_t i;

    /* The list of internas.h, which the minimum of memory also counts (D-211). */
    for (i = 0; i < NINTERNAS; i++) {
        uint32_t dir = internas[i].base + tid * internas[i].paso;

        st = o->reserve(o->ctx, p->proc, dir, internas[i].tam, PAGINA, internas[i].prot, flags);
        if (st != OS_OK) {
            liberar_internas(x, p, tid, i);
            return fallar(e, st, internas[i].nombre, dir);
        }
    }
    return OS_OK;
}

enum os_status os2exec_iniciar_hilo(struct os2exec *x, struct os2exec_proc *p, const struct os2exec_config *cfg,
                                    struct os2exec_error *e)
{
    const struct os2exec_ops *o = x->ops;
    uint32_t i, creada = 0;
    enum os_status st;

    /* GDT and per-thread block of thread 1, reserved by the facade (D-131, D-205). */
    const struct os2exec_hilo *h = &p->hilos[0];

    if ((st = os2exec_reservar_hilo(x, p, h->tcb, e)) != OS_OK)
        return st;
    if (os_procid_v(cfg->padre) != 0) {
        /* Spec H7, R3 (D-287, 3): the handles of the parent, 0 to 2 included. */
        if ((st = o->objects_inherit(o->ctx, cfg->padre, p->proc)) != OS_OK)
            return fallar(e, st, "objects.inherit", 0);
    } else {
        for (i = 0; i < HANDLES_INICIALES; i++) {
            if ((st = o->objects_install(o->ctx, p->proc, i)) != OS_OK)
                return fallar(e, st, "objects.install", i);
        }
    }
    /* Spec S11 (D-221): the transfer window of thread 1, before it starts. */
    if ((st = o->window_create(o->ctx, p->proc, h->tcb, &creada)) != OS_OK)
        return fallar(e, st, "vmctl.window_create", h->tcb);
    if ((st = o->task_create_thread(o->ctx, p->proc, h->tcb, cfg->prioridad)) != OS_OK)
        return fallar(e, st, "task.create_thread", h->tcb);
    if ((st = o->task_start_thread(o->ctx, p->proc, h->tcb)) != OS_OK)
        return fallar(e, st, "task.start_thread", h->tcb);
    return OS_OK;
}

/* Startup blocks of the loaded program (D-150 to D-152, D-169); ruta is the
 * name as invoked. */
static enum os_status preparar_arranque(struct os2exec *x, struct os2exec_proc *p, const struct os2exec_config *cfg,
                                        const char *ruta, size_t len, struct os2exec_error *e)
{
    uint32_t base, tope, esp, linea = 0;
    enum os_status st;

    if ((st = pila_exe(x, p, &base, &tope, &esp, e)) != OS_OK)
        return st;
    if ((st = trampolin(x, p, &p->eip0, e)) != OS_OK)
        return st;
    if ((st = crear_tib(x, p, base, tope, e)) != OS_OK)
        return st;
    if ((st = crear_entorno(x, p, cfg, ruta, len, &linea, e)) != OS_OK)
        return st;
    if ((st = crear_bloque(x, p, esp, linea, e)) != OS_OK)
        return st;
    p->esp0 = esp - 4;
    return OS_OK;
}

static void limpiar_error(struct os2exec_error *e)
{
    e->estado = OS_OK;
    e->detalle = 0;
    e->modulo[0] = 0;
    e->valor = 0;
    e->direccion = 0;
    e->is_exe = 0;
    e->proc = os_procid(0);
}

/*
 * A startup failure before the slot exists (precision of D-198, BUG-001):
 * there is no local entry to keep; a status other than OK goes to COM2 and
 * only proc retries.
 */
static void terminar_sin_entrada(struct os2exec *x, os_procid_t proc)
{
    const struct os2exec_ops *o = x->ops;
    enum os_status st = o->proc_terminate(o->ctx, proc, OS2EXEC_START_FAILED, 0);

    if (st != OS_OK)
        o->aviso(o->ctx, "os2: arranque fallido, proc.terminate estado=", (uint32_t)st);
}

enum os_status os2exec_proc_crear(struct os2exec *x, const struct os2exec_config *cfg, struct os2exec_proc **pp,
                                  struct os2exec_error *e)
{
    const struct os2exec_ops *o = x->ops;
    os_procid_t proc = os_procid(0);
    struct os2exec_proc *p;
    enum os_status st;

    limpiar_error(e);
    if ((st = o->proc_create(o->ctx, KIND_OS2, cfg->imagen, cfg->imagen_len, &proc)) != OS_OK)
        return fallar(e, st, "proc.create", 0);
    /* After proc.create every failure ends the process with START_FAILED (Spec S9). */
    if ((st = o->space_create(o->ctx, proc, KIND_OS2)) != OS_OK) {
        fallar(e, st, "vmctl.space_create", 0);
        terminar_sin_entrada(x, proc);
        return st;
    }
    if ((p = os2exec_proc_nuevo(x, proc)) == 0) {
        fallar(e, OS_QUOTA_EXCEEDED, "procesos", OS2EXEC_MAX_PROCS);
        terminar_sin_entrada(x, proc);
        return OS_QUOTA_EXCEEDED;
    }
    p->hilos[0].prio = cfg->prioridad;   /* the seL4 priority of thread 1, inherited by its threads */
    /* Spec H6b, R3 (D-275): the LDT region, its page 0 and the selector 0x0007. */
    if ((st = os2exec_ldt_crear(x, p, e)) != OS_OK) {
        os2exec_terminar(x, p, OS2EXEC_START_FAILED, 0);
        return st;
    }
    *pp = p;
    return OS_OK;
}

/* --- Modules of a process for files (Spec H7, R1; D-288, D-289) -------------------------- */

/* 1 if the registry entry mod has an instance in p. */
static int tiene_instancia(const struct os2exec_proc *p, int mod)
{
    uint32_t i;

    for (i = 0; i < p->n; i++) {
        if (p->inst[i].mod == mod)
            return 1;
    }
    return 0;
}

uint32_t os2exec_nombre_modulo(const struct os2exec *x, const struct os2exec_proc *p, uint32_t hmod, char *buf,
                               uint32_t cap, uint32_t *len)
{
    int mod = os2exec_mod_de_hmod(x, hmod);
    uint32_t n;

    *len = 0;
    if (mod < 0 || !tiene_instancia(p, mod))
        return ERROR_INVALID_HANDLE;
    /* The drive of its volume (Spec H10, H10a), its directory (H10b), canonical: upper case (D-288). */
    n = cap > 0 ? os2exec_ruta_completa(&x->mod[mod], buf, cap - 1u) : 0;
    if (n == 0)
        return ERROR_BAD_LENGTH;   /* the zero too (ABREEXE, H7 R0) */
    buf[n] = 0;
    *len = n;
    return 0;
}

enum os_status os2exec_crear(struct os2exec *x, const struct os2exec_config *cfg, const char *ruta, size_t len,
                             struct os2exec_proc **pp, struct os2exec_error *e)
{
    struct os2exec_proc *p = 0;
    enum os_status st;

    if ((st = os2exec_proc_crear(x, cfg, &p, e)) != OS_OK)
        return st;
    /* Spec H10, H10b (D-344, 6): «.» of LIBPATH is the current directory of p during the load. */
    p->carga_unidad = cfg->unidad_actual != 0 ? cfg->unidad_actual : 'C';
    p->carga_dir = cfg->dir_actual != 0 ? cfg->dir_actual : "";
    p->carga_dir_len = cfg->dir_actual != 0 && cfg->dir_actual_len <= OS2EXEC_MAX_DIR ? cfg->dir_actual_len : 0;
    /*
     * Spec H10, H10a (D-343, 5, and its precision): the load holds every
     * module on behalf of p before reading it, after proc.create and before
     * the first thread; any failure ends p with START_FAILED, and its
     * proclife.exit frees every hold taken (D-289, 3): one release point.
     */
    st = os2exec_cargar(x, p, ruta, len, e);
    if (st == OS_OK)
        st = preparar_arranque(x, p, cfg, ruta, len, e);
    if (st == OS_OK)
        st = os2exec_iniciar_hilo(x, p, cfg, e);
    p->carga_dir = "";
    p->carga_dir_len = 0;
    if (st != OS_OK) {
        e->proc = p->proc;   /* Spec H7, R2: the PID of a child that ends with TC_HARDERROR (D-203) */
        os2exec_terminar(x, p, OS2EXEC_START_FAILED, 0);
        return st;
    }
    *pp = p;
    return OS_OK;
}

/* --- Startup protocol ------------------------------------------------------------------ */

struct os2exec_hilo *os2exec_hilo_de_tcb(struct os2exec_proc *p, uint32_t tcb)
{
    uint32_t i;

    for (i = 0; i < OS2EXEC_MAX_HILOS; i++) {
        if (p->hilos[i].estado != OS2EXEC_HILO_LIBRE && p->hilos[i].tcb == tcb)
            return &p->hilos[i];
    }
    return 0;
}

enum os_status os2exec_thread_start(struct os2exec_proc *p, uint32_t tid, uint32_t *eip, uint32_t *esp,
                                    uint32_t *tib, uint32_t *pgdir, uint32_t *tlm, uint32_t *env)
{
    struct os2exec_hilo *h = os2exec_hilo_de_tcb(p, tid);

    if (h == 0 || h->estado != OS2EXEC_HILO_ARRANCADO ||
        (h == &p->hilos[0] && p->estado != OS2EXEC_CREADO && !p->en_term))
        return OS_INVALID_ARGUMENT;
    /* (TCB index, OS/2 TID of the TIB) must be the pair of the registry (D-213, B1; D-208). */
    if (h->tid_tib != h->tid)
        return OS_INTERNAL;
    if (h == &p->hilos[0] && p->en_term) {
        /* Restarted for the exit routines (Spec S13, R1): the top of the stack of the EXE. */
        *eip = p->eip_term;
        *esp = p->esp0 + 4;
    } else if (h == &p->hilos[0]) {
        *eip = p->eip0;
        *esp = p->esp0;
        p->estado = OS2EXEC_ARRANCANDO;
    } else {
        if (p->eip_hilo == 0)
            return OS_INTERNAL;
        *eip = p->eip_hilo;
        *esp = h->tope - PILA_HILO;
    }
    *tib = h->tib;
    *pgdir = OS2EXEC_BLOQUE_HILO(tid);
    *tlm = OS2EXEC_TLM;
    *env = p->entorno;   /* one value for the whole process (D-291, 1) */
    h->estado = OS2EXEC_HILO_VIVO;
    return OS_OK;
}

/* --- Threads of DosCreateThread (Spec S10, R7; D-27, D-208) ------------------------------ */

_Static_assert(OS2EXEC_MAX_HILOS * OS2EXEC_TIB_BLOQUE <= PAGINA, "bloques TIB en la primera página del hilo 1");
/*
 * With max_threads <= EPOCH_SLOTS every TCB index has its epoch slot, so the
 * runtime check of os2exec_crear_hilo only guards a later change of the
 * allocation of TCB indexes.
 */
_Static_assert(GEN_MAX_THREADS <= EPOCH_SLOTS, "max_threads sin ranura de épocas");

/* Lowest TID (or TCB index, if tcb) >= 2 that no thread of p uses. */
static uint32_t menor_libre(const struct os2exec_proc *p, int tcb)
{
    uint32_t n, i;

    for (n = 2;; n++) {
        for (i = 0; i < OS2EXEC_MAX_HILOS; i++) {
            const struct os2exec_hilo *h = &p->hilos[i];

            if (h->estado != OS2EXEC_HILO_LIBRE && (tcb ? h->tcb : h->tid) == n)
                break;
        }
        if (i == OS2EXEC_MAX_HILOS)
            return n;
    }
}

/* A failure of the creation: 8 for the memory states, OS2EXEC_HILO_INTERNO for the rest. */
static uint32_t fallo_hilo(struct os2exec_error *e, enum os_status st, const char *detalle, uint32_t valor)
{
    fallar(e, st, detalle, valor);
    return st == OS_NO_MEMORY || st == OS_QUOTA_EXCEEDED ? ERROR_NOT_ENOUGH_MEMORY : OS2EXEC_HILO_INTERNO;
}

uint32_t os2exec_crear_hilo(struct os2exec *x, struct os2exec_proc *p, uint32_t creador, uint32_t pfn,
                            uint32_t param, uint32_t flag, uint32_t cb, uint32_t *tid, struct os2exec_error *e)
{
    const struct os2exec_ops *o = x->ops;
    const struct os2exec_hilo *c = os2exec_hilo_de_tcb(p, creador);
    struct os2exec_hilo *h = 0, n = { 0 };
    uint8_t pila[PILA_HILO];
    uint32_t i, st, creada = 0;
    int listada;
    enum os_status s;

    limpiar_error(e);
    *tid = 0;
    if (c == 0)
        return fallo_hilo(e, OS_INTERNAL, "hilo creador", creador);
    for (i = 0; i < OS2EXEC_MAX_HILOS && h == 0; i++) {
        if (p->hilos[i].estado == OS2EXEC_HILO_LIBRE)
            h = &p->hilos[i];
    }
    if (h == 0)
        return ERROR_MAX_THRDS_REACHED;
    n.tid = menor_libre(p, 0);
    n.tcb = menor_libre(p, 1);
    n.prio = c->prio;
    n.ulpri = c->ulpri;
    n.tib = p->tib + (n.tid - 1) * OS2EXEC_TIB_BLOQUE;
    /* Without an epoch slot the monitor could not run the thread (Spec S10, R5a). */
    if (n.tcb >= EPOCH_SLOTS)
        return fallo_hilo(e, OS_NO_MEMORY, "ranura de épocas", n.tcb);
    /* cbStack = 0 gives 87, as in ArcaOS (precision of D-208 of 1 November 2026). */
    if (cb == 0)
        return ERROR_INVALID_PARAMETER;
    if (cb > 0xFFFFFFFFu - (PAGINA - 1))
        return fallo_hilo(e, OS_NO_MEMORY, "pila", cb);
    cb = (cb + PAGINA - 1) & ~(PAGINA - 1);
    /* Internal regions first (critical reserve), then the stack (quota and rest). */
    if ((s = os2exec_reservar_hilo(x, p, n.tcb, e)) != OS_OK)
        return fallo_hilo(e, s, e->detalle, e->valor);
    st = os2mem_objeto_hueco(&p->arena, &p->vm, cb, PAG_READ | PAG_WRITE, &n.pila);
    if (st != 0) {
        liberar_internas(x, p, n.tcb, NINTERNAS);
        return fallo_hilo(e, st == ERROR_NOT_ENOUGH_MEMORY ? OS_NO_MEMORY : OS_INTERNAL, "pila", cb);
    }
    n.tope = n.pila + cb;
    poner32(pila, pfn);
    poner32(pila + 4, param);
    /* Spec H6b, R3: its stack, listed for the LDT with the thread as owner; undone on a failure. */
    s = p->tib == 0 ? OS_INTERNAL : os2exec_ldt_agregar(x, p, n.pila, cb, OS2EXEC_LDT_DATOS, n.tcb);
    listada = s == OS_OK;
    if (s == OS_OK && (s = escribir_tib(x, p, &n)) == OS_OK && (s = escribir(x, p, n.tope - PILA_HILO, pila, PILA_HILO)) == OS_OK &&
             /* Spec S11 (D-221): the window of the slot; a failure undoes everything. */
             (s = o->window_create(o->ctx, p->proc, n.tcb, &creada)) == OS_OK) {
        s = o->task_create_thread(o->ctx, p->proc, n.tcb, n.prio);
        if (s != OS_OK && creada)
            o->window_destroy(o->ctx, p->proc, n.tcb);
    }
    if (s != OS_OK) {
        if (listada)
            os2exec_ldt_deshacer(p);
        os2mem_objeto_liberar(&p->arena, &p->vm, n.pila);
        liberar_internas(x, p, n.tcb, NINTERNAS);
        return fallo_hilo(e, s, p->tib == 0 ? "bloque TIB" : "task.create_thread", n.tcb);
    }
    n.estado = OS2EXEC_HILO_SUSPENDIDO;
    n.generacion = h->generacion;   /* the slot keeps its generation (D-208, step 3) */
    *h = n;
    *tid = n.tid;
    if ((flag & OS2EXEC_CREATE_SUSPENDED) == 0)
        return os2exec_reanudar_hilo(x, p, n.tid, e);
    return 0;
}

/* --- DosWaitThread (Spec S10, R8; D-209) ---------------------------------------------------- */

/* Registry entry of the live thread tid of p, or 0. */
/*
 * A thread that DosWaitThread can wait for: neither free nor stopped by phase
 * 1 of the termination, which answers as for a thread that ended (Spec S13,
 * R2; provisional, not observed in ArcaOS).
 */
static int esperable(const struct os2exec_hilo *h)
{
    return h->estado != OS2EXEC_HILO_LIBRE && h->estado != OS2EXEC_HILO_DETENIDO;
}

static struct os2exec_hilo *hilo_de_tid(struct os2exec_proc *p, uint32_t tid)
{
    uint32_t i;

    for (i = 0; i < OS2EXEC_MAX_HILOS; i++) {
        if (esperable(&p->hilos[i]) && p->hilos[i].tid == tid)
            return &p->hilos[i];
    }
    return 0;
}

uint32_t os2exec_esperar_hilo(struct os2exec *x, struct os2exec_proc *p, uint32_t tcb, uint32_t tid, uint32_t option,
                              const struct os2exec_diferir *d, struct os2exec_error *e)
{
    struct os2exec_hilo *h = os2exec_hilo_de_tcb(p, tcb);
    uint32_t i, otros = 0;
    uint64_t ficha;

    limpiar_error(e);
    if (h == 0 || h->esperando) {
        fallar(e, OS_INTERNAL, h == 0 ? "hilo que espera" : "segunda espera del hilo", tcb);
        return OS2EXEC_HILO_INTERNO;
    }
    if (option != OS2EXEC_DCWW_WAIT && option != OS2EXEC_DCWW_NOWAIT)
        return ERROR_INVALID_PARAMETER;
    if (tid != 0) {
        if (tid == h->tid || tid == 1 || hilo_de_tid(p, tid) == 0)
            return ERROR_INVALID_THREADID;
    } else {
        /* Any thread: the others besides the caller and thread 1. */
        for (i = 0; i < OS2EXEC_MAX_HILOS; i++) {
            const struct os2exec_hilo *o = &p->hilos[i];

            otros += esperable(o) && o != h && o->tid != 1;
        }
        if (otros == 0)
            return ERROR_INVALID_THREADID;
    }
    if (option == OS2EXEC_DCWW_NOWAIT)
        return ERROR_THREAD_NOT_TERMINATED;
    if ((ficha = d->guardar(d->ctx)) == 0) {
        x->ops->aviso(x->ops->ctx, "os2: banco de esperas lleno pid=", os_procid_index(p->proc));
        return ERROR_NOT_ENOUGH_MEMORY;
    }
    h->esperando = 1;
    h->objetivo = tid;
    h->ficha = ficha;
    return OS2EXEC_ESPERA_DIFERIDA;
}

uint32_t os2exec_hilo_termino(struct os2exec_proc *p, uint32_t tid, struct os2exec_respuesta *r)
{
    uint32_t i, n = 0;

    for (i = 0; i < OS2EXEC_MAX_HILOS; i++) {
        struct os2exec_hilo *h = &p->hilos[i];

        if (h->estado == OS2EXEC_HILO_LIBRE || !h->esperando || h->tid == tid ||
            (h->objetivo != tid && h->objetivo != 0))
            continue;
        r[n].ficha = h->ficha;
        r[n].tid = tid;
        n++;
        h->esperando = 0;
    }
    return n;
}

int os2exec_interrupt_wait_thread(struct os2exec_proc *p, uint32_t tcb, uint64_t *ficha)
{
    struct os2exec_hilo *h = os2exec_hilo_de_tcb(p, tcb);

    if (h == 0 || !h->esperando)
        return 0;
    h->esperando = 0;
    *ficha = h->ficha;
    return 1;
}

uint32_t os2exec_hilo_salir(struct os2exec *x, struct os2exec_proc *p, uint32_t tcb, struct os2exec_respuesta *r,
                            uint64_t *drop, struct os2exec_error *e)
{
    const struct os2exec_ops *o = x->ops;
    struct os2exec_hilo *h = os2exec_hilo_de_tcb(p, tcb);
    uint8_t ceros[OS2EXEC_TIB_BLOQUE] = { 0 };
    enum os_status st;
    uint32_t n;

    limpiar_error(e);
    *drop = 0;
    if (h == 0 || h == &p->hilos[0]) {
        fallar(e, OS_INTERNAL, "hilo que sale", tcb);
        return OS2EXEC_HILO_INTERNO;
    }
    /* (2) The TCB stopped for good; stop_thread answers after that. */
    if ((st = o->task_stop_thread(o->ctx, p->proc, tcb)) != OS_OK) {
        fallar(e, st, "task.stop_thread", tcb);
        return OS2EXEC_HILO_INTERNO;
    }
    /* Spec S11 (D-223): no operation can reach its transfer window before the slot is reused. */
    if ((st = o->xfer_drain(o->ctx, p->proc, tcb)) != OS_OK) {
        fallar(e, st, "xfer.drain", tcb);
        return OS2EXEC_HILO_INTERNO;
    }
    /* (3) Deferred replies, pending operations and identity. */
    n = os2exec_hilo_termino(p, h->tid, r);
    if (h->esperando)
        *drop = h->ficha;
    h->esperando = 0;
    st = o->time_drop(o->ctx, p->proc, tcb);
    if (st != OS_OK && st != OS_NOT_FOUND) {
        fallar(e, st, "time.drop", tcb);
        return OS2EXEC_HILO_INTERNO;
    }
    h->generacion++;
    /* (4) Stack, internal regions and TIB block, only now. */
    if (os2mem_objeto_liberar(&p->arena, &p->vm, h->pila) != 0) {
        fallar(e, OS_INTERNAL, "pila", h->pila);
        return OS2EXEC_HILO_INTERNO;
    }
    liberar_internas(x, p, tcb, NINTERNAS);
    if ((st = escribir(x, p, h->tib, ceros, sizeof ceros)) != OS_OK) {
        fallar(e, st, "bloque TIB", h->tib);
        return OS2EXEC_HILO_INTERNO;
    }
    /* (5) The slot is free. */
    h->estado = OS2EXEC_HILO_LIBRE;
    return n;
}

enum os_status os2exec_detener(struct os2exec *x, struct os2exec_proc *p, uint64_t *f, uint32_t *nf,
                               struct os2exec_error *e)
{
    const struct os2exec_ops *o = x->ops;
    enum os_status st;
    uint32_t k;

    limpiar_error(e);
    *nf = 0;
    /* The other threads first and thread 1 last (D-251, 5). */
    for (k = 1; k <= OS2EXEC_MAX_HILOS; k++) {
        struct os2exec_hilo *h = &p->hilos[k % OS2EXEC_MAX_HILOS];

        if (h->estado == OS2EXEC_HILO_LIBRE || h->estado == OS2EXEC_HILO_DETENIDO)
            continue;
        if ((st = o->task_stop_thread(o->ctx, p->proc, h->tcb)) != OS_OK)
            return fallar(e, st, "task.stop_thread", h->tcb);
        h->estado = OS2EXEC_HILO_DETENIDO;
        if (h->esperando)
            f[(*nf)++] = h->ficha;
        h->esperando = 0;
        st = o->time_drop(o->ctx, p->proc, h->tcb);
        if (st != OS_OK && st != OS_NOT_FOUND)
            return fallar(e, st, "time.drop", h->tcb);
    }
    return OS_OK;
}

enum os_status os2exec_reiniciar_uno(struct os2exec *x, struct os2exec_proc *p, struct os2exec_error *e)
{
    const struct os2exec_ops *o = x->ops;
    struct os2exec_hilo *h = &p->hilos[0];
    enum os_status st;

    limpiar_error(e);
    if (h->estado != OS2EXEC_HILO_DETENIDO || p->eip_term == 0)
        return fallar(e, OS_INTERNAL, "reinicio del hilo 1", h->estado);
    /* D-251, precision of 9 November 2026 (S11): the drain is a barrier before the restart. */
    if ((st = o->xfer_drain(o->ctx, p->proc, h->tcb)) != OS_OK)
        return fallar(e, st, "xfer.drain", h->tcb);
    if ((st = o->epoch_clear(o->ctx, p->proc, h->tcb)) != OS_OK)
        return fallar(e, st, "vmctl.epoch_clear", h->tcb);
    if ((st = o->task_create_thread(o->ctx, p->proc, h->tcb, h->prio)) != OS_OK)
        return fallar(e, st, "task.create_thread", h->tcb);
    h->estado = OS2EXEC_HILO_ARRANCADO;
    p->en_term = 1;
    if ((st = o->task_start_thread(o->ctx, p->proc, h->tcb)) != OS_OK)
        return fallar(e, st, "task.start_thread", h->tcb);
    return OS_OK;
}

uint32_t os2exec_entrada_de_hmod(const struct os2exec *x, uint32_t hmod)
{
    int m = os2exec_mod_de_hmod(x, hmod);

    return m < 0 ? 0 : entrada_de(x, (uint32_t)m);
}

uint32_t os2exec_fichas_proceso(struct os2exec_proc *p, uint64_t *f)
{
    uint32_t i, n = 0;

    for (i = 0; i < OS2EXEC_MAX_HILOS; i++) {
        struct os2exec_hilo *h = &p->hilos[i];

        if (h->estado == OS2EXEC_HILO_LIBRE || !h->esperando)
            continue;
        f[n++] = h->ficha;
        h->esperando = 0;
    }
    return n;
}

uint32_t os2exec_reanudar_hilo(struct os2exec *x, struct os2exec_proc *p, uint32_t tid, struct os2exec_error *e)
{
    const struct os2exec_ops *o = x->ops;
    enum os_status st;
    uint32_t i;

    for (i = 0; i < OS2EXEC_MAX_HILOS; i++) {
        struct os2exec_hilo *h = &p->hilos[i];

        /* A thread stopped by phase 1 answers as one that ended (Spec S13, R3; provisional). */
        if (!esperable(h) || h->tid != tid)
            continue;
        if (h->estado != OS2EXEC_HILO_SUSPENDIDO)
            return ERROR_NOT_FROZEN;
        if ((st = o->task_start_thread(o->ctx, p->proc, h->tcb)) != OS_OK) {
            fallar(e, st, "task.start_thread", h->tcb);
            return OS2EXEC_HILO_INTERNO;
        }
        h->estado = OS2EXEC_HILO_ARRANCADO;
        return 0;
    }
    return ERROR_INVALID_THREADID;
}

/* Instance of p of registry entry mod, or 0. */
static struct os2exec_inst *instancia(struct os2exec_proc *p, uint32_t mod)
{
    uint32_t i;

    for (i = 0; i < p->n; i++) {
        if (p->inst[i].mod == mod)
            return &p->inst[i];
    }
    return 0;
}

enum os_status os2exec_start_fail(struct os2exec *x, struct os2exec_proc *p, uint32_t hmod, uint32_t *mod)
{
    uint32_t i, k;
    int m;

    if (p->estado != OS2EXEC_ARRANCANDO)
        return OS_INVALID_ARGUMENT;
    for (i = 0; i < p->n_init; i++) {
        if (p->orden[i] == hmod)
            break;
    }
    if (i == p->n_init || (m = os2exec_mod_de_hmod(x, hmod)) < 0)
        return OS_INVALID_ARGUMENT;
    /* The modules before hmod are initialized; hmod and the rest are not. */
    for (k = 0; k < p->n_init; k++) {
        struct os2exec_inst *in = instancia(p, (uint32_t)os2exec_mod_de_hmod(x, p->orden[k]));

        if (in != 0)
            in->inicializada = k < i;
    }
    *mod = (uint32_t)m;
    p->llamadas = i + 1;            /* hmod and the ones before it were called (D-250, 7) */
    p->estado = OS2EXEC_INICIADO;   /* no further startup call is valid */
    return OS_OK;
}

enum os_status os2exec_start_done(struct os2exec *x, struct os2exec_proc *p)
{
    uint32_t i;

    (void)x;
    if (p->estado != OS2EXEC_ARRANCANDO)
        return OS_INVALID_ARGUMENT;
    for (i = 0; i < p->n; i++)
        p->inst[i].inicializada = 1;
    p->llamadas = p->n_init;
    p->estado = OS2EXEC_INICIADO;
    if (os2mem_objeto_liberar(&p->arena, &p->vm, p->bloque) != 0)
        return OS_INTERNAL;
    p->bloque = 0;
    return OS_OK;
}

struct os2exec_proc *os2exec_proc_de(struct os2exec *x, uint32_t pid)
{
    uint32_t i;

    for (i = 0; i < OS2EXEC_MAX_PROCS; i++) {
        if (x->procs[i].vivo && os_procid_index(x->procs[i].proc) == pid)
            return &x->procs[i];
    }
    return 0;
}

/* --- Signal exceptions, synchronous part (Spec H7b, R4; D-301, D-304) ------------------------- */

/* bsedos.h and bsexcpt.h (docs/fuentes.md, «Excepciones y señales (Spec H7b, R0)»). */
#define SIG_UNSETFOCUS 0u
#define SIG_SETFOCUS 1u
#define XCPT_SIGNAL_INTR 1u
#define XCPT_SIGNAL_KILLPROC 3u
#define XCPT_SIGNAL_BREAK 4u

uint32_t os2exec_foco_senales(struct os2exec_proc *p, uint32_t flag, uint32_t *veces)
{
    *veces = 0;
    switch (flag) {
    case SIG_UNSETFOCUS:
        if (p->foco_senales == 0)
            return ERROR_ALREADY_RESET;
        p->foco_senales--;
        break;
    case SIG_SETFOCUS:
        if (p->foco_senales == OS2EXEC_FOCO_MAX)
            return ERROR_NESTING_TOO_DEEP;
        p->foco_senales++;
        break;
    default:
        return ERROR_INVALID_FUNCTION;   /* flag 2 is OBS; the rest, INF */
    }
    *veces = p->foco_senales;
    return 0;
}

uint32_t os2exec_confirmar_senal(uint32_t senal)
{
    switch (senal) {
    case XCPT_SIGNAL_INTR:
    case XCPT_SIGNAL_KILLPROC:
    case XCPT_SIGNAL_BREAK:
        return 0;
    default:
        return ERROR_INVALID_SIGNAL_NUMBER;   /* 0, 2, 5 and 0xFFFFFFFF are OBS; the rest, INF */
    }
}
