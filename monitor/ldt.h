/*
 * LDT of the process (Spec H6b, R3; D-03, D-76, D-77, D-275, D-277). Every
 * monitor thread of a process writes the same tiled LDT through the host
 * window: one descriptor per 64 KB tile of every committed or loaded object,
 * cleared when the object goes. Standalone C, without seL4: tested in the
 * host. Segment descriptor format: Intel SDM, vol. 3A, section 3.4.5.
 *
 * The writers are named one by one in rule A8.2 (docs/reglas-arquitectura.toml),
 * each with its event; only ldt_escribir_tiles writes through ldt_ventana,
 * which preparar forms (A8.1), and only ldt_leer reads it (D-279, 1). Every
 * writer holds the lock, which yields while it waits, and makes no IPC (Spec
 * H6b, section 4); the reader takes no lock, and every access to a
 * descriptor is an aligned 8-byte atomic one.
 */

#pragma once

#include <stdint.h>

#include "internas.h"   /* OS2EXEC_LDT_BASE and the classes, shared with the personality */

#define LDT_BASE OS2EXEC_LDT_BASE /* D-76 */
#define LDT_LIMITE 0xFFFFu        /* 8192 entries */
#define LDT_ENTRADAS 8192u
#define LDT_TILE 0x10000u
#define LDT_REGION 0x20000000u    /* the tiled region: 512 MB (D-03) */
#define LDT_POR_PAGINA 512u       /* descriptors in one 4 KB page: 32 MB of tiles */

/* Class of an object (D-275, 3). */
enum ldt_clase {
    LDT_DATOS = OS2EXEC_LDT_DATOS,
    LDT_LECTURA = OS2EXEC_LDT_LECTURA,
    LDT_CODIGO = OS2EXEC_LDT_CODIGO,
};

/* An object of os2proc.ldt_objects: its index in the list of the process and its owner (0 for the process). */
struct ldt_objeto {
    uint32_t indice, dir, tam, clase, dueno;
};

#define LDT_DUENOS 16u    /* owners: TCB indexes 0 .. 15 (servers.toml, max_threads) */
#define LDT_PROPIOS 4u    /* objects of one thread: its stack and its block */

struct ldt {
    volatile uint64_t *ldt_ventana;   /* formed in preparar (A8.1; D-277, 1) */
    uint32_t cerrojo;
    uint32_t cursor;                  /* next index of os2proc.ldt_objects to publish */
    void (*ceder)(void);              /* seL4_Yield in the monitor */
    uint64_t (*reloj)(void);          /* for the hold time; 0 does not measure */
    uint64_t max_publicar, max_retirar;   /* longest hold of ldt_publicar and ldt_retirar */
    struct ldt_objeto propios[LDT_DUENOS][LDT_PROPIOS];
    uint32_t n_propios[LDT_DUENOS];
};

/* Access byte with the accessed bit set (D-15; D-275, 5), DPL 3 and P. */
uint32_t ldt_acceso(enum ldt_clase c);

/* Descriptor of tile t of [dir, dir + tam) with access acceso; D, B and G are 0 (D-275, 3). */
uint64_t ldt_descriptor(uint32_t t, uint32_t dir, uint32_t tam, uint32_t acceso);

/* First and last tile of [dir, dir + tam) inside the tiled region; returns 0 if none. */
int ldt_tiles(uint32_t dir, uint32_t tam, uint32_t *primero, uint32_t *ultimo);

/*
 * DosAllocMem with success and PAG_COMMIT: the descriptors of the new object.
 * tam is the requested size; the descriptors cover the committed size, tam
 * rounded up to 4 KB (D-278, 1).
 */
void ldt_publicar(struct ldt *l, uint32_t dir, uint32_t tam, enum ldt_clase c);

/* DosFreeMem with success: clears the descriptors of the freed object. */
void ldt_retirar(struct ldt *l, uint32_t dir, uint32_t tam);

/*
 * thread_start: publishes the objects of e[0 .. n) whose index is at or after
 * the cursor, keeps those of a thread as its own, and leaves the cursor
 * after the last one. Returns 0, or 1 if a thread has more own objects than
 * LDT_PROPIOS or an owner is out of range (nothing of that object is kept).
 */
int ldt_publicar_lista(struct ldt *l, const struct ldt_objeto *e, uint32_t n);

/* The end of thread tid, before DosExit(EXIT_THREAD) is sent: clears only its own objects. */
void ldt_retirar_hilo(struct ldt *l, uint32_t tid);

#define SEL_TI_LDT 0x4u   /* table indicator of a selector */

/*
 * D-279 (1): the descriptor of selector sel, read without the lock with an
 * atomic load; 0 for a GDT selector. The only reader of the LDT window.
 */
uint64_t ldt_leer(const struct ldt *l, uint32_t sel);

/*
 * Range of a 16:16 pointer with offset off in the segment of descriptor d
 * (Spec H6b, section 5): returns the bytes from off to the end of the
 * segment and leaves the linear address of off, or returns 0 if the
 * descriptor is not present, is not a code or data segment, cannot be read,
 * cannot be written and escribe is set, or off is outside the limit. It
 * does not check the memory: gen_guest_* does that afterwards (D-279, 1).
 */
uint32_t ldt_alcance(uint64_t d, uint32_t off, int escribe, uint32_t *lineal);
