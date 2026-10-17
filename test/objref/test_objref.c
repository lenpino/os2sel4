/*
 * Pruebas en el host de lib/objref/ (Spec S8, R5; D-122): alta, baja, baja
 * total, validación por índice y generación del handle, generación del
 * proceso, derechos y tabla llena.
 */

#include "objref.h"
#include "prueba.h"

int prueba_fallas;
int prueba_checks;

#define MAX 4
#define PIDS 8

static struct objref_ent ents[MAX];
static uint32_t vigente[PIDS];
static struct objref_tabla t;

static void preparar(void)
{
    objref_init(&t, ents, MAX, vigente, PIDS);
}

static void alta_y_validar(void)
{
    os_objid_t obj = os_objid(0);

    preparar();
    CHECK_EQ(objref_alta(&t, os_procid_make(3, 1), os_handle_make(1, 7), os_objid(1), OBJREF_WRITE | OBJREF_QUERY),
             OS_OK);
    CHECK_EQ(t.n, 1);
    CHECK_EQ(objref_validar(&t, 3, os_handle_make(1, 7), OBJREF_WRITE, &obj), OS_OK);
    CHECK_EQ(os_objid_v(obj), 1);
    CHECK_EQ(objref_validar(&t, 3, os_handle_make(1, 7), 0, &obj), OS_OK);   /* solo existencia */
    /* Derecho faltante, otro handle, otra generación del handle, otro PID. */
    CHECK_EQ(objref_validar(&t, 3, os_handle_make(1, 7), OBJREF_SEEK, &obj), OS_ACCESS_DENIED);
    CHECK_EQ(objref_validar(&t, 3, os_handle_make(2, 7), OBJREF_WRITE, &obj), OS_INVALID_HANDLE);
    CHECK_EQ(objref_validar(&t, 3, os_handle_make(1, 8), OBJREF_WRITE, &obj), OS_INVALID_HANDLE);
    CHECK_EQ(objref_validar(&t, 4, os_handle_make(1, 7), OBJREF_WRITE, &obj), OS_INVALID_HANDLE);
    CHECK_EQ(objref_validar(&t, PIDS, os_handle_make(1, 7), OBJREF_WRITE, &obj), OS_INVALID_HANDLE);
}

static void derechos_reservados(void)
{
    preparar();
    CHECK_EQ(objref_alta(&t, os_procid_make(3, 1), os_handle_make(1, 1), os_objid(1), 0x10), OS_ACCESS_DENIED);
    CHECK_EQ(objref_alta(&t, os_procid_make(PIDS, 1), os_handle_make(1, 1), os_objid(1), 0), OS_INVALID_ARGUMENT);
    CHECK_EQ(t.n, 0);
}

static void baja(void)
{
    os_objid_t obj;

    preparar();
    CHECK_EQ(objref_alta(&t, os_procid_make(3, 1), os_handle_make(1, 7), os_objid(1), OBJREF_WRITE), OS_OK);
    /* Un drop con otra generación del handle no retira la referencia. */
    objref_baja(&t, os_procid_make(3, 1), os_handle_make(1, 6));
    CHECK_EQ(t.n, 1);
    objref_baja(&t, os_procid_make(3, 1), os_handle_make(1, 7));
    CHECK_EQ(t.n, 0);
    CHECK_EQ(objref_validar(&t, 3, os_handle_make(1, 7), OBJREF_WRITE, &obj), OS_INVALID_HANDLE);
    objref_baja(&t, os_procid_make(3, 1), os_handle_make(1, 7));   /* repetido: nada */
    CHECK_EQ(t.n, 0);
}

static void baja_total(void)
{
    preparar();
    CHECK_EQ(objref_alta(&t, os_procid_make(3, 1), os_handle_make(0, 1), os_objid(1), OBJREF_WRITE), OS_OK);
    CHECK_EQ(objref_alta(&t, os_procid_make(3, 1), os_handle_make(1, 1), os_objid(1), OBJREF_WRITE), OS_OK);
    CHECK_EQ(objref_alta(&t, os_procid_make(5, 2), os_handle_make(1, 1), os_objid(1), OBJREF_WRITE), OS_OK);
    CHECK_EQ(objref_baja_total(&t, os_procid_make(3, 1)), 2);
    CHECK_EQ(t.n, 1);
    CHECK_EQ(objref_baja_total(&t, os_procid_make(5, 1)), 0);   /* otra generación */
    CHECK_EQ(objref_baja_total(&t, os_procid_make(5, 2)), 1);
    CHECK_EQ(t.n, 0);
}

static void generacion_del_proceso(void)
{
    os_objid_t obj;

    /* Una referencia de una generación anterior del mismo índice no vale. */
    preparar();
    CHECK_EQ(objref_alta(&t, os_procid_make(3, 1), os_handle_make(1, 1), os_objid(1), OBJREF_WRITE), OS_OK);
    CHECK_EQ(objref_alta(&t, os_procid_make(3, 2), os_handle_make(2, 1), os_objid(1), OBJREF_WRITE), OS_OK);
    CHECK_EQ(objref_validar(&t, 3, os_handle_make(1, 1), OBJREF_WRITE, &obj), OS_INVALID_HANDLE);
    CHECK_EQ(objref_validar(&t, 3, os_handle_make(2, 1), OBJREF_WRITE, &obj), OS_OK);
    /* El mismo (PID, handle) de la generación nueva reemplaza al anterior. */
    CHECK_EQ(objref_alta(&t, os_procid_make(3, 2), os_handle_make(1, 4), os_objid(1), OBJREF_WRITE), OS_OK);
    CHECK_EQ(t.n, 2);
    CHECK_EQ(objref_validar(&t, 3, os_handle_make(1, 4), OBJREF_WRITE, &obj), OS_OK);
}

static void tabla_llena(void)
{
    uint32_t i;

    preparar();
    for (i = 0; i < MAX; i++)
        CHECK_EQ(objref_alta(&t, os_procid_make(1, 0), os_handle_make(i, 0), os_objid(1), 0), OS_OK);
    CHECK_EQ(objref_alta(&t, os_procid_make(1, 0), os_handle_make(MAX, 0), os_objid(1), 0), OS_QUOTA_EXCEEDED);
    /* Reemplazar una existente no necesita lugar. */
    CHECK_EQ(objref_alta(&t, os_procid_make(1, 0), os_handle_make(0, 1), os_objid(1), 0), OS_OK);
    CHECK_EQ(t.n, MAX);
    objref_baja(&t, os_procid_make(1, 0), os_handle_make(2, 0));
    CHECK_EQ(objref_alta(&t, os_procid_make(1, 0), os_handle_make(MAX, 0), os_objid(1), 0), OS_OK);
}

int main(void)
{
    PRUEBA(alta_y_validar);
    PRUEBA(derechos_reservados);
    PRUEBA(baja);
    PRUEBA(baja_total);
    PRUEBA(generacion_del_proceso);
    PRUEBA(tabla_llena);
    return PRUEBA_FIN();
}
