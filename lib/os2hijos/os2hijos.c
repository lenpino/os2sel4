/*
 * Child processes of the OS/2 personality (Spec H7, R2; D-286): see os2hijos.h.
 */

#include "os2hijos.h"

#define NINGUNO (-1)

/* Result of looking at a wait: answer now, 128 now, or still pending. */
enum estado_espera { LISTA, SIN_HIJOS, PENDIENTE };

void os2hijos_init(struct os2hijos *h)
{
    uint32_t i;

    for (i = 0; i < OS2HIJOS_NODOS; i++)
        h->nodo[i].usado = 0;
    for (i = 0; i < OS2HIJOS_ESPERAS; i++)
        h->espera[i].usado = 0;
    h->orden = 0;
}

static int32_t buscar(const struct os2hijos *h, uint64_t procid)
{
    uint32_t i;

    for (i = 0; i < OS2HIJOS_NODOS; i++) {
        if (h->nodo[i].usado && h->nodo[i].procid == procid)
            return (int32_t)i;
    }
    return NINGUNO;
}

/* 1 if node j is a strict descendant of node i. */
static int desciende(const struct os2hijos *h, int32_t j, int32_t i)
{
    uint32_t pasos;
    int32_t k = h->nodo[j].padre;

    for (pasos = 0; k != NINGUNO && pasos < OS2HIJOS_NODOS; pasos++) {
        if (k == i)
            return 1;
        k = h->nodo[k].padre;
    }
    return 0;
}

/* 1 if node i or one of its descendants runs. */
static int arbol_vivo(const struct os2hijos *h, int32_t i)
{
    uint32_t j;

    if (h->nodo[i].vivo)
        return 1;
    for (j = 0; j < OS2HIJOS_NODOS; j++) {
        if (h->nodo[j].usado && h->nodo[j].vivo && desciende(h, (int32_t)j, i))
            return 1;
    }
    return 0;
}

static int esperable(const struct os2hijos_nodo *n)
{
    return n->modo == OS2HIJOS_EXEC_ASYNC || n->modo == OS2HIJOS_EXEC_ASYNCRESULT;
}

/*
 * Child of node p with that pid: one not collected first (alive or with its
 * result), else, with anclas, a collected one (an anchor of the tree).
 */
static int32_t hijo(const struct os2hijos *h, int32_t p, uint32_t pid, int anclas)
{
    int32_t ancla = NINGUNO;
    uint32_t i;

    for (i = 0; i < OS2HIJOS_NODOS; i++) {
        const struct os2hijos_nodo *n = &h->nodo[i];

        if (!n->usado || n->padre != p || n->pid != pid || !esperable(n))
            continue;
        if (!n->recogido)
            return (int32_t)i;
        ancla = (int32_t)i;
    }
    return anclas ? ancla : NINGUNO;
}

/* Frees node i if nothing keeps it, then the nodes that only it kept. */
static void liberar_si_puede(struct os2hijos *h, int32_t i)
{
    struct os2hijos_nodo *n = &h->nodo[i];
    int32_t padre = n->padre;
    uint32_t j;

    if (!n->usado || n->vivo || n->con_resultado || n->ficha_sync != 0)
        return;
    if (padre != NINGUNO && arbol_vivo(h, i))
        return;   /* an anchor of the tree of its parent */
    n->usado = 0;
    for (j = 0; j < OS2HIJOS_ESPERAS; j++) {
        if (h->espera[j].usado && h->espera[j].padre == i)
            h->espera[j].usado = 0;   /* their tokens went with os2hijos_fichas_de */
    }
    for (j = 0; j < OS2HIJOS_NODOS; j++) {
        if (h->nodo[j].usado && h->nodo[j].padre == i) {
            h->nodo[j].padre = NINGUNO;
            liberar_si_puede(h, (int32_t)j);
        }
    }
    if (padre != NINGUNO)
        liberar_si_puede(h, padre);
}

static void recoger(struct os2hijos *h, int32_t c, struct os2hijos_respuesta *r)
{
    struct os2hijos_nodo *n = &h->nodo[c];

    r->apiret = 0;
    r->terminate = n->terminate;
    r->result = n->result;
    r->pid = n->pid;
    n->con_resultado = 0;
    n->recogido = 1;
    liberar_si_puede(h, c);
}

/* What a wait of node p would get now; with LISTA, the result is collected into *r. */
static enum estado_espera mirar(struct os2hijos *h, int32_t p, uint32_t accion, uint32_t pid,
                                struct os2hijos_respuesta *r)
{
    int32_t c = NINGUNO, viva = NINGUNO;
    uint32_t i;

