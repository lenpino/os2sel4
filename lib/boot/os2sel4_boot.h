/*
 * Boot page and address space of the tasks (Spec S3, "Página de arranque"
 * and "Espacio de direcciones de las tareas"; D-18, D-25, D-53, D-55).
 * Hand-written: it is not marshalling.
 */

#pragma once

#include <stdint.h>

#define OS2SEL4_BOOT_VERSION 3   /* 2: procid (Spec S9); 3: counter_mhz (Spec ST) */

struct os2sel4_boot {
    uint32_t version;          /* OS2SEL4_BOOT_VERSION */
    uint32_t kind;             /* GEN_KIND_* */
    uint32_t pid;              /* 0 in servers */
    uint32_t server_id;        /* 0 in processes */
    uint32_t max_threads;
    uint32_t counter_mhz;      /* counter frequency reported by the kernel, MHz, or 0 (Spec ST, D-189) */
    uint64_t pool_first_slot;  /* memory only */
    uint64_t pool_count;
    uint64_t pool_bytes;
    uint64_t bootfs_base;      /* OS/2 only */
    uint64_t bootfs_size;
    uint64_t guest_window;     /* OS/2 tasks only (D-18) */
    uint64_t procid;           /* own procid (index and generation, D-132); 0 in servers (Spec S9) */
};

/* (Host) address space of every task. */
#define OS2SEL4_ELF_BASE 0x0000000000400000ull       /* every task is linked here */
#define OS2SEL4_ELF_END 0x0000000070000000ull        /* top of the ELF region */
#define OS2SEL4_STACK_BASE 0x0000000070000000ull     /* + tid × OS2SEL4_STACK_STRIDE */
#define OS2SEL4_STACK_STRIDE 0x100000ull
#define OS2SEL4_STACK_SIZE 0x10000ull                /* 64 KB; the page below stays unmapped */
#define OS2SEL4_IPC_BASE 0x000000007F000000ull       /* + tid × 0x1000 */
#define OS2SEL4_CLOCK_PAGE 0x000000007FFFE000ull      /* read-only clock page (lib/clock; Spec ST, D-190) */
#define OS2SEL4_BOOT_PAGE 0x000000007FFFF000ull
#define OS2SEL4_BOOTFS_BASE 0x0000000100000000ull
#define OS2SEL4_GUEST_WINDOW 0x0000001000000000ull   /* 4 GB, OS/2 tasks only (D-18) */
#define OS2SEL4_LOAD_WINDOW 0x0000002000000000ull    /* 2^GEN_LOAD_WINDOW_BITS, personality only (D-82) */
#define OS2SEL4_PAGE_MAP 0x0000001100000000ull       /* 256 KB read-only, OS/2 tasks only (D-86) */

/*
 * Guest page map (D-86): 2 bits per 4 KB page, page p in byte p / 4, bits
 * (p % 4) × 2 and the next one. Memory writes it.
 */
#define OS2SEL4_PAGE_MAP_SIZE 0x40000u
#define OS2SEL4_PAGE_COMMITTED 1u   /* bit 0: committed */
#define OS2SEL4_PAGE_WRITABLE 2u    /* bit 1: writable by the guest */
#define OS2SEL4_PAGE_BITS(map, page) (((map)[(page) >> 2] >> (((page) & 3u) * 2u)) & 3u)

#define OS2SEL4_STACK(tid) (OS2SEL4_STACK_BASE + (uint64_t)(tid) * OS2SEL4_STACK_STRIDE)
#define OS2SEL4_STACK_TOP(tid) (OS2SEL4_STACK(tid) + OS2SEL4_STACK_SIZE)
#define OS2SEL4_IPC_BUFFER(tid) (OS2SEL4_IPC_BASE + (uint64_t)(tid) * 0x1000ull)

/* Bits of the bound notification (D-25, D-58). */
#define OS2SEL4_NOTIFY_FAULT 1u   /* bit 0: a fault is pending (task.fault_info) */
#define OS2SEL4_NOTIFY_PROC 2u    /* bit 1: a process ended without its owner asking (proc.query; Spec S9) */
#define OS2SEL4_NOTIFY_BOOT 4u    /* bit 2, to proc: every server is ready (boot_task; Spec S9) */
#define OS2SEL4_NOTIFY_IRQ 8u     /* bit 3: the interrupt of servers.toml (irq; Spec ST) */

/* 64-bit badge (D-55): kind << 56 | pid << 32 | tid << 16. */
#define OS2SEL4_BADGE(kind, pid, tid) \
    (((uint64_t)(kind) << 56) | ((uint64_t)(pid) << 32) | ((uint64_t)(tid) << 16))
#define OS2SEL4_BADGE_KIND(b) ((uint32_t)((b) >> 56))
#define OS2SEL4_BADGE_PID(b) ((uint32_t)(((b) >> 32) & 0xFFFFFFu))
#define OS2SEL4_BADGE_TID(b) ((uint32_t)(((b) >> 16) & 0xFFFFu))

#ifndef __ASSEMBLER__

/* Boot page of the task, read-only. */
static inline const struct os2sel4_boot *os2sel4_boot(void)
{
    return (const struct os2sel4_boot *)OS2SEL4_BOOT_PAGE;
}

/* TID of the current thread: 0 in servers, 1 in the initial thread of a process. */
uint32_t os2sel4_tid(void);

/*
 * Body of the threads with tid > 1 (the task defines it). The root task
 * starts those threads at os2sel4_thread_entry, which prepares the TLS and the
 * IPC buffer and calls this function. If it returns, the thread blocks.
 */
void os2sel4_thread_main(uint32_t tid);

/* Debug output (seL4_DebugPutChar). */
void os2sel4_puts(const char *s);
void os2sel4_put_dec(uint64_t n);
void os2sel4_put_hex(uint64_t n);

/* Blocks the thread forever. */
void os2sel4_halt(void) __attribute__((noreturn));

#endif
