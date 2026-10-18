/*
 * OS/2 process loading and life cycle (Spec S6b; D-148 to D-157), common to
 * the OS/2 server and to s4test (D-154). Standalone C, without seL4: the
 * core services (task, vmctl, objects and the bootfs) are called through
 * struct os2exec_ops, which is fake in the host tests (as D-52).
 *
 * Global module registry (D-148, D-157): one entry per distinct module of the
 * bootfs, identified by its canonical path (upper case). A DLL gets, on its
 * first load, a region of the shared arena that keeps the relative layout of
 * its objects, so that a single delta relocates the whole module; the address
 * is never reused in the boot session and the entry survives with zero
 * instances. An EXE is placed at its link bases in the private arena of each
 * process and takes no global address. Fixups only depend on global
 * addresses: the bytes of a relocated DLL are the same in every process.
 *
 * Every process has one instance per module, in load order: the order in
 * which each module is first instantiated by a depth-first walk of the
 * imported module tables, starting at the EXE (cycles are allowed). The
 * initialization order is the reverse (Control Program API, p. 10).
 *
 * LX values (docs/fuentes.md, rows of D-148 and S6a): module flags 00000004h
 * (per-process initialization) and 40000000h (per-process termination);
 * object flags 0002h (writable), 0020h (shared) and 2000h (Big/Default).
 */

#pragma once

#include <stddef.h>
#include <stdint.h>

#include "arena.h"
#include "lx.h"
#include "os2mem.h"
#include "os_tipos.h"

/* Fixed limits of the implementation (not compatibility data). */
#define OS2EXEC_MAX_MODULOS 32      /* registry entries per boot session */
#define OS2EXEC_MAX_INSTANCIAS 16   /* modules per process */
#define OS2EXEC_MAX_DEPS 16         /* imported modules per module */
#define OS2EXEC_MAX_OBJETOS 16      /* objects per module */
#define OS2EXEC_MAX_NOMBRE 32       /* canonical path, terminator included */
#define OS2EXEC_MAX_PROCS 4         /* live processes */

/* LX flags used by the loader. */
#define OS2EXEC_LX_INITINSTANCE 0x00000004u
#define OS2EXEC_LX_TERMINSTANCE 0x40000000u
#define OS2EXEC_LX_OBJ_WRITE 0x0002u
#define OS2EXEC_LX_OBJ_SHARED 0x0020u
#define OS2EXEC_LX_OBJ_BIG 0x2000u

/* Neutral vmctl values (Spec S8, «Memoria»). */
#define OS2EXEC_PROT_R 0x1u
#define OS2EXEC_PROT_W 0x2u
#define OS2EXEC_PROT_X 0x4u
#define OS2EXEC_EXACT 0x1u
#define OS2EXEC_COMMIT 0x2u

/* Name of the module that holds the private ordinals (Spec S6b, R1). */
#define OS2EXEC_DOSCALLS "DOSCALLS.DLL"

/* A file of the bootfs root (as a CPIO entry: name without terminator). */
struct os2exec_archivo {
    const char *nombre;
    size_t nombre_len;
    const uint8_t *datos;
    size_t tam;
};

/*
 * Core services, provided by the caller. Every function returns a neutral
 * status; proc is the process being loaded or ended.
 */
struct os2exec_ops {
    void *ctx;
    /* vmctl (Spec S8, «Memoria»): addr and size in bytes of the guest. */
    enum os_status (*reserve)(void *ctx, os_procid_t proc, uint64_t addr, uint64_t size, uint64_t align,
                              uint32_t prot, uint32_t flags);
    enum os_status (*commit)(void *ctx, os_procid_t proc, uint64_t addr, uint64_t size, uint32_t prot);
    enum os_status (*release)(void *ctx, os_procid_t proc, uint64_t addr);
    /*
     * vmctl.load_map: maps [addr, addr + size) of proc and leaves in *win the
     * address of the load window where the caller writes it.
     */
    enum os_status (*load_map)(void *ctx, os_procid_t proc, uint64_t addr, uint64_t size, uint8_t **win);
    enum os_status (*load_unmap)(void *ctx, os_procid_t proc);
    /*
     * Walks the bootfs: *pos starts at 0. Returns 1 and fills f with the next
     * file, 0 at the end and -1 if the bootfs is malformed.
     */
    int (*bootfs_next)(void *ctx, size_t *pos, struct os2exec_archivo *f);
};

