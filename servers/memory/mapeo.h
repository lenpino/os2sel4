/*
 * Mapeos del invitado (Spec S5, "Frames, caps y tablas"; D-18, D-75, D-77,
 * D-81, D-82, D-84; enmienda S4, D-86). Cada página comprometida de un PID
 * es un frame mapeado en dos lugares: en la EPT del proceso (ranura 1024 + pid × 2), en la
 * dirección del invitado, y en la ventana host de su tarea (ranura
 * 1025 + pid × 2), en OS2SEL4_GUEST_WINDOW + dirección. Las tablas de ambos
 * lados se crean al primer uso y se devuelven al destruir el proceso.
 *
 * La ventana de carga es una región del VSpace de la personalidad (ranura
 * 6) donde load_map mapea copias transitorias de frames de un PID.
 */

#pragma once

#include <stdint.h>

#define MAPEO_GB 4u                /* espacio del invitado: 4 GB */
#define MAPEO_REGIONES 2048u       /* regiones de 2 MB (una PT por lado) */
#define MAPEO_MAPA_FRAMES 64u      /* mapa de páginas de D-86: 256 KB */

/* Tablas de un PID. Los valores son índices de objeto (0 = sin tabla). */
struct mapeo_proc {
    uint32_t pid;
    uint32_t mapa[MAPEO_MAPA_FRAMES];  /* frames del mapa de páginas (D-86) */
    uint32_t mapa_pd, mapa_pt;         /* sus tablas en la tarea */
    uint32_t ept_pdpt;
    uint32_t ept_pd[MAPEO_GB];
    uint32_t host_pd[MAPEO_GB];
    uint16_t region[MAPEO_REGIONES];   /* 1 + índice en la tabla de regiones, o 0 */
};

/* Crea las tablas permanentes del mapa de páginas en el VSpace de memoria. Devuelve 0 o un APIRET. */
uint32_t mapeo_init(void);

/*
 * Prepara m para pid: crea el PDPT de la EPT y lo mapea en la EPT del
 * proceso, y crea el mapa de páginas (D-86), en lectura y escritura en
 * memoria y en solo lectura en OS2SEL4_PAGE_MAP de la tarea. Devuelve 0,
 * ERROR_INVALID_PARAMETER si la ranura no tiene una EPT utilizable (o no hay
 * VT-x) o ERROR_NOT_ENOUGH_MEMORY. Si falla, m puede quedar a medias:
 * quien llama usa mapeo_destruir.
 */
uint32_t mapeo_crear(struct mapeo_proc *m, uint32_t pid);

/*
 * Crea un frame en cero y lo mapea en gpa (alineada a página): en la EPT,
 * escribible solo si escritura, y en la ventana host en lectura y escritura.
 * Marca la página en el mapa (comprometida y, si escritura, escribible).
 * Devuelve 0 o un APIRET (8 si se agotan el pool, las ranuras o las
 * regiones).
 */
uint32_t mapeo_pagina(struct mapeo_proc *m, uint32_t pid, uint32_t gpa, int escritura);

/*
 * Desmapea el frame de gpa, si lo hay, lo devuelve (con sus copias de la
 * ventana de carga) y borra la página del mapa.
 */
void mapeo_quitar(struct mapeo_proc *m, uint32_t gpa);

/* Objeto del frame mapeado en gpa, o 0. */
uint32_t mapeo_frame(const struct mapeo_proc *m, uint32_t gpa);

/* Desmapea todo y devuelve frames y tablas (D-84). m queda vacío. */
void mapeo_destruir(struct mapeo_proc *m);

/*
 * Ventana de carga (D-82): mapea en lectura y escritura las páginas de
 * [addr, addr + size), ya comprometidas en m, en páginas contiguas de la
 * ventana (primer hueco) y deja en *off el offset de la primera. Devuelve 0,
 * ERROR_NOT_ENOUGH_MEMORY (sin hueco o sin tablas) o ERROR_INVALID_PARAMETER.
 */
uint32_t ventana_mapear(const struct mapeo_proc *m, uint32_t pid, uint32_t addr, uint32_t size, uint32_t *off);

/* Retira de la ventana de carga todos los mapeos de pid. */
void ventana_quitar(uint32_t pid);
