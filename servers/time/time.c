/*
 * Time server (Spec ST; D-187 to D-191). Owner of the monotonic clock of the
 * system and only writer of the clock page (lib/clock): instant =
 * nanoseconds since the calibration at boot. The device is reached through
 * arch.h (x86_64: TSC and PIT, arch/x86_64/pit.c).
 *
 * Boot (R2): calibrates the counter, publishes the clock page, logs the
 * calibration on COM2 («time: tsc …»), checks that the interrupt of the
 * timer arrives on the pin of servers.toml («time: irq …») and only then
 * calls task.ready: it is the first server, so no task reads the page
 * before it is valid.
 *
 * Deadlines (R3): wait_until and wait_for defer their reply (D-200) into the
 * queue of plazos.c; the timer is armed for min(earliest − now, the longest
 * interval of arch/) and every interrupt answers the waits that are due and
 * arms it again. A deadline already reached answers at once; the timer may
 * fire a little early (its clock is not the counter's), in which case it is
 * armed again for the rest. cancel answers INTERRUPTED; drop (Spec S13, R3;
 * D-252) drops the wait of a thread stopped for good and proclife.exit the
 * waits of the process, both without answering (gen_defer_drop).
 *
 * Late waits (I-8 of docs/incidencias.md): late.c records every load of the
 * timer and every interrupt, and a wait answered more than
 * LATE_LINE_THRESHOLD_NS after its deadline writes one line
 * «time: medida tarde …» (at most LATE_MAX_EVENT_LINES, then one limit line);
 * LATE_THRESHOLD_NS still decides its class. Nothing is written otherwise,
 * and the timer is armed as before.
 */

#include <sel4/sel4.h>

#include "alarmas.h"
#include "arch.h"
#include "clock.h"
#include "gen_cspace.h"
#include "gen_interrupt_demux.h"
#include "gen_proclife_demux.h"
#include "gen_task_client.h"
#include "gen_time_demux.h"
#include "kal42_boot.h"
#include "late.h"
#include "marks.h"
#include "plazos.h"
#include "srvloop.h"
#include "transport_sel4.h"

#define NS_PER_MS 1000000ull
#define SONDA_NS (1u * NS_PER_MS)        /* interval armed by the IRQ probe */
#define SONDA_LIMITE_NS (100u * NS_PER_MS) /* the probe gives up after this */

/*
 * The class of a late wait (I-8): two ticks of the grid of the OS/2 personality
 * (os2_timer_interval of servers.toml, in tenths of ms; D-215), the unit in
 * which the delay of I-8 was seen.
 */
#define LATE_THRESHOLD_NS (2ull * GEN_OS2_TIMER_INTERVAL * 100000u)

/*
 * When a late wait writes its line (I-8, review of 25 December 2026): five
 * ticks of the same grid, 155 ms. Only the line depends on it; the class
 * still depends on LATE_THRESHOLD_NS. The value is provisional. It makes the
 * lines of time that cut a line of another task less frequent; it does NOT
 * correct their cause, because COM2 is still written one character at a time
 * by several tasks (kal42_puts).
 */
#define LATE_LINE_THRESHOLD_NS (5ull * GEN_OS2_TIMER_INTERVAL * 100000u)

/* Ids of the deferred operations: each one answers with its own _reply. */
#define OP_WAIT_UNTIL 2u
#define OP_WAIT_FOR 3u

/* One wait per thread of every task (deferred_slots of servers.toml). */
static struct plazo memoria_plazos[GEN_DEFERRED_SLOTS_TIME];
static struct plazos plazos;
static struct alarmas alarmas;   /* SM, R1: one slot per client server (D-218) */
static struct late late;         /* I-8: diagnosis only */
/* Spec H10, H10d (D-348, 4): the interruption marks of the waits. */
static uint8_t marcas_mem[GEN_MAX_TASKS * GEN_MAX_THREADS];
static struct marks marcas;

