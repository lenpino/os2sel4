/*
 * Native client of the time server (Spec ST, R4; D-101, D-190), launched by
 * proc as a boot process. In every round:
 *   1 now       time.now grows, and info gives the resolution and source;
 *   2 clock     clock_now() and time.now differ in less than 1 ms;
 *   3 wait_for  wait_for(10 ms) wakes up at or after the deadline and before
 *               deadline + 20 ms (test tolerance, not contractual);
 *   4 wait_until  wait_until(now + 50 ms), the same; a past instant answers
 *               at once;
 *   5 cancel    the wait of a child (stespera) is cancelled through stsrv:
 *               it ends with INTERRUPTED (9);
 *   6 fin       stsrv ends with proc.terminate another stespera while it
 *               waits; afterwards time.cancel of that thread gives NOT_FOUND
 *               (proclife.exit dropped the wait).
 * Prints «ST caso <n> <name> OK» per case, the measured waits («ST medida …»)
 * and «ST OK <config>», or «ST FALLA <step> <value>».
 */

#include <sel4/sel4.h>

#include "clock.h"
#include "gen_proc_client.h"
#include "gen_stctl_client.h"
#include "gen_time_client.h"
#include "os2sel4_boot.h"

#define VUELTAS 3
#define KIND_NATIVO 2u
#define EXIT 0u               /* reason of proc (D-197) */
#define MS 1000000ull
#define TOLERANCIA (20 * MS)  /* of the test, not of the contract (Spec ST) */
#define REINTENTOS 1000u      /* yields until the child waits */
#define RESOLUCION 839u       /* one tick of the PIT, rounded up (x86_64) */
#define FUENTE_TSC_PIT 1u

static void falla(const char *paso, uint64_t valor) __attribute__((noreturn));
static void falla(const char *paso, uint64_t valor)
{
    os2sel4_puts("ST FALLA ");
    os2sel4_puts(paso);
    os2sel4_puts(" ");
    os2sel4_put_hex(valor);
    os2sel4_puts("\n");
    os2sel4_halt();
}

static void exigir(const char *paso, uint32_t st, uint32_t esperado)
{
    if (st != esperado)
        falla(paso, st);
}

static void caso(unsigned n, const char *nombre)
{
    os2sel4_puts("ST caso ");
    os2sel4_put_dec(n);
    os2sel4_puts(" ");
    os2sel4_puts(nombre);
    os2sel4_puts(" OK\n");
}

static uint64_t reloj(void)
{
    os_instant_t t = os_instant(0);

    exigir("clock_now", clock_now(&t), OS_OK);
    return os_instant_v(t);
}

static uint64_t ahora(void)
{
    os_instant_t t = os_instant(0);

    exigir("time.now", gen_time_now(&t), OS_OK);
    return os_instant_v(t);
}

static void medida(const char *que, uint64_t ns)
{
    os2sel4_puts("ST medida ");
    os2sel4_puts(que);
    os2sel4_puts("=");
    os2sel4_put_dec(ns / 1000);
    os2sel4_puts(" us\n");
}

static void caso_now(void)
{
    os_duration_t res = os_duration(0);
    uint32_t fuente = 0;
    uint64_t t1 = ahora(), t2, t3;

    t2 = ahora();
    if (t2 < t1)
        falla("now decrece", t1 - t2);
    while (reloj() - t1 < MS)
        ;
    t3 = ahora();
    if (t3 <= t1)
        falla("now no crece", t3);
    exigir("time.info", gen_time_info(&res, &fuente), OS_OK);
    if (os_duration_v(res) != RESOLUCION || fuente != FUENTE_TSC_PIT)
        falla("time.info", os_duration_v(res) << 32 | fuente);
    caso(1, "now");
}

static void caso_clock(void)
{
    uint64_t a = reloj(), b = ahora(), c = reloj();

    if (b < a || c < b)
        falla("clock fuera de orden", b);
    if (c - a >= MS)
        falla("clock difiere", c - a);
    caso(2, "clock");
}

static void plazo(const char *paso, uint64_t vence, uint64_t despierta)
{
    if (despierta < vence)
        falla(paso, vence - despierta);
    if (despierta - vence >= TOLERANCIA)
        falla(paso, despierta - vence);
}

static void caso_wait_for(void)
{
    uint64_t t0 = reloj(), t1;

    exigir("time.wait_for", gen_time_wait_for(os_duration(10 * MS)), OS_OK);
    t1 = reloj();
    medida("wait_for(10 ms)", t1 - t0);
    plazo("wait_for", t0 + 10 * MS, t1);
    caso(3, "wait_for");
}

static void caso_wait_until(void)
{
    uint64_t vence = reloj() + 50 * MS, t1, t2;

    exigir("time.wait_until", gen_time_wait_until(os_instant(vence)), OS_OK);
    t1 = reloj();
    /* A past instant answers at once (measured before writing on COM2, which is slow). */
    exigir("time.wait_until pasado", gen_time_wait_until(os_instant(vence)), OS_OK);
    t2 = reloj();
    medida("wait_until(+50 ms) tras el plazo", t1 - vence);
    plazo("wait_until", vence, t1);
    if (t2 - t1 >= MS)
        falla("wait_until pasado", t2 - t1);
    caso(4, "wait_until");
}

static uint32_t largo(const char *s)
{
    uint32_t n = 0;

    while (s[n] != 0)
        n++;
    return n;
}

static void caso_cancel(void)
{
    static const char imagen[] = "stespera";
    os_procid_t hijo = os_procid(0);
    uint32_t st = OS_NOT_FOUND, r = 0xEE, c = 0xEE, i;

    exigir("proc.create", gen_proc_create(KIND_NATIVO, imagen, largo(imagen), os_procid(os2sel4_boot()->procid),
                                          &hijo), OS_OK);
    /* Same priority, FIFO: the child runs until it blocks in its wait. */
    for (i = 0; i < REINTENTOS && st == OS_NOT_FOUND; i++) {
        seL4_Yield();
        exigir("stctl.cancelar", gen_stctl_cancelar(hijo, 1, &st), 0);
    }
    exigir("time.cancel", st, OS_OK);
    exigir("proc.wait", gen_proc_wait(hijo, &r, &c), OS_OK);
    if (r != EXIT || c != OS_INTERRUPTED)
        falla("cancel", (uint64_t)r << 32 | c);
    caso(5, "cancel");
}

static void caso_fin(void)
{
    os_procid_t hijo = os_procid(0);
    uint32_t st = 0xEE;

    exigir("stctl.lanzar", gen_stctl_lanzar(&st, &hijo), 0);
    exigir("lanzar", st, OS_OK);
    seL4_Yield();
    exigir("stctl.terminar", gen_stctl_terminar(hijo, &st), 0);
    exigir("proc.terminate", st, OS_OK);
    /* The wait of the ended process is gone. */
    exigir("stctl.cancelar", gen_stctl_cancelar(hijo, 1, &st), 0);
    exigir("time.cancel tras el fin", st, OS_NOT_FOUND);
    /* time keeps serving. */
    exigir("time.wait_for tras el fin", gen_time_wait_for(os_duration(MS)), OS_OK);
    caso(6, "fin");
}

int main(void)
{
    unsigned v;

    for (v = 0; v < VUELTAS; v++) {
        caso_now();
        caso_clock();
        caso_wait_for();
        caso_wait_until();
        caso_cancel();
        caso_fin();
    }
    os2sel4_puts("ST OK " OS2SEL4_CONFIG "\n");
    os2sel4_halt();
}
