/* Core of the pipes server (Spec H7, R4; D-285, D-295, D-296). See pipes.h. */

#include "pipes.h"

void pipes_init(struct pipes *p, struct pipes_pipe *pipes, uint32_t max_pipes, struct pipes_ref *refs,
                uint32_t max_refs, struct pipes_op *ops, uint32_t max_ops, uint8_t *espacio, uint8_t *bloque_usado,
                uint32_t n_bloques, const struct pipes_fn *fn, struct marks *marks)
{
    uint32_t i;

    p->pipes = pipes;
    p->max_pipes = max_pipes;
    p->refs = refs;
    p->max_refs = max_refs;
    p->ops = ops;
    p->max_ops = max_ops;
    p->espacio = espacio;
    p->bloque_usado = bloque_usado;
    p->n_bloques = n_bloques;
    p->fn = *fn;
    p->marks = marks;
    for (i = 0; i < max_pipes; i++) {
        pipes[i].gen = 0;
        pipes[i].usado = 0;
    }
    for (i = 0; i < max_refs; i++)
        refs[i].usada = 0;
    for (i = 0; i < max_ops; i++)
        ops[i].usada = 0;
    for (i = 0; i < n_bloques; i++)
        bloque_usado[i] = 0;
}

/* --- Buffer: a ring over contiguous blocks ------------------------------------------- */

static uint8_t *base(struct pipes *p, const struct pipes_pipe *pp)
{
    return p->espacio + (uint64_t)pp->bloque * PIPES_BLOQUE;
}

/* Copies into the ring as much of len bytes of src as fits; returns how many. */
static uint32_t meter(struct pipes *p, struct pipes_pipe *pp, const uint8_t *src, uint32_t len)
{
    uint8_t *b = base(p, pp);
    uint32_t libre = pp->cap - pp->n, c = len < libre ? len : libre, i, k;

    for (i = 0, k = (pp->ini + pp->n) % pp->cap; i < c; i++, k = k + 1 == pp->cap ? 0 : k + 1)
        b[k] = src[i];
    pp->n += c;
    return c;
}

/* Takes from the ring at most len bytes into dst; returns how many. */
static uint32_t sacar(struct pipes *p, struct pipes_pipe *pp, uint8_t *dst, uint32_t len)
{
    const uint8_t *b = base(p, pp);
    uint32_t c = len < pp->n ? len : pp->n, i;

    for (i = 0; i < c; i++) {
        dst[i] = b[pp->ini];
        pp->ini = pp->ini + 1 == pp->cap ? 0 : pp->ini + 1;
    }
    pp->n -= c;
    if (pp->n == 0)
        pp->ini = 0;
    return c;
}

/* First fit of a run of blocks; returns the first one, or n_bloques if none. */
static uint32_t reservar_bloques(struct pipes *p, uint32_t bloques)
{
    uint32_t i, corrida = 0;

    for (i = 0; i < p->n_bloques; i++) {
        corrida = p->bloque_usado[i] ? 0 : corrida + 1;
        if (corrida == bloques) {
            uint32_t ini = i + 1 - bloques, k;

            for (k = ini; k <= i; k++)
                p->bloque_usado[k] = 1;
            return ini;
        }
    }
    return p->n_bloques;
}

static void liberar_pipe(struct pipes *p, uint32_t i)
{
    struct pipes_pipe *pp = &p->pipes[i];
    uint32_t k;

    for (k = pp->bloque; k < pp->bloque + pp->bloques; k++)
        p->bloque_usado[k] = 0;
    pp->usado = 0;
    if (++pp->gen == 0)
        pp->gen = 1;
}

/* --- Queues of operations ----------------------------------------------------------- */

static void encolar(struct pipes *p, struct pipes_pipe *pp, uint32_t lado, uint32_t k)
{
    p->ops[k].sig = 0;
    if (pp->cola[lado] == 0)
        pp->cola[lado] = k + 1;
    else
        p->ops[pp->fin[lado] - 1].sig = k + 1;
    pp->fin[lado] = k + 1;
}

