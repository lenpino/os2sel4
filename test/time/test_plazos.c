/*
 * Host tests of the deadline queue of the time server (Spec ST, R3):
 * order, cancellation, proclife and full queue. Since Spec S13 (R3; D-252),
 * the drop of the wait of a thread stopped for good, against a model of the
 * bank of deferred replies: every token leaves the bank exactly once, by a
 * reply or by a drop, and drop never answers. Since Spec H10, H10d (D-348,
 * 4): the decision of a wait and the life of the mark (lib/marks/).
 */

#include "plazos.h"
#include "prueba.h"

int prueba_fallas;
int prueba_checks;

#define SERVIDOR 3u   /* kind of the servers in these tests */
#define NATIVO 2u
#define OS2 1u

static struct plazo mem[8];
static struct plazos q;
static uint8_t marks_mem[16 * 16];
static struct marks marks;

static struct plazo plazo(uint64_t vence, uint32_t kind, uint32_t pid, uint32_t tid, uint64_t ficha)
{
    struct plazo p = { vence, ficha, kind, pid, tid, 3 };

    return p;
}

static void agregar(uint64_t vence, uint32_t kind, uint32_t pid, uint32_t tid, uint64_t ficha)
{
    struct plazo p = plazo(vence, kind, pid, tid, ficha);

    CHECK_EQ(plazos_agregar(&q, &p), OS_OK);
}

static void orden(void)
{
    struct plazo p;
    uint64_t v = 0;

    plazos_init(&q, mem, 8);
    CHECK_EQ(plazos_proximo(&q, &v), 0);
    CHECK_EQ(plazos_sacar_vencido(&q, ~0ull, &p), 0);
    agregar(300, NATIVO, 1, 1, 0xA);
    agregar(100, NATIVO, 2, 1, 0xB);
    agregar(200, OS2, 3, 2, 0xC);
    agregar(100, NATIVO, 4, 1, 0xD);   /* same deadline as 0xB: after it */
    CHECK_EQ(plazos_proximo(&q, &v), 1);
    CHECK_EQ(v, 100);
    /* Nothing is due before its deadline. */
    CHECK_EQ(plazos_sacar_vencido(&q, 99, &p), 0);
    CHECK_EQ(plazos_sacar_vencido(&q, 150, &p), 1);
    CHECK_EQ(p.ficha, 0xB);
    CHECK_EQ(plazos_sacar_vencido(&q, 150, &p), 1);
    CHECK_EQ(p.ficha, 0xD);
    CHECK_EQ(p.op, 3);
    CHECK_EQ(plazos_sacar_vencido(&q, 150, &p), 0);
    /* A deadline equal to now is due. */
    CHECK_EQ(plazos_sacar_vencido(&q, 200, &p), 1);
    CHECK_EQ(p.ficha, 0xC);
    CHECK_EQ(plazos_proximo(&q, &v), 1);
    CHECK_EQ(v, 300);
    CHECK_EQ(plazos_sacar_vencido(&q, ~0ull, &p), 1);
    CHECK_EQ(p.ficha, 0xA);
    CHECK_EQ(q.n, 0);
}

static void cancelacion(void)
{
    struct plazo p;

    plazos_init(&q, mem, 8);
    agregar(100, NATIVO, 5, 1, 0x1);
    agregar(200, NATIVO, 5, 2, 0x2);
    agregar(300, SERVIDOR, 5, 2, 0x3);   /* a server with id 5 is not process 5 */
    CHECK_EQ(plazos_quitar_hilo(&q, SERVIDOR, 5, 3, &p), 0);
    CHECK_EQ(plazos_quitar_hilo(&q, SERVIDOR, 6, 2, &p), 0);
    CHECK_EQ(plazos_quitar_hilo(&q, SERVIDOR, 5, 2, &p), 1);
    CHECK_EQ(p.ficha, 0x2);
    CHECK_EQ(plazos_quitar_hilo(&q, SERVIDOR, 5, 2, &p), 0);
    CHECK_EQ(q.n, 2);
    /* The order of the rest is kept. */
    CHECK_EQ(plazos_sacar_vencido(&q, ~0ull, &p), 1);
    CHECK_EQ(p.ficha, 0x1);
    CHECK_EQ(plazos_sacar_vencido(&q, ~0ull, &p), 1);
    CHECK_EQ(p.ficha, 0x3);
}

