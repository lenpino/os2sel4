/*
 * Host tests of the deadline queue of the time server (Spec ST, R3):
 * order, cancellation, proclife and full queue.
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

int main(void)
{
    PRUEBA(orden);
    PRUEBA(cancelacion);
    PRUEBA(proclife);
    PRUEBA(cola_llena);
    return PRUEBA_FIN();
}
