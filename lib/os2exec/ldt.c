/*
 * LDT of a process in the personality (Spec H6b, R3; D-76, D-77, D-275).
 * The facade owns its pages: it reserves the internal region, commits the
 * pages that the objects need and keeps the list of os2proc.ldt_objects. It
 * never writes a descriptor: the monitor does (D-77). See os2exec.h.
 */

#include "flags.h"
#include "gen_errors.h"
#include "internas.h"
#include "os2exec.h"
#include "os2mem.h"

#define PAGINA 0x1000u
#define REGION_TILED 0x20000000u   /* 512 MB (D-03) */
#define LDT_PAGINAS (OS2EXEC_LDT_TAM / PAGINA)

static enum os_status fallar(struct os2exec_error *e, enum os_status st, const char *detalle, uint32_t valor)
{
    e->estado = st;
    e->detalle = detalle;
    e->modulo[0] = 0;
    e->valor = valor;
    e->direccion = 0;
    return st;
}

enum os_status os2exec_ldt_cubrir(struct os2exec *x, struct os2exec_proc *p, uint32_t dir, uint32_t tam)
{
    const struct os2exec_ops *o = x->ops;
    uint64_t fin = (uint64_t)dir + tam;
    uint32_t k, ultima;
    enum os_status st;

    if (tam == 0 || dir >= REGION_TILED)
        return OS_OK;
    if (fin > REGION_TILED)
        fin = REGION_TILED;
    ultima = (uint32_t)((fin - 1) / OS2EXEC_LDT_FRANJA);
    for (k = dir / OS2EXEC_LDT_FRANJA; k <= ultima; k++) {
        if (p->ldt_paginas & (1u << k))
            continue;
        st = o->commit(o->ctx, p->proc, OS2EXEC_LDT_BASE + k * PAGINA, PAGINA, OS2EXEC_INTERNA_R, OS2EXEC_INTERNAL);
        if (st != OS_OK)
            return st;
        p->ldt_paginas |= 1u << k;
    }
    return OS_OK;
}

enum os_status os2exec_ldt_agregar(struct os2exec *x, struct os2exec_proc *p, uint32_t dir, uint32_t tam,
                                   uint32_t clase, uint32_t dueno)
{
    enum os_status st;

    if (tam == 0 || dir >= REGION_TILED)
        return OS_OK;   /* nothing to describe */
    if (p->ldt_siguiente - p->ldt_primero == OS2EXEC_LDT_OBJETOS)
        return OS_QUOTA_EXCEEDED;
    if ((st = os2exec_ldt_cubrir(x, p, dir, tam)) != OS_OK)
        return st;
    p->ldt[p->ldt_siguiente % OS2EXEC_LDT_OBJETOS] = (struct os2exec_ldt_obj){ dir, tam, clase, dueno };
    p->ldt_siguiente++;
    return OS_OK;
}

enum os_status os2exec_ldt_crear(struct os2exec *x, struct os2exec_proc *p, struct os2exec_error *e)
{
    const struct os2exec_ops *o = x->ops;
    enum os_status st;

    _Static_assert(OS2EXEC_LDT_TAM / PAGINA * OS2EXEC_LDT_FRANJA == REGION_TILED, "una página por franja");
    _Static_assert(LDT_PAGINAS <= 32, "ldt_paginas tiene un bit por página");
    p->ldt_paginas = 0;
    p->ldt_primero = p->ldt_siguiente = 0;
    st = o->reserve(o->ctx, p->proc, OS2EXEC_LDT_BASE, OS2EXEC_LDT_TAM, PAGINA, OS2EXEC_INTERNA_R,
                    OS2EXEC_INTERNAL | OS2EXEC_EXACT);
    if (st != OS_OK)
        return fallar(e, st, "LDT", OS2EXEC_LDT_BASE);
    /* D-275 (4): the selector 0x0007, read-only data with limit 0xFFFF, on page 0. */
    if ((st = os2exec_ldt_agregar(x, p, 0, 0x10000u, OS2EXEC_LDT_LECTURA, 0)) != OS_OK)
        return fallar(e, st, "LDT", OS2EXEC_LDT_BASE);
    return OS_OK;
}

void os2exec_ldt_deshacer(struct os2exec_proc *p)
{
    if (p->ldt_siguiente != p->ldt_primero)
        p->ldt_siguiente--;
}

int os2exec_ldt_objeto(struct os2exec_proc *p, uint32_t desde, uint32_t *indice, struct os2exec_ldt_obj *o)
{
    if (desde > p->ldt_siguiente)
        desde = p->ldt_siguiente;
    if (desde > p->ldt_primero)
        p->ldt_primero = desde;
    if (p->ldt_primero == p->ldt_siguiente)
        return 0;
    *indice = p->ldt_primero;
    *o = p->ldt[p->ldt_primero % OS2EXEC_LDT_OBJETOS];
    return 1;
}

uint32_t os2exec_dos_alloc(struct os2exec *x, struct os2exec_proc *p, uint32_t size, uint32_t flags,
                           uint32_t *addr)
{
    uint32_t st = os2mem_dos_alloc(&p->arena, &p->vm, size, flags, addr);

    if (st == 0 && (flags & PAG_COMMIT) && os2exec_ldt_cubrir(x, p, *addr, size) != OS_OK) {
        os2mem_dos_free(&p->arena, &p->vm, *addr);
        return ERROR_NOT_ENOUGH_MEMORY;
    }
    return st;
}

uint32_t os2exec_dos_free(struct os2exec_proc *p, uint32_t addr, uint32_t *size)
{
    uint32_t st;

    *size = os2mem_comprometido(&p->arena, addr);
    st = os2mem_dos_free(&p->arena, &p->vm, addr);
    if (st != 0)
        *size = 0;
    return st;
}