static void proclife(void)
{
    struct plazo p;
    unsigned n = 0;
    uint64_t fichas = 0;

    plazos_init(&q, mem, 8);
    agregar(400, OS2, 7, 1, 0x10);
    agregar(100, NATIVO, 8, 1, 0x20);
    agregar(200, OS2, 7, 3, 0x40);
    agregar(300, SERVIDOR, 7, 0, 0x80);
    agregar(500, OS2, 7, 2, 0x100);
    while (plazos_quitar_proceso(&q, SERVIDOR, 7, &p)) {
        n++;
        fichas |= p.ficha;
    }
    CHECK_EQ(n, 3);
    CHECK_EQ(fichas, 0x150);
    /* Idempotent: an ended process has nothing left. */
    CHECK_EQ(plazos_quitar_proceso(&q, SERVIDOR, 7, &p), 0);
    CHECK_EQ(q.n, 2);
    CHECK_EQ(plazos_sacar_vencido(&q, ~0ull, &p), 1);
    CHECK_EQ(p.ficha, 0x20);
    CHECK_EQ(plazos_sacar_vencido(&q, ~0ull, &p), 1);
    CHECK_EQ(p.ficha, 0x80);
}

static void cola_llena(void)
{
    struct plazo p = plazo(1, NATIVO, 1, 1, 0x99), x;
    unsigned i;

    plazos_init(&q, mem, 3);
    for (i = 0; i < 3; i++) {
        CHECK_EQ(plazos_hay_lugar(&q), 1);
        agregar(10 - i, NATIVO, 1, i + 1, i);
    }
    CHECK_EQ(plazos_hay_lugar(&q), 0);
    CHECK_EQ(plazos_agregar(&q, &p), OS_QUOTA_EXCEEDED);
    CHECK_EQ(q.n, 3);
    CHECK_EQ(plazos_sacar_vencido(&q, 8, &x), 1);
    CHECK_EQ(x.ficha, 2);
    CHECK_EQ(plazos_agregar(&q, &p), OS_OK);
    CHECK_EQ(plazos_sacar_vencido(&q, 8, &x), 1);
    CHECK_EQ(x.ficha, 0x99);
}

/* --- time.drop (Spec S13, R3; D-252) --------------------------------------------------- */

/* The bank of deferred replies: 1 while a token is held; 2 once it left (answered or dropped). */
static uint8_t banco[32];
static unsigned respondidas, soltadas, dobles;

static void guardar(uint64_t ficha)
{
    CHECK_EQ(banco[ficha], 0);
    banco[ficha] = 1;
}

static void salir_del_banco(uint64_t ficha)
{
    if (banco[ficha] != 1)
        dobles++;
    banco[ficha] = 2;
}

/* What the time server does with a wait that is due: answers it. */
static void responder(uint64_t ficha)
{
    salir_del_banco(ficha);
    respondidas++;
}

/* gen_defer_drop of the server, as soltar of plazos_descartar_hilo. */
static void soltar(void *ctx, uint64_t ficha)
{
    CHECK(ctx == &banco);
    salir_del_banco(ficha);
    soltadas++;
}

static void esperar(uint64_t vence, uint32_t pid, uint32_t tid, uint64_t ficha)
{
    guardar(ficha);
    agregar(vence, OS2, pid, tid, ficha);
}

static unsigned retenidas(void)
{
    unsigned i, n = 0;

    for (i = 0; i < sizeof banco; i++)
        n += banco[i] == 1;
    return n;
}

static void reiniciar_banco(void)
{
    unsigned i;

    for (i = 0; i < sizeof banco; i++)
        banco[i] = 0;
    respondidas = soltadas = dobles = 0;
    plazos_init(&q, mem, 8);
    marks_init(&marks, marks_mem, 16, 16);
}

static uint32_t descartar(uint32_t pid, uint32_t tid)
{
    return plazos_descartar_hilo(&q, &marks, SERVIDOR, pid, tid, soltar, &banco);
}

/* A thread stopped while it sleeps: its wait leaves without an answer; the others stay. */
static void descarte_durmiendo(void)
{
    struct plazo p;
    uint64_t v = 0;

    reiniciar_banco();
    esperar(5000, 7, 1, 1);    /* thread 1 of process 7 sleeps a long time */
    esperar(9000, 7, 2, 2);
    esperar(100, 8, 1, 3);     /* another process */
    CHECK_EQ(descartar(7, 1), 1);
    CHECK_EQ(soltadas, 1);
    CHECK_EQ(respondidas, 0);
    CHECK_EQ(banco[1], 2);
    /* The rest of the queue is intact and the earliest deadline is the one of process 8. */
    CHECK_EQ(plazos_proximo(&q, &v), 1);
    CHECK_EQ(v, 100);
    /* The deadline of the dropped wait comes and nothing answers it. */
    while (plazos_sacar_vencido(&q, 6000, &p))
        responder(p.ficha);
    CHECK_EQ(respondidas, 1);   /* only process 8 */
    CHECK_EQ(banco[3], 2);
    CHECK_EQ(dobles, 0);
}