static void error_seL4(const char *donde, seL4_Error err)
{
    kal42_puts("time: error de seL4 ");
    kal42_put_dec(err);
    kal42_puts(" en ");
    kal42_puts(donde);
    kal42_puts("\n");
}

static void detener(void) __attribute__((noreturn));
static void detener(void)
{
    kal42_puts("time: arranque detenido\n");
    kal42_halt();
}

/* Calibrates the counter and publishes the clock page (instant 0 = now). */
static void calibrar(void)
{
    volatile struct clock_page *pagina = (volatile struct clock_page *)KAL42_CLOCK_PAGE;
    int invariante = arch_counter_invariant();
    uint64_t hz = 0;
    seL4_Error err = arch_counter_calibrate(&hz);

    if (err != seL4_NoError) {
        error_seL4("la calibración", err);
        detener();
    }
    if (clock_publish(pagina, clock_arch_counter(), 0, hz, invariante ? CLOCK_FLAG_INVARIANT : 0) != OS_OK) {
        kal42_puts("time: calibración nula\n");
        detener();
    }
    kal42_puts("time: tsc hz=");
    kal42_put_dec(hz);
    kal42_puts(" bootinfo_mhz=");
    kal42_put_dec(kal42_boot()->counter_mhz);
    kal42_puts(" invariante=");
    kal42_put_dec((uint64_t)invariante);
    kal42_puts("\n");
    if (!invariante)
        kal42_puts("time: aviso: el contador no es invariante\n");
}

static uint64_t ahora_ns(void)
{
    os_instant_t t = os_instant(0);

    clock_now(&t);
    return os_instant_v(t);
}

/* The device behind plazos_sonda: the clock, the PIT and the notification. */
static uint64_t sonda_ahora(void *ctx)
{
    (void)ctx;
    return ahora_ns();
}

static int sonda_armar(void *ctx, uint64_t ns)
{
    (void)ctx;
    return (int)arch_timer_arm(ns);
}

static int sonda_irq_vista(void *ctx)
{
    seL4_Word bits = 0;

    (void)ctx;
    seL4_Poll(GEN_SLOT_NOTIFY(0), &bits);
    return (bits & KAL42_NOTIFY_IRQ) != 0;
}

static void sonda_ack(void *ctx)
{
    (void)ctx;
    seL4_IRQHandler_Ack(GEN_SLOT_IRQ);
}

static void sonda_temprana(void *ctx, uint64_t us)
{
    (void)ctx;
    kal42_puts("time: irq temprana descartada us=");
    kal42_put_dec(us);
    kal42_puts("\n");
}

/*
 * IRQ probe (Spec ST, R2): arms the timer for SONDA_NS and waits, polling the
 * notification, until its bit arrives or SONDA_LIMITE_NS pass. Before arming
 * it disarms the timer and drains whatever was pending (the firmware may have
 * left channel 0 periodic). Since H6 (decision of the stop of R2), an
 * interrupt that arrives before SONDA_NS is acknowledged and dropped, with
 * the line «time: irq temprana descartada»; since the correction of 2
 * December 2026 the line carries the µs measured, the start is taken before
 * arming and the timer is armed again after a drop, at most
 * PLAZOS_SONDA_REARMES times (plazos_sonda, tested in the host).
 */
static void sonda_irq(void)
{
    static const struct plazos_sonda_ops ops = { sonda_ahora, sonda_armar, sonda_irq_vista, sonda_ack,
                                                 sonda_temprana };
    seL4_Word bits = 0;
    seL4_Error err;
    enum plazos_sonda_res r;
    int e = 0;

    if ((err = arch_timer_disarm()) != seL4_NoError) {
        error_seL4("el temporizador", err);
        detener();
    }
    seL4_Poll(GEN_SLOT_NOTIFY(0), &bits);
    seL4_IRQHandler_Ack(GEN_SLOT_IRQ);
    seL4_Poll(GEN_SLOT_NOTIFY(0), &bits);
    r = plazos_sonda(&ops, 0, SONDA_NS, SONDA_LIMITE_NS, &e);
    if (r == PLAZOS_SONDA_ERROR) {
        error_seL4("el temporizador", (seL4_Error)e);
        detener();
    }
    kal42_puts("time: irq pin=");
    kal42_put_dec(GEN_IRQ_PIN_TIME);
    if (r == PLAZOS_SONDA_OBSERVADA) {
        kal42_puts(" observada\n");
        seL4_IRQHandler_Ack(GEN_SLOT_IRQ);
    } else {
        kal42_puts(" sin interrupción en 100 ms\n");
    }
}

