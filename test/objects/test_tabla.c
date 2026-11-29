/*
 * Host tests of servers/objects/tabla.c (Spec S8, R6; D-124): lowest free,
 * exact index, occupied, full table, generation on reuse, cancelled
 * reservation, query, close and proc_exit; pending entries and the
 * proc_exit by owner (BUG-002); a cancelled reservation keeps an existing
 * empty table (BUG-008). Spec H7, R3 (D-294): the word of the personality
 * of each entry, the empty table of tabla_crear and set_attrs.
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

/* Full install: reserve and publish. */
static enum os_status instalar(os_procid_t p, uint32_t index, uint32_t owner, os_handle_t *h)
{
    enum os_status st = tabla_reservar(&t, p, index, h);

    if (st == OS_OK)
        tabla_publicar(&t, p, *h, owner, os_objid(1), 0xA, 0x42u);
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
    /* Another generation of the same index, with the table alive: NOT_FOUND. */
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
    /* The old handle does not close the new one. */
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
    /* Reserved: invisible to query and close (D-119). */
    CHECK_EQ(tabla_consultar(&t, 3, 0, &e, &h2), OS_INVALID_HANDLE);
    CHECK_EQ(tabla_validar(&t, 3, h, &e), OS_INVALID_HANDLE);
    CHECK_EQ(tabla_reservar(&t, p, 0, &h2), OS_ALREADY_EXISTS);
    tabla_cancelar(&t, p, h);
    CHECK_EQ(t.procs, 0);    /* the table was created for that install */
    CHECK_EQ(t.usados, 0);
    CHECK_EQ(tabla_reservar(&t, p, 0, &h2), OS_OK);
    CHECK_EQ(os_handle_gen(h2), os_handle_gen(h));   /* not published, no new generation */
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
    /* The next process of the same index gets new generations. */
    CHECK_EQ(instalar(os_procid_make(3, 2), 1, CONSOLA, &h), OS_OK);
    CHECK_EQ(os_handle_gen(h), 1);
}

/* BUG-002: a pending entry is invisible, keeps its index and its owner, and is freed by owner. */
static void pendiente_y_salida_por_dueno(void)
{
    os_procid_t p = os_procid_make(3, 1);
    const struct tabla_ent *e;
    struct tabla_proc *tp;
    uint32_t owners[4];
    os_handle_t h, hp, q;

    preparar();
    CHECK_EQ(instalar(p, 0, CONSOLA, &h), OS_OK);
    CHECK_EQ(tabla_reservar(&t, p, TABLA_MENOR_LIBRE, &hp), OS_OK);
    tabla_pendiente(&t, p, hp, DISCO);
    CHECK_EQ(os_handle_index(hp), 1);
    CHECK_EQ(tabla_consultar(&t, 3, 1, &e, &q), OS_INVALID_HANDLE);
    CHECK_EQ(tabla_validar(&t, 3, hp, &e), OS_INVALID_HANDLE);
    CHECK_EQ(t.usados, 1);
    /* Its index is not free; a second pending of the same handle changes nothing. */
    CHECK_EQ(tabla_reservar(&t, p, TABLA_MENOR_LIBRE, &h), OS_OK);
    CHECK_EQ(os_handle_index(h), 2);
    tabla_cancelar(&t, p, h);
    tabla_pendiente(&t, p, hp, CONSOLA);
    tp = tabla_de(&t, p);
    CHECK_EQ(tabla_duenos(tp, HANDLES, owners, 4), 2);
    CHECK_EQ(owners[0], CONSOLA);
    CHECK_EQ(owners[1], DISCO);
    /* The console accepts its drop_all: its entry goes, the pending one of the disk stays. */
    tabla_soltar_dueno(&t, tp, CONSOLA);
    CHECK_EQ(t.usados, 0);
    CHECK_EQ(tp->n, 1);
    CHECK_EQ(tabla_duenos(tp, HANDLES, owners, 4), 1);
    CHECK_EQ(owners[0], DISCO);
    CHECK(tabla_de(&t, p) == tp);
    tabla_soltar_dueno(&t, tp, DISCO);
    CHECK_EQ(tp->n, 0);
    CHECK_EQ(tabla_duenos(tp, HANDLES, owners, 4), 0);
    tabla_borrar(&t, tp);
    CHECK_EQ(t.procs, 0);
    /* The freed occupied entry got a new generation; the pending one, never published, did not. */
    CHECK_EQ(instalar(os_procid_make(3, 2), 0, CONSOLA, &h), OS_OK);
    CHECK_EQ(os_handle_gen(h), 1);
    CHECK_EQ(instalar(os_procid_make(3, 2), 1, CONSOLA, &h), OS_OK);
    CHECK_EQ(os_handle_gen(h), 0);
}