/* The deadline expired before the drop: answered once, and the drop finds nothing (NOT_FOUND). */
static void vencido_antes(void)
{
    struct plazo p;

    reiniciar_banco();
    esperar(100, 7, 1, 1);
    CHECK_EQ(plazos_sacar_vencido(&q, 150, &p), 1);
    responder(p.ficha);
    CHECK_EQ(descartar(7, 1), 0);
    CHECK_EQ(respondidas, 1);
    CHECK_EQ(soltadas, 0);
    CHECK_EQ(dobles, 0);
}

/* A thread without a wait, an unknown process and a server with the same pid and tid: nothing. */
static void sin_espera(void)
{
    reiniciar_banco();
    esperar(100, 7, 2, 1);
    guardar(2);
    agregar(100, SERVIDOR, 7, 1, 2);   /* a server is never a thread of a process */
    CHECK_EQ(descartar(7, 1), 0);
    CHECK_EQ(descartar(9, 2), 0);
    CHECK_EQ(soltadas, 0);
    CHECK_EQ(retenidas(), 2);
}

/*
 * Several waits of the process (phase 1 stops every thread, then drops each
 * one): all of them leave exactly once, none answered, and the bank ends
 * empty, also after a second drop of the same threads.
 */
static void varias_del_proceso(void)
{
    struct plazo p;
    uint32_t tid;

    reiniciar_banco();
    for (tid = 1; tid <= 5; tid++)
        esperar(1000 * tid, 7, tid, tid);
    esperar(2500, 8, 1, 6);
    for (tid = 1; tid <= 5; tid++)
        CHECK_EQ(descartar(7, tid), 1);
    for (tid = 1; tid <= 5; tid++)
        CHECK_EQ(descartar(7, tid), 0);
    CHECK_EQ(soltadas, 5);
    CHECK_EQ(respondidas, 0);
    CHECK_EQ(retenidas(), 1);
    while (plazos_sacar_vencido(&q, ~0ull, &p))
        responder(p.ficha);
    CHECK_EQ(respondidas, 1);
    CHECK_EQ(retenidas(), 0);   /* no leak of the bank */
    CHECK_EQ(dobles, 0);
    CHECK_EQ(plazos_proximo(&q, &(uint64_t){ 0 }), 0);
}

/* Spec H6 (decision of the stop of R2): the IRQ probe drops an interrupt that
 * arrives before the armed interval; exactly the interval is on time. */
static void irq_a_tiempo(void)
{
    CHECK_EQ(plazos_irq_a_tiempo(1000, 1000, 1000000), 0);
    CHECK_EQ(plazos_irq_a_tiempo(1000, 1000999, 1000000), 0);
    CHECK_EQ(plazos_irq_a_tiempo(1000, 1001000, 1000000), 1);
    CHECK_EQ(plazos_irq_a_tiempo(1000, 50000000, 1000000), 1);
    CHECK_EQ(plazos_irq_a_tiempo(UINT64_MAX - 10, 999989, 1000000), 1);   /* the counter wraps */
}

/*
 * The IRQ probe (correction of 2 December 2026) against a fake device. The
 * clock advances PASO ns at each reading; the interrupt fires once its
 * instant is reached, at the instant the test chooses for each arming. The
 * log records the order of the calls.
 */
#define PASO 1000u            /* ns per reading of the fake clock */
#define INTERVALO 1000000u    /* SONDA_NS of time.c */
#define LIMITE 100000000u     /* SONDA_LIMITE_NS of time.c */

struct falso {
    uint64_t t;               /* the clock */
    uint64_t dispara;         /* instant of the pending interrupt, or 0 */
    uint64_t retrasos[8];     /* per arming: ns from the arming to the interrupt, 0 none */
    uint32_t armados, acks, tempranas;
    uint64_t us[8];           /* µs of each drop */
    uint64_t t_armado[8];     /* clock at each arming */
    uint64_t t_lectura_previa[8];   /* last clock reading before each arming */
    uint64_t ultima_lectura;
    int error_armar;
};