/* --- Deadlines -------------------------------------------------------------------- */

static void responder(const struct plazo *p, enum os_status st)
{
    if (p->op == OP_WAIT_UNTIL)
        gen_time_wait_until_reply(p->ficha, st);
    else
        gen_time_wait_for_reply(p->ficha, st);
}

/* Arms the timer for the earliest deadline or alarm, or disarms it; origin
 * (enum late_origin) is only recorded. */
static void programar(uint32_t origin)
{
    uint64_t vence = 0, alarma, ahora = ahora_ns();
    seL4_Error err;
    int hay_plazo = plazos_proximo(&plazos, &vence);

    if (alarmas_proxima(&alarmas, &alarma) && (!hay_plazo || alarma < vence)) {
        vence = alarma;
        hay_plazo = 1;
    }
    if (!hay_plazo) {
        err = arch_timer_disarm();
        if (err == seL4_NoError)
            late_disarmed(&late);
    } else {
        uint64_t ns = vence > ahora ? vence - ahora : 0;
        uint32_t cuenta = arch_timer_count(ns);

        err = arch_timer_arm(ns);
        if (err == seL4_NoError)
            late_armed(&late, ahora, cuenta, arch_timer_count_ns(cuenta), origin);
    }
    if (err != seL4_NoError)
        error_seL4("el temporizador", err);
}

/* Writes what late_answered decided (I-8); nothing for LATE_SILENT. */
static void informar_tarde(enum late_output salida, const struct late_event *ev)
{
    if (salida == LATE_LIMIT) {
        kal42_puts("time: medida tarde limite lineas=");
        kal42_put_dec(LATE_MAX_EVENT_LINES);
        kal42_puts("\n");
        return;
    }
    if (salida != LATE_LINE)
        return;
    kal42_puts("time: medida tarde clase=");
    kal42_puts(late_class_name(ev->cls));
    kal42_puts(" retraso_us=");
    kal42_put_dec(ev->delay_ns / 1000u);
    kal42_puts(" armado=");
    kal42_puts(late_origin_name(ev->load.origin));
    kal42_puts(" cuenta=");
    kal42_put_dec(ev->load.count);
    kal42_puts(" cuenta_us=");
    kal42_put_dec(ev->load.count_ns / 1000u);
    kal42_puts(" desde_carga_us=");
    kal42_put_dec(ev->since_load_ns / 1000u);
    kal42_puts(" vencida_sin_irq_us=");
    kal42_put_dec(ev->load.overdue_ns / 1000u);
    kal42_puts(" edad_ms=");
    kal42_put_dec(ev->age_ns / 1000000u);
    kal42_puts(" menores=");
    kal42_put_dec(ev->minor);
    kal42_puts(" menores_max_us=");
    kal42_put_dec(ev->minor_max_ns / 1000u);
    kal42_puts("\n");
}

/* Answers OK to every wait that is due and signals every alarm that is due
 * (each one leaves its slot first), then arms the timer again. */
static void despertar(void)
{
    struct plazo p;
    struct late_event ev;
    enum late_output salida;
    uint32_t servidor;
    uint64_t ahora = ahora_ns();

    while (plazos_sacar_vencido(&plazos, ahora, &p)) {
        salida = late_answered(&late, p.vence, ahora, &ev);
        responder(&p, OS_OK);
        informar_tarde(salida, &ev);
    }
    while (alarmas_sacar_vencida(&alarmas, ahora, &servidor))
        transport_signal(GEN_SLOT_NOTIFY_ALARM(servidor));
    programar(LATE_ORIGIN_IRQ);
}