static void quitar(struct pipes *p, struct pipes_pipe *pp, uint32_t lado, uint32_t k)
{
    uint32_t ant = 0, x = pp->cola[lado];

    while (x != 0 && x != k + 1) {
        ant = x;
        x = p->ops[x - 1].sig;
    }
    if (x == 0)
        return;
    if (ant == 0)
        pp->cola[lado] = p->ops[k].sig;
    else
        p->ops[ant - 1].sig = p->ops[k].sig;
    if (pp->fin[lado] == k + 1)
        pp->fin[lado] = ant;
}

/* Ends an operation: out of its queue, record freed, its end released. */
static void cerrar_op(struct pipes *p, uint32_t k)
{
    struct pipes_op *op = &p->ops[k];
    struct pipes_pipe *pp = &p->pipes[op->pipe];

    quitar(p, pp, op->lado, k);
    op->usada = 0;
    pp->cuenta[op->lado]--;
}

/* A waiting write ends with st (OS_OK: all written; OS_PEER_CLOSED: 0). */
static void completar_escritura(struct pipes *p, uint32_t k, enum os_status st)
{
    struct pipes_op *op = &p->ops[k];

    p->fn.responder_escritura(p->fn.ctx, op->ficha, st, st == OS_OK ? op->hecho : 0);
    cerrar_op(p, k);
}

/* A waiting read ends with what the pipe has, up to its length (0: end of data).
 * The bytes go to its destination only now (D-295, 2). */
static void completar_lectura(struct pipes *p, uint32_t k)
{
    struct pipes_op *op = &p->ops[k];
    struct pipes_pipe *pp = &p->pipes[op->pipe];
    uint32_t m;

    if (op->ventana != 0) {
        m = sacar(p, pp, op->ventana, op->largo);
        p->fn.responder_lectura(p->fn.ctx, op->ficha, 0, m);
    } else {
        m = sacar(p, pp, op->datos, op->largo);
        p->fn.responder_lectura(p->fn.ctx, op->ficha, op->datos, m);
    }
    cerrar_op(p, k);
}

/* Moves data between the waiting operations of pipe i while something advances:
 * reads first (they free room), then writes in their order. */
static void avanzar(struct pipes *p, uint32_t i)
{
    struct pipes_pipe *pp = &p->pipes[i];
    int cambio;

    do {
        cambio = 0;
        while (pp->cola[PIPES_LECTURA] != 0 && pp->n > 0) {
            completar_lectura(p, pp->cola[PIPES_LECTURA] - 1);
            cambio = 1;
        }
        while (pp->cola[PIPES_ESCRITURA] != 0) {
            uint32_t k = pp->cola[PIPES_ESCRITURA] - 1;
            struct pipes_op *op = &p->ops[k];
            const uint8_t *src = op->ventana != 0 ? op->ventana : op->datos;
            uint32_t c = meter(p, pp, src + op->hecho, op->largo - op->hecho);

            op->hecho += c;
            if (op->hecho == op->largo) {
                completar_escritura(p, k, OS_OK);
                cambio = 1;
                continue;
            }
            if (c != 0)
                cambio = 1;
            break;
        }
    } while (cambio);
}

/* The effects of an end whose count reached 0 (D-295, 4), and the free of the
 * pipe when both did. */
static void revisar(struct pipes *p, uint32_t i)
{
    struct pipes_pipe *pp = &p->pipes[i];

    if (!pp->usado)
        return;
    if (pp->cuenta[PIPES_LECTURA] == 0) {
        pp->n = pp->ini = 0;
        while (pp->cola[PIPES_ESCRITURA] != 0)
            completar_escritura(p, pp->cola[PIPES_ESCRITURA] - 1, OS_PEER_CLOSED);
    }
    if (pp->cuenta[PIPES_ESCRITURA] == 0) {
        while (pp->cola[PIPES_LECTURA] != 0)
            completar_lectura(p, pp->cola[PIPES_LECTURA] - 1);
    }
    if (pp->cuenta[PIPES_LECTURA] == 0 && pp->cuenta[PIPES_ESCRITURA] == 0)
        liberar_pipe(p, i);
}

/* --- References ------------------------------------------------------------------------ */

static uint32_t ref_libre(const struct pipes *p, uint32_t desde)
{
    uint32_t i;

    for (i = desde; i < p->max_refs && p->refs[i].usada; i++)
        ;
    return i;
}

