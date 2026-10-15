/*
 * Página de arranque y espacio de direcciones de las tareas (Spec S3,
 * "Página de arranque" y "Espacio de direcciones de las tareas"; D-18, D-25,
 * D-53, D-55). Escrita a mano: no es marshalling.
 */

#pragma once

#include <stdint.h>

#define OS2SEL4_BOOT_VERSION 1

struct os2sel4_boot {
    uint32_t version;          /* 1 */
    uint32_t kind;             /* GEN_KIND_* */
    uint32_t pid;              /* 0 en servidores */
    uint32_t server_id;        /* 0 en procesos */
    uint32_t max_threads;
    uint32_t reserved;
    uint64_t pool_first_slot;  /* solo memoria */
    uint64_t pool_count;
    uint64_t pool_bytes;
    uint64_t bootfs_base;      /* solo OS/2 */
    uint64_t bootfs_size;
    uint64_t guest_window;     /* solo tareas OS/2 (D-18) */
};

/* Espacio de direcciones (host) de cada tarea. */
#define OS2SEL4_ELF_BASE 0x0000000000400000ull       /* todas las tareas se enlazan aquí */
#define OS2SEL4_ELF_END 0x0000000070000000ull        /* tope de la región del ELF */
#define OS2SEL4_STACK_BASE 0x0000000070000000ull     /* + tid × OS2SEL4_STACK_STRIDE */
#define OS2SEL4_STACK_STRIDE 0x100000ull
#define OS2SEL4_STACK_SIZE 0x10000ull                /* 64 KB; la página de abajo queda sin mapear */
#define OS2SEL4_IPC_BASE 0x000000007F000000ull       /* + tid × 0x1000 */
#define OS2SEL4_BOOT_PAGE 0x000000007FFFF000ull
#define OS2SEL4_BOOTFS_BASE 0x0000000100000000ull
#define OS2SEL4_GUEST_WINDOW 0x0000001000000000ull   /* 4 GB, solo tareas OS/2 (D-18) */
#define OS2SEL4_LOAD_WINDOW 0x0000002000000000ull    /* 2^GEN_LOAD_WINDOW_BITS, solo la personalidad (D-82) */
#define OS2SEL4_PAGE_MAP 0x0000001100000000ull       /* 256 KB en solo lectura, solo tareas OS/2 (D-86) */

/*
 * Mapa de páginas del invitado (D-86): 2 bits por página de 4 KB, la página p
 * en el byte p / 4, bits (p % 4) × 2 y siguiente. Lo escribe memoria.
 */
#define OS2SEL4_PAGE_MAP_SIZE 0x40000u
#define OS2SEL4_PAGE_COMMITTED 1u   /* bit 0: comprometida */
#define OS2SEL4_PAGE_WRITABLE 2u    /* bit 1: escribible por el invitado */
#define OS2SEL4_PAGE_BITS(map, page) (((map)[(page) >> 2] >> (((page) & 3u) * 2u)) & 3u)

#define OS2SEL4_STACK(tid) (OS2SEL4_STACK_BASE + (uint64_t)(tid) * OS2SEL4_STACK_STRIDE)
#define OS2SEL4_STACK_TOP(tid) (OS2SEL4_STACK(tid) + OS2SEL4_STACK_SIZE)
#define OS2SEL4_IPC_BUFFER(tid) (OS2SEL4_IPC_BASE + (uint64_t)(tid) * 0x1000ull)

/* Bits de la notificación ligada (D-25, D-58). */
#define OS2SEL4_NOTIFY_FAULT 1u   /* bit 0: hay un fallo pendiente (task.fault_info) */

/* Badge de 64 bits (D-55): tipo << 56 | pid << 32 | tid << 16. */
#define OS2SEL4_BADGE(kind, pid, tid) \
    (((uint64_t)(kind) << 56) | ((uint64_t)(pid) << 32) | ((uint64_t)(tid) << 16))
#define OS2SEL4_BADGE_KIND(b) ((uint32_t)((b) >> 56))
#define OS2SEL4_BADGE_PID(b) ((uint32_t)(((b) >> 32) & 0xFFFFFFu))
#define OS2SEL4_BADGE_TID(b) ((uint32_t)(((b) >> 16) & 0xFFFFu))

#ifndef __ASSEMBLER__

/* Página de arranque de la tarea, en solo lectura. */
static inline const struct os2sel4_boot *os2sel4_boot(void)
{
    return (const struct os2sel4_boot *)OS2SEL4_BOOT_PAGE;
}

/* TID del hilo actual: 0 en servidores, 1 en el hilo inicial de un proceso. */
uint32_t os2sel4_tid(void);

/*
 * Cuerpo de los hilos con tid > 1 (lo define la tarea). La root task arranca
 * esos hilos en os2sel4_thread_entry, que prepara el TLS y el búfer de IPC y
 * llama a esta función. Si vuelve, el hilo queda bloqueado.
 */
void os2sel4_thread_main(uint32_t tid);

/* Salida de depuración (seL4_DebugPutChar). */
void os2sel4_puts(const char *s);
void os2sel4_put_dec(uint64_t n);
void os2sel4_put_hex(uint64_t n);

/* Bloquea el hilo para siempre. */
void os2sel4_halt(void) __attribute__((noreturn));

#endif
