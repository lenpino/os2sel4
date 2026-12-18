/*
 * Test personality of the S10A image (Spec S10, R4; D-211; B only):
 * exhaustion of the budgets of memory, with the small ones of
 * test/s10a/servers.toml (critical reserve of 1000 objects, quota of 8 frames
 * per space, slots of the shared rest for 20 frames). The processes are
 * created with os2exec_proc_crear and their threads never start. Since R7 a
 * thread is the real DosCreateThread of lib/os2exec (os2exec_crear_hilo),
 * with CREATE_SUSPENDED, because this personality does not serve
 * os2proc.thread_start, and cbStack = 4096. Its TIB block goes in the TIB
 * page of thread 1 (D-165), which the test reserves with one committed page:
 * the processes of s10a load no EXE.
 *
 *   1 cuota      A commits until its quota: 8 frames, then NO_MEMORY with
 *                cause quota. B creates four threads, whose stacks take its
 *                quota (D-211, 2), and commits until the quota; one more
 *                thread gives 8 with cause quota, and the space_stats of B do
 *                not change. «S10A hilo costo» logs the measured cost of each
 *                thread. With the quota of A exhausted, a new process C is
 *                still created. Verify internal frames after space creation,
 *                LDT reservation and the page-zero commit: 67, 67 and 68.
 *   2 ranuras    C commits until the slots of the shared rest run out: 4
 *                frames, NO_MEMORY with cause slots, with its quota not
 *                exhausted and free frames in the pool. «S10A causa <P>=<c>»
 *                tells the cause of every failure, since the status no longer
 *                does.
 *   3 tres       quota (A, B), slots (C) and critical reserve at once: a
 *                fourth process D commits (NO_MEMORY, slots), fills the
 *                critical reserve with internal pages (NO_MEMORY, COM2
 *                warning of memory), creates a thread (8, cause critical
 *                reserve, with the warning between «S10A hilo de D: intento»
 *                and «S10A hilo de D: NO_MEMORY», and its space_stats
 *                unchanged), commits again (NO_MEMORY, slots) and creates a
 *                process (NO_MEMORY, critical reserve). Then all of them end.
 *   4 alta     one object short fails at the initial LDT commit; two short
 *                fail at the sentinel. Both attempts roll back their space.
 *   5 tablas     one page every 2 MB, committed and released, until the
 *                critical reserve has no room for more tables.
 * At the end the counters of vmctl.stats are back to their initial values:
 * used frames, spaces and free frames plus the retained tables (D-83). The
 * initial values are taken after a process W used the load window once,
 * whose tables stay (global infrastructure).
 * Prints «S10A caso <n> OK» per case and «S10A OK B», or «S10A FALLA <caso>
 * <motivo> <valor>».
 */

#include <sel4/sel4.h>

#include "gen_cspace.h"
#include "gen_errors.h"
#include "gen_task_client.h"
#include "gen_vmctl_client.h"
#include "internas.h"
#include "kal42_boot.h"
#include "flags.h"
#include "os2exec.h"
#include "os2mem.h"
#include "servicios.h"

