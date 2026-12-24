/*
 * OS/2 process loading and life cycle (Spec S6b; D-148 to D-157), common to
 * the OS/2 server and to s4test (D-154). Standalone C, without seL4: the
 * core services (task, vmctl, objects and the bootfs) are called through
 * struct os2exec_ops, which is fake in the host tests (as D-52).
 *
 * Global module registry (D-148, D-157): one entry per distinct module,
 * identified since Spec H10 (H10a; D-343, 7) by its file within its volume,
 * as files.hold answers it, and named by its canonical name (upper case).
 * The loader reads every module whole through files (D-343, 1 and 4): the
 * hold of the file, on behalf of the process being loaded, and then
 * files.read through that hold, into the static reserve of module bytes of
 * the caller (os2_module_space). The bytes of an EXE are freed with its last
 * instance and read again on its next load; those of a DLL live as long as
 * its registry entry. A DLL gets, on its
 * first load, a region of the shared arena that keeps the relative layout of
 * its objects, so that a single delta relocates the whole module; the address
 * is never reused in the boot session and the entry survives with zero
 * instances. An EXE is placed at its link bases in the private arena of each
 * process and takes no global address. Fixups only depend on global
 * addresses: the bytes of a relocated DLL are the same in every process.
 *
 * Every process has one instance per module, in load order: the order in
 * which each module is first instantiated by a depth-first walk of the
 * imported module tables, starting at the EXE (cycles are allowed), and then
 * DOSCALLS.DLL if nobody imported it (implicit load, Spec S6b,
 * implementation decision 7). The initialization order is the reverse
 * (Control Program API, p. 10).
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
#include "gen_cspace.h"
#include "os_tipos.h"
#include "os2path.h"

/* Fixed limits of the implementation (not compatibility data). */
#define OS2EXEC_MAX_MODULOS 32      /* registry entries per boot session */
#define OS2EXEC_MAX_INSTANCIAS 16   /* modules per process */
#define OS2EXEC_MAX_DEPS 16         /* imported modules per module */
#define OS2EXEC_MAX_OBJETOS 16      /* objects per module */
#define OS2EXEC_MAX_NOMBRE 32       /* canonical file name of a module, terminator included */
/* The directory of a module within its volume, «A\B», without the NUL (Spec H10, H10b; OS2PATH_DIR_MAX). */
#define OS2EXEC_MAX_DIR OS2PATH_DIR_MAX
/*
 * A path of a module: the neutral path for files, «/<volume>/<dir>/<name>»,
 * or the full OS/2 path «X:\<dir>\<name>» of the search of the EXE, with
 * room for the NUL (Spec H10, H10a and H10b).
 */
#define OS2EXEC_MAX_RUTA (3u + OS2PATH_VOLUME_MAX + OS2EXEC_MAX_DIR + OS2EXEC_MAX_NOMBRE)
#define OS2EXEC_MAX_LIBPATH 8u      /* entries of LIBPATH (Spec H10, H10a) */
#define OS2EXEC_MAX_PROCS GEN_OS2_MAX_PROCS   /* live processes: os2_max_procs of servers.toml (D-199) */
#define OS2EXEC_MAX_HILOS (GEN_MAX_THREADS - 1u)   /* threads per process: max_threads - 1 (D-208) */

/* Reasons of proc.terminate (Spec S9, D-197). */
#define OS2EXEC_EXIT 0u
#define OS2EXEC_FAULT 1u
#define OS2EXEC_KILLED 2u           /* Spec H7, R2: DosKillProcess */
#define OS2EXEC_START_FAILED 3u
/* States of proc.query (idl/core/proc.toml): the ones the release of a pending process reads. */
#define OS2EXEC_PROC_RUNNING 1u
#define OS2EXEC_PROC_EXITED 3u

/* LX flags used by the loader. */
#define OS2EXEC_LX_INITINSTANCE 0x00000004u
#define OS2EXEC_LX_TERMINSTANCE 0x40000000u
#define OS2EXEC_LX_OBJ_READ 0x0001u    /* the same bits as PAG_READ, PAG_WRITE and PAG_EXECUTE */
#define OS2EXEC_LX_OBJ_WRITE 0x0002u
#define OS2EXEC_LX_OBJ_EXEC 0x0004u
#define OS2EXEC_LX_OBJ_SHARED 0x0020u
#define OS2EXEC_LX_OBJ_BIG 0x2000u

/* Neutral vmctl values (Spec S8, «Memoria»). */
#define OS2EXEC_PROT_R 0x1u
#define OS2EXEC_PROT_W 0x2u
#define OS2EXEC_PROT_X 0x4u
#define OS2EXEC_EXACT 0x1u
#define OS2EXEC_COMMIT 0x2u
#define OS2EXEC_INTERNAL 0x4u   /* Spec S10, R3 (D-205) */

/* Name of the module that holds the private ordinals (Spec S6b, R1). */
#define OS2EXEC_DOSCALLS "DOSCALLS.DLL"
/* The two modules whose entries a 16:16 fixup may import (Spec H6b, R2; D-273). */
#define OS2EXEC_VIOCALLS "VIOCALLS.DLL"
#define OS2EXEC_KBDCALLS "KBDCALLS.DLL"

/*
 * Core services, provided by the caller. Every function returns a neutral
 * status; proc is the process being loaded or ended.
 */
