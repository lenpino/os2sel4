/*
 * Host test of the D-212 sentinel (Spec S10, R1): the real memory.c,
 * mapeo.c and reservas.c over a simulated backend (seL4 invocations,
 * lib/sel4arch, arch.h and objetos.h), which records every frame mapping
 * and unmapping. It checks what the integration test cannot tell in B
 * (nested VT-x): after a batch of unmaps of a guest space the sentinel is
 * unmapped and mapped again exactly once, after the last unmap and before
 * the operation answers; without unmaps it is not touched; a native space
 * never has one; the space destruction returns it without mapping it again;
 * and the personality cannot commit, release nor reserve its page.
 *
 * Since R3 (D-205), also the internal regions: mapped in the EPT but neither
 * committed nor writable in the page map, reachable by commit, release and
 * load_map only as the spec says, and rejected by vm.
 *
 * Every batch operation is one entry of LOTES; the retirement of D-213
 * (R5b) is added there as one more batch.
 */

#include <assert.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>

#include "arch.h"
#include "gen_cspace.h"
#include "gen_proclife_demux.h"
#include "gen_task_client.h"
#include "gen_vm_demux.h"
#include "gen_vmctl_demux.h"
#include "kal42_boot.h"
#include "mapeo.h"
#include "objetos.h"
#include "sel4arch.h"
#include "srvloop.h"

#define PROT_RW 0x3u
#define FLAG_EXACT 0x1u
#define FLAG_COMMIT 0x2u
#define FLAG_INTERNAL 0x4u
#define KIND_INVITADO 1u
#define KIND_NATIVO 2u
#define MAPA_MEMORIA 0x0000004000000000ull   /* the one of mapeo.c */

static int fallos;

static void falla(const char *fmt, ...)
{
    va_list ap;

    va_start(ap, fmt);
    fprintf(stderr, "test_centinela: FALLA ");
    vfprintf(stderr, fmt, ap);
    fprintf(stderr, "\n");
    va_end(ap);
    fallos++;
}

/* --- Recorded events ------------------------------------------------------------------- */

enum evento_tipo { EV_MAPA_INVITADO, EV_MAPA_HOST, EV_DESMAPA };
static struct evento {
    enum evento_tipo tipo;
    seL4_CPtr cap;
    uint64_t dir;
} eventos[4096];
static unsigned n_eventos;

static void anotar(enum evento_tipo tipo, seL4_CPtr cap, uint64_t dir)
{
    assert(n_eventos < sizeof eventos / sizeof eventos[0]);
    eventos[n_eventos++] = (struct evento){ tipo, cap, dir };
}

/* --- Simulated objects (objetos.h) ------------------------------------------------- */

static uint32_t creados = 1, usados, tipo_de[OBJ_MAX];
static uint32_t libres_obj[OBJ_MAX], n_libres_obj;
static int fallar_frames = -1;   /* >= 0: frames still handed out before NO_MEMORY */

enum os_status obj_init(void)
{
    return OS_OK;
}

enum os_status obj_nuevo(enum obj_tipo t, uint32_t *k)
{
    if (t == OBJ_FRAME && fallar_frames >= 0) {
        if (fallar_frames == 0)
            return OS_NO_MEMORY;
        fallar_frames--;
    }
    if (n_libres_obj > 0 && tipo_de[libres_obj[n_libres_obj - 1]] == (uint32_t)t)
        *k = libres_obj[--n_libres_obj];
    else
        *k = creados++;
    tipo_de[*k] = t;
    if (t == OBJ_FRAME)
        usados++;
    return OS_OK;
}

void obj_soltar(uint32_t k)
{
    if (tipo_de[k] == OBJ_FRAME)
        usados--;
    libres_obj[n_libres_obj++] = k;
}

uint64_t obj_frames_libres(void)
{
    return 1000000 - usados;
}

uint64_t obj_frames_usados(void)
{
    return usados;
}

