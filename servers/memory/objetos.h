/*
 * Objetos del servidor de memoria (Spec S5, "Frames, caps y tablas"; D-54,
 * D-83; enmienda S8): frames de los espacios y tablas de la EPT, de la
 * ventana host, de los VSpace nativos y de la ventana de carga, creados a demanda desde el pool de Untyped y reutilizados
 * mediante una lista libre por tipo.
 *
 * Todos los objetos miden 4 KB. El objeto k (1 .. OBJ_MAX - 1) ocupa dos
 * ranuras fijas del CNode de memoria: la primera es su cap (la que se mapea
 * en la EPT, o la de la tabla) y la segunda, solo en frames, la copia que se
 * mapea en la ventana host. Las copias transitorias de la ventana de carga
 * se derivan de la segunda y tienen su propia región de ranuras.
 */

#pragma once

#include <sel4/sel4.h>
#include <stdint.h>

#include "gen_cspace.h"
#include "os_tipos.h"

/* Disposición de las ranuras desde 4096 (Spec S5). */
#define RANURAS_MEMORIA (1u << GEN_CNODE_BITS_MEMORY)
#define VENTANA_PAGINAS (1u << (GEN_LOAD_WINDOW_BITS - 12))
#define RANURA_VENTANA 4096u                              /* + página de la ventana de carga */
#define RANURA_OBJETOS (RANURA_VENTANA + VENTANA_PAGINAS)  /* + 2k y + 2k + 1 */
#define OBJ_MAX ((RANURAS_MEMORIA - RANURA_OBJETOS) / 2)

_Static_assert(RANURA_OBJETOS < RANURAS_MEMORIA, "la ventana de carga no deja ranuras para objetos");

enum obj_tipo {
    OBJ_FRAME = 1,
    OBJ_EPT_PDPT,
    OBJ_EPT_PD,
    OBJ_EPT_PT,
    OBJ_PD,          /* ventana host, VSpace nativo y ventana de carga */
    OBJ_PT,
    OBJ_NTIPOS,
};

/*
 * Lee el pool de la página de arranque y prepara el mapeo temporal con que se
 * ponen en cero los frames reutilizados. Devuelve un estado neutro.
 */
enum os_status obj_init(void);

/*
 * Objeto nuevo de tipo t en *k: de la lista libre o creado desde el pool. Un
 * frame se entrega en cero, con sus dos caps y con referencia 1. Devuelve
 * OS_OK, OS_NO_MEMORY (pool agotado), OS_QUOTA_EXCEEDED (ranuras agotadas)
 * u OS_INTERNAL.
 */
enum os_status obj_nuevo(enum obj_tipo t, uint32_t *k);

/*
 * Devuelve el objeto k a la lista libre de su tipo. Un frame pierde antes una
 * referencia y solo vuelve a la lista al llegar a 0 (D-83). Sus caps ya deben
 * estar desmapeadas.
 */
void obj_soltar(uint32_t k);

/* Cap del objeto (EPT o tabla) y, en frames, la de la ventana host. */
static inline seL4_CPtr obj_cap(uint32_t k)
{
    return RANURA_OBJETOS + 2 * (seL4_CPtr)k;
}

static inline seL4_CPtr obj_cap_host(uint32_t k)
{
    return RANURA_OBJETOS + 2 * (seL4_CPtr)k + 1;
}

/* Contadores de vmctl.stats. */
uint64_t obj_frames_libres(void);
uint64_t obj_frames_usados(void);

/* Registra en COM2 un error inesperado de seL4 («memoria: ...»). */
void memoria_error(const char *donde, seL4_Error err);

/* Estado de un error de seL4: OS_NO_MEMORY si falta memoria, OS_INTERNAL en otro caso. */
enum os_status estado_de(seL4_Error err);