struct os2exec_ops {
    void *ctx;
    /*
     * proc (Spec S9, D-197): create (kind 1 is an OS/2 process, without
     * parent) and terminate, which runs task.quiesce, proclife.exit of
     * objects and memory and task.destroy, and replies when it ends.
     */
    enum os_status (*proc_create)(void *ctx, uint32_t kind, const char *image, size_t len, os_procid_t *proc);
    enum os_status (*proc_terminate)(void *ctx, os_procid_t proc, uint32_t reason, uint32_t code);
    /* proc.query (precision of D-198, BUG-001): only the state; it retries the pending cleanup first. */
    enum os_status (*proc_query)(void *ctx, os_procid_t proc, uint32_t *state);
    /* task (Spec S8, «Root task»): threads of the OS/2 processes. */
    enum os_status (*task_create_thread)(void *ctx, os_procid_t proc, uint32_t tid, uint32_t prio);
    enum os_status (*task_start_thread)(void *ctx, os_procid_t proc, uint32_t tid);
    /*
     * Spec S10, R9 (D-208): task.stop_thread; and, since Spec S13 (R3; D-252),
     * time.drop of the wait of the stopped thread tid, without an answer
     * (NOT_FOUND if none, an expected result).
     */
    enum os_status (*task_stop_thread)(void *ctx, os_procid_t proc, uint32_t tid);
    enum os_status (*time_drop)(void *ctx, os_procid_t proc, uint32_t tid);
    /*
     * Spec S13, R1 (D-251, 3): vmctl.epoch_clear, S[k] = 0 for the TCB index k
     * of proc, which task.stop_thread already stopped for good (B2 of D-213).
     */
    enum os_status (*epoch_clear)(void *ctx, os_procid_t proc, uint32_t k);
    /*
     * Spec S11 (D-221, D-223): vmctl.window_create of slot k (*creada = 1 if it
     * made it), vmctl.window_destroy of a window just created, and xfer.drain
     * of slot k in every server with window, as a barrier.
     */
    enum os_status (*window_create)(void *ctx, os_procid_t proc, uint32_t k, uint32_t *creada);
    enum os_status (*window_destroy)(void *ctx, os_procid_t proc, uint32_t k);
    enum os_status (*xfer_drain)(void *ctx, os_procid_t proc, uint32_t k);
    /* vmctl.space_create (kind 1, guest with EPT). */
    enum os_status (*space_create)(void *ctx, os_procid_t proc, uint32_t kind);
    /* vmctl (Spec S8, «Memoria»): addr and size in bytes of the guest. */
    enum os_status (*reserve)(void *ctx, os_procid_t proc, uint64_t addr, uint64_t size, uint64_t align,
                              uint32_t prot, uint32_t flags);
    enum os_status (*commit)(void *ctx, os_procid_t proc, uint64_t addr, uint64_t size, uint32_t prot,
                             uint32_t flags);
    enum os_status (*release)(void *ctx, os_procid_t proc, uint64_t addr, uint32_t flags);
    /*
     * vmctl.load_map: maps [addr, addr + size) of proc and leaves in *win the
     * address of the load window where the caller writes it.
     */
    enum os_status (*load_map)(void *ctx, os_procid_t proc, uint64_t addr, uint64_t size, uint8_t **win);
    enum os_status (*load_unmap)(void *ctx, os_procid_t proc);
    /*
     * files.hold (Spec H7, R1; D-289; Spec H10, H10a): proc holds the file of
     * the path (len bytes, «/<volume>/<NAME>») with the neutral mode of
     * objref.open, and gets the identifier of the hold, the identity of the
     * file within its volume and its size. NOT_SUPPORTED without a files
     * server.
     */
    enum os_status (*files_hold)(void *ctx, os_procid_t proc, uint32_t mode, const char *ruta, uint32_t len,
                                 uint32_t *hold, uint64_t *archivo, uint64_t *tam);
    /*
     * files.read (Spec H10, H10a; D-343, 1 and 2): at most cap bytes of the
     * file of the hold of proc from desde into buf; *n bytes read, 0 at the
     * end. The caller asks again for the rest: an implementation may answer
     * less (os2 reads in the message, at most window_threshold per call).
     */
    enum os_status (*files_read)(void *ctx, os_procid_t proc, uint32_t hold, uint64_t desde, uint8_t *buf,
                                 uint32_t cap, uint32_t *n);
    /*
     * files.exists (Spec H7, R2; D-291, 3): OK if the path (len bytes,
     * «/<volume>/<name>») names an entry of its volume, with *dir = 1 for a
     * directory; NOT_FOUND or INVALID_ARGUMENT otherwise.
     */
    enum os_status (*files_existe)(void *ctx, const char *ruta, uint32_t len, uint32_t *dir);
    /* objects.install of handle index towards the console object with WRITE and QUERY (D-126). */
    enum os_status (*objects_install)(void *ctx, os_procid_t proc, uint32_t index);
    /*
     * objects.inherit (Spec H7, R3; D-287): the table of child gets the
     * inheritable handles of parent with the same index, all or nothing.
     */
    enum os_status (*objects_inherit)(void *ctx, os_procid_t parent, os_procid_t child);
    /* A warning for COM2 (Spec S10, R8): the text, then valor in decimal and the end of the line. */
    void (*aviso)(void *ctx, const char *texto, uint32_t valor);
    /*
     * Configuration of the caller (Spec H10, H10a): the static reserve of
     * module bytes (os2_module_space of servers.toml; 0 bytes: no module
     * loads, NO_MEMORY), and LIBPATH, the entries of the form «X:\» ending
     * in 0 (libpath of servers.toml); 0 or an empty list is the root of the
     * bootfs alone (D-149). Since Spec H10, H10b (D-344, 6), the entry «.»
     * is the current directory of the process being created
     * (os2exec_config, unidad_actual and dir_actual); and drive_volume is
     * the map of letters of the image (gen_drive_volume, 26 entries, A:
     * first, 0 without a volume), or 0 for D-288.
     */
    uint8_t *reserva;
    uint32_t reserva_tam;
    const char *const *libpath;
    const char *const *drive_volume;
};

/* Parameters of os2exec_crear. */
struct os2exec_config {
    const char *imagen;             /* ELF of the OS/2 tasks in the CPIO (the monitor) */
    size_t imagen_len;
    uint32_t prioridad;             /* of thread 1 */
    const char *const *entorno;     /* environment strings (startup_env, D-152), ending in 0; or 0 */
    /*
     * A child of DosExecPgm (Spec H7, R2; D-290, D-291): its environment and
     * its arguments as lists of the block (strings ending in a zero and a
     * final zero; lib/os2bloque), copied as they are. With lista != 0 they
     * replace entorno and the argv0 of D-169.
     */
    const uint8_t *lista_entorno;
    uint32_t lista_entorno_len;
    const uint8_t *lista_args;
    uint32_t lista_args_len;
    /*
     * Spec H7, R3 (D-287, 3): the parent of a child of DosExecPgm, whose
     * handles it inherits (handles 0 to 2 included); 0 for a process without
     * a parent, which gets 0 to 2 towards the console (D-126).
     */
    os_procid_t padre;
    /*
     * Spec H10, H10b (D-344, 2 and 6): the current drive of the new process
     * («C» if 0) and the current directory of that drive, dir_actual_len
     * bytes without the leading «\»: the entry «.» of LIBPATH during the
     * creation. For a child, the ones of its parent at the call.
     */
    char unidad_actual;
    const char *dir_actual;
    uint32_t dir_actual_len;
};