#define PRIO_MONITOR 100
#define IMAGEN "monitor"
#define PAGINA 0x1000u
#define PROT_R 0x1u
#define PROT_RW 0x3u
#define EXACT 0x1u
#define COMMIT 0x2u
#define INTERNAL 0x4u
#define USUARIO 0x10000000u    /* user pages, far from the arenas of os2exec */
#define RELLENO 0xE0000000u    /* internal pages that fill the critical reserve */
#define MAX_RELLENO 4096u
#define SUELTAS (RELLENO + MAX_RELLENO * PAGINA)   /* internal pages of their own (case 4) */
#define FINAS 100u             /* objects of the critical reserve released one at a time (case 4) */
#define MAPA_FRAMES 64u        /* D-86: page map of a guest space */
#define EPOCA_FRAMES 2u        /* epoch pages of a guest space (Spec S10, R5b) */
#define CENTINELA_FRAMES 1u    /* D-212 */
#define LDT_INICIAL_FRAMES 1u  /* D-278 (5): only page 0 is committed at creation */
#define ESPACIO_INTERNO (MAPA_FRAMES + EPOCA_FRAMES + CENTINELA_FRAMES)
#define PROCESO_INTERNO (ESPACIO_INTERNO + LDT_INICIAL_FRAMES)
#define VENTANA GEN_WINDOW_PAGES /* frames of the transfer window of a thread (Spec S11; D-221) */
#define CUOTA (8u + HILOS_B * VENTANA)  /* frames, test/s10a/servers.toml */
#define RESTO (2u * CUOTA + 4u)  /* frames of the slots of the shared rest */
#define PILA PAGINA            /* cbStack of the threads */
#define HILOS_B 4u             /* threads of B in case 1 */
/*
 * Measured cost of one thread of DosCreateThread with cbStack = 4096 (Spec
 * S10, R7): user frames (its stack), internal frames (internas.h: GDT,
 * directory and table, thread-local frame) and tables of the space. The TIB
 * block shares the TIB page of thread 1.
 */
#define HILO_USUARIO (1u + VENTANA)  /* its stack and its window */
#define HILO_INTERNO 5u
#define HILO_TABLAS 0u

/* Causes of vmctl.space_stats (idl/core/vmctl.toml). */
#define CAUSA_CUOTA 1u
#define CAUSA_RANURAS 3u
#define CAUSA_CRITICA 4u

static struct os2exec x;
static const struct os2exec_config config = { IMAGEN, sizeof IMAGEN - 1, PRIO_MONITOR, 0, 0, 0, 0, 0, { 0 }, 0, 0, 0 };
static unsigned caso_actual;

static void falla(const char *motivo, uint64_t valor) __attribute__((noreturn));
static void falla(const char *motivo, uint64_t valor)
{
    kal42_puts("S10A FALLA ");
    kal42_put_dec(caso_actual);
    kal42_puts(" ");
    kal42_puts(motivo);
    kal42_puts(" ");
    kal42_put_hex(valor);
    kal42_puts("\n");
    kal42_halt();
}

static void exigir(const char *motivo, uint32_t st, uint32_t esperado)
{
    if (st != esperado)
        falla(motivo, st);
}

/* --- Helpers --------------------------------------------------------------------------------- */

static struct os2exec_proc *crear(const char *motivo)
{
    struct os2exec_proc *p = 0;
    struct os2exec_error e;

    exigir(motivo, os2exec_proc_crear(&x, &config, &p, &e), OS_OK);
    return p;
}

static void terminar(struct os2exec_proc *p)
{
    exigir("os2exec_terminar", os2exec_terminar(&x, p, OS2EXEC_FAULT, 0), OS_OK);
}

static enum os_status pagina(struct os2exec_proc *p, uint32_t dir)
{
    os_vaddr_t b = os_vaddr(0);

    return gen_vmctl_reserve(p->proc, os_vaddr(dir), os_size(PAGINA), os_size(PAGINA), PROT_RW, EXACT | COMMIT, &b);
}

static enum os_status interna(struct os2exec_proc *p, uint32_t dir)
{
    os_vaddr_t b = os_vaddr(0);

    return gen_vmctl_reserve(p->proc, os_vaddr(dir), os_size(PAGINA), os_size(PAGINA), PROT_R,
                             INTERNAL | EXACT | COMMIT, &b);
}

/*
 * Fills the critical reserve: one internal reservation of MAX_RELLENO pages
 * at base (a space holds 128 reservations), committed page by page, at most
 * tope pages; returns how many until the first NO_MEMORY.
 */
