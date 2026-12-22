/*
 * Fake core services for the lib/os2exec tests (Spec S6b, R3 and R4): vmctl
 * spaces with host memory, a bootfs of files read from the fixtures, task and
 * objects with a log of the calls, and the generated constant table (D-42)
 * with a test constant.
 */

#ifndef FALSO_H
#define FALSO_H

#include <stddef.h>
#include <stdint.h>

#include "os2exec.h"

#define FALSO_MAX_REGIONES 1024   /* Spec S10, R8: 16 processes with 15 threads each */
#define FALSO_MAX_ARCHIVOS 32
#define FALSO_MAX_TAM 0x02000000u   /* larger reservations: NO_MEMORY (mutations) */

/* Test constant of the fake gen_constants (not compatibility data). */
#define FALSO_CONST_ORDINAL 1000u
#define FALSO_CONST_VALOR 0xCAFEF00Du

struct falso_region {
    int usada;
    uint64_t proc;
    uint64_t addr, size;
    uint32_t prot;
    int comprometida;
    int interna;        /* vmctl INTERNAL (Spec S10, R3) */
    uint8_t *mem;
};

extern struct falso_region falso_regiones[FALSO_MAX_REGIONES];

/* Log of the task, vmctl.space_* and objects calls, as text («quiesce 1 »). */
extern char falso_log[4096];
/* Next procid given by task.create; task.create fails if falso_task_falla. */
extern uint64_t falso_sig_pid;
extern int falso_task_falla;
extern int falso_install_falla;   /* objects.install fails at this index (+1), 0 never */
extern int falso_inherit_falla;   /* Spec H7, R3: objects.inherit fails (QUOTA_EXCEEDED) */
/* Spec H7, R1 (D-289): files.hold, apart from falso_log («<proc> <mode> <path>;»), its
 * calls, and the call (from 1) that fails with falso_hold_st (BUSY by default; 0 never). */
extern char falso_retenciones[1024];
extern int falso_holds, falso_hold_falla;
extern enum os_status falso_hold_st;
/* Spec S10, R7: vmctl.reserve at this address gives NO_MEMORY (0 never). */
extern uint32_t falso_reserva_falla;
/* task.create_thread gives NO_MEMORY if set. */
extern int falso_hilo_falla;
/* Priority of every TCB index created by task.create_thread (0: none) and bit
 * mask of the TCB indexes started by task.start_thread (TCB indexes 1 to 15). */
extern uint32_t falso_prio[16];
extern uint32_t falso_arrancados;
/* Spec S10, R9: TCB indexes with a time.drop (since S13, R3; D-252), and the ones of proc stopped by task.stop_thread. */
extern uint32_t falso_descartados;
uint32_t falso_detenidos(uint64_t proc);
/* Spec S11: windows and drains: bitmasks per TCB index; a failure can be injected. */
extern int falso_ventana_falla, falso_drenaje_falla;
extern uint32_t falso_ventanas, falso_drenados;

/* Spec S13, R1: TCB indexes cleared by vmctl.epoch_clear; it fails with INTERNAL if falso_epoca_falla. */
extern uint32_t falso_epocas_limpiadas;
extern int falso_epoca_falla;
/*
 * BUG-001 (precision of D-198): status of proc.terminate (OK by default; any
 * other keeps the regions, as proc in CLEANUP_PENDING), and the answer of
 * proc.query (status and state; OK and EXITED by default) with its count.
 * An OK with EXITED, or NOT_FOUND, destroys the regions: proc ended.
 */
extern enum os_status falso_terminar_st, falso_query_st;
extern uint32_t falso_query_estado;
extern int falso_queries;
/* Spec S10, R8: the warnings of ops->aviso, one per line. */
extern char falso_avisos[512];
extern const struct os2exec_ops falso_ops;
extern int falso_n_load_map;    /* load_map calls */
extern int falso_mapeado;       /* 1 between load_map and load_unmap */

/* Empties the bootfs, frees every region and every hold. */
void falso_init(void);

/* Adds a bootfs file (the data is copied; name with terminator). */
void falso_agregar(const char *nombre, const uint8_t *datos, size_t tam);

/* Adds the fixture name of FIX_DIR to the bootfs, with the name nombre. */
void falso_agregar_fixture(const char *fixture, const char *nombre);

/*
 * Spec H10, H10a: files.read gives at most falso_trozo bytes per call (440 by
 * default, as os2 in the message); the call falso_lectura_falla (from 1, 0
 * never) fails with falso_lectura_st (IO_ERROR by default); with
 * falso_lectura_corta the file ends one byte before its size. A path of
 * falso_escritores («;<path>;» each, as the loader writes it) has a writer:
 * its hold gives BUSY. falso_lecturas counts the calls; falso_retenidas, the
 * live holds of proc (0: of every process). The reserve of module bytes is
 * falso_reserva, of FALSO_RESERVA bytes.
 */
#define FALSO_RESERVA (1u << 20)
extern uint8_t falso_reserva[FALSO_RESERVA];
extern uint32_t falso_trozo;
extern int falso_lecturas, falso_lectura_falla, falso_lectura_corta;
extern enum os_status falso_lectura_st;
extern const char *falso_escritores;
int falso_retenidas(uint64_t proc);

/* Bootfs file data (to patch it before loading), or NULL. */
uint8_t *falso_archivo(const char *nombre, size_t *tam);

/* Reads a fixture of FIX_DIR into a malloc'd buffer. */
uint8_t *falso_leer(const char *fixture, size_t *tam);

/* vmctl.space_destroy: frees every region of proc. */
void falso_destruir(uint64_t proc);

/* Live regions of proc. */
int falso_regiones_de(uint64_t proc);

/* Host address of [addr, addr + size) of proc, or NULL if not committed. */
uint8_t *falso_mem(uint64_t proc, uint32_t addr, uint32_t size);

/* files.exists (Spec H7, R2): «;<path>;» per existing path, and the queries made. */
extern const char *falso_existentes;
extern char falso_consultas[1024];
/*
 * D-203, precision of 22 December 2026 (maintenance after H10c), «;<path>;»
 * each: falso_directorios are directories (files.exists gives dir = 1 and
 * files.hold ACCESS_DENIED, D-334, 5); falso_sin_directorio have no parent
 * directory (files.exists gives PATH_NOT_FOUND); falso_existe_falla fail in
 * files.exists with falso_existe_falla_st (IO_ERROR by default), a device.
 */
extern const char *falso_directorios, *falso_sin_directorio, *falso_existe_falla;
extern enum os_status falso_existe_falla_st;

#endif /* FALSO_H */