    if (pid == 0) {
        for (i = 0; i < OS2HIJOS_NODOS; i++) {
            const struct os2hijos_nodo *n = &h->nodo[i];

            if (!n->usado || n->padre != p || !esperable(n) || n->recogido)
                continue;
            if (n->con_resultado && (c == NINGUNO || n->orden < h->nodo[c].orden))
                c = (int32_t)i;
            if (n->vivo)
                viva = (int32_t)i;
        }
        if (c != NINGUNO) {
            recoger(h, c, r);
            return LISTA;
        }
        return viva != NINGUNO ? PENDIENTE : SIN_HIJOS;
    }
    c = hijo(h, p, pid, accion == OS2HIJOS_DCWA_PROCESSTREE);
    if (c == NINGUNO)
        return SIN_HIJOS;
    if (accion == OS2HIJOS_DCWA_PROCESSTREE ? arbol_vivo(h, c) : h->nodo[c].vivo)
        return PENDIENTE;
    if (!h->nodo[c].con_resultado)
        return SIN_HIJOS;   /* EXEC_ASYNC, or collected: no result (HIJOS, 2026-11-25b) */
    recoger(h, c, r);
    return LISTA;
}

static void sin_hijos(struct os2hijos_respuesta *r)
{
    r->apiret = OS2HIJOS_ERROR_WAIT_NO_CHILDREN;
    r->terminate = r->result = r->pid = 0;
}

int os2hijos_alta(struct os2hijos *h, uint64_t padre, uint64_t procid, uint32_t pid, uint32_t modo)
{
    int32_t p = padre != 0 ? buscar(h, padre) : NINGUNO;
    uint32_t i;

    if ((padre != 0 && p == NINGUNO) || buscar(h, procid) != NINGUNO)
        return -1;
    for (i = 0; i < OS2HIJOS_NODOS && h->nodo[i].usado; i++)
        ;
    if (i == OS2HIJOS_NODOS)
        return -1;
    h->nodo[i] = (struct os2hijos_nodo){ 1, 1, (uint8_t)(padre != 0 ? modo : OS2HIJOS_SIN_MODO), 0, 0, pid, procid,
                                         p, 0, 0, 0, 0 };
    return 0;
}

void os2hijos_ficha_sync(struct os2hijos *h, uint64_t procid, uint64_t ficha)
{
    int32_t i = buscar(h, procid);

    if (i != NINGUNO)
        h->nodo[i].ficha_sync = ficha;
}

uint32_t os2hijos_fin(struct os2hijos *h, uint64_t procid, uint32_t terminate, uint32_t result,
                      struct os2hijos_respuesta *r)
{
    int32_t x = buscar(h, procid), padre;
    struct os2hijos_nodo *n;
    uint32_t k = 0, i;

    if (x == NINGUNO || !h->nodo[x].vivo)
        return 0;
    n = &h->nodo[x];
    padre = n->padre;
    n->vivo = 0;
    n->terminate = terminate;
    n->result = result;
    if (n->ficha_sync != 0) {
        r[k++] = (struct os2hijos_respuesta){ n->ficha_sync, 1, 0, terminate, result, n->pid };
        n->ficha_sync = 0;
        n->recogido = 1;
    } else if (n->modo == OS2HIJOS_EXEC_ASYNCRESULT && padre != NINGUNO && h->nodo[padre].vivo) {
        n->con_resultado = 1;
        n->orden = ++h->orden;
    } else {
        n->recogido = 1;   /* EXEC_ASYNC, the startup list, or a parent that already ended */
    }
    /* As a parent: the results of its children are dropped; the live ones keep running. */
    for (i = 0; i < OS2HIJOS_NODOS; i++) {
        struct os2hijos_nodo *c = &h->nodo[i];

        if (c->usado && c->padre == x && c->con_resultado) {
            c->con_resultado = 0;
            c->recogido = 1;
        }
    }
    /* The waits that this end satisfies: every waiting process looks again. */
    for (i = 0; i < OS2HIJOS_ESPERAS; i++) {
        struct os2hijos_espera *w = &h->espera[i];
        struct os2hijos_respuesta s;
        enum estado_espera e;

        if (!w->usado)
            continue;
        e = mirar(h, w->padre, w->accion, w->pid, &s);
        if (e == PENDIENTE)
            continue;
        if (e == SIN_HIJOS)
            sin_hijos(&s);
        s.ficha = w->ficha;
        s.sync = 0;
        w->usado = 0;
        r[k++] = s;
    }
    /* The node and those it kept go once nothing needs them. */
    for (i = 0; i < OS2HIJOS_NODOS; i++) {
        if (h->nodo[i].usado && h->nodo[i].padre == x)
            liberar_si_puede(h, (int32_t)i);
    }
    liberar_si_puede(h, x);
    return k;
}