/* Startup state of a process (Spec S6b, «Bloque de arranque y trampolín»). */
enum os2exec_estado {
    OS2EXEC_CREADO = 1,             /* thread 1 started, thread_start pending */
    OS2EXEC_ARRANCANDO = 2,         /* in the trampoline: start_fail or start_done pending */
    OS2EXEC_INICIADO = 3,           /* start_done received: the EXE runs */
};

/* Failure of a load, for the log of the caller (D-149). */
struct os2exec_error {
    enum os_status estado;
    const char *detalle;                /* static text; 0 if there was no failure */
    char modulo[OS2EXEC_MAX_NOMBRE];    /* module concerned, or empty */
    char dir[OS2EXEC_MAX_DIR];          /* its directory within the volume (Spec H10, H10b), dir_len bytes */
    uint32_t dir_len;
    uint32_t valor;                     /* ordinal, object or LX error, per detalle */
    uint32_t direccion;                 /* base found of a misaligned 16:16 object (D-277, 4), or 0 */
    char unidad;                        /* drive of modulo (Spec H10, H10a): «D» unless known */
    uint32_t is_exe;                    /* 1 if modulo is the EXE of the load, not a DLL (I-10; since the
                                         * maintenance after H10c, for every failure of a module) */
    uint32_t firma_ajena;               /* 1 if the file of modulo has 2 bytes or more and starts with
                                         * neither MZ, LX nor NE (D-203, precision of 21 December 2026) */
    /*
     * Spec H7, R2 (D-203): the process that os2exec_crear created and ended
     * again after a failure of the load, or 0 if it failed before
     * proc.create; DosExecPgm gives its PID to a child that ends with
     * TC_HARDERROR.
     */
    os_procid_t proc;
};

/* Entry of the global registry. */
/*
 * An LX object of a module as DosQueryMem reports it (Spec S10, R6b; D-237):
 * [base, fin), with base the address of the object, bytes its vsize (the
 * committed region) and atrib its LX flags 0001h, 0002h and 0004h. fin is the
 * next 64 KB boundary after the object, or the next object or the end of the
 * region if it comes first.
 */
struct os2exec_objeto {
    uint32_t base, fin, bytes, atrib;
};

struct os2exec_modulo {
    char ruta[OS2EXEC_MAX_NOMBRE];      /* canonical file name, upper case */
    uint32_t ruta_len;
    char unidad;                        /* drive of its volume (Spec H10, H10a) */
    /*
     * Spec H10, H10b: its directory within the volume, «A\B» in upper case,
     * dir_len bytes; 0 bytes for the root. Its OS/2 path is
     * «<unidad>:\<dir>\<ruta>» (os2exec_ruta_completa).
     */
    char dir[OS2EXEC_MAX_DIR];
    uint32_t dir_len;
    uint64_t archivo;                   /* identity of its file (files.hold; D-343, 7) */
    /*
     * Its bytes in the reserve (Spec H10, H10a), or 0: an EXE without
     * instances. lx is a view over them, valid only while datos != 0.
     */
    uint8_t *datos;
    uint32_t datos_tam;
    struct lx_module lx;
    uint32_t tipo;                      /* LX_EXE or LX_DLL */
    uint32_t base, tam;                 /* region (DLL: shared arena, multiple of 64 KB) */
    uint32_t delta;                     /* base - lowest link base of its objects */
    uint32_t ndeps;
    uint8_t deps[OS2EXEC_MAX_DEPS];     /* registry index of every imported module */
    uint32_t instancias;                /* live instances */
    uint8_t compartido, init_global;    /* reserved: always 0 in S6b (D-148) */
    uint32_t nobj;                      /* LX objects, kept when registered (D-237) */
    struct os2exec_objeto obj[OS2EXEC_MAX_OBJETOS];
};

/* Instance of a module in a process. */
struct os2exec_inst {
    uint8_t mod;                        /* registry index */
    uint8_t inicializada;               /* its entry routine returned (start_done) */
};

/* A process of the personality. */
/*
 * Thread registry of the personality (Spec S10, R5b and R7): the index of the
 * TCB in the task (the badge, D-55, and the epoch slot, D-213 B1) and the
 * OS/2 TID, with the server's own copy of what it wrote in the TIB (D-41).
 * Entry 0 is thread 1, (1, 1); DosCreateThread takes the lowest free TID >= 2
 * and the lowest free TCB index >= 2, which may differ once a slot is reused
 * (D-208, R9).
 */
enum os2exec_hilo_estado {
    OS2EXEC_HILO_LIBRE = 0,
    OS2EXEC_HILO_SUSPENDIDO = 1,        /* created with CREATE_SUSPENDED, never started */
    OS2EXEC_HILO_ARRANCADO = 2,         /* task.start_thread done, thread_start pending */
    OS2EXEC_HILO_VIVO = 3,              /* thread_start answered: it runs in the guest */
    /*
     * Spec S13, R1 (D-251, 4): stopped by phase 1 of the termination, with
     * its identity, generation, stack, TIB and regions kept; thread 1 is
     * restarted from here for the exit routines.
     */
    OS2EXEC_HILO_DETENIDO = 4,
};

struct os2exec_hilo {
    uint32_t tcb, tid;
    uint32_t estado;                    /* enum os2exec_hilo_estado */
    uint32_t prio;                      /* seL4 priority of its TCB */
    uint32_t ulpri;                     /* tib2_ulpri written in its TIB */
    uint32_t tid_tib;                   /* tib2_ultid written in its TIB */
    uint32_t tib;                       /* address of its TIB block */
    uint32_t pila, tope;                /* its stack object, [pila, tope) */
    /* Its pending DosWaitThread (Spec S10, R8; D-209): at most one, since the thread is blocked. */
    uint32_t esperando;                 /* 1 while ficha holds its deferred reply */
    uint32_t objetivo;                  /* TID it waits for, or 0 for any thread */
    uint64_t ficha;                     /* token of the deferred reply (D-200) */
    /* Generation of the slot (Spec S10, R9; D-208, step 3): grows at every end; kept when reused. */
    uint32_t generacion;
};

