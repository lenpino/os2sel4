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

/* --- Model of the seL4 state (sim.h) ------------------------------------------------------ */

static struct {
    seL4_CPtr vspace;
    uint64_t dir;
    uint8_t vivo, tabla;
    uint32_t tipo;   /* enum obj_tipo of a table */
} mapeo_de[RANURAS_MEMORIA];
static unsigned n_mapeos;
/* Live copies of a host cap: head per source object slot, next per copy slot. */
static seL4_CPtr copia_cabeza[RANURAS_MEMORIA], copia_sig[RANURAS_MEMORIA], copia_src[RANURAS_MEMORIA];
static unsigned n_copias;

static struct {
    int activa;
    unsigned despues;
    seL4_Error err;
} inyeccion[SIM_NOPS];
int sim_errores_esperados;
unsigned sim_errores_vistos;

void sim_inyectar(enum sim_op op, unsigned despues, seL4_Error err)
{
    inyeccion[op].activa = 1;
    inyeccion[op].despues = despues;
    inyeccion[op].err = err;
}

void sim_inyectar_limpiar(void)
{
    memset(inyeccion, 0, sizeof inyeccion);
}

/* seL4_NoError, or the injected error of op once its turn comes. */
static seL4_Error inyectado(enum sim_op op)
{
    if (!inyeccion[op].activa)
        return seL4_NoError;
    if (inyeccion[op].despues-- > 0)
        return seL4_NoError;
    inyeccion[op].activa = 0;
    return inyeccion[op].err;
}

static void mapeo_poner(seL4_CPtr cap, seL4_CPtr vspace, uint64_t dir, int tabla, uint32_t tipo)
{
    assert(cap < RANURAS_MEMORIA);
    n_mapeos += !mapeo_de[cap].vivo;
    mapeo_de[cap].vspace = vspace;
    mapeo_de[cap].dir = dir;
    mapeo_de[cap].vivo = 1;
    mapeo_de[cap].tabla = (uint8_t)tabla;
    mapeo_de[cap].tipo = tipo;
}

static void mapeo_quitar(seL4_CPtr cap)
{
    assert(cap < RANURAS_MEMORIA);
    n_mapeos -= mapeo_de[cap].vivo;
    mapeo_de[cap].vivo = 0;
}

/* A table and a frame can be mapped at the same address (the first page of what the table maps). */
static seL4_CPtr buscar(seL4_CPtr vspace, uint64_t dir, int tabla)
{
    seL4_CPtr c;

    for (c = 0; c < RANURAS_MEMORIA; c++) {
        if (mapeo_de[c].vivo && mapeo_de[c].tabla == tabla && mapeo_de[c].vspace == vspace && mapeo_de[c].dir == dir)
            return c;
    }
    return 0;
}

seL4_CPtr sim_mapeado_en(seL4_CPtr vspace, uint64_t dir)
{
    return buscar(vspace, dir, 0);
}

seL4_CPtr sim_tabla_en(seL4_CPtr vspace, uint64_t dir)
{
    return buscar(vspace, dir, 1);
}

unsigned sim_tablas_en(enum obj_tipo tipo, seL4_CPtr vspace, uint64_t dir)
{
    seL4_CPtr c;
    unsigned n = 0;

    for (c = 0; c < RANURAS_MEMORIA; c++)
        n += mapeo_de[c].vivo && mapeo_de[c].tabla && mapeo_de[c].tipo == tipo && mapeo_de[c].vspace == vspace &&
             mapeo_de[c].dir == dir;
    return n;
}

unsigned sim_mapeos_vivos(void)
{
    return n_mapeos;
}

unsigned sim_copias_vivas(void)
{
    return n_copias;
}

int sim_mapeado(seL4_CPtr cap)
{
    return mapeo_de[cap].vivo;
}

/* Deletes the copy in slot: it leaves its source's chain and, being a cap, its mapping goes with it. */
static void copia_borrar(seL4_CPtr slot)
{
    seL4_CPtr *p;

    if (copia_src[slot] == 0)
        return;
    for (p = &copia_cabeza[copia_src[slot]]; *p != slot; p = &copia_sig[*p])
        ;
    *p = copia_sig[slot];
    copia_sig[slot] = copia_src[slot] = 0;
    n_copias--;
    mapeo_quitar(slot);
}

/* --- Simulated objects (objetos.h): a free list per type, as objetos.c ----------------- */

