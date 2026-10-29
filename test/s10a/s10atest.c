/*
 * Test personality of the S10A image (Spec S10, R4; D-211; B only):
 * exhaustion of the budgets of memory, with the small ones of
 * test/s10a/servers.toml (critical reserve of 1000 objects, quota of 8 frames
 * per space, slots of the shared rest for 20 frames). The processes are
 * created with os2exec_proc_crear and their threads never start: in R4 a
 * thread is emulated with os2exec_reservar_hilo, which is its whole cost in
 * memory (D-205). In R7 the image moves to the real DosCreateThread.
 *
 *   1 cuota      A commits until its quota: 8 frames, then NO_MEMORY with
 *                cause quota. B commits its 8 and creates threads. With the
 *                quota of A exhausted, a new process C is still created, with
 *                its sentinel (internal frames of C: page map, epoch pages and
 *                sentinel).
 *   2 ranuras    C commits until the slots of the shared rest run out: 4
 *                frames, NO_MEMORY with cause slots, with its quota not
 *                exhausted and free frames in the pool. «S10A causa <P>=<c>»
 *                tells the cause of every failure, since the status no longer
 *                does.
 *   3 tres       quota (A, B), slots (C) and critical reserve at once: a
 *                fourth process D commits (NO_MEMORY, slots), creates threads
 *                and internal pages until the critical reserve runs out
 *                (NO_MEMORY, COM2 warning of memory), commits again
 *                (NO_MEMORY, slots) and creates a process (NO_MEMORY,
 *                critical reserve). Then all of them end.
 *   4 centinela  a critical reserve one object short for the sentinel: the
 *                process creation fails with NO_MEMORY (8 in the facade) and
 *                memory warns «... para=centinela».
 *   5 tablas     one page every 2 MB, committed and released, until the
 *                critical reserve has no room for more tables.
 * At the end the counters of vmctl.stats are back to their initial values:
 * used frames, spaces and free frames plus the retained tables (D-83).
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
#include "os2exec.h"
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
#define CUOTA 8u               /* frames, test/s10a/servers.toml */
#define RESTO 20u              /* frames of the slots of the shared rest */

/* Causes of vmctl.space_stats (idl/core/vmctl.toml). */
#define CAUSA_CUOTA 1u
#define CAUSA_RANURAS 3u
#define CAUSA_CRITICA 4u

static struct os2exec x;
static const struct os2exec_config config = { IMAGEN, sizeof IMAGEN - 1, PRIO_MONITOR, 0 };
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

static struct cuenta cuenta(struct os2exec_proc *p)
{
    struct cuenta c;

    exigir("vmctl.space_stats", gen_vmctl_space_stats(p->proc, &c.usuario, &c.interno, &c.tablas, &c.causa,
                                                      &c.retirados, &c.recuperados),
           OS_OK);
    return c;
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

struct contadores {
    uint64_t libres, usados, libres_y_retenidas;
    uint32_t espacios;
};

static struct contadores contar(void)
{
    struct contadores c;
    uint8_t t[60];
    uint32_t n = 0, i;

    exigir("vmctl.stats", gen_vmctl_stats(&c.libres, &c.usados, &c.espacios, t, sizeof t, &n), OS_OK);
    c.libres_y_retenidas = c.libres;
    for (i = 0; i + 12 <= n; i += 12)
        c.libres_y_retenidas += (uint32_t)t[i + 4] | (uint32_t)t[i + 5] << 8 | (uint32_t)t[i + 6] << 16 |
                                (uint32_t)t[i + 7] << 24;
    return c;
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
    struct os2exec_error e;
    struct cuenta k;
    uint32_t tid, n;

    caso_actual = 1;
    a = crear("crear A");
    if ((n = comprometer(a, 0)) != CUOTA)
        falla("frames de A dentro de la cuota", n);
    informar_causa("A", a, CAUSA_CUOTA);
    b = crear("crear B");
    if ((n = comprometer(b, 0)) != CUOTA)
        falla("frames de B dentro de la cuota", n);
    /* Threads of B with its quota exhausted: they only take the critical reserve. */
    for (tid = 1; tid <= 4; tid++)
        exigir("hilo de B", os2exec_reservar_hilo(&x, b, tid, &e), OS_OK);
    /* With the quota of A exhausted, C is created with its sentinel. */
    c = crear("crear C con la cuota de A agotada");
    k = cuenta(c);
    if (k.interno != MAPA_FRAMES + EPOCA_FRAMES + 1 || k.usuario != 0)
        falla("frames internos de C (mapa, épocas y centinela)", k.interno);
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
    enum os_status st = OS_OK;
    uint32_t tid;

    caso_actual = 3;
    d = crear("crear D");
    /* The first commit of D creates the tables of its region and is denied the frame: slots. */
    exigir("commit de D con las ranuras agotadas", pagina(d, USUARIO), OS_NO_MEMORY);
    informar_causa("D", d, CAUSA_RANURAS);
    for (tid = 1; tid < GEN_MAX_THREADS && st == OS_OK; tid++)
        st = os2exec_reservar_hilo(&x, d, tid, &e);
    /* With 15 threads the reserve of 1000 objects may still have room: fill it with internal pages. */
    if (st == OS_OK && llenar(d, RELLENO, MAX_RELLENO) == MAX_RELLENO)
        falla("la reserva crítica no se agotó", MAX_RELLENO);
    if (st != OS_OK)
        exigir("reserva crítica agotada por D", st, OS_NO_MEMORY);
    informar_causa("D", d, CAUSA_CRITICA);
    /* The three at once: a commit in the same region (its tables exist) and a new process. */
    exigir("commit de D con todo agotado", pagina(d, USUARIO + PAGINA), OS_NO_MEMORY);
    informar_causa("D", d, CAUSA_RANURAS);
    exigir("proceso nuevo sin reserva crítica", os2exec_proc_crear(&x, &config, &e2, &e), OS_NO_MEMORY);
    terminar(d);
    terminar(a);
    terminar(b);
    terminar(c);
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
     * that process leaves its tables retained and gives back its frames, and
     * with one object less the next creation fails exactly at the sentinel.
     */
    for (i = sueltas; st != OS_OK && i > 0;) {
        i--;
        exigir("release interno", gen_vmctl_release(h->proc, os_vaddr(SUELTAS + i * PAGINA), INTERNAL), OS_OK);
        st = os2exec_proc_crear(&x, &config, &p, &e);
        if (st != OS_OK)
            exigir("creación sin reserva crítica", st, OS_NO_MEMORY);
    }
    if (st != OS_OK || i + 1 == sueltas)
        falla("el proceso cupo al primer intento o no cupo nunca", i);
    terminar(p);
    exigir("una página interna más", interna(h, SUELTAS + i * PAGINA), OS_OK);
    kal42_puts("S10A centinela: intento\n");
    exigir("creación un objeto corta", os2exec_proc_crear(&x, &config, &p, &e), OS_NO_MEMORY);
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

int main(void)
{
    struct contadores inicio, fin;

    os2exec_init(&x, &os2exec_ops_sel4);
    gen_task_ready();
    inicio = contar();
    caso_1();
    caso_2();
    caso_3();
    caso_4();
    caso_5();
    caso_actual = 6;
    fin = contar();
    if (fin.usados != inicio.usados || fin.espacios != inicio.espacios ||
        fin.libres_y_retenidas != inicio.libres_y_retenidas)
        falla("contadores finales", fin.usados << 32 | fin.espacios);
    kal42_puts("S10A contadores iniciales\n");
    kal42_puts("S10A OK " OS2SEL4_CONFIG "\n");
    kal42_halt();
}
