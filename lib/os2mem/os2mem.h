/*
 * DosAllocMem and DosFreeMem in the OS/2 facade (Spec S8, R4; D-80, D-81,
 * D-131). Computes the address in the arenas (arena.h), validates PAG_*
 * (flags.h) and keeps the OS/2 reservation table of the process; the memory
 * is reserved and committed by the memory server through vmctl, with
 * operations provided by the caller. The names carry «dos» so as not to clash
 * with os2mem_alloc and os2mem_free, which the facade implements for the
 * generated demultiplexer. Standalone C, without seL4: tested in the host.
 * Used by the S5 and S4 test personalities and, in S6b, the OS/2 server.
 */

#pragma once

#include <stdint.h>

#include "arena.h"
#include "os_tipos.h"

/* Neutral vmctl rights (Spec S8, «Memoria»). */
#define OS2MEM_PROT_R 0x1u
#define OS2MEM_PROT_W 0x2u
#define OS2MEM_PROT_X 0x4u

/*
 * Return value that is not an APIRET: vmctl answered a status the facade
 * does not translate. Since it is not one of the declared errors of os2mem,
 * the monitor dispatch treats it as an internal error (D-128).
 */
#define OS2MEM_INTERNO 0xFFFFFFFFu

/* vmctl operations on the space of the OS/2 process. */
struct os2mem_vm {
    void *ctx;
    /* vmctl.reserve with EXACT, 64 KB alignment and no commit. */
    enum os_status (*reserve)(void *ctx, uint64_t addr, uint64_t size, uint32_t prot);
    enum os_status (*commit)(void *ctx, uint64_t addr, uint64_t size, uint32_t prot);
    enum os_status (*release)(void *ctx, uint64_t addr);
};

/*
 * DosAllocMem(size, flags): first hole of the private arena; with PAG_COMMIT
 * it commits size rounded to 4 KB. Returns an APIRET (0, 8 or 87) or
 * OS2MEM_INTERNO; on failure it leaves nothing reserved.
 */
uint32_t os2mem_dos_alloc(struct arena *a, const struct os2mem_vm *vm, uint32_t size, uint32_t flags, uint32_t *addr);

/* DosFreeMem(addr): only the base of an os2mem_dos_alloc reservation. 0, 487 or OS2MEM_INTERNO. */
uint32_t os2mem_dos_free(struct arena *a, const struct os2mem_vm *vm, uint32_t addr);

/*
 * Committed bytes of the reservation whose base is addr, or 0 (Spec H6b, R3:
 * the size output of os2mem.free, the bytes that had LDT descriptors).
 */
uint32_t os2mem_comprometido(const struct arena *a, uint32_t addr);

/*
 * Facade object at a given address (image, stack, TIB): reserves [addr, addr
 * + size rounded to 64 KB) and commits size rounded to 4 KB with the rights
 * of flags (implicit PAG_COMMIT). DosFreeMem does not free it. Returns 0, 8,
 * 87 or OS2MEM_INTERNO.
 */
uint32_t os2mem_objeto(struct arena *a, const struct os2mem_vm *vm, uint32_t addr, uint32_t size, uint32_t flags);

/*
 * Facade object in the first hole of the private arena (Spec S6b: TIB,
 * environment and startup block): like os2mem_objeto, at the address that
 * arena_reservar gives; it leaves it in *addr. DosFreeMem does not free it.
 */
uint32_t os2mem_objeto_hueco(struct arena *a, const struct os2mem_vm *vm, uint32_t size, uint32_t flags,
                             uint32_t *addr);

/* Frees a facade object (os2mem_objeto or os2mem_objeto_hueco). 0, 487 or OS2MEM_INTERNO. */
uint32_t os2mem_objeto_liberar(struct arena *a, const struct os2mem_vm *vm, uint32_t addr);

/*
 * An object as DosQueryMem sees it (Spec S10, R6b; D-237): [base, fin), with
 * a committed region of bytes from base when comprometido is set and the rest
 * reserved, both with the access flags atrib; compartido adds PAG_SHARED (the
 * class of the object: DLL objects, DosAllocSharedMem, thread-local memory).
 */
struct os2mem_vista {
    uint32_t base, fin, bytes, atrib;
    int comprometido, compartido;
};

/* The view of reservation r of an arena. */
struct os2mem_vista os2mem_vista_reserva(const struct arena_reserva *r);

/*
 * DosQueryMem from addr, inside object o, with size bytes asked (size > 0):
 * *len is the distance from addr to the end of its region, in bytes, limited
 * by size; *flags the access flags, PAG_COMMIT in the committed region,
 * PAG_SHARED by class and PAG_BASE if the page of addr is the first one of
 * the object (D-237, (a), (c) and (d)).
 */
void os2mem_tramo(const struct os2mem_vista *o, uint32_t addr, uint32_t size, uint32_t *len, uint32_t *flags);

/* Neutral rights of already validated flags: R and X always (D-81), W with PAG_WRITE. */
uint32_t os2mem_prot(uint32_t flags);