static uint32_t llenar(struct os2exec_proc *p, uint32_t base, uint32_t tope)
{
    os_vaddr_t b = os_vaddr(0);
    enum os_status st = OS_OK;
    uint32_t n = 0;

    exigir("reserva del relleno", gen_vmctl_reserve(p->proc, os_vaddr(base), os_size(MAX_RELLENO * PAGINA),
                                                    os_size(PAGINA), PROT_R, INTERNAL | EXACT, &b),
           OS_OK);
    while (n < tope &&
           (st = gen_vmctl_commit(p->proc, os_vaddr(base + n * PAGINA), os_size(PAGINA), PROT_R, INTERNAL)) == OS_OK)
        n++;
    if (n < tope)
        exigir("relleno hasta agotar", st, OS_NO_MEMORY);
    return n;
}

/* User pages from USUARIO until the first failure, which must be NO_MEMORY; returns how many. */
static uint32_t comprometer(struct os2exec_proc *p, uint32_t desde)
{
    uint32_t n = 0;
    enum os_status st;

    while ((st = pagina(p, USUARIO + (desde + n) * PAGINA)) == OS_OK)
        n++;
    exigir("commit hasta agotar", st, OS_NO_MEMORY);
    return n;
}

struct cuenta {
    uint32_t usuario, interno, tablas, causa, retirados, recuperados;
};

/* Accounts of space_stats that a failed creation must leave as they were. */
static int iguales(const struct cuenta *a, const struct cuenta *b)
{
    return a->usuario == b->usuario && a->interno == b->interno && a->tablas == b->tablas;
}

static enum os_status leer_cuenta(os_procid_t proc, struct cuenta *c)
{
    return gen_vmctl_space_stats(proc, &c->usuario, &c->interno, &c->tablas, &c->causa,
                                 &c->retirados, &c->recuperados);
}

static struct cuenta cuenta(struct os2exec_proc *p)
{
    struct cuenta c;

    exigir("vmctl.space_stats", leer_cuenta(p->proc, &c), OS_OK);
    return c;
}

enum fase_alta { ALTA_INICIAL, ALTA_ESPACIO, ALTA_RESERVA_LDT, ALTA_COMMIT_LDT };

struct alta {
    enum fase_alta fase;
    enum os_status estado;
    os_procid_t proc;
};

/* Test callbacks delegate first and then read counters for the selected creation. */
static struct alta *alta_en_prueba;

static void medir_alta(enum fase_alta anterior, enum fase_alta fase, os_procid_t proc, enum os_status estado)
{
    struct cuenta c;
    uint32_t internos = ESPACIO_INTERNO;

    if (alta_en_prueba == 0)
        return;
    if (alta_en_prueba->fase != anterior ||
        (anterior != ALTA_INICIAL &&
         (alta_en_prueba->estado != OS_OK || os_procid_v(alta_en_prueba->proc) != os_procid_v(proc))))
        falla("secuencia de creación del espacio y de la LDT", fase);
    *alta_en_prueba = (struct alta){ fase, estado, proc };
    if (fase == ALTA_ESPACIO && estado != OS_OK)
        return;
    if (fase == ALTA_COMMIT_LDT && estado == OS_OK)
        internos += LDT_INICIAL_FRAMES;
    exigir("vmctl.space_stats durante el alta", leer_cuenta(proc, &c), OS_OK);
    if (c.usuario != 0 || c.interno != internos || c.retirados != 0)
        falla("contabilidad por etapa del alta", (uint64_t)c.interno << 32 | c.usuario);
    if (caso_actual == 1) {
        kal42_puts("S10A alta C etapa=");
        kal42_put_dec(fase);
        kal42_puts(" internos=");
        kal42_put_dec(c.interno);
        kal42_puts(" usuario=");
        kal42_put_dec(c.usuario);
        kal42_puts("\n");
    }
    if (fase == ALTA_COMMIT_LDT && estado == OS_NO_MEMORY)
        exigir("causa del compromiso de la LDT", c.causa, CAUSA_CRITICA);
}

static enum os_status medir_espacio(void *ctx, os_procid_t proc, uint32_t kind)
{
    enum os_status st = os2exec_ops_sel4.space_create(ctx, proc, kind);