/*
 * An object of the LDT list of a process (Spec H6b, R3; os2proc.ldt_objects):
 * clase is one of OS2EXEC_LDT_DATOS, _LECTURA and _CODIGO (internas.h), dueno 0 for the
 * process or the TCB index of the thread whose stack it is.
 */
struct os2exec_ldt_obj {
    uint32_t dir, tam, clase, dueno;
};

#define OS2EXEC_LDT_OBJETOS 320u   /* kept entries: every module object, the blocks and two per thread */

struct os2exec_proc {
    int vivo;
    /*
     * Pending release (precision of D-198, BUG-001): proc.terminate did not
     * answer OK. The slot, its entry (regions and modules) and the instance
     * counters stay until os2exec_liberar_pendientes sees the end in proc.
     */
    int liberando;
    os_procid_t proc;
    struct arena arena;                 /* private arena, tied to the global floor */
    struct os2mem_vm vm;                /* vmctl operations of lib/os2mem on proc */
    struct os2exec *x;
    uint32_t n;                         /* instances in load order; inst[0] is the EXE */
    struct os2exec_inst inst[OS2EXEC_MAX_INSTANCIAS];
    /* Startup (R4): the server's own copy, never read back from the guest. */
    enum os2exec_estado estado;
    uint32_t tib, entorno, bloque;      /* addresses of the facade reservations */
    uint32_t eip0, esp0;                /* initial state of thread 1 (thread_start) */
    uint32_t eip_hilo;                  /* DOS_THREAD_ENTRY of its DOSCALLS (R7), or 0 */
    struct os2exec_hilo hilos[OS2EXEC_MAX_HILOS];   /* hilos[0] is thread 1 */
    uint32_t n_init;
    uint32_t orden[OS2EXEC_MAX_INSTANCIAS];   /* hmod of the DLLs with entry routine, in init order */
    /*
     * Spec S13, R1 (D-250, 7): how many entry routines of orden were called,
     * the failed one included: n_init after start_done, the position of hmod
     * plus 1 after start_fail, 0 before (the server does not know which ones
     * the trampoline called before an exception during the startup).
     */
    uint32_t llamadas;
    uint32_t eip_term;                  /* DOS_TERM_ENTRY of its DOSCALLS, or 0 (Spec S13) */
    uint32_t eip_xcpt;                  /* DOS_XCPT_ENTRY of its DOSCALLS, or 0 (Spec H7b, R2) */
    uint32_t eip_signal;                /* DOS_SIGNAL_ENTRY of its DOSCALLS, or 0 (Spec H10, H10d) */
    uint32_t retenciones;               /* files.hold calls of its load (Spec H7, R1; D-289, 5) */
    /*
     * Spec H10, H10a: the registry entries that the load of p reached through
     * a hold of its own, so that a module is held once per process.
     */
    uint32_t n_retenidos;
    uint8_t retenidos[2u * OS2EXEC_MAX_INSTANCIAS];
    /* Spec H10, H10b: «.» of LIBPATH, valid only during os2exec_crear (os2exec_config). */
    char carga_unidad;
    const char *carga_dir;
    uint32_t carga_dir_len;
    uint32_t en_term;                   /* 1 once thread 1 restarts for the exit routines */
    uint32_t foco_senales;              /* count of DosSetSignalExceptionFocus (Spec H7b, R4; D-304) */
    /*
     * LDT (Spec H6b, R3): the committed pages of the LDT region (bit k, page
     * k) and the list of os2proc.ldt_objects. It only grows; entry i is at
     * ldt[i % OS2EXEC_LDT_OBJETOS] while ldt_primero <= i < ldt_siguiente.
     * Entries below the desde of a request were published and are dropped.
     */
    uint32_t ldt_paginas;
    uint32_t ldt_primero, ldt_siguiente;
    struct os2exec_ldt_obj ldt[OS2EXEC_LDT_OBJETOS];
};

struct os2exec {
    const struct os2exec_ops *ops;
    struct arena_global global;
    uint32_t nmod;
    struct os2exec_modulo mod[OS2EXEC_MAX_MODULOS];
    struct os2exec_proc procs[OS2EXEC_MAX_PROCS];
    uint32_t sig_ordinal;               /* next tib_ordinal, unique in the system (D-41) */
    /*
     * Spec H10, H10a: bytes of the reserve in use and their peak, and the
     * files.read calls and the bytes they gave since os2exec_init.
     */
    uint32_t reserva_uso, reserva_pico;
    uint32_t lecturas;
    uint64_t bytes_leidos;
};

void os2exec_init(struct os2exec *x, const struct os2exec_ops *ops);

/*
 * Takes a free process slot for proc, whose space the caller already
 * created, with its private arena tied to the global floor. Returns 0 if
 * every slot is in use.
 */
struct os2exec_proc *os2exec_proc_nuevo(struct os2exec *x, os_procid_t proc);

/*
 * Loads the EXE ruta (len bytes, without terminator: a name of the bootfs
 * root; since Spec H10 (H10a) a neutral path «/<volume>/<name>», on the first
 * letter of that volume; since H10b a full OS/2 path «X:\<dir>\<name>», on
 * its letter, the form of os2exec_buscar_exe; the last two with
 * subdirectories) and its DLLs, searched in LIBPATH, into the space of p: holds on behalf of p, each
 * before its file is read, reads, registry, instances, reservations, pages
 * and fixups (Spec S6b, «Carga de una instancia»). Returns OK or the
 * internal status of the failure, with its detail in *e: NOT_FOUND (module,
 * ordinal or name that does not exist; detail «DOSCALLS» if DOSCALLS.DLL is
 * missing), INVALID_ARGUMENT (rejected module or import), NO_MEMORY (arena
 * or reserve of module bytes exhausted, or registry full), QUOTA_EXCEEDED
 * (another limit of os2exec.h), BUSY with detail «files.hold» (a writer has
 * the module open) or the status of a service (a failure of files.read with
 * detail «files.read»). The holds taken stay: the end of p frees them
 * (proclife.exit; D-289, 3). On failure the instances stay in p; the caller undoes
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

/*
 * Creation sequence (Spec S8, «Secuencias de la personalidad»; D-150 to
 * D-152): os2exec_proc_crear -> os2exec_cargar -> reservations of the TIB
 * block, the environment block and the startup block, written through the
 * load window -> os2exec_iniciar_hilo. Leaves the process in *pp (state
 * OS2EXEC_CREADO). On failure it undoes what was done with the termination
 * sequence and returns the status, with the detail in *e.
 */