static uint64_t f_ahora(void *ctx)
{
    struct falso *f = ctx;

    f->t += PASO;
    f->ultima_lectura = f->t;
    return f->t;
}

static int f_armar(void *ctx, uint64_t ns)
{
    struct falso *f = ctx;

    CHECK_EQ(ns, INTERVALO);
    if (f->error_armar)
        return f->error_armar;
    f->t += PASO;   /* arming takes time: an interrupt counted from here */
    f->t_armado[f->armados] = f->t;
    f->t_lectura_previa[f->armados] = f->ultima_lectura;
    f->dispara = f->retrasos[f->armados] ? f->t + f->retrasos[f->armados] : 0;
    f->armados++;
    return 0;
}

static int f_irq(void *ctx)
{
    struct falso *f = ctx;

    return f->dispara != 0 && f->t >= f->dispara;
}

static void f_ack(void *ctx)
{
    struct falso *f = ctx;

    f->acks++;
    f->dispara = 0;
}

static void f_temprana(void *ctx, uint64_t us)
{
    struct falso *f = ctx;

    f->us[f->tempranas++] = us;
}

static const struct plazos_sonda_ops ops_falsas = { f_ahora, f_armar, f_irq, f_ack, f_temprana };

/* t0 is read before arming: an interrupt exactly INTERVALO after the arming is on time. */
static void sonda_orden_t0(void)
{
    struct falso f = { 0 };
    int err = 0;

    f.retrasos[0] = INTERVALO;
    CHECK_EQ(plazos_sonda(&ops_falsas, &f, INTERVALO, LIMITE, &err), PLAZOS_SONDA_OBSERVADA);
    CHECK_EQ(f.armados, 1);
    CHECK_EQ(f.tempranas, 0);
    CHECK(f.t_lectura_previa[0] != 0 && f.t_lectura_previa[0] < f.t_armado[0]);
}

/* An early interrupt is dropped with its µs, and the timer is armed again with a new t0. */
static void sonda_rearme(void)
{
    struct falso f = { 0 };
    int err = 0;

    f.retrasos[0] = 300000u;   /* a stale one, 300 µs after the arming */
    f.retrasos[1] = INTERVALO;
    CHECK_EQ(plazos_sonda(&ops_falsas, &f, INTERVALO, LIMITE, &err), PLAZOS_SONDA_OBSERVADA);
    CHECK_EQ(f.armados, 2);
    CHECK_EQ(f.tempranas, 1);
    CHECK_EQ(f.acks, 1);
    CHECK(f.us[0] >= 300 && f.us[0] < 1000);
    CHECK(f.t_lectura_previa[1] > f.t_armado[0] && f.t_lectura_previa[1] < f.t_armado[1]);
}

/* At most PLAZOS_SONDA_REARMES rearms: one more early interrupt ends the probe. */
static void sonda_tope(void)
{
    struct falso f = { 0 };
    uint32_t i;
    int err = 0;

    for (i = 0; i < 8; i++)
        f.retrasos[i] = 10000u;   /* always early */
    CHECK_EQ(plazos_sonda(&ops_falsas, &f, INTERVALO, LIMITE, &err), PLAZOS_SONDA_SIN_IRQ);
    CHECK_EQ(f.armados, PLAZOS_SONDA_REARMES + 1u);
    CHECK_EQ(f.tempranas, PLAZOS_SONDA_REARMES + 1u);
    CHECK(f.t < LIMITE);
}

/* The total limit counts from the first t0, not from the last rearm. */
static void sonda_limite(void)
{
    struct falso f = { 0 };
    int err = 0;

    CHECK_EQ(plazos_sonda(&ops_falsas, &f, INTERVALO, LIMITE, &err), PLAZOS_SONDA_SIN_IRQ);
    CHECK_EQ(f.armados, 1);
    CHECK(f.t >= LIMITE && f.t < LIMITE + 4u * PASO);

    f = (struct falso){ 0 };
    f.retrasos[0] = 900000u;     /* 0.9 ms: early */
    f.retrasos[1] = 0;           /* the rearm never fires */
    CHECK_EQ(plazos_sonda(&ops_falsas, &f, INTERVALO, LIMITE, &err), PLAZOS_SONDA_SIN_IRQ);
    CHECK_EQ(f.armados, 2);
    CHECK(f.t >= LIMITE && f.t < LIMITE + 4u * PASO);

    f = (struct falso){ 0 };
    f.error_armar = 7;
    CHECK_EQ(plazos_sonda(&ops_falsas, &f, INTERVALO, LIMITE, &err), PLAZOS_SONDA_ERROR);
    CHECK_EQ(err, 7);
}