    medir_alta(ALTA_INICIAL, ALTA_ESPACIO, proc, st);
    return st;
}

static enum os_status medir_reserva(void *ctx, os_procid_t proc, uint64_t addr, uint64_t size, uint64_t align,
                                    uint32_t prot, uint32_t flags)
{
    enum os_status st;

    if (alta_en_prueba != 0 &&
        (addr != OS2EXEC_LDT_BASE || size != OS2EXEC_LDT_TAM || flags != (INTERNAL | EXACT) || prot != PROT_R))
        falla("reserva inicial de la LDT", addr);
    st = os2exec_ops_sel4.reserve(ctx, proc, addr, size, align, prot, flags);

    medir_alta(ALTA_ESPACIO, ALTA_RESERVA_LDT, proc, st);
    return st;
}

static enum os_status medir_commit(void *ctx, os_procid_t proc, uint64_t addr, uint64_t size, uint32_t prot,
                                   uint32_t flags)
{
    enum os_status st;

    if (alta_en_prueba != 0 &&
        (addr != OS2EXEC_LDT_BASE || size != PAGINA || flags != INTERNAL || prot != PROT_R))
        falla("compromiso inicial de la LDT", addr);
    st = os2exec_ops_sel4.commit(ctx, proc, addr, size, prot, flags);

    medir_alta(ALTA_RESERVA_LDT, ALTA_COMMIT_LDT, proc, st);
    return st;
}

static const char *nombre_causa(uint32_t c)
{
    static const char *const nombres[] = { "ninguna", "cuota", "resto", "ranuras", "critica", "critica_ranuras",
                                           "capacidad" };

    return c < sizeof nombres / sizeof nombres[0] ? nombres[c] : "?";
}

/* «S10A causa <nombre>=<causa>»: the cause of the last NO_MEMORY of p (COM2). */
static void informar_causa(const char *nombre, struct os2exec_proc *p, uint32_t esperada)
{
    struct cuenta c = cuenta(p);

    kal42_puts("S10A causa ");
    kal42_puts(nombre);
    kal42_puts("=");
    kal42_puts(nombre_causa(c.causa));
    kal42_puts("\n");
    if (c.causa != esperada)
        falla("causa del último NO_MEMORY", c.causa);
}

/* TIB page of thread 1 (D-165), where DosCreateThread writes the TIB blocks: one committed page. */
static void pagina_tib(struct os2exec_proc *p)
{
    exigir("página TIB", os2mem_objeto_hueco(&p->arena, &p->vm, PAGINA, PAG_READ | PAG_WRITE, &p->tib), 0);
}

/* DosCreateThread of thread 1 of p, suspended (lib/os2exec). */
static uint32_t hilo(struct os2exec_proc *p, uint32_t *tid)
{
    struct os2exec_error e;

    return os2exec_crear_hilo(&x, p, 1, 0, 0, OS2EXEC_CREATE_SUSPENDED, PILA, tid, &e);
}

/*
 * A DosCreateThread that must fail with 8 and leave the accounts of p as they
 * were. The frames released by the rollback stay retired until memory
 * evaluates (E): the commit of one user page in an existing region, which
 * must fail with NO_MEMORY too, makes it evaluate before the second count.
 */
static void hilo_sin_memoria(const char *nombre, struct os2exec_proc *p, uint32_t causa, uint32_t dir)
{
    struct cuenta antes = cuenta(p), despues;
    uint32_t tid = 0;

    exigir("DosCreateThread sin memoria", hilo(p, &tid), ERROR_NOT_ENOUGH_MEMORY);
    informar_causa(nombre, p, causa);
    exigir("evaluación de (E)", pagina(p, dir), OS_NO_MEMORY);
    despues = cuenta(p);
    if (!iguales(&antes, &despues))
        falla("space_stats tras el fallo de DosCreateThread", (uint64_t)despues.interno << 32 | despues.usuario);
}

struct contadores {
    uint64_t libres, usados, libres_y_retenidas, activas;
    uint32_t espacios;
};

