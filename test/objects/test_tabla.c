/*
 * Pruebas en el host de servers/objects/tabla.c (Spec S8, R6; D-124): menor
 * libre, índice exacto, ocupado, tabla llena, generación al reutilizar,
 * reserva cancelada, consulta, cierre y proc_exit.
 */

#include "prueba.h"
#include "tabla.h"

int prueba_fallas;
int prueba_checks;

#define PROCS 8
#define HANDLES 4
#define CONSOLA 3u
#define DISCO 6u

static struct tabla_proc procs[PROCS];
static struct tabla_ent ents[PROCS * HANDLES];
static struct tabla t;

static void preparar(void)
{
    tabla_init(&t, procs, ents, PROCS, HANDLES);
}

/* install completo: reserva y publica. */
static enum os_status instalar(os_procid_t p, uint32_t index, uint32_t owner, os_handle_t *h)
{
    enum os_status st = tabla_reservar(&t, p, index, h);

    if (st == OS_OK)
        tabla_publicar(&t, p, *h, owner, os_objid(1), 0xA);
    return st;
}

static void menor_libre_y_exacto(void)
{
    os_procid_t p = os_procid_make(3, 1);
    os_handle_t h;

    preparar();
    CHECK_EQ(instalar(p, 1, CONSOLA, &h), OS_OK);
    CHECK_EQ(os_handle_v(h), 1);
    CHECK_EQ(instalar(p, TABLA_MENOR_LIBRE, CONSOLA, &h), OS_OK);
    CHECK_EQ(os_handle_index(h), 0);
    CHECK_EQ(instalar(p, TABLA_MENOR_LIBRE, CONSOLA, &h), OS_OK);
    CHECK_EQ(os_handle_index(h), 2);
    CHECK_EQ(t.usados, 3);
    CHECK_EQ(t.procs, 1);
}

static void ocupado_y_rango(void)
{
    os_procid_t p = os_procid_make(3, 1);
    os_handle_t h;

    preparar();
    CHECK_EQ(instalar(p, 2, CONSOLA, &h), OS_OK);
    CHECK_EQ(tabla_reservar(&t, p, 2, &h), OS_ALREADY_EXISTS);
    CHECK_EQ(tabla_reservar(&t, p, HANDLES, &h), OS_INVALID_ARGUMENT);
    CHECK_EQ(tabla_reservar(&t, os_procid_make(0, 1), 0, &h), OS_INVALID_ARGUMENT);
    CHECK_EQ(tabla_reservar(&t, os_procid_make(PROCS, 1), 0, &h), OS_INVALID_ARGUMENT);
    /* Otra generación del mismo índice, con la tabla viva: NOT_FOUND. */
    CHECK_EQ(tabla_reservar(&t, os_procid_make(3, 2), 0, &h), OS_NOT_FOUND);
}

static void tabla_llena(void)
{
    os_procid_t p = os_procid_make(3, 1);
    os_handle_t h;
    uint32_t i;

    preparar();
    for (i = 0; i < HANDLES; i++)
        CHECK_EQ(instalar(p, TABLA_MENOR_LIBRE, CONSOLA, &h), OS_OK);
    CHECK_EQ(tabla_reservar(&t, p, TABLA_MENOR_LIBRE, &h), OS_QUOTA_EXCEEDED);
}

static void generacion_al_reutilizar(void)
{
    os_procid_t p = os_procid_make(3, 1);
    const struct tabla_ent *e;
    os_handle_t h, h2;

    preparar();
    CHECK_EQ(instalar(p, 1, CONSOLA, &h), OS_OK);
    CHECK_EQ(tabla_validar(&t, 3, h, &e), OS_OK);
    tabla_liberar(&t, 3, h);
    CHECK_EQ(t.usados, 0);
    CHECK_EQ(tabla_validar(&t, 3, h, &e), OS_INVALID_HANDLE);
    CHECK_EQ(instalar(p, 1, DISCO, &h2), OS_OK);
    CHECK_EQ(os_handle_index(h2), 1);
    CHECK_EQ(os_handle_gen(h2), os_handle_gen(h) + 1);
    /* El handle viejo no cierra el nuevo. */
    CHECK_EQ(tabla_validar(&t, 3, h, &e), OS_INVALID_HANDLE);
    CHECK_EQ(tabla_validar(&t, 3, h2, &e), OS_OK);
    CHECK_EQ(e->owner, DISCO);
}