void obj_conteo(enum obj_tipo t, uint32_t *c, uint32_t *r)
{
    (void)t;
    *c = *r = 0;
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

/* --- What memory.c links but the test never runs ------------------------------------ */

void kal42_puts(const char *s)
{
    fputs(s, stderr);
}

void kal42_put_dec(uint64_t n)
{
    fprintf(stderr, "%llu", (unsigned long long)n);
}

void kal42_put_hex(uint64_t n)
{
    fprintf(stderr, "0x%llx", (unsigned long long)n);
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

/* --- Helpers ------------------------------------------------------------------------- */

static const struct gen_caller PERSONALIDAD = { GEN_KIND_SERVER, GEN_SERVER_PERSONALITY, 0 };
static const struct gen_caller PROC = { GEN_KIND_SERVER, GEN_SERVER_PROC, 0 };

static void exigir(const char *paso, enum os_status st, enum os_status esperado)
{
    if (st != esperado)
        falla("%s: estado %d, se esperaba %d", paso, st, esperado);
}

/* Cap of the frame mapped at the sentinel address since event desde, or 0. */
static seL4_CPtr centinela_desde(unsigned desde)
{
    unsigned i;

    for (i = desde; i < n_eventos; i++) {
        if (eventos[i].tipo == EV_MAPA_INVITADO && eventos[i].dir == MAPEO_CENTINELA)
            return eventos[i].cap;
    }
    return 0;
}

/*
 * Checks the events since desde: the sentinel cap c is unmapped exactly
 * veces times and mapped again right after each unmap, and no other frame is
 * unmapped after the first of them (the invalidation closes the batch).
 */
static void revisar_lote(const char *caso, unsigned desde, seL4_CPtr c, unsigned veces)
{
    unsigned i, desmapeos = 0, mapeos = 0, primero = n_eventos, otros = 0;

    for (i = desde; i < n_eventos; i++) {
        const struct evento *e = &eventos[i];

        if (e->tipo == EV_DESMAPA && e->cap == c) {
            desmapeos++;
            if (primero == n_eventos)
                primero = i;
            if (i + 1 >= n_eventos || eventos[i + 1].tipo != EV_MAPA_INVITADO || eventos[i + 1].cap != c ||
                eventos[i + 1].dir != MAPEO_CENTINELA)
                falla("%s: el desmapeo del centinela no va seguido de su mapeo", caso);
        } else if (e->tipo == EV_MAPA_INVITADO && e->cap == c) {
            mapeos++;
        } else if (e->tipo == EV_DESMAPA) {
            otros++;
            if (i > primero)
                falla("%s: un frame se desmapeó después de la invalidación", caso);
        }
    }
    if (desmapeos != veces || mapeos != veces)
        falla("%s: centinela desmapeado %u y mapeado %u veces, se esperaba %u", caso, desmapeos, mapeos, veces);
    if (veces > 0 && otros == 0)
        falla("%s: invalidación sin desmapeos de frames", caso);
}

/* --- Batches of a guest space --------------------------------------------------------- */

static os_procid_t invitado;
static seL4_CPtr cent;

/* Release (DosFreeMem) of a reservation with three committed pages: one invalidation. */
static void lote_release(void)
{
    os_vaddr_t b = os_vaddr(0);
    unsigned desde;

    exigir("release: reserve", kal42_ipc_vmctl_reserve(&PERSONALIDAD, invitado, os_vaddr(0x10000), os_size(0x3000),
                                                        os_size(0x10000), PROT_RW, FLAG_EXACT | FLAG_COMMIT, &b),
           OS_OK);
    desde = n_eventos;
    exigir("release", kal42_ipc_vmctl_release(&PERSONALIDAD, invitado, b, 0), OS_OK);
    revisar_lote("release", desde, cent, 1);
}

/* Release of a reservation without committed pages: the sentinel is not touched. */
static void lote_release_vacio(void)
{
    os_vaddr_t b = os_vaddr(0);
    unsigned desde;

    exigir("release vacío: reserve", kal42_ipc_vmctl_reserve(&PERSONALIDAD, invitado, os_vaddr(0x20000),
                                                              os_size(0x3000), os_size(0x10000), PROT_RW, FLAG_EXACT,
                                                              &b),
           OS_OK);
    desde = n_eventos;
    exigir("release vacío", kal42_ipc_vmctl_release(&PERSONALIDAD, invitado, b, 0), OS_OK);
    revisar_lote("release vacío", desde, cent, 0);
}

/* A commit that succeeds does not unmap: no invalidation. */
static void lote_commit(void)
{
    os_vaddr_t b = os_vaddr(0);
    unsigned desde;

    exigir("commit: reserve", kal42_ipc_vmctl_reserve(&PERSONALIDAD, invitado, os_vaddr(0x30000), os_size(0x4000),
                                                       os_size(0x10000), PROT_RW, FLAG_EXACT, &b),
           OS_OK);
    desde = n_eventos;
    exigir("commit", kal42_ipc_vmctl_commit(&PERSONALIDAD, invitado, b, os_size(0x4000), PROT_RW, 0), OS_OK);
    revisar_lote("commit", desde, cent, 0);
    desde = n_eventos;
    exigir("commit: release", kal42_ipc_vmctl_release(&PERSONALIDAD, invitado, b, 0), OS_OK);
    revisar_lote("commit: release", desde, cent, 1);
}

/* A commit that fails halfway unmaps what it committed: one invalidation. */
static void lote_commit_fallido(void)
{
    os_vaddr_t b = os_vaddr(0);
    unsigned desde;

    exigir("commit fallido: reserve", kal42_ipc_vmctl_reserve(&PERSONALIDAD, invitado, os_vaddr(0x40000),
                                                               os_size(0x4000), os_size(0x10000), PROT_RW, FLAG_EXACT,
                                                               &b),
           OS_OK);
    desde = n_eventos;
    fallar_frames = 2;
    exigir("commit fallido", kal42_ipc_vmctl_commit(&PERSONALIDAD, invitado, b, os_size(0x4000), PROT_RW, 0),
           OS_NO_MEMORY);
    fallar_frames = -1;
    revisar_lote("commit fallido", desde, cent, 1);
    desde = n_eventos;
    exigir("commit fallido: release", kal42_ipc_vmctl_release(&PERSONALIDAD, invitado, b, 0), OS_OK);
    revisar_lote("commit fallido: release", desde, cent, 0);
}

/* A reserve with COMMIT that fails halfway: one invalidation, no reservation left. */
static void lote_reserve_fallido(void)
{
    os_vaddr_t b = os_vaddr(0);
    unsigned desde = n_eventos;

    fallar_frames = 1;
    exigir("reserve fallido", kal42_ipc_vmctl_reserve(&PERSONALIDAD, invitado, os_vaddr(0x50000), os_size(0x3000),
                                                       os_size(0x10000), PROT_RW, FLAG_EXACT | FLAG_COMMIT, &b),
           OS_NO_MEMORY);
    fallar_frames = -1;
    revisar_lote("reserve fallido", desde, cent, 1);
    exigir("reserve fallido: release", kal42_ipc_vmctl_release(&PERSONALIDAD, invitado, os_vaddr(0x50000), 0),
           OS_INVALID_ADDRESS);
}

/* The personality cannot reach the sentinel page. */
static void lote_protegido(void)
{
    os_vaddr_t b = os_vaddr(0);
    unsigned desde = n_eventos;

    exigir("centinela: release", kal42_ipc_vmctl_release(&PERSONALIDAD, invitado, os_vaddr(MAPEO_CENTINELA), 0),
           OS_INVALID_ADDRESS);
    exigir("centinela: commit", kal42_ipc_vmctl_commit(&PERSONALIDAD, invitado, os_vaddr(MAPEO_CENTINELA),
                                                        os_size(0x1000), PROT_RW, 0),
           OS_INVALID_ARGUMENT);
    exigir("centinela: reserve", kal42_ipc_vmctl_reserve(&PERSONALIDAD, invitado, os_vaddr(MAPEO_CENTINELA),
                                                          os_size(0x1000), os_size(0x1000), PROT_RW, FLAG_EXACT, &b),
           OS_ALREADY_EXISTS);
    revisar_lote("centinela protegido", desde, cent, 0);
}

/* Page map bits of the guest page at dir (D-86). */
static uint32_t bits(uint64_t dir)
{
    return KAL42_PAGE_BITS((const volatile uint8_t *)(MAPA_MEMORIA + (uint64_t)os_procid_index(invitado) *
                                                                         KAL42_PAGE_MAP_SIZE),
                           dir / 0x1000);
}

/* Number of guest mappings at dir since event desde. */
static unsigned mapeos_en(unsigned desde, uint64_t dir)
{
    unsigned i, n = 0;

    for (i = desde; i < n_eventos; i++)
        n += eventos[i].tipo == EV_MAPA_INVITADO && eventos[i].dir == dir;
    return n;
}

/*
 * Internal regions (Spec S10, R3; D-205): in the EPT, not in the page map;
 * commit and release only with the same flag; INTERNAL on a region that is
 * not internal is rejected too; load_map reaches it. Unmapping them is a batch
 * like any other.
 */
static void lote_interno(void)
{
    os_vaddr_t b = os_vaddr(0), u = os_vaddr(0);
    os_size_t off = os_size(0);
    unsigned desde = n_eventos;

    exigir("interno: reserve", kal42_ipc_vmctl_reserve(&PERSONALIDAD, invitado, os_vaddr(0xF4004000u),
                                                        os_size(0x3000), os_size(0x1000), PROT_RW,
                                                        FLAG_EXACT | FLAG_COMMIT | FLAG_INTERNAL, &b),
           OS_OK);
    if (mapeos_en(desde, 0xF4004000u) != 1 || mapeos_en(desde, 0xF4006000u) != 1)
        falla("interno: las páginas no se mapearon en la EPT");
    if (bits(0xF4004000u) != 0 || bits(0xF4006000u) != 0)
        falla("interno: el mapa de páginas marca la región (%u, %u)", bits(0xF4004000u), bits(0xF4006000u));
    exigir("interno: load_map", kal42_ipc_vmctl_load_map(&PERSONALIDAD, invitado, b, os_size(0x3000), &off), OS_OK);
    exigir("interno: load_unmap", kal42_ipc_vmctl_load_unmap(&PERSONALIDAD, invitado), OS_OK);
    exigir("interno: commit sin el indicador",
           kal42_ipc_vmctl_commit(&PERSONALIDAD, invitado, b, os_size(0x1000), PROT_RW, 0), OS_INVALID_ARGUMENT);
    exigir("interno: commit con el indicador",
           kal42_ipc_vmctl_commit(&PERSONALIDAD, invitado, b, os_size(0x1000), PROT_RW, FLAG_INTERNAL), OS_OK);
    exigir("interno: commit con otro indicador",
           kal42_ipc_vmctl_commit(&PERSONALIDAD, invitado, b, os_size(0x1000), PROT_RW, FLAG_EXACT),
           OS_INVALID_ARGUMENT);
    exigir("interno: release sin el indicador", kal42_ipc_vmctl_release(&PERSONALIDAD, invitado, b, 0),
           OS_INVALID_ARGUMENT);
    /* A user reservation: INTERNAL on it is rejected, and its pages are in the map. */
    exigir("usuario: reserve", kal42_ipc_vmctl_reserve(&PERSONALIDAD, invitado, os_vaddr(0x60000), os_size(0x1000),
                                                        os_size(0x10000), PROT_RW, FLAG_EXACT | FLAG_COMMIT, &u),
           OS_OK);
    if (bits(0x60000) != (KAL42_PAGE_COMMITTED | KAL42_PAGE_WRITABLE))
        falla("usuario: el mapa de páginas no marca la región (%u)", bits(0x60000));
    exigir("usuario: commit interno",
           kal42_ipc_vmctl_commit(&PERSONALIDAD, invitado, u, os_size(0x1000), PROT_RW, FLAG_INTERNAL),
           OS_INVALID_ARGUMENT);
    exigir("usuario: release interno", kal42_ipc_vmctl_release(&PERSONALIDAD, invitado, u, FLAG_INTERNAL),
           OS_INVALID_ARGUMENT);
    exigir("usuario: release", kal42_ipc_vmctl_release(&PERSONALIDAD, invitado, u, 0), OS_OK);
    exigir("reserve con un indicador desconocido",
           kal42_ipc_vmctl_reserve(&PERSONALIDAD, invitado, os_vaddr(0x70000), os_size(0x1000), os_size(0x10000),
                                   PROT_RW, FLAG_EXACT | 0x8u, &u),
           OS_INVALID_ARGUMENT);
    desde = n_eventos;
    exigir("interno: release", kal42_ipc_vmctl_release(&PERSONALIDAD, invitado, b, FLAG_INTERNAL), OS_OK);
    revisar_lote("interno: release", desde, cent, 1);
    exigir("interno: release repetido", kal42_ipc_vmctl_release(&PERSONALIDAD, invitado, b, FLAG_INTERNAL),
           OS_INVALID_ADDRESS);
}

static const struct {
    const char *nombre;
    void (*lote)(void);
} LOTES[] = {
    { "release", lote_release },
    { "release vacío", lote_release_vacio },
    { "commit", lote_commit },
    { "commit fallido", lote_commit_fallido },
    { "reserve fallido", lote_reserve_fallido },
    { "centinela protegido", lote_protegido },
    { "interno", lote_interno },
    /* R5b (D-213): the retirement of a frame is added here as one more batch. */
};

/* --- Cases ----------------------------------------------------------------------------- */

static void espacio_invitado(void)
{
    unsigned i, desde = n_eventos;

    invitado = os_procid_make(1, 0);
    exigir("space_create invitado", kal42_ipc_vmctl_space_create(&PERSONALIDAD, invitado, KIND_INVITADO), OS_OK);
    cent = centinela_desde(desde);
    if (cent == 0) {
        falla("space_create no mapeó el centinela en 0x%x", MAPEO_CENTINELA);
        return;
    }
    for (i = 0; i < sizeof LOTES / sizeof LOTES[0]; i++)
        LOTES[i].lote();
    /* The destruction returns the sentinel without mapping it again. */
    desde = n_eventos;
    exigir("proclife.exit", kal42_ipc_proclife_exit(&PROC, invitado), OS_OK);
    for (i = desde; i < n_eventos; i++) {
        if (eventos[i].tipo == EV_MAPA_INVITADO)
            falla("la destrucción mapeó un frame en 0x%llx", (unsigned long long)eventos[i].dir);
    }
    revisar_lote("destrucción", desde, 0, 0);
}

static void espacio_nativo(void)
{
    const struct gen_caller nativo = { GEN_KIND_NATIVE, 2, 1 };
    os_procid_t proc = os_procid_make(2, 0);
    os_vaddr_t b = os_vaddr(0);
    unsigned i, desde = n_eventos;

    exigir("space_create nativo", kal42_ipc_vmctl_space_create(&PERSONALIDAD, proc, KIND_NATIVO), OS_OK);
    exigir("vm.reserve", kal42_ipc_vm_reserve(&nativo, os_vaddr(MAPEO_NATIVO_BASE), os_size(0x3000), os_size(0x1000),
                                              PROT_RW, FLAG_EXACT | FLAG_COMMIT, &b),
           OS_OK);
    exigir("vm.reserve interno", kal42_ipc_vm_reserve(&nativo, os_vaddr(MAPEO_NATIVO_BASE + 0x10000), os_size(0x1000),
                                                      os_size(0x1000), PROT_RW, FLAG_EXACT | FLAG_INTERNAL, &b),
           OS_INVALID_ARGUMENT);
    exigir("vm.release", kal42_ipc_vm_release(&nativo, os_vaddr(MAPEO_NATIVO_BASE)), OS_OK);
    exigir("proclife.exit nativo", kal42_ipc_proclife_exit(&PROC, proc), OS_OK);
    for (i = desde; i < n_eventos; i++) {
        if (eventos[i].tipo == EV_MAPA_INVITADO)
            falla("el espacio nativo mapeó un frame de invitado en 0x%llx", (unsigned long long)eventos[i].dir);
    }
}

int main(void)
{
    void *mapa = mmap((void *)MAPA_MEMORIA, (size_t)GEN_MAX_TASKS * KAL42_PAGE_MAP_SIZE, PROT_READ | PROT_WRITE,
                      MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0);

    if (mapa != (void *)MAPA_MEMORIA) {
        perror("test_centinela: mmap del mapa de páginas");
        return 2;
    }
    exigir("mapeo_init", mapeo_init(), OS_OK);
    espacio_invitado();
    espacio_nativo();
    if (fallos != 0) {
        fprintf(stderr, "test_centinela: %d fallos\n", fallos);
        return 1;
    }
    printf("test_centinela: %zu lotes de un espacio invitado, destrucción y espacio nativo, OK\n",
           sizeof LOTES / sizeof LOTES[0]);
    return 0;
}