static struct contadores contar(void)
{
    struct contadores c;
    uint8_t t[60];
    uint32_t n = 0, i;

    exigir("vmctl.stats", gen_vmctl_stats(&c.libres, &c.usados, &c.espacios, t, sizeof t, &n), OS_OK);
    c.libres_y_retenidas = c.libres;
    c.activas = 0;
    for (i = 0; i + 12 <= n; i += 12) {
        c.activas += (uint32_t)t[i] | (uint32_t)t[i + 1] << 8 | (uint32_t)t[i + 2] << 16 | (uint32_t)t[i + 3] << 24;
        c.libres_y_retenidas += (uint32_t)t[i + 4] | (uint32_t)t[i + 5] << 8 | (uint32_t)t[i + 6] << 16 |
                                (uint32_t)t[i + 7] << 24;
    }
    return c;
}

static void sin_espacio(os_procid_t proc)
{
    struct cuenta ignorada;

    exigir("espacio destruido", leer_cuenta(proc, &ignorada), OS_NOT_FOUND);
}

static void terminar_c(struct os2exec_proc *p)
{
    os_procid_t proc = p->proc;
    struct cuenta cargo = cuenta(p);
    struct contadores antes = contar(), despues;
    uint64_t devueltos = (uint64_t)cargo.interno + cargo.usuario;

    if (cargo.interno != PROCESO_INTERNO || cargo.retirados != 0)
        falla("cargo de C antes de destruir", cargo.interno);
    terminar(p);
    sin_espacio(proc);
    despues = contar();
    if (despues.usados + devueltos != antes.usados || despues.espacios + 1 != antes.espacios ||
        despues.activas + cargo.tablas != antes.activas ||
        despues.libres_y_retenidas != antes.libres_y_retenidas + devueltos + cargo.tablas)
        falla("devolución de frames y tablas de C", despues.usados);
    kal42_puts("S10A liberar C usados=");
    kal42_put_dec(antes.usados);
    kal42_puts("/");
    kal42_put_dec(despues.usados);
    kal42_puts(" espacios=");
    kal42_put_dec(antes.espacios);
    kal42_puts("/");
    kal42_put_dec(despues.espacios);
    kal42_puts(" internos=");
    kal42_put_dec(cargo.interno);
    kal42_puts(" usuario=");
    kal42_put_dec(cargo.usuario);
    kal42_puts(" tablas=");
    kal42_put_dec(cargo.tablas);
    kal42_puts(" activas=");
    kal42_put_dec(antes.activas);
    kal42_puts("/");
    kal42_put_dec(despues.activas);
    kal42_puts(" libres_y_retenidas=");
    kal42_put_dec(antes.libres_y_retenidas);
    kal42_puts("/");
    kal42_put_dec(despues.libres_y_retenidas);
    kal42_puts("\n");
}

static void alta_sin_reserva(enum fase_alta esperada)
{
    struct alta alta = {0};
    struct os2exec_proc *p = 0;
    struct os2exec_error e;
    struct contadores antes = contar(), despues;
    enum os_status st;

    alta_en_prueba = &alta;
    st = os2exec_proc_crear(&x, &config, &p, &e);
    alta_en_prueba = 0;
    exigir("creación sin reserva crítica", st, OS_NO_MEMORY);
    if (p != 0 || alta.fase != esperada || alta.estado != OS_NO_MEMORY)
        falla("etapa de agotamiento de la creación", alta.fase);
    if (esperada == ALTA_COMMIT_LDT && e.valor != OS2EXEC_LDT_BASE)
        falla("dirección de la página LDT agotada", e.valor);
    sin_espacio(alta.proc);
    despues = contar();
    if (despues.usados != antes.usados || despues.espacios != antes.espacios ||
        despues.activas != antes.activas || despues.libres_y_retenidas != antes.libres_y_retenidas)
        falla("rollback de la creación sin reserva", despues.usados);
}