/* --- Interruption (Spec H10, H10d, section 3) -------------------------------------------- */

static void interrupt_decision(void)
{
    reiniciar_banco();
    /* No mark: a reached deadline answers at once, a later one waits. */
    CHECK_EQ(plazos_decidir(&marks, SERVIDOR, OS2, 7, 1, 100, 100), MARKS_ANSWER);
    CHECK_EQ(plazos_decidir(&marks, SERVIDOR, OS2, 7, 1, 101, 100), MARKS_WAIT);
    /* With the mark: a reached deadline still answers OK; a later one is interrupted. */
    marks_set(&marks, 7, 1);
    CHECK_EQ(plazos_decidir(&marks, SERVIDOR, OS2, 7, 1, 100, 100), MARKS_ANSWER);
    CHECK_EQ(plazos_decidir(&marks, SERVIDOR, OS2, 7, 1, 101, 100), MARKS_INTERRUPTED);
    CHECK_EQ(plazos_decidir(&marks, SERVIDOR, OS2, 7, 2, 101, 100), MARKS_WAIT);
    /* A server with the same pid and tid is never marked. */
    CHECK_EQ(plazos_decidir(&marks, SERVIDOR, SERVIDOR, 7, 1, 101, 100), MARKS_WAIT);
}

static void interrupt_raise(void)
{
    struct plazo p;

    /* A waiting thread leaves the queue for its INTERRUPTED; the other waits stay. */
    reiniciar_banco();
    esperar(5000, 7, 1, 1);
    esperar(6000, 7, 2, 2);
    CHECK_EQ(plazos_raise(&q, &marks, SERVIDOR, 7, 1, &p), 1);
    CHECK_EQ(p.ficha, 1);
    responder(p.ficha);
    CHECK_EQ(plazos_raise(&q, &marks, SERVIDOR, 7, 1, &p), 0);   /* nothing left: only the mark */
    CHECK_EQ(marks_test(&marks, 7, 1), 1);
    while (plazos_sacar_vencido(&q, 9000, &p))
        responder(p.ficha);
    CHECK_EQ(respondidas, 2);
    CHECK_EQ(dobles, 0);
    /* The life of the mark: clear, drop (end of the thread) and exit. */
    plazos_clear(&marks, 7, 1);
    CHECK_EQ(marks_count(&marks), 0);
    plazos_raise(&q, &marks, SERVIDOR, 7, 1, &p);
    descartar(7, 1);
    CHECK_EQ(marks_count(&marks), 0);
    plazos_raise(&q, &marks, SERVIDOR, 7, 1, &p);
    plazos_raise(&q, &marks, SERVIDOR, 7, 3, &p);
    esperar(100, 7, 2, 3);
    CHECK_EQ(plazos_salir(&q, &marks, SERVIDOR, 7, soltar, &banco), 1);
    CHECK_EQ(marks_count(&marks), 0);
    CHECK_EQ(retenidas(), 0);
    /* raise against drop, in both orders: one end for the wait. */
    reiniciar_banco();
    esperar(5000, 7, 1, 1);
    CHECK_EQ(plazos_raise(&q, &marks, SERVIDOR, 7, 1, &p), 1);
    responder(p.ficha);
    CHECK_EQ(descartar(7, 1), 0);
    CHECK_EQ(marks_count(&marks), 0);
    reiniciar_banco();
    esperar(5000, 7, 1, 1);
    CHECK_EQ(descartar(7, 1), 1);
    CHECK_EQ(plazos_raise(&q, &marks, SERVIDOR, 7, 1, &p), 0);
    CHECK_EQ(marks_count(&marks), 1);
    CHECK_EQ(dobles, 0);
}

int main(void)
{
    PRUEBA(orden);
    PRUEBA(cancelacion);
    PRUEBA(proclife);
    PRUEBA(cola_llena);
    PRUEBA(descarte_durmiendo);
    PRUEBA(vencido_antes);
    PRUEBA(sin_espera);
    PRUEBA(varias_del_proceso);
    PRUEBA(irq_a_tiempo);
    PRUEBA(sonda_orden_t0);
    PRUEBA(sonda_rearme);
    PRUEBA(sonda_tope);
    PRUEBA(sonda_limite);
    PRUEBA(interrupt_decision);
    PRUEBA(interrupt_raise);
    return PRUEBA_FIN();
}
