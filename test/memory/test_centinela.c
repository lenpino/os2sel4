/*
 * Host test of the D-212 sentinel (Spec S10, R1): the real memory.c,
 * mapeo.c, presupuesto.c and reservas.c over the simulated backend of sim/
 * (seL4 invocations, lib/sel4arch, arch.h and objetos.h), which records every
 * frame mapping and unmapping. It checks what the integration test cannot tell in B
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
 *
 * Since Spec S13 (R1; D-251, 3), also vmctl.epoch_clear (B2 of D-213): only
 * the personality, only a live guest space and only k < EPOCH_SLOTS, and it
 * sets S[k] to 0 without touching the other slots.
 */

#include <stdio.h>
#include <sys/mman.h>

#include "gen_cspace.h"
#include "gen_proclife_demux.h"
#include "gen_vm_demux.h"
#include "gen_vmctl_demux.h"
#include "epoch.h"
#include "kal42_boot.h"
#include "mapeo.h"
#include "objetos.h"
#include "presupuesto.h"
#include "sim.h"

#define PROT_RW 0x3u
#define FLAG_EXACT 0x1u
#define FLAG_COMMIT 0x2u
#define FLAG_INTERNAL 0x4u
#define KIND_INVITADO 1u
#define KIND_NATIVO 2u
#define MAPA_MEMORIA 0x0000004000000000ull   /* the one of mapeo.c */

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
        } else if (e->tipo == EV_DESMAPA && (e->cap - RANURA_OBJETOS) % 2 == 0) {
            /* A guest frame out of the EPT (obj_cap); the copy of the host window (obj_cap_host) is
             * unmapped only by the reclamation of D-213, which may follow the invalidation. */
            otros++;
            if (i > primero)
                falla("%s: un frame salió de la EPT después de la invalidación", caso);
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

static void limpiar_epocas(void);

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
    limpiar_epocas();
    /* The destruction returns the sentinel without mapping it again. */
    desde = n_eventos;
    exigir("proclife.exit", kal42_ipc_proclife_exit(&PROC, invitado), OS_OK);
    for (i = desde; i < n_eventos; i++) {
        if (eventos[i].tipo == EV_MAPA_INVITADO)
            falla("la destrucción mapeó un frame en 0x%llx", (unsigned long long)eventos[i].dir);
    }
    revisar_lote("destrucción", desde, 0, 0);
}

/* S[k] of the space of PID pid: the epoch slots follow the page maps (mapeo.c, EPOCA_MEMORIA). */
static _Atomic uint64_t *ranura(uint32_t pid, uint32_t k)
{
    struct epoch_slots *s = (struct epoch_slots *)(MAPA_MEMORIA + (uint64_t)GEN_MAX_TASKS * KAL42_PAGE_MAP_SIZE +
                                                   (uint64_t)pid * 0x2000u + 0x1000u);

    return &s->s[k];
}

/* vmctl.epoch_clear (Spec S13, R1; D-251, 3). */
static void limpiar_epocas(void)
{
    *ranura(1, 1) = 7;   /* TCB 1 stopped inside a span */
    *ranura(1, 3) = 9;
    *ranura(1, EPOCH_SLOTS - 1) = 5;
    exigir("epoch_clear de proc", kal42_ipc_vmctl_epoch_clear(&PROC, invitado, 1), OS_ACCESS_DENIED);
    exigir("epoch_clear sin espacio", kal42_ipc_vmctl_epoch_clear(&PERSONALIDAD, os_procid_make(5, 0), 1),
           OS_NOT_FOUND);
    exigir("epoch_clear de otra generación", kal42_ipc_vmctl_epoch_clear(&PERSONALIDAD, os_procid_make(1, 1), 1),
           OS_NOT_FOUND);
    exigir("epoch_clear fuera de la página", kal42_ipc_vmctl_epoch_clear(&PERSONALIDAD, invitado, EPOCH_SLOTS),
           OS_INVALID_ARGUMENT);
    if (*ranura(1, 1) != 7 || *ranura(1, 3) != 9)
        falla("un epoch_clear rechazado cambió una ranura");
    exigir("epoch_clear", kal42_ipc_vmctl_epoch_clear(&PERSONALIDAD, invitado, 1), OS_OK);
    if (*ranura(1, 1) != 0 || *ranura(1, 3) != 9)
        falla("epoch_clear de 1: S[1] = %llu, S[3] = %llu", (unsigned long long)*ranura(1, 1),
              (unsigned long long)*ranura(1, 3));
    exigir("epoch_clear de la última", kal42_ipc_vmctl_epoch_clear(&PERSONALIDAD, invitado, EPOCH_SLOTS - 1), OS_OK);
    exigir("epoch_clear repetido", kal42_ipc_vmctl_epoch_clear(&PERSONALIDAD, invitado, 1), OS_OK);
    if (*ranura(1, EPOCH_SLOTS - 1) != 0)
        falla("epoch_clear de la última ranura no la puso en 0");
    *ranura(1, 3) = 0;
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
    /* A native space has no epoch pages (Spec S13, R1). */
    exigir("epoch_clear nativo", kal42_ipc_vmctl_epoch_clear(&PERSONALIDAD, proc, 1), OS_INVALID_ARGUMENT);
    exigir("proclife.exit nativo", kal42_ipc_proclife_exit(&PROC, proc), OS_OK);
    for (i = desde; i < n_eventos; i++) {
        if (eventos[i].tipo == EV_MAPA_INVITADO)
            falla("el espacio nativo mapeó un frame de invitado en 0x%llx", (unsigned long long)eventos[i].dir);
    }
}

int main(void)
{
    /* The page maps and, right after them, the epoch pages (8 KB per PID, mapeo.c). */
    void *mapa = mmap((void *)MAPA_MEMORIA, (size_t)GEN_MAX_TASKS * (KAL42_PAGE_MAP_SIZE + 0x2000), PROT_READ | PROT_WRITE,
                      MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0);

    if (mapa != (void *)MAPA_MEMORIA) {
        perror("test_centinela: mmap del mapa de páginas");
        return 2;
    }
    exigir("obj_init", obj_init(), OS_OK);
    exigir("pres_init", pres_init(), OS_OK);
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