enum os_status os2exec_crear(struct os2exec *x, const struct os2exec_config *cfg, const char *ruta, size_t len,
                             struct os2exec_proc **pp, struct os2exec_error *e);

/*
 * First steps of the creation, isolated for s4test (D-154): task.create(1,
 * imagen) -> vmctl.space_create -> process slot with its private arena. On
 * failure it undoes them. Its objects are reserved by the caller (lib/os2mem
 * on p->arena and p->vm, or os2exec_cargar).
 */
enum os_status os2exec_proc_crear(struct os2exec *x, const struct os2exec_config *cfg, struct os2exec_proc **pp,
                                  struct os2exec_error *e);

/*
 * Internal regions of the thread whose TCB index is tid (Spec S10, R3; D-131,
 * D-205), all with vmctl INTERNAL, EXACT and COMMIT: its GDT (OS2EXEC_GDT,
 * read-only in the EPT) and its per-thread block (OS2EXEC_BLOQUE_HILO):
 * directory and table read-write in the EPT (provisional, D-205, modification
 * of R2) and the thread-local frame read-write. The space destruction frees
 * them. On a failure the regions already reserved are released (R7).
 */
enum os_status os2exec_reservar_hilo(struct os2exec *x, struct os2exec_proc *p, uint32_t tid,
                                     struct os2exec_error *e);

/*
 * Last steps of the creation (D-154): internal regions of thread 1
 * (os2exec_reservar_hilo) -> objects.install of 0, 1 and 2 towards the
 * console (D-126) -> task.create_thread -> task.start_thread. The caller
 * undoes a failure with os2exec_terminar.
 */
enum os_status os2exec_iniciar_hilo(struct os2exec *x, struct os2exec_proc *p, const struct os2exec_config *cfg,
                                    struct os2exec_error *e);

/*
 * os2mem.query (DosQueryMem, Spec S10, R6b; D-237) of process p from addr with
 * size bytes asked: the reservations of its arena (objects of DosAllocMem,
 * the EXE, the facade and the thread-local memory block) and the objects of
 * the DLLs it has an instance of. Returns 0 with *len and *flags,
 * ERROR_INVALID_PARAMETER (size = 0) or ERROR_INVALID_ADDRESS (no object
 * contains addr); on an error *len = size and *flags = 0.
 */
uint32_t os2exec_consultar_mem(const struct os2exec *x, const struct os2exec_proc *p, uint32_t addr, uint32_t size,
                               uint32_t *len, uint32_t *flags);

/*
 * os2proc.thread_start of the thread whose TCB index is tid (the badge, D-55,
 * which is the epoch slot of the thread, D-213 B1): its TIB block and, since
 * Spec S10 (R3; D-205, D-206), the per-thread block (pgdir) and the
 * thread-local page (tlm). Thread 1: EIP = DOS_TRAMPOLINE and ESP = exe_esp -
 * 4 (where the address of the startup block is), only while the process is
 * OS2EXEC_CREADO; once restarted for the exit routines (Spec S13, R1),
 * EIP = DOS_TERM_ENTRY and ESP = exe_esp, the top of the stack of the EXE. A thread of DosCreateThread (R7): EIP = DOS_THREAD_ENTRY and
 * ESP = top of its stack - 8, with [ESP] = pfn and [ESP+4] = param. Once per
 * started thread; a TCB index without a started thread in the registry gives
 * INVALID_ARGUMENT. The TID written in its TIB must be the TID of the
 * registry; otherwise INTERNAL (Spec S10, R5b). Since Spec H7 (R2; D-291, 1),
 * *env is the address of the environment block of the process, the same for
 * every thread.
 */
enum os_status os2exec_thread_start(struct os2exec_proc *p, uint32_t tid, uint32_t *eip, uint32_t *esp,
                                    uint32_t *tib, uint32_t *pgdir, uint32_t *tlm, uint32_t *env);

/* Codes of os2exec_crear_hilo and os2exec_reanudar_hilo besides the APIRETs. */
#define OS2EXEC_HILO_INTERNO 0xFFFFFFFFu   /* internal failure, with its detail in *e */
#define OS2EXEC_CREATE_SUSPENDED 0x1u      /* bit 0 of flag (fuentes.md, «DosCreateThread») */

/*
 * DosCreateThread(ptid, pfn, param, flag, cbStack) of the thread whose TCB
 * index is creador (Spec S10, R7; D-27, D-208): the lowest free TID >= 2 and
 * the lowest free TCB index >= 2; the internal regions of that TCB index
 * (os2exec_reservar_hilo) and then the stack (cbStack rounded up to 4 KB;
 * committed whole, with STACK_SPARSE too) and the TIB block, at
 * p->tib + (TID - 1) × 0x30 (D-40, D-165; TIBHILO); the initial stack ([top -
 * 8] = pfn, [top - 4] = param, for DOS_THREAD_ENTRY); task.create_thread with
 * the seL4 priority of the creator, and task.start_thread unless flag has
 * CREATE_SUSPENDED. tib2_ulpri is the one of the creator; tib_ordinal is new
 * (D-41). pfn is not validated. Returns 0 with *tid, ERROR_INVALID_PARAMETER
 * (cbStack = 0, as in ArcaOS; precision of D-208 of 1 November 2026),
 * ERROR_MAX_THRDS_REACHED
 * (OS2EXEC_MAX_HILOS threads alive), ERROR_NOT_ENOUGH_MEMORY (the critical
 * reserve, the quota, the rest, a vmctl limit or the Untyped of the task, and
 * a TCB index >= EPOCH_SLOTS) or OS2EXEC_HILO_INTERNO. On any failure what was
 * reserved is released and the registry does not change.
 */
uint32_t os2exec_crear_hilo(struct os2exec *x, struct os2exec_proc *p, uint32_t creador, uint32_t pfn,
                            uint32_t param, uint32_t flag, uint32_t cb, uint32_t *tid, struct os2exec_error *e);