/*
 * Defers the request in progress until vence. A deadline already reached
 * answers at once (OK, without deferring); a marked thread answers
 * INTERRUPTED at once (Spec H10, H10d; plazos_decidir); a full queue or bank
 * answers QUOTA_EXCEEDED.
 */
static enum os_status esperar(const struct gen_caller *caller, uint32_t op, uint64_t vence)
{
    struct plazo p;
    gen_token_t ficha;

    switch (plazos_decidir(&marcas, GEN_KIND_SERVER, caller->kind, caller->pid, caller->tid, vence, ahora_ns())) {
    case MARKS_ANSWER:
        return OS_OK;
    case MARKS_INTERRUPTED:
        return OS_INTERRUPTED;
    case MARKS_WAIT:
        break;
    }
    ficha = plazos_hay_lugar(&plazos) ? (op == OP_WAIT_UNTIL ? gen_time_wait_until_defer(caller)
                                                             : gen_time_wait_for_defer(caller))
                                      : 0;
    if (ficha == 0) {
        /* stubgen sizes both for every possible thread: this should never happen. */
        kal42_puts("time: aviso: cola de plazos llena\n");
        return OS_QUOTA_EXCEEDED;
    }
    p.vence = vence;
    p.ficha = ficha;
    p.kind = caller->kind;
    p.pid = caller->pid;
    p.tid = caller->tid;
    p.op = op;
    plazos_agregar(&plazos, &p);
    programar(LATE_ORIGIN_WAIT);
    return OS_OK;   /* ignored: the demultiplexer sees the deferral */
}

/* --- time service --------------------------------------------------------------- */

enum os_status kal42_ipc_time_now(const struct gen_caller *caller, os_instant_t *now)
{
    (void)caller;
    return clock_now(now);
}

enum os_status kal42_ipc_time_wait_until(const struct gen_caller *caller, os_instant_t until)
{
    return esperar(caller, OP_WAIT_UNTIL, os_instant_v(until));
}

enum os_status kal42_ipc_time_wait_for(const struct gen_caller *caller, os_duration_t duration)
{
    uint64_t ahora = ahora_ns(), d = os_duration_v(duration);

    return esperar(caller, OP_WAIT_FOR, d > UINT64_MAX - ahora ? UINT64_MAX : ahora + d);
}

/* Personality and proc only (callers of the IDL). */
enum os_status kal42_ipc_time_cancel(const struct gen_caller *caller, os_procid_t proc, uint32_t tid)
{
    struct plazo p;

    (void)caller;
    if (!plazos_quitar_hilo(&plazos, GEN_KIND_SERVER, os_procid_index(proc), tid, &p))
        return OS_NOT_FOUND;
    responder(&p, OS_INTERRUPTED);
    programar(LATE_ORIGIN_CANCEL);
    return OS_OK;
}

static void soltar(void *ctx, uint64_t ficha)
{
    (void)ctx;
    gen_defer_drop(ficha);
}

/*
 * D-252 (Spec S13, R3): the wait of a thread that task.stop_thread already
 * stopped for good goes without an answer (its reply cap is gone, D-200).
 * Only personality and proc (callers of the IDL).
 */
enum os_status kal42_ipc_time_drop(const struct gen_caller *caller, os_procid_t proc, uint32_t tid)
{
    (void)caller;
    if (plazos_descartar_hilo(&plazos, &marcas, GEN_KIND_SERVER, os_procid_index(proc), tid, soltar, 0) == 0)
        return OS_NOT_FOUND;
    programar(LATE_ORIGIN_DROP);
    return OS_OK;
}

/*
 * Alarm of the calling server (SM, R1; D-218): replaces the one in force,
 * 0 cancels it, an instant already reached signals at once. Only servers with
 * personality get here (callers of the IDL); the slot is the server id.
 */
