/*
 * Simulated backend of the host tests of the memory server (Spec S10, R1 and
 * R4). See sim.h.
 */

#include <assert.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "arch.h"
#include "gen_proclife_demux.h"
#include "gen_task_client.h"
#include "gen_vm_demux.h"
#include "gen_vmctl_demux.h"
#include "kal42_boot.h"
#include "objetos.h"
#include "sel4arch.h"
#include "sim.h"
#include "srvloop.h"

int fallos;

void falla(const char *fmt, ...)
{
    va_list ap;

    va_start(ap, fmt);
    fprintf(stderr, "FALLA ");
    vfprintf(stderr, fmt, ap);
    fprintf(stderr, "\n");
    va_end(ap);
    fallos++;
}

void exigir(const char *paso, enum os_status st, enum os_status esperado)
{
    if (st != esperado)
        falla("%s: estado %d, se esperaba %d", paso, st, esperado);
}

const struct gen_caller PERSONALIDAD = { GEN_KIND_SERVER, GEN_SERVER_PERSONALITY, 0 };
const struct gen_caller PROC = { GEN_KIND_SERVER, GEN_SERVER_PROC, 0 };

/* --- Recorded events ------------------------------------------------------------------- */

struct evento eventos[1u << 20];
unsigned n_eventos;

static void anotar(enum evento_tipo tipo, seL4_CPtr cap, uint64_t dir)
{
    assert(n_eventos < sizeof eventos / sizeof eventos[0]);
    eventos[n_eventos++] = (struct evento){ tipo, cap, dir };
}

/* --- Simulated objects (objetos.h): a free list per type, as objetos.c ----------------- */

static uint32_t creados = 1, usados, tipo_de[OBJ_MAX], creados_de[OBJ_NTIPOS];
static uint32_t libres[OBJ_NTIPOS][OBJ_MAX], n_libres[OBJ_NTIPOS];
int fallar_frames = -1;
uint64_t sim_pool_paginas = 130540;   /* the pool of B (S3 pool 534685696 bytes) */

enum os_status obj_init(void)
{
    uint32_t k;

    /* The two tables of the temporary mapping, as objetos.c. */
    obj_nuevo(OBJ_HOST_TABLE_2, &k);
    obj_nuevo(OBJ_HOST_TABLE_1, &k);
    return OS_OK;
}

void obj_pool(uint32_t *actual, uint32_t *total, uint64_t *bytes, uint64_t *usados)
{
    *actual = 0;
    *total = 1;
    *bytes = sim_pool_paginas * 0x1000;
    *usados = (uint64_t)(creados - 1) * 0x1000;
}

void obj_capacidad(uint64_t *pool_paginas, uint64_t *objetos)
{
    *pool_paginas = sim_pool_paginas;
    *objetos = OBJ_MAX - 1;
}

enum os_status obj_nuevo(enum obj_tipo t, uint32_t *k)
{
    if (t == OBJ_FRAME && fallar_frames >= 0) {
        if (fallar_frames == 0)
            return OS_NO_MEMORY;
        fallar_frames--;
    }
    if (n_libres[t] > 0) {
        *k = libres[t][--n_libres[t]];
    } else {
        if (creados == OBJ_MAX || creados - 1 >= sim_pool_paginas)
            return OS_NO_MEMORY;
        *k = creados++;
        creados_de[t]++;
    }
    tipo_de[*k] = t;
    if (t == OBJ_FRAME)
        usados++;
    return OS_OK;
}

void obj_soltar(uint32_t k)
{
    uint32_t t = tipo_de[k];

    if (t == OBJ_FRAME)
        usados--;
    libres[t][n_libres[t]++] = k;
}

uint64_t obj_frames_libres(void)
{
    uint64_t restantes = sim_pool_paginas - (creados - 1), ranuras = OBJ_MAX - creados;

    return n_libres[OBJ_FRAME] + (restantes < ranuras ? restantes : ranuras);
}

uint64_t obj_frames_usados(void)
{
    return usados;
}

void obj_conteo(enum obj_tipo t, uint32_t *c, uint32_t *r)
{
    *c = creados_de[t];
    *r = n_libres[t];
}

void memoria_error(const char *donde, seL4_Error err)
{
    falla("memoria_error en %s: %d", donde, err);
}