/*
 * DosResumeThread(tid), limited (Spec S10, R7; D-208): a thread created with
 * CREATE_SUSPENDED that never ran gets task.start_thread (0); another live
 * thread or the caller, ERROR_NOT_FROZEN; a TID without a thread, or a thread
 * stopped by phase 1 of the termination (Spec S13, R3; provisional, not
 * observed in ArcaOS), ERROR_INVALID_THREADID. OS2EXEC_HILO_INTERNO if task.start_thread fails.
 */
uint32_t os2exec_reanudar_hilo(struct os2exec *x, struct os2exec_proc *p, uint32_t tid, struct os2exec_error *e);

/*
 * DosSetSignalExceptionFocus and DosAcknowledgeSignalException, synchronous
 * part (Spec H7b, R4; D-301, D-304; the codes and their marks are in
 * idl/os2/os2proc.toml). The first one gives the new count in *veces, 0 on an
 * error, which does not change it.
 */
#define OS2EXEC_FOCO_MAX 0xFFFFu   /* OBS: the last count that SENALES got; that it is the maximum is INF */
uint32_t os2exec_foco_senales(struct os2exec_proc *p, uint32_t flag, uint32_t *veces);
uint32_t os2exec_confirmar_senal(uint32_t senal);

/* Codes and values of the waits (Spec S10, R8; D-209). */
#define OS2EXEC_ESPERA_DIFERIDA 0xFFFFFFFEu   /* the reply was deferred: the server does not answer */
#define OS2EXEC_DCWW_WAIT 0u                  /* fuentes.md, «APIs de las sondas de S0» */
#define OS2EXEC_DCWW_NOWAIT 1u                /* fuentes.md, «APIs de las sondas de S0, segunda entrega» */

/* Deferral of the request in progress: guardar returns its token, or 0 if the bank is full. */
struct os2exec_diferir {
    uint64_t (*guardar)(void *ctx);
    void *ctx;
};

/*
 * DosWaitThread(ptid, option) of the thread whose TCB index is tcb (Spec S10,
 * R8; D-209). tid is the input *ptid. An option other than DCWW_WAIT and
 * DCWW_NOWAIT gives ERROR_INVALID_PARAMETER before any other check
 * (precision of D-209 of 2 November 2026; the extension to 3 and above and
 * the order are provisional). On itself, on thread 1 or on a TID
 * without a thread, ERROR_INVALID_THREADID; tid = 0 without another live
 * thread besides the caller and thread 1, ERROR_INVALID_THREADID at once; with
 * option = DCWW_NOWAIT on a live thread (or tid = 0 with one),
 * ERROR_THREAD_NOT_TERMINATED. Otherwise it defers the request with d and
 * keeps the token in the registry: OS2EXEC_ESPERA_DIFERIDA. If the bank is
 * full (an implementation error, since it holds one wait per thread) it
 * warns through ops->aviso and returns ERROR_NOT_ENOUGH_MEMORY. A caller not
 * in the registry, or one that already waits, gives OS2EXEC_HILO_INTERNO.
 * A thread created with CREATE_SUSPENDED counts as alive (D-210). A thread
 * stopped by phase 1 of the termination counts as ended: 309 for its TID and
 * not counted for tid = 0 (Spec S13, R2; provisional, not observed in ArcaOS).
 */
uint32_t os2exec_esperar_hilo(struct os2exec *x, struct os2exec_proc *p, uint32_t tcb, uint32_t tid, uint32_t option,
                              const struct os2exec_diferir *d, struct os2exec_error *e);

/* A reply to a pending wait: its token and the TID that ended. */
struct os2exec_respuesta {
    uint64_t ficha;
    uint32_t tid;
};

/*
 * The end of thread tid of p (Spec S10, R8; D-209, precision of 29 October
 * 2026): every pending wait of p for tid or for any thread (tid = 0) gets a
 * reply with tid, in r (room for OS2EXEC_MAX_HILOS), and is no longer
 * pending. Returns how many. Waits that arrive later do not see this end.
 * Called from the end of a thread since R9.
 */
uint32_t os2exec_hilo_termino(struct os2exec_proc *p, uint32_t tid, struct os2exec_respuesta *r);

/*
 * A signal interrupts the pending DosWaitThread of the thread whose TCB
 * index is tcb (Spec H10, H10d, rule 6): the wait is no longer pending, its
 * token goes to *ficha, unanswered, and the server answers it 95. Returns 1,
 * or 0 if that thread has no pending wait.
 */
int os2exec_interrupt_wait_thread(struct os2exec_proc *p, uint32_t tcb, uint64_t *ficha);

/*
 * DosExit(EXIT_THREAD) of the thread whose TCB index is tcb, not thread 1
 * (Spec S10, R9; D-210 and the steps of D-208): (2) task.stop_thread; (3)
 * every wait for its TID or for any thread gets a reply in r (room for
 * OS2EXEC_MAX_HILOS), its own pending wait, if any, goes to *drop to be
 * dropped, time.drop of its wait (D-252) and the generation of its slot grows; (4)
 * its stack and its internal regions are released (their frames are
 * reclaimed by epochs, D-213) and its TIB block is zeroed; (5) the slot is
 * free. Returns how many replies, or OS2EXEC_HILO_INTERNO with the detail in
 * *e (then the process ends).
 */
uint32_t os2exec_hilo_salir(struct os2exec *x, struct os2exec_proc *p, uint32_t tcb, struct os2exec_respuesta *r,
                            uint64_t *drop, struct os2exec_error *e);

/*
 * The tokens of every pending wait of p, in f (room for OS2EXEC_MAX_HILOS),
 * no longer pending. Returns how many. The server drops them without a reply
 * once proc.terminate answers (D-198, D-209).
 */
uint32_t os2exec_fichas_proceso(struct os2exec_proc *p, uint64_t *f);

/*
 * Phase 1 of the termination (Spec S13, R1; D-250, 4; D-251, 4 and 5): every
 * thread of p that is neither free nor already stopped gets task.stop_thread,
 * thread 1 last, and time.drop of its TCB index (D-252; NOT_FOUND is normal); the
 * tokens of its pending DosWaitThread go to f (room for OS2EXEC_MAX_HILOS),
 * no longer pending, with their count in *nf, to be dropped unanswered. The
 * threads stay as OS2EXEC_HILO_DETENIDO with their TID, generation, stack,
 * TIB block and internal regions: this is not the end of a thread
 * (os2exec_hilo_salir). Returns OK, or the status of the first failure, with
 * the detail in *e (D-251, 7: then phase 3 follows with no routines).
 */