enum os_status kal42_ipc_time_alarm(const struct gen_caller *caller, os_instant_t instant)
{
    int r;

    if (caller->kind != GEN_KIND_SERVER)
        return OS_ACCESS_DENIED;
    r = alarmas_armar(&alarmas, caller->pid, os_instant_v(instant), ahora_ns());
    if (r < 0)
        return OS_ACCESS_DENIED;
    if (r > 0)
        transport_signal(GEN_SLOT_NOTIFY_ALARM(caller->pid));
    programar(LATE_ORIGIN_ALARM);
    return OS_OK;
}

enum os_status kal42_ipc_time_info(const struct gen_caller *caller, os_duration_t *resolution, uint32_t *source)
{
    (void)caller;
    *resolution = os_duration(arch_timer_resolution_ns());
    *source = arch_clock_source();
    return OS_OK;
}

#ifdef GEN_CHECK_STATUS
/* An undeclared status is a test failure (D-128). */
void gen_status_undeclared(uint32_t label, uint32_t status)
{
    kal42_puts("time: estado no declarado etiqueta=");
    kal42_put_hex(label);
    kal42_puts(" estado=");
    kal42_put_dec(status);
    kal42_puts("\n");
}
#endif

/*
 * interrupt (Spec H10, H10d, section 3; D-348, 4): only the personality
 * (callers, checked by the demultiplexer). raise marks the thread and answers
 * its wait INTERRUPTED; clear ends the mark. The rules are in plazos.h.
 */
enum os_status kal42_ipc_interrupt_raise(const struct gen_caller *caller, os_procid_t proc, uint32_t tid)
{
    struct plazo p;

    (void)caller;
    if (plazos_raise(&plazos, &marcas, GEN_KIND_SERVER, os_procid_index(proc), tid, &p)) {
        responder(&p, OS_INTERRUPTED);
        programar(LATE_ORIGIN_CANCEL);
    }
    return OS_OK;
}

enum os_status kal42_ipc_interrupt_clear(const struct gen_caller *caller, os_procid_t proc, uint32_t tid)
{
    (void)caller;
    plazos_clear(&marcas, os_procid_index(proc), tid);
    return OS_OK;
}

/* proclife.exit (Spec S9; D-198): only proc (checked by the demultiplexer);
 * drops every wait of the process without answering and, since H10d, its
 * marks. Idempotent. */
enum os_status kal42_ipc_proclife_exit(const struct gen_caller *caller, os_procid_t proc)
{
    (void)caller;
    if (plazos_salir(&plazos, &marcas, GEN_KIND_SERVER, os_procid_index(proc), soltar, 0) != 0)
        programar(LATE_ORIGIN_EXIT);
#ifdef OS2_PRUEBA_SENAL
    srv_defer_report("time", marks_count(&marcas));   /* test image h10de (Spec H10, H10d, section 5) */
#endif
    return OS_OK;
}

void srv_notify(uint64_t bits)
{
    if (bits & KAL42_NOTIFY_IRQ) {
        seL4_IRQHandler_Ack(GEN_SLOT_IRQ);
        late_irq(&late);
        despertar();
    }
}

static const struct srv_service servicios[] = {
    { 14, gen_time_demux },
    { 13, gen_proclife_demux },
    { 20, gen_interrupt_demux },
};

int main(void)
{
    plazos_init(&plazos, memoria_plazos, GEN_DEFERRED_SLOTS_TIME);
    marks_init(&marcas, marcas_mem, GEN_MAX_TASKS, GEN_MAX_THREADS);
    alarmas_init(&alarmas);
    late_init(&late, LATE_THRESHOLD_NS, LATE_LINE_THRESHOLD_NS);
    srv_defer_init(GEN_DEFERRED_SLOTS_TIME);
    calibrar();
    sonda_irq();
    gen_task_ready();
    srv_loop(servicios, sizeof servicios / sizeof servicios[0]);
}