uint32_t os2hijos_fichas_de(struct os2hijos *h, uint64_t procid, uint64_t *f)
{
    int32_t x = buscar(h, procid);
    uint32_t k = 0, i;

    if (x == NINGUNO)
        return 0;
    for (i = 0; i < OS2HIJOS_ESPERAS; i++) {
        if (h->espera[i].usado && h->espera[i].padre == x) {
            f[k++] = h->espera[i].ficha;
            h->espera[i].usado = 0;
        }
    }
    for (i = 0; i < OS2HIJOS_NODOS; i++) {
        if (h->nodo[i].usado && h->nodo[i].padre == x && h->nodo[i].ficha_sync != 0) {
            f[k++] = h->nodo[i].ficha_sync;
            h->nodo[i].ficha_sync = 0;
        }
    }
    return k;
}

int os2hijos_interrupt(struct os2hijos *h, uint64_t ficha)
{
    uint32_t i;

    for (i = 0; i < OS2HIJOS_ESPERAS; i++) {
        if (h->espera[i].usado && h->espera[i].ficha == ficha) {
            h->espera[i].usado = 0;
            return 1;
        }
    }
    return 0;
}

uint32_t os2hijos_esperar(struct os2hijos *h, uint64_t procid, uint32_t accion, uint32_t opcion, uint32_t pid,
                          const struct os2hijos_diferir *d, struct os2hijos_respuesta *out)
{
    int32_t p;
    uint32_t i;
    uint64_t ficha;

    out->ficha = 0;
    out->sync = 0;
    sin_hijos(out);
    if (accion > OS2HIJOS_DCWA_PROCESSTREE || opcion > OS2HIJOS_DCWW_NOWAIT) {
        out->apiret = OS2HIJOS_ERROR_INVALID_DATA;   /* observed: 13 (HIJOS, «invalidos») */
        return out->apiret;
    }
    if ((p = buscar(h, procid)) == NINGUNO)
        return out->apiret;
    switch (mirar(h, p, accion, pid, out)) {
    case LISTA:
        return 0;
    case SIN_HIJOS:
        return out->apiret;
    case PENDIENTE:
        break;
    }
    if (opcion == OS2HIJOS_DCWW_NOWAIT) {
        out->apiret = OS2HIJOS_ERROR_CHILD_NOT_COMPLETE;
        return out->apiret;
    }
    for (i = 0; i < OS2HIJOS_ESPERAS && h->espera[i].usado; i++)
        ;
    if (i == OS2HIJOS_ESPERAS || (ficha = d->guardar(d->ctx)) == 0) {
        out->apiret = OS2HIJOS_ERROR_NOT_ENOUGH_MEMORY;
        return out->apiret;
    }
    h->espera[i] = (struct os2hijos_espera){ 1, accion, pid, p, ficha };
    return OS2HIJOS_DIFERIDA;
}

uint32_t os2hijos_matar(const struct os2hijos *h, uint64_t procid, uint32_t accion, uint32_t pid, uint64_t *m,
                        uint32_t *n)
{
    int32_t p = buscar(h, procid), c = NINGUNO;
    uint32_t i;

    *n = 0;
    if (accion > OS2HIJOS_DKP_PROCESS)
        return OS2HIJOS_ERROR_INVALID_DATA;
    for (i = 0; p != NINGUNO && pid != 0 && i < OS2HIJOS_NODOS; i++) {
        const struct os2hijos_nodo *x = &h->nodo[i];

        if (x->usado && x->vivo && x->padre == p && x->pid == pid)
            c = (int32_t)i;
    }
    if (c == NINGUNO)
        return OS2HIJOS_ERROR_INVALID_PROCID;   /* observed on a PID already collected (HIJOS, «vivo») */
    m[(*n)++] = h->nodo[c].procid;
    if (accion == OS2HIJOS_DKP_PROCESSTREE) {
        for (i = 0; i < OS2HIJOS_NODOS; i++) {
            if (h->nodo[i].usado && h->nodo[i].vivo && desciende(h, (int32_t)i, c))
                m[(*n)++] = h->nodo[i].procid;
        }
    }
    return 0;
}

uint32_t os2hijos_en_uso(const struct os2hijos *h)
{
    uint32_t i, n = 0;

    for (i = 0; i < OS2HIJOS_NODOS; i++)
        n += h->nodo[i].usado;
    return n;
}