enum os_status os2exec_detener(struct os2exec *x, struct os2exec_proc *p, uint64_t *f, uint32_t *nf,
                               struct os2exec_error *e);

/*
 * Restart of thread 1 for the exit routines (Spec S13, R1; D-251, 2 and 3):
 * thread 1 must be OS2EXEC_HILO_DETENIDO and p must have DOS_TERM_ENTRY.
 * vmctl.epoch_clear of its TCB index, task.create_thread on its stopped slot
 * (the root task reuses it with kal42_thread_entry) and task.start_thread;
 * its next thread_start gets the termination entry. Its identity does not
 * change. Returns OK or the status of the failure, with the detail in *e.
 */
enum os_status os2exec_reiniciar_uno(struct os2exec *x, struct os2exec_proc *p, struct os2exec_error *e);

/*
 * Address of the entry routine of the DLL hmod in the registry, or 0 (the
 * routine that term_next hands to the trampoline, Spec S13).
 */
uint32_t os2exec_entrada_de_hmod(const struct os2exec *x, uint32_t hmod);

/*
 * LDT of the process (Spec H6b, R3; D-275). os2exec_ldt_crear reserves the
 * internal region, commits its page 0 and lists the selector 0x0007; the
 * creation of the process calls it. os2exec_ldt_cubrir commits the pages of
 * the LDT that [dir, dir + tam) needs below 512 MB, before the monitor writes
 * them. os2exec_ldt_agregar does that and lists the object; the loader, the
 * facade blocks and DosCreateThread call it. They return OS_OK, the status of
 * vmctl, or OS_QUOTA_EXCEEDED if the list is full.
 */
enum os_status os2exec_ldt_crear(struct os2exec *x, struct os2exec_proc *p, struct os2exec_error *e);
enum os_status os2exec_ldt_cubrir(struct os2exec *x, struct os2exec_proc *p, uint32_t dir, uint32_t tam);
enum os_status os2exec_ldt_agregar(struct os2exec *x, struct os2exec_proc *p, uint32_t dir, uint32_t tam,
                                   uint32_t clase, uint32_t dueno);

/*
 * Drops the last listed object, added by the request in progress, which
 * failed afterwards: no monitor asked for it yet (one request at a time).
 */
void os2exec_ldt_deshacer(struct os2exec_proc *p);

/*
 * DosAllocMem and DosFreeMem of p with the LDT (Spec H6b, R3): with
 * PAG_COMMIT, the pages of the LDT that the hook monitor.ldt_alloc writes are
 * committed before the reply (without them, the object is freed and the
 * result is ERROR_NOT_ENOUGH_MEMORY); os2exec_dos_free leaves in *size the
 * committed bytes of the freed object, 0 on an error. The APIRETs are those
 * of os2mem_dos_alloc and os2mem_dos_free.
 */
uint32_t os2exec_dos_alloc(struct os2exec *x, struct os2exec_proc *p, uint32_t size, uint32_t flags,
                           uint32_t *addr);
uint32_t os2exec_dos_free(struct os2exec_proc *p, uint32_t addr, uint32_t *size);

/*
 * os2proc.ldt_objects(desde): the first listed object with index >= desde, in
 * *o with its index in *indice; returns 0 if there is none. The entries below
 * desde were published and are dropped.
 */
int os2exec_ldt_objeto(struct os2exec_proc *p, uint32_t desde, uint32_t *indice, struct os2exec_ldt_obj *o);

/* Registry entry of p whose TCB index is tcb, or 0. */
struct os2exec_hilo *os2exec_hilo_de_tcb(struct os2exec_proc *p, uint32_t tcb);

/*
 * os2proc.start_fail(hmod): valid only before start_done and with hmod in the
 * server's copy of the initialization order. The modules before hmod stay
 * initialized and the rest do not; leaves the registry index of hmod in *mod.
 * Returns OK (the caller ends the process with reason 295) or
 * INVALID_ARGUMENT (startup protocol violated: exception kind 6). The
 * routines called, the failed one included, are counted in p->llamadas.
 */
enum os_status os2exec_start_fail(struct os2exec *x, struct os2exec_proc *p, uint32_t hmod, uint32_t *mod);

/*
 * os2proc.start_done: valid once, after thread_start. Marks the instances as
 * initialized and frees the reservation of the startup block. Returns OK or
 * INVALID_ARGUMENT (protocol violated: exception kind 6).
 */
enum os_status os2exec_start_done(struct os2exec *x, struct os2exec_proc *p);

/*
 * Termination (Spec S9; D-197, D-198): proc.terminate with reason and code,
 * then os2exec_descargar (the state of the personality is freed when proc
 * answers, with the threads already stopped). Returns the status of
 * proc.terminate. With any status but OK (BUSY: the process stays in
 * CLEANUP_PENDING in proc), p stays in pending release (p->liberando,
 * precision of D-198, BUG-001) and is not unloaded.
 */
enum os_status os2exec_terminar(struct os2exec *x, struct os2exec_proc *p, uint32_t reason, uint32_t code);

/*
 * One pass over the processes in pending release (precision of D-198,
 * BUG-001), run by the personality at each later termination or load: one
 * proc.query per process. OK with EXITED, or NOT_FOUND (the procid carries
 * its generation, D-132), frees it with os2exec_descargar and warns «os2:
 * liberacion completada pid=». CLEANUP_PENDING or an error of proc.query
 * keeps it; RUNNING keeps it too and warns of the anomaly. Without later
 * activity of the personality there is no progress (as in proc, D-198).
 */
void os2exec_liberar_pendientes(struct os2exec *x);

/* Process whose PID index is pid, live or in pending release, or 0. */
struct os2exec_proc *os2exec_proc_de(struct os2exec *x, uint32_t pid);

/* Module handle of a registry entry (Spec S6b, implementation decision 6). */
static inline uint32_t os2exec_hmod(uint32_t mod)
{
    return mod + 1;
}

/* Registry index of hmod, or -1 if it is not a module of the registry. */
int os2exec_mod_de_hmod(const struct os2exec *x, uint32_t hmod);