static uint32_t creados = 1, usados, tipo_de[OBJ_MAX], creados_de[OBJ_NTIPOS];
static uint32_t libres[OBJ_NTIPOS][OBJ_MAX], n_libres[OBJ_NTIPOS];
static uint8_t en_lista[OBJ_MAX];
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
    en_lista[*k] = 0;
    if (t == OBJ_FRAME)
        usados++;
    return OS_OK;
}

void obj_soltar(uint32_t k)
{
    uint32_t t = tipo_de[k];

    if (en_lista[k])
        falla("el objeto %u se devolvió dos veces", k);
    if (mapeo_de[obj_cap(k)].vivo || mapeo_de[obj_cap_host(k)].vivo)
        falla("el objeto %u volvió a su lista con un mapeo vivo (cap %d, host %d)", k, mapeo_de[obj_cap(k)].vivo,
              mapeo_de[obj_cap_host(k)].vivo);
    if (copia_cabeza[obj_cap_host(k)] != 0)
        falla("el objeto %u volvió a su lista con copias en la ventana de carga", k);
    en_lista[k] = 1;
    if (t == OBJ_FRAME)
        usados--;
    libres[t][n_libres[t]++] = k;
}

int sim_en_lista(uint32_t k)
{
    return en_lista[k];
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
    sim_errores_vistos++;
    if (sim_errores_esperados)
        return;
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
    seL4_Error err = inyectado(SIM_TABLA);

    /*
     * Like the kernel (decodeX86PageTableInvocation and its siblings): a table
     * where one of its level is already present fails with DeleteFirst (BUG-007).
     */
    if (err == seL4_NoError && sim_tablas_en(t, raiz, dir) != 0)
        err = seL4_DeleteFirst;
    if (err == seL4_NoError)
        mapeo_poner(cap, raiz, dir, 1, (uint32_t)t);
    return err;
}

seL4_Error arch_table_unmap(enum obj_tipo t, seL4_CPtr cap)
{
    (void)t;
    mapeo_quitar(cap);
    return seL4_NoError;
}

seL4_Error arch_guest_page_map(seL4_CPtr cap, seL4_CPtr espacio, seL4_Word gpa, int escritura)
{
    seL4_Error err = inyectado(SIM_MAPA_INVITADO);

    (void)escritura;
    if (err != seL4_NoError)
        return err;
    anotar(EV_MAPA_INVITADO, cap, gpa);
    mapeo_poner(cap, espacio, gpa, 0, 0);
    return seL4_NoError;
}

seL4_Error sel4arch_page_map(seL4_CPtr frame, seL4_CPtr vspace, seL4_Word vaddr, seL4_CapRights_t rights)
{
    seL4_Error err = inyectado(SIM_MAPA_HOST);

    (void)rights;
    if (err != seL4_NoError)
        return err;
    anotar(EV_MAPA_HOST, frame, vaddr);
    mapeo_poner(frame, vspace, vaddr, 0, 0);
    return seL4_NoError;
}

seL4_Error sel4arch_page_unmap(seL4_CPtr frame)
{
    anotar(EV_DESMAPA, frame, 0);
    mapeo_quitar(frame);
    return seL4_NoError;
}

/* Revoke deletes every copy of the cap (the children in the derivation tree). */
seL4_Error seL4_CNode_Revoke(seL4_CPtr root, seL4_Word index, uint8_t depth)
{
    (void)root, (void)depth;
    assert(index < RANURAS_MEMORIA);
    while (copia_cabeza[index] != 0)
        copia_borrar(copia_cabeza[index]);
    return seL4_NoError;
}

seL4_Error seL4_CNode_Delete(seL4_CPtr root, seL4_Word index, uint8_t depth)
{
    (void)root, (void)depth;
    assert(index < RANURAS_MEMORIA);
    copia_borrar(index);
    mapeo_quitar(index);
    return seL4_NoError;
}

seL4_Error seL4_CNode_Copy(seL4_CPtr root, seL4_Word index, uint8_t depth, seL4_CPtr src_root, seL4_Word src_index,
                           uint8_t src_depth, seL4_CapRights_t rights)
{
    seL4_Error err = inyectado(SIM_COPIA);

    (void)root, (void)depth, (void)src_root, (void)src_depth, (void)rights;
    if (err != seL4_NoError)
        return err;
    assert(index < RANURAS_MEMORIA && src_index < RANURAS_MEMORIA);
    if (copia_src[index] != 0)
        return seL4_DeleteFirst;   /* the slot is not empty */
    copia_src[index] = src_index;
    copia_sig[index] = copia_cabeza[src_index];
    copia_cabeza[src_index] = index;
    n_copias++;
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