static void caso_ok(unsigned n)
{
    kal42_puts("S10A caso ");
    kal42_put_dec(n);
    kal42_puts(" OK\n");
}

/* --- Cases ------------------------------------------------------------------------------------------ */

static struct os2exec_proc *a, *b, *c;

static void caso_1(void)
{
    struct alta alta = {0};
    struct cuenta k, antes;
    uint32_t tid, n, i, quedan;

    caso_actual = 1;
    a = crear("crear A");
    if ((n = comprometer(a, 0)) != CUOTA)
        falla("frames de A dentro de la cuota", n);
    informar_causa("A", a, CAUSA_CUOTA);
    b = crear("crear B");
    pagina_tib(b);
    /* Threads of B first: their stacks take its quota (D-211, 2); the measured cost of each one. */
    for (i = 0; i < HILOS_B; i++) {
        antes = cuenta(b);
        exigir("hilo de B", hilo(b, &tid), 0);
        if (tid != i + 2)
            falla("TID del hilo de B", tid);
        k = cuenta(b);
        kal42_puts("S10A hilo costo tid=");
        kal42_put_dec(tid);
        kal42_puts(" usuario=");
        kal42_put_dec(k.usuario - antes.usuario);
        kal42_puts(" interno=");
        kal42_put_dec(k.interno - antes.interno);
        kal42_puts(" tablas=");
        kal42_put_dec(k.tablas - antes.tablas);
        kal42_puts("\n");
        if (k.usuario - antes.usuario != HILO_USUARIO || k.interno - antes.interno != HILO_INTERNO ||
            (i > 0 && k.tablas != antes.tablas + HILO_TABLAS))
            falla("costo de un hilo", (uint64_t)(k.interno - antes.interno) << 32 | (k.usuario - antes.usuario));
    }
    /*
     * Spec S11 (R4; D-221): a thread whose stack still fits and whose window does
     * not: 8 and nothing kept. The quota leaves one frame; the commit of that
     * frame makes memory evaluate (E) for the retired stack.
     */
    quedan = CUOTA - 1 - HILOS_B * HILO_USUARIO;
    for (i = 0; i + 1 < quedan; i++)
        exigir("página de B", pagina(b, USUARIO + i * PAGINA), OS_OK);
    antes = cuenta(b);
    exigir("DosCreateThread sin la ventana", hilo(b, &tid), ERROR_NOT_ENOUGH_MEMORY);
    if (cuenta(b).causa != CAUSA_CUOTA)
        falla("causa del fallo en la ventana", cuenta(b).causa);
    exigir("evaluación de (E) y último frame de B", pagina(b, USUARIO + (quedan - 1) * PAGINA), OS_OK);
    k = cuenta(b);
    if (k.usuario != antes.usuario + 1 || k.interno != antes.interno || k.tablas != antes.tablas)
        falla("cuentas de B tras fallar en la ventana", (uint64_t)k.interno << 32 | k.usuario);
    if ((n = comprometer(b, quedan)) != 0)
        falla("frames de B dentro de la cuota tras sus hilos", n);
    informar_causa("B", b, CAUSA_CUOTA);
    /* One more thread with the quota exhausted: 8, cause quota, nothing kept. */
    hilo_sin_memoria("B", b, CAUSA_CUOTA, USUARIO + quedan * PAGINA);
    /* With the quota of A exhausted, C is created with its sentinel. */
    alta_en_prueba = &alta;
    c = crear("crear C con la cuota de A agotada");
    alta_en_prueba = 0;
    k = cuenta(c);
    if (alta.fase != ALTA_COMMIT_LDT || alta.estado != OS_OK ||
        k.interno != PROCESO_INTERNO || k.usuario != 0 || k.retirados != 0)
        falla("frames internos de C (mapa, épocas, centinela y LDT)", k.interno);
    caso_ok(1);
}