/*
 * DosQueryModuleName (Spec H7, R1; D-288): the public path of module hmod of
 * p, «<drive>:\<NAME>» in upper case (the drive of its volume since Spec H10,
 * H10a), with its zero, in buf (cap bytes) and its
 * length without the zero in *len. ERROR_INVALID_HANDLE if hmod is not a
 * module of p; ERROR_BAD_LENGTH if the path and its zero do not fit in cap
 * (nothing is written: *len = 0).
 */
uint32_t os2exec_nombre_modulo(const struct os2exec *x, const struct os2exec_proc *p, uint32_t hmod, char *buf,
                               uint32_t cap, uint32_t *len);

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

/*
 * Class of a load failure of os2exec_crear, for the APIRET of DosExecPgm
 * (Spec H7, R2; D-203): a module that does not exist (e->modulo, its
 * canonical name); an import (name or ordinal) that does not exist, which
 * D-203 reports after the creation of the child as TC_HARDERROR; a file
 * that is not LX; another rejection of the loader; memory; another limit of
 * os2exec.h (the processes included); a module that a writer has open, whose
 * hold files refuses (Spec H10, H10a; D-343, 5: DosExecPgm returns 32); a
 * failure of the device or a corrupt volume during the load, IO_ERROR or
 * CORRUPT from files.hold or files.read, kept apart from memory (D-343,
 * precision of 18 December 2026; D-203, precision of 22 December 2026:
 * DosExecPgm returns 21); a file that is not LX and does not start with MZ,
 * LX or NE (D-203, precision of 21 December 2026: 191, where a file that is
 * not LX gives 193); or anything else.
 */
enum os2exec_clase_fallo {
    OS2EXEC_FALLO_MODULO,
    OS2EXEC_FALLO_IMPORTACION,
    OS2EXEC_FALLO_FORMATO,
    OS2EXEC_FALLO_RECHAZO,
    OS2EXEC_FALLO_MEMORIA,
    OS2EXEC_FALLO_LIMITE,
    OS2EXEC_FALLO_COMPARTIDO,
    OS2EXEC_FALLO_LECTURA,
    OS2EXEC_FALLO_FIRMA,
    OS2EXEC_FALLO_OTRO,
};

enum os2exec_clase_fallo os2exec_clase_fallo(const struct os2exec_error *e);

/* os2exec_apiret_fallo: the APIRET has no pObjname. */
#define OS2EXEC_SIN_OBJETO 0xFFFFFFFFu

/*
 * The APIRET of DosExecPgm for a load failure before the child exists, any
 * class but OS2EXEC_FALLO_IMPORTACION (D-203 and its precisions of 21 and 22
 * December 2026), and its pObjname in obj, *obj_len bytes without a zero, or
 * OS2EXEC_SIN_OBJETO if the APIRET has none: a missing DLL gives 2 with its
 * name; a file that is not LX or a rejection 193, a file that does not start
 * with MZ, LX or NE 191, a module open by a writer 32 and a failure of the
 * device or a corrupt volume 21, each with the full path of the EXE or the
 * name of the DLL, without extension; a limit 89; anything else 8.
 */
uint32_t os2exec_apiret_fallo(const struct os2exec_error *e, char obj[OS2EXEC_MAX_RUTA], uint32_t *obj_len);

/* The full OS/2 path of the module of e, «X:\<dir>\<name>», in ruta; returns its length. */
uint32_t os2exec_ruta_fallo(const struct os2exec_error *e, char ruta[OS2EXEC_MAX_RUTA]);

/*
 * The text of the line of COM2 of a 21 (D-203, precision of 22 December
 * 2026): «<op> <status> <path>», op the operation of files (files.exists,
 * files.hold or files.read), status its name (IO_ERROR or CORRUPT, which
 * stay distinct) and the full path that failed (rlen bytes). Writes at most
 * cap - 1 bytes and a zero into linea; returns the length without the zero.
 */
uint32_t os2exec_linea_dispositivo(const char *op, enum os_status st, const char *ruta, uint32_t rlen, char *linea,
                                   uint32_t cap);

/*
 * Search of the EXE of DosExecPgm (Spec H7, R2; cp1.inf, toc:453; D-291, 3).
 * If nombre (len bytes, without its NUL) is fully qualified («:» or «\» in
 * the second position) it is the only candidate; otherwise the name in the
 * drives cwd of the caller (Spec H10, H10b; D-344, 1: relative to its
 * current directory, C:\ for a process without a change) and then every
 * entry of path (the value of PATH of the parent, path_len bytes, entries
 * separated by «;»), in that order. Each candidate is resolved with
 * os2path_resolve (the map of x->ops->drive_volume) and goes to
 * files.exists. Returns 0 with the full OS/2 path for os2exec_crear in boot
 * (*boot_len bytes, at most OS2EXEC_MAX_RUTA - 1). A candidate that is not a
 * file does not end the search (D-203, precision of 22 December 2026). If no
 * candidate is a file: 21 (ERROR_NOT_READY) if one failed by the device
 * (IO_ERROR or CORRUPT from files.exists), with the full path of the first
 * one that failed so in boot and its status in *falla; otherwise the reason
 * of the first candidate: 3 for a missing directory, 5 for a directory, 15
 * for a drive without a volume, 206 for a wildcard, or 2 (also for a file
 * name longer than OS2EXEC_MAX_NOMBRE - 1, which is not a candidate).
 */
uint32_t os2exec_buscar_exe(struct os2exec *x, const struct os2path_cwd *cwd, const char *nombre, uint32_t len,
                            const char *path, uint32_t path_len, char *boot, uint32_t *boot_len,
                            enum os_status *falla);

/* The map of letters of x (x->ops->drive_volume, or D-288 without one). */
struct os2path_map os2exec_mapa(const struct os2exec *x);

/*
 * The OS/2 path of the module m, «<unidad>:\<dir>\<ruta>», in buf (cap
 * bytes, without a NUL): its length, or 0 if it does not fit.
 */
uint32_t os2exec_ruta_completa(const struct os2exec_modulo *m, char *buf, uint32_t cap);

/* Name of the module for the logs: canonical path without extension. */
void os2exec_nombre_corto(const struct os2exec_modulo *m, const char **nombre, size_t *len);
