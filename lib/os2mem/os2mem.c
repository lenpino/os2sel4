/*
 * DosAllocMem and DosFreeMem in the OS/2 facade (Spec S8, R4; D-80, D-81,
 * D-131). See os2mem.h.
 */

#include "flags.h"
#include "gen_errors.h"
#include "os2mem.h"

/* OS2MEM_INTERNO does not match any APIRET the facade may return. */
_Static_assert(OS2MEM_INTERNO != 0 && OS2MEM_INTERNO != ERROR_NOT_ENOUGH_MEMORY &&
                   OS2MEM_INTERNO != ERROR_INVALID_PARAMETER && OS2MEM_INTERNO != ERROR_INVALID_ADDRESS,
               "OS2MEM_INTERNO choca con un APIRET");

uint32_t os2mem_prot(uint32_t flags)
{
    return OS2MEM_PROT_R | OS2MEM_PROT_X | ((flags & PAG_WRITE) ? OS2MEM_PROT_W : 0);
}

/* APIRET of a vmctl status: lack of memory or quota is 8; anything else, internal. */
static uint32_t apiret(enum os_status st)
{
    switch (st) {
    case OS_OK:
        return 0;
    case OS_NO_MEMORY:
    case OS_QUOTA_EXCEEDED:
        return ERROR_NOT_ENOUGH_MEMORY;
    default:
        return OS2MEM_INTERNO;
    }
}

/* Reserves and commits in vmctl the reservation i of the arena; on failure, removes it. */
static uint32_t materializar(struct arena *a, const struct os2mem_vm *vm, int i)
{
    const struct arena_reserva r = a->r[i];
    uint32_t prot = os2mem_prot(r.flags), st;

    st = apiret(vm->reserve(vm->ctx, r.base, r.size, prot));
    if (st == 0 && r.committed != 0) {
        st = apiret(vm->commit(vm->ctx, r.base, r.committed, prot));
        if (st != 0)
            vm->release(vm->ctx, r.base);
    }
    if (st != 0)
        arena_quitar(a, i);
    return st;
}

uint32_t os2mem_dos_alloc(struct arena *a, const struct os2mem_vm *vm, uint32_t size, uint32_t flags, uint32_t *addr)
{
    struct flags_mem f;
    uint32_t base = 0, st;

    if ((st = flags_alloc(flags, &f)) != 0)
        return st;
    st = arena_reservar(a, ARENA_PRIVADA, size, f.compromiso ? size : 0, flags, ARENA_ORIGEN_ALLOC, &base);
    if (st == 0)
        st = materializar(a, vm, arena_buscar(a, base));
    if (st == 0)
        *addr = base;
    return st;
}

uint32_t os2mem_dos_free(struct arena *a, const struct os2mem_vm *vm, uint32_t addr)
{
    int i = arena_buscar(a, addr);
    uint32_t st;

    /* The thread-local memory block: 5, as in ArcaOS (TLM, D-193). */
    if (i >= 0 && a->r[i].origen == ARENA_ORIGEN_TLM)
        return ERROR_ACCESS_DENIED;
    if (i < 0 || a->r[i].origen != ARENA_ORIGEN_ALLOC)
        return ERROR_INVALID_ADDRESS;
    st = apiret(vm->release(vm->ctx, addr));
    if (st == 0)
        arena_quitar(a, i);
    return st == 0 ? 0 : OS2MEM_INTERNO;
}

uint32_t os2mem_comprometido(const struct arena *a, uint32_t addr)
{
    int i = arena_buscar(a, addr);

    return i < 0 ? 0 : a->r[i].committed;
}

uint32_t os2mem_objeto(struct arena *a, const struct os2mem_vm *vm, uint32_t addr, uint32_t size, uint32_t flags)
{
    struct flags_mem f;
    uint32_t st;

    if ((st = flags_map(flags, &f)) != 0)
        return st;
    if ((st = arena_reservar_en(a, addr, size, size, flags, ARENA_ORIGEN_MAP)) != 0)
        return st;
    return materializar(a, vm, arena_buscar(a, addr));
}

uint32_t os2mem_objeto_hueco(struct arena *a, const struct os2mem_vm *vm, uint32_t size, uint32_t flags,
                             uint32_t *addr)
{
    struct flags_mem f;
    uint32_t base = 0, st;

    if ((st = flags_map(flags, &f)) != 0)
        return st;
    if ((st = arena_reservar(a, ARENA_PRIVADA, size, size, flags, ARENA_ORIGEN_MAP, &base)) != 0)
        return st;
    if ((st = materializar(a, vm, arena_buscar(a, base))) == 0)
        *addr = base;
    return st;
}

uint32_t os2mem_objeto_liberar(struct arena *a, const struct os2mem_vm *vm, uint32_t addr)
{
    int i = arena_buscar(a, addr);

    if (i < 0 || a->r[i].origen != ARENA_ORIGEN_MAP)
        return ERROR_INVALID_ADDRESS;
    if (apiret(vm->release(vm->ctx, addr)) != 0)
        return OS2MEM_INTERNO;
    arena_quitar(a, i);
    return 0;
}

/* --- DosQueryMem (Spec S10, R6b; D-237) ------------------------------------------------ */

struct os2mem_vista os2mem_vista_reserva(const struct arena_reserva *r)
{
    struct os2mem_vista v;

    v.base = r->base;
    v.fin = r->base + r->size;
    v.bytes = r->bytes;
    v.atrib = r->atrib;
    v.comprometido = r->committed != 0 || r->origen == ARENA_ORIGEN_TLM;
    v.compartido = r->origen == ARENA_ORIGEN_TLM;
    return v;
}

void os2mem_tramo(const struct os2mem_vista *o, uint32_t addr, uint32_t size, uint32_t *len, uint32_t *flags)
{
    uint32_t comprometidos = o->comprometido ? o->bytes : 0, fin, fl = o->atrib;

    if (addr - o->base < comprometidos) {
        fin = o->base + comprometidos;
        fl |= PAG_COMMIT;
    } else {
        fin = o->fin;
    }
    if (o->compartido)
        fl |= PAG_SHARED;
    if ((addr & ~(ARENA_PAGINA - 1)) == o->base)
        fl |= PAG_BASE;
    *len = fin - addr < size ? fin - addr : size;
    *flags = fl;
}