/* BUG-008: cancelling a reservation keeps a table that existed before it, even empty. */
static void cancelar_en_tabla_vacia(void)
{
    os_procid_t p = os_procid_make(3, 1);
    os_handle_t h;

    preparar();
    CHECK_EQ(instalar(p, 0, CONSOLA, &h), OS_OK);
    tabla_liberar(&t, 3, h);
    CHECK_EQ(procs[3].n, 0);
    CHECK_EQ(t.procs, 1);
    CHECK_EQ(tabla_reservar(&t, p, TABLA_MENOR_LIBRE, &h), OS_OK);
    tabla_cancelar(&t, p, h);
    CHECK(tabla_de(&t, p) == &procs[3]);
    CHECK_EQ(t.procs, 1);
    CHECK_EQ(procs[3].n, 0);
    /* The next reservation finds the same table. */
    CHECK_EQ(tabla_reservar(&t, p, TABLA_MENOR_LIBRE, &h), OS_OK);
    CHECK_EQ(os_handle_index(h), 0);
    CHECK_EQ(os_handle_gen(h), 1);
    CHECK_EQ(t.procs, 1);
    /* A table created and emptied by a cancelled reservation still goes away. */
    CHECK_EQ(tabla_reservar(&t, os_procid_make(5, 1), 0, &h), OS_OK);
    CHECK_EQ(t.procs, 2);
    tabla_cancelar(&t, os_procid_make(5, 1), h);
    CHECK_EQ(t.procs, 1);
    CHECK(tabla_de(&t, os_procid_make(5, 1)) == 0);
}

/* Spec H7, R3 (D-294): the word is published with the entry and goes away with it. */
static void atributos(void)
{
    os_procid_t p = os_procid_make(3, 1);
    const struct tabla_ent *e;
    os_handle_t h, h2;

    preparar();
    CHECK_EQ(instalar(p, 1, CONSOLA, &h), OS_OK);
    CHECK_EQ(tabla_consultar(&t, 3, 1, &e, &h2), OS_OK);
    CHECK_EQ(e->attrs, 0x42u);
    /* attrs = (attrs & ~mask) | (value & mask): the access and sharing bits stay. */
    CHECK_EQ(tabla_fijar_attrs(&t, 3, 1, 0x7080u, 0x80u), OS_OK);
    CHECK_EQ(e->attrs, 0xC2u);
    CHECK_EQ(tabla_fijar_attrs(&t, 3, 1, 0x7080u, 0xFFFFFFFFu), OS_OK);
    CHECK_EQ(e->attrs, 0x70C2u);
    CHECK_EQ(tabla_fijar_attrs(&t, 3, 1, 0x7080u, 0), OS_OK);
    CHECK_EQ(e->attrs, 0x42u);
    /* Only an occupied entry of a live table, in range. */
    CHECK_EQ(tabla_fijar_attrs(&t, 3, 0, 0x80u, 0x80u), OS_INVALID_HANDLE);
    CHECK_EQ(tabla_fijar_attrs(&t, 3, HANDLES, 0x80u, 0x80u), OS_INVALID_ARGUMENT);
    CHECK_EQ(tabla_fijar_attrs(&t, 4, 1, 0x80u, 0x80u), OS_NOT_FOUND);
    CHECK_EQ(tabla_fijar_attrs(&t, PROCS, 1, 0x80u, 0x80u), OS_NOT_FOUND);
    /* close: the free entry has no word; a new entry at the same index starts from its own. */
    tabla_liberar(&t, 3, h);
    CHECK_EQ(ents[3 * HANDLES + 1].attrs, 0);
    CHECK_EQ(tabla_reservar(&t, p, 1, &h), OS_OK);
    tabla_publicar(&t, p, h, CONSOLA, os_objid(1), 0xA, 0x22u);
    CHECK_EQ(tabla_consultar(&t, 3, 1, &e, &h2), OS_OK);
    CHECK_EQ(e->attrs, 0x22u);
    /* proc_exit by owner and the deletion of the table clear the words too. */
    CHECK_EQ(instalar(p, 2, DISCO, &h), OS_OK);
    tabla_soltar_dueno(&t, &procs[3], DISCO);
    CHECK_EQ(ents[3 * HANDLES + 2].attrs, 0);
    tabla_borrar(&t, &procs[3]);
    CHECK_EQ(ents[3 * HANDLES + 1].attrs, 0);
}

/* Spec H7, R3 (D-287): the empty table of a child that inherits nothing. */
static void crear_vacia(void)
{
    os_procid_t p = os_procid_make(3, 1);
    os_handle_t h;

    preparar();
    CHECK_EQ(tabla_crear(&t, p), OS_OK);
    CHECK(tabla_de(&t, p) == &procs[3]);
    CHECK_EQ(t.procs, 1);
    CHECK_EQ(procs[3].n, 0);
    CHECK_EQ(tabla_crear(&t, p), OS_ALREADY_EXISTS);
    CHECK_EQ(tabla_crear(&t, os_procid_make(3, 2)), OS_ALREADY_EXISTS);   /* another generation */
    CHECK_EQ(tabla_crear(&t, os_procid_make(0, 1)), OS_INVALID_ARGUMENT);
    CHECK_EQ(tabla_crear(&t, os_procid_make(PROCS, 1)), OS_INVALID_ARGUMENT);
    CHECK_EQ(tabla_crear(&t, os_procid((uint64_t)1 << 24 | 3)), OS_INVALID_ARGUMENT);
    /* A cancelled reservation does not delete a table that it did not create. */
    CHECK_EQ(tabla_reservar(&t, p, 0, &h), OS_OK);
    tabla_cancelar(&t, p, h);
    CHECK(tabla_de(&t, p) == &procs[3]);
    CHECK_EQ(t.procs, 1);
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
    PRUEBA(pendiente_y_salida_por_dueno);
    PRUEBA(cancelar_en_tabla_vacia);
    PRUEBA(atributos);
    PRUEBA(crear_vacia);
    return PRUEBA_FIN();
}