/* Failure of a load, for the log of the caller (D-149). */
struct os2exec_error {
    enum os_status estado;
    const char *detalle;                /* static text; 0 if there was no failure */
    char modulo[OS2EXEC_MAX_NOMBRE];    /* module concerned, or empty */
    uint32_t valor;                     /* ordinal, object or LX error, per detalle */
};

/* Entry of the global registry. */
struct os2exec_modulo {
    char ruta[OS2EXEC_MAX_NOMBRE];      /* canonical path, upper case */
    uint32_t ruta_len;
    struct lx_module lx;                /* view over the bootfs, without copy (D-68) */
    uint32_t tipo;                      /* LX_EXE or LX_DLL */
    uint32_t base, tam;                 /* region (DLL: shared arena, multiple of 64 KB) */
    uint32_t delta;                     /* base - lowest link base of its objects */
    uint32_t ndeps;
    uint8_t deps[OS2EXEC_MAX_DEPS];     /* registry index of every imported module */
    uint32_t instancias;                /* live instances */
    uint8_t compartido, init_global;    /* reserved: always 0 in S6b (D-148) */
};

/* Instance of a module in a process. */
struct os2exec_inst {
    uint8_t mod;                        /* registry index */
    uint8_t inicializada;               /* its entry routine returned (start_done) */
};

/* A process of the personality. */
struct os2exec_proc {
    int vivo;
    os_procid_t proc;
    struct arena arena;                 /* private arena, tied to the global floor */
    struct os2mem_vm vm;                /* vmctl operations of lib/os2mem on proc */
    struct os2exec *x;
    uint32_t n;                         /* instances in load order; inst[0] is the EXE */
    struct os2exec_inst inst[OS2EXEC_MAX_INSTANCIAS];
};

struct os2exec {
    const struct os2exec_ops *ops;
    struct arena_global global;
    uint32_t nmod;
    struct os2exec_modulo mod[OS2EXEC_MAX_MODULOS];
    struct os2exec_proc procs[OS2EXEC_MAX_PROCS];
};

void os2exec_init(struct os2exec *x, const struct os2exec_ops *ops);

/*
 * Takes a free process slot for proc, whose space the caller already
 * created, with its private arena tied to the global floor. Returns 0 if
 * every slot is in use.
 */
struct os2exec_proc *os2exec_proc_nuevo(struct os2exec *x, os_procid_t proc);

/*
 * Loads the EXE ruta (len bytes, without terminator) of the bootfs root and
 * its DLLs into the space of p: registry, instances, reservations, pages and
 * fixups (Spec S6b, «Carga de una instancia»). Returns OK or the internal
 * status of the failure, with its detail in *e: NOT_FOUND (module, ordinal or
 * name that does not exist), INVALID_ARGUMENT (rejected module or import),
 * NO_MEMORY (arena exhausted), QUOTA_EXCEEDED (a limit of os2exec.h) or the
 * status of a service. On failure the instances stay in p; the caller undoes
 * them with os2exec_descargar and the termination sequence. New registry
 * entries are kept (D-157).
 */
enum os_status os2exec_cargar(struct os2exec *x, struct os2exec_proc *p, const char *ruta, size_t len,
                              struct os2exec_error *e);

/*
 * Drops the instances of p and frees its slot. The memory goes with
 * vmctl.space_destroy, which the caller runs (D-133).
 */
void os2exec_descargar(struct os2exec *x, struct os2exec_proc *p);

/* Module handle of a registry entry (Spec S6b, implementation decision 6). */
static inline uint32_t os2exec_hmod(uint32_t mod)
{
    return mod + 1;
}

/* Registry index of hmod, or -1 if it is not a module of the registry. */
int os2exec_mod_de_hmod(const struct os2exec *x, uint32_t hmod);

/*
 * Real base of object obj (1..) of registry entry mod. Returns 0 if the
 * object does not exist.
 */
uint32_t os2exec_base_objeto(const struct os2exec *x, uint32_t mod, uint32_t obj);

/*
 * Module of p whose objects contain addr (D-90): leaves its registry index in
 * *mod and addr minus the base of its region in *off. Returns 1, or 0 if addr
 * is in no module of p.
 */
int os2exec_buscar_dir(const struct os2exec *x, const struct os2exec_proc *p, uint32_t addr, uint32_t *mod,
                       uint32_t *off);

/* Name of the module for the logs: canonical path without extension. */
void os2exec_nombre_corto(const struct os2exec_modulo *m, const char **nombre, size_t *len);
