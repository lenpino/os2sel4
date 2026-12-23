/*
 * Deadline queue of the time server (Spec ST, R3). See plazos.h.
 */

#include "plazos.h"

void plazos_init(struct plazos *q, struct plazo *mem, uint32_t cap)
{
    q->e = mem;
    q->cap = cap;
    q->n = 0;
}

int plazos_hay_lugar(const struct plazos *q)
{
    return q->n < q->cap;
}

enum os_status plazos_agregar(struct plazos *q, const struct plazo *p)
{
    uint32_t i;

    if (!plazos_hay_lugar(q))
        return OS_QUOTA_EXCEEDED;
    /* From the end, every later deadline moves one place. */
    for (i = q->n; i > 0 && q->e[i - 1].vence > p->vence; i--)
        q->e[i] = q->e[i - 1];
    q->e[i] = *p;
    q->n++;
    return OS_OK;
}

int plazos_proximo(const struct plazos *q, uint64_t *vence)
{
    if (q->n == 0)
        return 0;
    *vence = q->e[0].vence;
    return 1;
}

/* Removes entry i, keeping the order, and copies it to *p. */
static void quitar(struct plazos *q, uint32_t i, struct plazo *p)
{
    *p = q->e[i];
    for (; i + 1 < q->n; i++)
        q->e[i] = q->e[i + 1];
    q->n--;
}

int plazos_sacar_vencido(struct plazos *q, uint64_t ahora, struct plazo *p)
{
    if (q->n == 0 || q->e[0].vence > ahora)
        return 0;
    quitar(q, 0, p);
    return 1;
}

int plazos_quitar_hilo(struct plazos *q, uint32_t kind_servidor, uint32_t pid, uint32_t tid, struct plazo *p)
{
    uint32_t i;

    for (i = 0; i < q->n; i++) {
        if (q->e[i].kind != kind_servidor && q->e[i].pid == pid && q->e[i].tid == tid) {
            quitar(q, i, p);
            return 1;
        }
    }
    return 0;
}

uint32_t plazos_descartar_hilo(struct plazos *q, struct marks *k, uint32_t kind_servidor, uint32_t pid, uint32_t tid,
                               void (*soltar)(void *ctx, uint64_t ficha), void *ctx)
{
    struct plazo p;
    uint32_t n = 0;

    marks_clear(k, pid, tid);
    /* Out of the queue first, so no later expiry answers it; then the token, once. */
    while (plazos_quitar_hilo(q, kind_servidor, pid, tid, &p)) {
        soltar(ctx, p.ficha);
        n++;
    }
    return n;
}

int plazos_quitar_proceso(struct plazos *q, uint32_t kind_servidor, uint32_t pid, struct plazo *p)
{
    uint32_t i;

    for (i = 0; i < q->n; i++) {
        if (q->e[i].kind != kind_servidor && q->e[i].pid == pid) {
            quitar(q, i, p);
            return 1;
        }
    }
    return 0;
}

enum marks_decision plazos_decidir(const struct marks *k, uint32_t kind_servidor, uint32_t kind, uint32_t pid,
                                   uint32_t tid, uint64_t vence, uint64_t ahora)
{
    if (vence <= ahora)
        return MARKS_ANSWER;
    if (kind == kind_servidor)
        return MARKS_WAIT;
    return marks_decide(k, pid, tid, 0);
}

int plazos_raise(struct plazos *q, struct marks *k, uint32_t kind_servidor, uint32_t pid, uint32_t tid,
                 struct plazo *p)
{
    marks_set(k, pid, tid);
    return plazos_quitar_hilo(q, kind_servidor, pid, tid, p);
}

void plazos_clear(struct marks *k, uint32_t pid, uint32_t tid)
{
    marks_clear(k, pid, tid);
}

uint32_t plazos_salir(struct plazos *q, struct marks *k, uint32_t kind_servidor, uint32_t pid,
                      void (*soltar)(void *ctx, uint64_t ficha), void *ctx)
{
    struct plazo p;
    uint32_t n = 0;

    marks_clear_process(k, pid);
    while (plazos_quitar_proceso(q, kind_servidor, pid, &p)) {
        soltar(ctx, p.ficha);
        n++;
    }
    return n;
}

int plazos_irq_a_tiempo(uint64_t armado, uint64_t ahora, uint64_t intervalo)
{
    return ahora - armado >= intervalo;
}

enum plazos_sonda_res plazos_sonda(const struct plazos_sonda_ops *o, void *ctx, uint64_t intervalo, uint64_t limite,
                                   int *err)
{
    uint64_t inicio, t0, t;
    uint32_t rearmes = 0;

    inicio = t0 = o->ahora(ctx);   /* before arming: the interrupt cannot precede it */
    if ((*err = o->armar(ctx, intervalo)) != 0)
        return PLAZOS_SONDA_ERROR;
    for (;;) {
        int irq = o->irq(ctx);

        t = o->ahora(ctx);
        if (irq) {
            if (plazos_irq_a_tiempo(t0, t, intervalo))
                return PLAZOS_SONDA_OBSERVADA;
            o->temprana(ctx, (t - t0) / 1000u);
            o->ack(ctx);
            if (rearmes == PLAZOS_SONDA_REARMES)
                return PLAZOS_SONDA_SIN_IRQ;
            rearmes++;
            t0 = o->ahora(ctx);
            if ((*err = o->armar(ctx, intervalo)) != 0)
                return PLAZOS_SONDA_ERROR;
            continue;
        }
        if (t - inicio >= limite)
            return PLAZOS_SONDA_SIN_IRQ;
    }
}
