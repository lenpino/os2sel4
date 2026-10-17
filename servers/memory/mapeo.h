/*
 * Mapeos de los espacios de memoria (Spec S5; enmienda S8, R4; D-18, D-75,
 * D-77, D-81, D-82, D-84, D-86, D-131). Un espacio es de uno de dos
 * backends:
 *
 * - Invitado (MAPEO_INVITADO, D-75): cada página comprometida es un frame
 *   mapeado en la EPT del proceso (ranura 1024 + pid × 2), en la dirección
 *   del invitado, y en la ventana host de su tarea (ranura 1025 + pid × 2),
 *   en OS2SEL4_GUEST_WINDOW + dirección. Lleva el mapa de páginas (D-86).
 * - Nativo (MAPEO_NATIVO): el frame se mapea en el VSpace de la tarea
 *   (ranura 1025 + pid × 2, D-56) en la dirección pedida, dentro de
 *   [MAPEO_NATIVO_BASE, MAPEO_NATIVO_BASE + 4 GB).
 *
 * Las tablas se crean al primer uso y se devuelven al destruir el espacio.
 * La ventana de carga es una región del VSpace de la personalidad (ranura
 * 6) donde load_map mapea copias transitorias de frames de un invitado.
 */

#pragma once

#include <stdint.h>

#include "os_tipos.h"

#define MAPEO_GB 4u                /* tamaño de un espacio: 4 GB */
#define MAPEO_REGIONES 2048u       /* regiones de 2 MB (una PT por lado) */
#define MAPEO_MAPA_FRAMES 64u      /* mapa de páginas de D-86: 256 KB */

/* Backends (kind de vmctl.space_create). */
#define MAPEO_INVITADO 1u
#define MAPEO_NATIVO 2u
#define MAPEO_NATIVO_BASE 0x0000005000000000ull

/* Tablas de un espacio. Los valores son índices de objeto (0 = sin tabla). */
struct mapeo_proc {
    uint32_t pid;
    uint32_t kind;                     /* MAPEO_INVITADO o MAPEO_NATIVO */
    uint32_t mapa[MAPEO_MAPA_FRAMES];  /* frames del mapa de páginas (D-86, solo invitado) */
    uint32_t mapa_pd, mapa_pt;         /* sus tablas en la tarea */
    uint32_t ept_pdpt;
    uint32_t ept_pd[MAPEO_GB];
    uint32_t host_pd[MAPEO_GB];        /* ventana host (invitado) o VSpace de la tarea (nativo) */
    uint16_t region[MAPEO_REGIONES];   /* 1 + índice en la tabla de regiones, o 0 */
};

/* Crea las tablas permanentes del mapa de páginas en el VSpace de memoria. */
enum os_status mapeo_init(void);

/*
 * Prepara m para el espacio de pid. Invitado: crea el PDPT de la EPT y lo
 * mapea en la EPT del proceso, y crea el mapa de páginas (D-86), en lectura y
 * escritura en memoria y en solo lectura en OS2SEL4_PAGE_MAP de la tarea.
 * Nativo: nada que crear. Devuelve OS_OK, OS_NO_MEMORY u OS_INTERNAL (la
 * ranura no tiene una EPT utilizable). Si falla, m puede quedar a medias:
 * quien llama usa mapeo_destruir.
 */
enum os_status mapeo_crear(struct mapeo_proc *m, uint32_t pid, uint32_t kind);

/*
 * Crea un frame en cero y lo mapea en vaddr (alineada a página, del rango del
 * backend), escribible por el proceso solo si escritura. Invitado: en la EPT
 * y en la ventana host en lectura y escritura, y marca la página en el mapa.
 * Devuelve OS_OK, OS_NO_MEMORY (pool), OS_QUOTA_EXCEEDED (ranuras o
 * regiones) u OS_INTERNAL.
 */
enum os_status mapeo_pagina(struct mapeo_proc *m, uint64_t vaddr, int escritura);

/*
 * Desmapea el frame de vaddr, si lo hay, lo devuelve (con sus copias de la
 * ventana de carga) y borra la página del mapa.
 */
void mapeo_quitar(struct mapeo_proc *m, uint64_t vaddr);

/* Objeto del frame mapeado en vaddr, o 0. */
uint32_t mapeo_frame(const struct mapeo_proc *m, uint64_t vaddr);

/* Desmapea todo y devuelve frames y tablas (D-84). m queda vacío. */
void mapeo_destruir(struct mapeo_proc *m);

/*
 * Ventana de carga (D-82), solo invitado: mapea en lectura y escritura las
 * páginas de [addr, addr + size), ya comprometidas en m, en páginas contiguas
 * de la ventana (primer hueco) y deja en *off el offset de la primera.
 * Devuelve OS_OK, OS_QUOTA_EXCEEDED (sin hueco), OS_NO_MEMORY,
 * OS_INVALID_ADDRESS (página sin comprometer) u OS_INTERNAL.
 */
enum os_status ventana_mapear(const struct mapeo_proc *m, uint64_t addr, uint64_t size, uint64_t *off);

/* Retira de la ventana de carga todos los mapeos de pid. */
void ventana_quitar(uint32_t pid);