static void ref_poner(struct pipes *p, uint32_t r, uint32_t pipe, uint32_t lado, uint32_t rights, os_procid_t proc,
                      os_handle_t h)
{
    p->refs[r].usada = 1;
    p->refs[r].pipe = pipe;
    p->refs[r].lado = lado;
    p->refs[r].rights = rights;
    p->refs[r].proc = proc;
    p->refs[r].h = h;
    p->pipes[pipe].cuenta[lado]++;
}

enum os_status pipes_crear(struct pipes *p, os_procid_t proc, os_handle_t h_r, os_handle_t h_w, uint32_t size,
                           os_objid_t *obj, uint32_t *rights_r, uint32_t *rights_w)
{
    struct pipes_pipe *pp;
    uint32_t i, bloques, bloque, r1, r2;

    if (size == 0)
        return OS_INVALID_ARGUMENT;
    for (i = 0; i < p->max_pipes && p->pipes[i].usado; i++)
        ;
    if (i == p->max_pipes)
        return OS_NO_MEMORY;
    bloques = size / PIPES_BLOQUE + (size % PIPES_BLOQUE != 0);
    if (bloques > p->n_bloques || (bloque = reservar_bloques(p, bloques)) == p->n_bloques)
        return OS_NO_MEMORY;
    pp = &p->pipes[i];
    if (pp->gen == 0)
        pp->gen = 1;
    pp->usado = 1;
    pp->cap = size;
    pp->ini = pp->n = 0;
    pp->bloque = bloque;
    pp->bloques = bloques;
    pp->cuenta[0] = pp->cuenta[1] = 0;
    pp->cola[0] = pp->cola[1] = pp->fin[0] = pp->fin[1] = 0;
    /* Both references or none (D-295, 1): a failure on the second end undoes the first. */
    if ((r1 = ref_libre(p, 0)) == p->max_refs || (r2 = ref_libre(p, r1 + 1)) == p->max_refs) {
        liberar_pipe(p, i);
        return OS_QUOTA_EXCEEDED;
    }
    ref_poner(p, r1, i, PIPES_LECTURA, PIPES_DERECHOS_LECTURA, proc, h_r);
    ref_poner(p, r2, i, PIPES_ESCRITURA, PIPES_DERECHOS_ESCRITURA, proc, h_w);
    *obj = os_objid((uint64_t)pp->gen << 32 | i);
    *rights_r = PIPES_DERECHOS_LECTURA;
    *rights_w = PIPES_DERECHOS_ESCRITURA;
    return OS_OK;
}

enum os_status pipes_agregar(struct pipes *p, os_procid_t proc, os_handle_t h, os_objid_t obj, uint32_t rights)
{
    uint64_t v = os_objid_v(obj);
    uint32_t i = (uint32_t)v, lado, r;

    if (i >= p->max_pipes || !p->pipes[i].usado || p->pipes[i].gen != (uint32_t)(v >> 32))
        return OS_NOT_FOUND;
    if ((rights & PIPES_DERECHO_LEER) != 0 && (rights & ~PIPES_DERECHOS_LECTURA) == 0)
        lado = PIPES_LECTURA;
    else if ((rights & PIPES_DERECHO_ESCRIBIR) != 0 && (rights & ~PIPES_DERECHOS_ESCRITURA) == 0)
        lado = PIPES_ESCRITURA;
    else
        return OS_ACCESS_DENIED;
    if (p->pipes[i].cuenta[lado] == 0)
        return OS_NOT_FOUND;
    if ((r = ref_libre(p, 0)) == p->max_refs)
        return OS_QUOTA_EXCEEDED;
    ref_poner(p, r, i, lado, rights, proc, h);
    return OS_OK;
}

static void soltar_ref(struct pipes *p, uint32_t r)
{
    uint32_t i = p->refs[r].pipe;

    p->refs[r].usada = 0;
    p->pipes[i].cuenta[p->refs[r].lado]--;
    revisar(p, i);
}

void pipes_soltar(struct pipes *p, os_procid_t proc, os_handle_t h)
{
    uint32_t r;

    for (r = 0; r < p->max_refs; r++) {
        if (p->refs[r].usada && os_procid_v(p->refs[r].proc) == os_procid_v(proc) &&
            os_handle_v(p->refs[r].h) == os_handle_v(h)) {
            soltar_ref(p, r);
            return;
        }
    }
}

