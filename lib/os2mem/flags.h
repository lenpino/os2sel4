/*
 * PAG_* flags of DosAllocMem and of the facade objects (Spec S5; D-80, D-81;
 * moved from servers/memory/ by Spec S8, D-131). Standalone C, without seL4:
 * tested in the host. Values: *Control Program API*, pp. 163–164
 * (DosAllocMem), and Garfinkle for OBJ_ANY (docs/fuentes.md).
 */

#pragma once

#include <stdint.h>

#define PAG_READ 0x01u
#define PAG_WRITE 0x02u
#define PAG_EXECUTE 0x04u
#define PAG_GUARD 0x08u
#define PAG_COMMIT 0x10u
#define PAG_SHARED 0x2000u    /* DosQueryMem (Spec S10, R6b; D-237) */
#define PAG_FREE 0x4000u
#define PAG_BASE 0x10000u
#define OBJ_TILE 0x40u    /* all memory is tiled: accepted and changes nothing */
#define OBJ_ANY 0x400u    /* high memory comes after the MVP: accepted and ignored (D-80) */

/* Effect of valid flags. */
struct flags_mem {
    int escritura;    /* the guest may write (PAG_WRITE) */
    int compromiso;   /* frames are created when reserving */
};

/*
 * DosAllocMem: at least one of PAG_READ, PAG_WRITE or PAG_EXECUTE; PAG_GUARD
 * and every unknown bit are rejected (D-81). Returns 0 or
 * ERROR_INVALID_PARAMETER.
 */
uint32_t flags_alloc(uint32_t flags, struct flags_mem *f);

/* Facade objects: the same rules, with an implicit PAG_COMMIT. */
uint32_t flags_map(uint32_t flags, struct flags_mem *f);