static void caso_2(void)
{
    struct contadores t;
    uint32_t n;

    caso_actual = 2;
    if ((n = comprometer(c, 0)) != RESTO - 2 * CUOTA)
        falla("frames de C hasta agotar las ranuras", n);
    informar_causa("C", c, CAUSA_RANURAS);
    if (cuenta(c).usuario >= CUOTA)
        falla("la cuota de C también está agotada", cuenta(c).usuario);
    t = contar();
    if (t.libres == 0)
        falla("sin frames libres en el pool", 0);
    caso_ok(2);
}

static void caso_3(void)
{
    struct os2exec_proc *d, *e2 = 0;
    struct os2exec_error e;

    caso_actual = 3;
    d = crear("crear D");
    /* The first commit of D creates the tables of its region and is denied the frame: slots. */
    exigir("commit de D con las ranuras agotadas", pagina(d, USUARIO), OS_NO_MEMORY);
    informar_causa("D", d, CAUSA_RANURAS);
    /* The critical reserve full of internal pages. */
    if (llenar(d, RELLENO, MAX_RELLENO) == MAX_RELLENO)
        falla("la reserva crítica no se agotó", MAX_RELLENO);
    informar_causa("D", d, CAUSA_CRITICA);
    /* DosCreateThread: its internal regions go first, so 8 comes from the critical reserve, with the warning. */
    kal42_puts("S10A hilo de D: intento\n");
    hilo_sin_memoria("D", d, CAUSA_CRITICA, USUARIO);
    kal42_puts("S10A hilo de D: NO_MEMORY\n");
    /* The three at once: a commit in the same region (its tables exist) and a new process. */
    exigir("commit de D con todo agotado", pagina(d, USUARIO + PAGINA), OS_NO_MEMORY);
    informar_causa("D", d, CAUSA_RANURAS);
    exigir("proceso nuevo sin reserva crítica", os2exec_proc_crear(&x, &config, &e2, &e), OS_NO_MEMORY);
    terminar(d);
    terminar(a);
    terminar(b);
    terminar_c(c);
    caso_ok(3);
}

static void caso_4(void)
{
    struct os2exec_proc *h, *p = 0;
    struct os2exec_error e;
    enum os_status st = OS_NO_MEMORY;
    uint32_t n, i, sueltas = 0;

    caso_actual = 4;
    h = crear("crear H");
    /*
     * The critical reserve full, its last FINAS objects in reservations of one
     * page (the release unit): fill, release the big reservation and fill it
     * again with FINAS pages less, then pages of their own.
     */
    n = llenar(h, RELLENO, MAX_RELLENO);
    if (n == MAX_RELLENO || n < FINAS)
        falla("relleno de la reserva crítica", n);
    exigir("release del relleno", gen_vmctl_release(h->proc, os_vaddr(RELLENO), INTERNAL), OS_OK);
    if (llenar(h, RELLENO, n - FINAS) != n - FINAS)
        falla("segundo relleno", n);
    while (sueltas < 2 * FINAS && interna(h, SUELTAS + sueltas * PAGINA) == OS_OK)
        sueltas++;
    if (sueltas == 2 * FINAS)
        falla("la reserva crítica no se agotó", sueltas);
    /*
     * One page back at a time until a process fits. A failed attempt leaves
     * its tables retained (charged), so the first success is tight; ended,
     * that process leaves its tables retained and gives back its frames.
     * The initial LDT page comes after the sentinel. Take back one object
     * to fail at LDT commit, then one more to fail at the sentinel.
     */
    for (i = sueltas; st != OS_OK && i > 0;) {
        i--;
        exigir("release interno", gen_vmctl_release(h->proc, os_vaddr(SUELTAS + i * PAGINA), INTERNAL), OS_OK);
        st = os2exec_proc_crear(&x, &config, &p, &e);
        if (st != OS_OK)
            exigir("creación sin reserva crítica", st, OS_NO_MEMORY);
    }
    if (st != OS_OK || i + 2 > sueltas)
        falla("no se aislaron dos objetos para comprobar ambos límites", i);
    terminar(p);
    exigir("retener el objeto de la LDT", interna(h, SUELTAS + i * PAGINA), OS_OK);
    kal42_puts("S10A LDT: intento\n");
    alta_sin_reserva(ALTA_COMMIT_LDT);
    kal42_puts("S10A LDT: NO_MEMORY\n");
    exigir("retener el objeto del centinela", interna(h, SUELTAS + (i + 1) * PAGINA), OS_OK);
    kal42_puts("S10A centinela: intento\n");
    alta_sin_reserva(ALTA_ESPACIO);
    kal42_puts("S10A centinela: NO_MEMORY\n");
    terminar(h);
    caso_ok(4);
}