void pipes_soltar_todo(struct pipes *p, os_procid_t proc)
{
    uint32_t r;

    for (r = 0; r < p->max_refs; r++)
        if (p->refs[r].usada && os_procid_v(p->refs[r].proc) == os_procid_v(proc))
            soltar_ref(p, r);
}

static int buscar_ref(const struct pipes *p, uint32_t pid, os_handle_t h, uint32_t *r)
{
    uint32_t i;

    for (i = 0; i < p->max_refs; i++) {
        if (p->refs[i].usada && os_procid_index(p->refs[i].proc) == pid &&
            os_handle_v(p->refs[i].h) == os_handle_v(h)) {
            *r = i;
            return 1;
        }
    }
    return 0;
}

enum os_status pipes_ref_de(const struct pipes *p, uint32_t pid, os_handle_t h, uint32_t *rights, uint32_t *lado)
{
    uint32_t r;

    if (!buscar_ref(p, pid, h, &r))
        return OS_INVALID_HANDLE;
    *rights = p->refs[r].rights;
    *lado = p->refs[r].lado;
    return OS_OK;
}

/* --- Reads and writes ------------------------------------------------------------------ */

/* A record and a token for an operation that waits; k = max_ops if there is none. */
static uint32_t nueva_op(struct pipes *p, uint64_t *ficha)
{
    uint32_t k;

    for (k = 0; k < p->max_ops && p->ops[k].usada; k++)
        ;
    if (k == p->max_ops)
        return k;
    if ((*ficha = p->fn.diferir(p->fn.ctx)) == 0)
        return p->max_ops;
    return k;
}

enum os_status pipes_escribir(struct pipes *p, uint32_t pid, uint32_t tid, os_handle_t h, const uint8_t *buf,
                              uint32_t len, int ventana, uint32_t *escritos, int *diferida)
{
    struct pipes_pipe *pp;
    struct pipes_op *op;
    uint32_t r, i, k, c = 0, j;
    uint64_t ficha = 0;

    *escritos = 0;
    *diferida = 0;
    if (!buscar_ref(p, pid, h, &r))
        return OS_INVALID_HANDLE;
    if ((p->refs[r].rights & PIPES_DERECHO_ESCRIBIR) == 0)
        return OS_ACCESS_DENIED;
    i = p->refs[r].pipe;
    pp = &p->pipes[i];
    if (pp->cuenta[PIPES_LECTURA] == 0)
        return OS_PEER_CLOSED;
    if (len == 0)
        return OS_OK;
    if (pp->cola[PIPES_ESCRITURA] == 0 && pp->cap - pp->n >= len) {
        meter(p, pp, buf, len);
        avanzar(p, i);
        *escritos = len;
        return OS_OK;
    }
    /* It would wait: with the mark, INTERRUPTED and nothing written (Spec H10, H10d). */
    if (marks_decide(p->marks, pid, tid, 0) == MARKS_INTERRUPTED)
        return OS_INTERRUPTED;
    /* It waits (D-295, 5: what fits now, the rest later, behind the earlier writes). */
    if ((!ventana && len > PIPES_EN_LINEA) || (k = nueva_op(p, &ficha)) == p->max_ops)
        return OS_IO_ERROR;
    if (pp->cola[PIPES_ESCRITURA] == 0)
        c = meter(p, pp, buf, len);
    op = &p->ops[k];
    op->usada = 1;
    op->pipe = i;
    op->lado = PIPES_ESCRITURA;
    op->pid = pid;
    op->tid = tid;
    op->largo = len;
    op->hecho = c;
    op->ficha = ficha;
    op->ventana = ventana ? (uint8_t *)buf : 0;
    if (!ventana)
        for (j = 0; j < len; j++)
            op->datos[j] = buf[j];
    pp->cuenta[PIPES_ESCRITURA]++;
    encolar(p, pp, PIPES_ESCRITURA, k);
    *diferida = 1;
    avanzar(p, i);
    return OS_OK;
}