enum os_status estado_de(seL4_Error err)
{
    return err == seL4_NotEnoughMemory ? OS_NO_MEMORY : OS_INTERNAL;
}

/* --- Simulated architecture (arch.h, sel4arch.h) and seL4 ------------------------------- */

int arch_guest_supported(void)
{
    return 1;
}

seL4_Word arch_obj_type(enum obj_tipo t)
{
    return t;
}

seL4_Error arch_table_map(enum obj_tipo t, seL4_CPtr cap, seL4_CPtr raiz, seL4_Word dir)
{
    (void)t, (void)cap, (void)raiz, (void)dir;
    return seL4_NoError;
}

seL4_Error arch_table_unmap(enum obj_tipo t, seL4_CPtr cap)
{
    (void)t, (void)cap;
    return seL4_NoError;
}

seL4_Error arch_guest_page_map(seL4_CPtr cap, seL4_CPtr espacio, seL4_Word gpa, int escritura)
{
    (void)espacio, (void)escritura;
    anotar(EV_MAPA_INVITADO, cap, gpa);
    return seL4_NoError;
}

seL4_Error sel4arch_page_map(seL4_CPtr frame, seL4_CPtr vspace, seL4_Word vaddr, seL4_CapRights_t rights)
{
    (void)vspace, (void)rights;
    anotar(EV_MAPA_HOST, frame, vaddr);
    return seL4_NoError;
}

seL4_Error sel4arch_page_unmap(seL4_CPtr frame)
{
    anotar(EV_DESMAPA, frame, 0);
    return seL4_NoError;
}

seL4_Error seL4_CNode_Revoke(seL4_CPtr root, seL4_Word index, uint8_t depth)
{
    (void)root, (void)index, (void)depth;
    return seL4_NoError;
}

seL4_Error seL4_CNode_Delete(seL4_CPtr root, seL4_Word index, uint8_t depth)
{
    (void)root, (void)index, (void)depth;
    return seL4_NoError;
}

seL4_Error seL4_CNode_Copy(seL4_CPtr root, seL4_Word index, uint8_t depth, seL4_CPtr src_root, seL4_Word src_index,
                           uint8_t src_depth, seL4_CapRights_t rights)
{
    (void)root, (void)index, (void)depth, (void)src_root, (void)src_index, (void)src_depth, (void)rights;
    return seL4_NoError;
}

/* --- COM2 and what memory.c links but the tests never run ------------------------------ */

static char salida[1u << 16];
static size_t n_salida;

static void escribir(const char *s)
{
    size_t n = strlen(s);

    fputs(s, stderr);
    if (n > sizeof salida - 1 - n_salida)
        n = sizeof salida - 1 - n_salida;
    memcpy(salida + n_salida, s, n);
    n_salida += n;
    salida[n_salida] = 0;
}

const char *sim_salida(void)
{
    return salida;
}

void sim_salida_borrar(void)
{
    n_salida = 0;
    salida[0] = 0;
}

void kal42_puts(const char *s)
{
    escribir(s);
}

void kal42_put_dec(uint64_t n)
{
    char b[24];

    snprintf(b, sizeof b, "%llu", (unsigned long long)n);
    escribir(b);
}

void kal42_put_hex(uint64_t n)
{
    char b[24];

    snprintf(b, sizeof b, "0x%llx", (unsigned long long)n);
    escribir(b);
}

void kal42_halt(void)
{
    falla("kal42_halt: memoria no respondería ready");
    exit(1);
}

enum os_status gen_task_ready(void)
{
    return OS_OK;
}

void srv_loop(const struct srv_service *services, unsigned n)
{
    (void)services, (void)n;
    abort();
}

int gen_vm_demux(const struct gen_caller *caller, const struct gen_msg *req, struct gen_msg *rep)
{
    (void)caller, (void)req, (void)rep;
    return 0;
}

int gen_vmctl_demux(const struct gen_caller *caller, const struct gen_msg *req, struct gen_msg *rep)
{
    (void)caller, (void)req, (void)rep;
    return 0;
}

int gen_proclife_demux(const struct gen_caller *caller, const struct gen_msg *req, struct gen_msg *rep)
{
    (void)caller, (void)req, (void)rep;
    return 0;
}