static void caso_5(void)
{
    struct os2exec_proc *t;
    enum os_status st;
    uint32_t r = 0;

    caso_actual = 5;
    t = crear("crear T");
    /* One page in every 2 MB region below the GDT, committed and released: its tables stay. */
    while ((st = pagina(t, USUARIO + r * 0x200000u)) == OS_OK) {
        exigir("release", gen_vmctl_release(t->proc, os_vaddr(USUARIO + r * 0x200000u), 0), OS_OK);
        if (++r == (OS2EXEC_GDT_BASE - USUARIO) / 0x200000u)
            falla("las tablas no se agotaron", r);
    }
    exigir("tabla sin reserva crítica", st, OS_NO_MEMORY);
    informar_causa("T", t, CAUSA_CRITICA);
    if (cuenta(t).usuario != 0)
        falla("frames de usuario de T", cuenta(t).usuario);
    kal42_puts("S10A tablas regiones=");
    kal42_put_dec(r);
    kal42_puts("\n");
    terminar(t);
    caso_ok(5);
}

/*
 * The tables of the load window are global infrastructure that stays (Spec
 * S10, R4, «Clases de objeto»). Since R7 DosCreateThread writes the TIB block
 * and the initial stack through the window, so a process W maps one page
 * before the initial counters are taken.
 */
static void calentar_ventana(void)
{
    struct os2exec_proc *w = crear("crear W");
    os_size_t off = os_size(0);

    pagina_tib(w);
    exigir("load_map de W", gen_vmctl_load_map(w->proc, os_vaddr(w->tib), os_size(PAGINA), &off), OS_OK);
    exigir("load_unmap de W", gen_vmctl_load_unmap(w->proc), OS_OK);
    terminar(w);
}

int main(void)
{
    struct contadores inicio, fin;
    struct os2exec_ops ops = os2exec_ops_sel4;

    ops.space_create = medir_espacio;
    ops.reserve = medir_reserva;
    ops.commit = medir_commit;
    os2exec_init(&x, &ops);
    gen_task_ready();
    calentar_ventana();
    inicio = contar();
    caso_1();
    caso_2();
    caso_3();
    caso_4();
    caso_5();
    caso_actual = 6;
    fin = contar();
    /*
     * The level 2 table of the windows of every server with window is global and
     * permanent once created (Spec S11; D-221): the only difference allowed.
     */
    if (fin.usados != inicio.usados || fin.espacios != inicio.espacios ||
        fin.libres_y_retenidas + GEN_WINDOW_N != inicio.libres_y_retenidas) {
        kal42_puts("S10A contadores libres=");
        kal42_put_dec(inicio.libres);
        kal42_puts("/");
        kal42_put_dec(fin.libres);
        kal42_puts(" libres_y_retenidas=");
        kal42_put_dec(inicio.libres_y_retenidas);
        kal42_puts("/");
        kal42_put_dec(fin.libres_y_retenidas);
        kal42_puts(" activas=");
        kal42_put_dec(inicio.activas);
        kal42_puts("/");
        kal42_put_dec(fin.activas);
        kal42_puts("\n");
        falla("contadores finales", fin.usados << 32 | fin.espacios);
    }
    kal42_puts("S10A contadores iniciales\n");
    kal42_puts("S10A OK " OS2SEL4_CONFIG "\n");
    kal42_halt();
}