static void reserva_cancelada(void)
{
    os_procid_t p = os_procid_make(3, 1);
    const struct tabla_ent *e;
    os_handle_t h, h2;

    preparar();
    CHECK_EQ(tabla_reservar(&t, p, 0, &h), OS_OK);
    /* Reservada: invisible para query y close (D-119). */
    CHECK_EQ(tabla_consultar(&t, 3, 0, &e, &h2), OS_INVALID_HANDLE);
    CHECK_EQ(tabla_validar(&t, 3, h, &e), OS_INVALID_HANDLE);
    CHECK_EQ(tabla_reservar(&t, p, 0, &h2), OS_ALREADY_EXISTS);
    tabla_cancelar(&t, p, h);
    CHECK_EQ(t.procs, 0);    /* la tabla se creó para ese install */
    CHECK_EQ(t.usados, 0);
    CHECK_EQ(tabla_reservar(&t, p, 0, &h2), OS_OK);
    CHECK_EQ(os_handle_gen(h2), os_handle_gen(h));   /* sin publicar, sin generación nueva */
}

static void consultar(void)
{
    os_procid_t p = os_procid_make(3, 1);
    const struct tabla_ent *e;
    os_handle_t h, q;

    preparar();
    CHECK_EQ(tabla_consultar(&t, 3, 0, &e, &q), OS_NOT_FOUND);
    CHECK_EQ(instalar(p, 1, CONSOLA, &h), OS_OK);
    CHECK_EQ(tabla_consultar(&t, 3, 1, &e, &q), OS_OK);
    CHECK_EQ(os_handle_v(q), os_handle_v(h));
    CHECK_EQ(e->owner, CONSOLA);
    CHECK_EQ(e->rights, 0xA);
    CHECK_EQ(tabla_consultar(&t, 3, 0, &e, &q), OS_INVALID_HANDLE);
    CHECK_EQ(tabla_consultar(&t, 3, HANDLES, &e, &q), OS_INVALID_ARGUMENT);
    CHECK_EQ(tabla_consultar(&t, 4, 1, &e, &q), OS_NOT_FOUND);
    CHECK_EQ(tabla_validar(&t, 3, os_handle_make(HANDLES + 5, 0), &e), OS_INVALID_HANDLE);
}

static void proc_exit(void)
{
    os_procid_t p = os_procid_make(3, 1);
    struct tabla_proc *tp;
    uint32_t owners[4];
    os_handle_t h;

    preparar();
    CHECK_EQ(instalar(p, 0, CONSOLA, &h), OS_OK);
    CHECK_EQ(instalar(p, 1, CONSOLA, &h), OS_OK);
    CHECK_EQ(instalar(p, 2, DISCO, &h), OS_OK);
    CHECK_EQ(instalar(os_procid_make(5, 1), 0, CONSOLA, &h), OS_OK);
    CHECK(tabla_de(&t, os_procid_make(3, 2)) == 0);
    tp = tabla_de(&t, p);
    CHECK(tp != 0);
    CHECK_EQ(tabla_duenos(tp, HANDLES, owners, 4), 2);
    CHECK_EQ(owners[0], CONSOLA);
    CHECK_EQ(owners[1], DISCO);
    tabla_borrar(&t, tp);
    CHECK_EQ(t.usados, 1);
    CHECK_EQ(t.procs, 1);
    CHECK(tabla_de(&t, p) == 0);
    /* El proceso siguiente del mismo índice recibe generaciones nuevas. */
    CHECK_EQ(instalar(os_procid_make(3, 2), 1, CONSOLA, &h), OS_OK);
    CHECK_EQ(os_handle_gen(h), 1);
}

int main(void)
{
    PRUEBA(menor_libre_y_exacto);
    PRUEBA(ocupado_y_rango);
    PRUEBA(tabla_llena);
    PRUEBA(generacion_al_reutilizar);
    PRUEBA(reserva_cancelada);
    PRUEBA(consultar);
    PRUEBA(proc_exit);
    return PRUEBA_FIN();
}