enum os_status pipes_leer(struct pipes *p, uint32_t pid, uint32_t tid, os_handle_t h, uint8_t *buf, uint32_t len,
                          int ventana, int continuacion, uint32_t *n, int *diferida)
{
    struct pipes_pipe *pp;
    struct pipes_op *op;
    uint32_t r, i, k;
    uint64_t ficha = 0;

    *n = 0;
    *diferida = 0;
    if (!buscar_ref(p, pid, h, &r))
        return OS_INVALID_HANDLE;
    if ((p->refs[r].rights & PIPES_DERECHO_LEER) == 0)
        return OS_ACCESS_DENIED;
    i = p->refs[r].pipe;
    pp = &p->pipes[i];
    if (len == 0)
        return OS_OK;
    if (pp->n > 0) {
        *n = sacar(p, pp, buf, len);   /* a partial read: what there is (PIPES, parcial) */
        avanzar(p, i);
        return OS_OK;
    }
    /* Empty: end of data without writers; a continuation chunk never waits (D-296, 2). */
    if (pp->cuenta[PIPES_ESCRITURA] == 0 || continuacion)
        return OS_OK;
    if (marks_decide(p->marks, pid, tid, 0) == MARKS_INTERRUPTED)
        return OS_INTERRUPTED;
    if ((!ventana && len > PIPES_EN_LINEA) || (k = nueva_op(p, &ficha)) == p->max_ops)
        return OS_IO_ERROR;
    op = &p->ops[k];
    op->usada = 1;
    op->pipe = i;
    op->lado = PIPES_LECTURA;
    op->pid = pid;
    op->tid = tid;
    op->largo = len;
    op->hecho = 0;
    op->ficha = ficha;
    op->ventana = ventana ? buf : 0;
    pp->cuenta[PIPES_LECTURA]++;
    encolar(p, pp, PIPES_LECTURA, k);
    *diferida = 1;
    return OS_OK;
}

/* --- Drain and exit --------------------------------------------------------------------- */

/* Takes the operations of pid, of thread tid or of any thread with todos out
 * of their queues: dropped without a reply, or answered INTERRUPTED with
 * interrumpir. */
static void descartar_ops(struct pipes *p, uint32_t pid, uint32_t tid, int todos, int interrumpir)
{
    uint32_t k;

    for (k = 0; k < p->max_ops; k++) {
        struct pipes_op *op = &p->ops[k];
        uint32_t i;

        if (!op->usada || op->pid != pid || (!todos && op->tid != tid))
            continue;
        i = op->pipe;
        if (interrumpir)
            p->fn.interrumpida(p->fn.ctx, op->ficha, op->lado, op->hecho);
        else
            p->fn.descartar(p->fn.ctx, op->ficha);
        cerrar_op(p, k);
        /* The written bytes stay; the next write may go on, or the end may have closed. */
        avanzar(p, i);
        revisar(p, i);
    }
}

void pipes_drenar(struct pipes *p, uint32_t pid, uint32_t tid)
{
    marks_clear(p->marks, pid, tid);
    descartar_ops(p, pid, tid, 0, 0);
}

void pipes_salir(struct pipes *p, os_procid_t proc)
{
    marks_clear_process(p->marks, os_procid_index(proc));
    descartar_ops(p, os_procid_index(proc), 0, 1, 0);
    pipes_soltar_todo(p, proc);
}

void pipes_raise(struct pipes *p, uint32_t pid, uint32_t tid)
{
    marks_set(p->marks, pid, tid);
    descartar_ops(p, pid, tid, 0, 1);
}

void pipes_clear(struct pipes *p, uint32_t pid, uint32_t tid)
{
    marks_clear(p->marks, pid, tid);
}

void pipes_cuentas(const struct pipes *p, uint32_t *pipes, uint32_t *refs, uint32_t *ops, uint32_t *bloques)
{
    uint32_t i;

    *pipes = *refs = *ops = *bloques = 0;
    for (i = 0; i < p->max_pipes; i++)
        *pipes += p->pipes[i].usado != 0;
    for (i = 0; i < p->max_refs; i++)
        *refs += p->refs[i].usada != 0;
    for (i = 0; i < p->max_ops; i++)
        *ops += p->ops[i].usada != 0;
    for (i = 0; i < p->n_bloques; i++)
        *bloques += p->bloque_usado[i] != 0;
}
