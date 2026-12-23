/*
 * Boot page and address space of the tasks (Spec S3, "Página de arranque"
 * and "Espacio de direcciones de las tareas"; D-18, D-25, D-53, D-55).
 * Hand-written: it is not marshalling.
 */

#pragma once

#include <stdint.h>

#define KAL42_BOOT_VERSION 4   /* 2: procid (Spec S9); 3: counter_mhz (Spec ST); 4: pool_bits (Spec S10) */
#define KAL42_POOL_MAX 1024     /* entries of pool_bits: at least GEN_POOL_MAX */

struct kal42_boot {
    uint32_t version;          /* KAL42_BOOT_VERSION */
    uint32_t kind;             /* GEN_KIND_* */
    uint32_t pid;              /* 0 in servers */
    uint32_t server_id;        /* 0 in processes */
    uint32_t max_threads;
    uint32_t counter_mhz;      /* counter frequency reported by the kernel, MHz, or 0 (Spec ST, D-189) */
    uint64_t pool_first_slot;  /* memory only */
    uint64_t pool_count;
    uint64_t pool_bytes;
    uint64_t bootfs_base;      /* servers with bootfs: files (D-53, D-280); os2 since Spec H10, H10b, no more */
    uint64_t bootfs_size;
    uint64_t guest_window;     /* OS/2 tasks only (D-18) */
    uint64_t procid;           /* own procid (index and generation, D-132); 0 in servers (Spec S9) */
    uint8_t pool_bits[KAL42_POOL_MAX];   /* memory only: size of pool Untyped i, 2^bits bytes (Spec S10, R4) */
};

_Static_assert(sizeof(struct kal42_boot) <= 0x1000, "la página de arranque mide 4 KB");

/* (Host) address space of every task. */
#define KAL42_ELF_BASE 0x0000000000400000ull       /* every task is linked here */
#define KAL42_ELF_END 0x0000000070000000ull        /* top of the ELF region */
#define KAL42_STACK_BASE 0x0000000070000000ull     /* + tid × KAL42_STACK_STRIDE */
#define KAL42_STACK_STRIDE 0x100000ull
#define KAL42_STACK_SIZE 0x10000ull                /* 64 KB; the page below stays unmapped */
#define KAL42_IPC_BASE 0x000000007F000000ull       /* + tid × 0x1000 */
#define KAL42_CLOCK_PAGE 0x000000007FFFE000ull      /* read-only clock page (lib/clock; Spec ST, D-190) */
#define KAL42_BOOT_PAGE 0x000000007FFFF000ull
#define KAL42_DEVMEM_BASE 0x0000000080000000ull      /* device_memory of servers.toml (Spec H8, R3) */
#define KAL42_BOOTFS_BASE 0x0000000100000000ull
#define KAL42_GUEST_WINDOW 0x0000001000000000ull   /* 4 GB, OS/2 tasks only (D-18) */
#define KAL42_LOAD_WINDOW 0x0000002000000000ull    /* 2^GEN_LOAD_WINDOW_BITS, personality only (D-82) */
#define KAL42_PAGE_MAP 0x0000001100000000ull       /* 256 KB read-only, OS/2 tasks only (D-86) */
/*
 * Epoch pages of a guest space (Spec S10, R5b; D-213 and its modification):
 * G read-only and the slots read-write, right after the page map, OS/2 tasks
 * only (lib/epoch).
 */
#define KAL42_EPOCH_GLOBAL 0x0000001100040000ull
#define KAL42_EPOCH_SLOTS 0x0000001100041000ull

/*
 * Guest page map (D-86): 2 bits per 4 KB page, page p in byte p / 4, bits
 * (p % 4) × 2 and the next one. Memory writes it.
 */
#define KAL42_PAGE_MAP_SIZE 0x40000u
#define KAL42_PAGE_COMMITTED 1u   /* bit 0: committed */
#define KAL42_PAGE_WRITABLE 2u    /* bit 1: writable by the guest */
#define KAL42_PAGE_BITS(map, page) (((map)[(page) >> 2] >> (((page) & 3u) * 2u)) & 3u)

_Static_assert(KAL42_EPOCH_GLOBAL == KAL42_PAGE_MAP + KAL42_PAGE_MAP_SIZE, "épocas detrás del mapa de páginas");
_Static_assert(KAL42_EPOCH_SLOTS == KAL42_EPOCH_GLOBAL + 0x1000, "ranuras detrás de G");

#define KAL42_STACK(tid) (KAL42_STACK_BASE + (uint64_t)(tid) * KAL42_STACK_STRIDE)
#define KAL42_STACK_TOP(tid) (KAL42_STACK(tid) + KAL42_STACK_SIZE)
#define KAL42_IPC_BUFFER(tid) (KAL42_IPC_BASE + (uint64_t)(tid) * 0x1000ull)

/* Bits of the bound notification (D-25, D-58). */
#define KAL42_NOTIFY_FAULT 1u   /* bit 0: a fault is pending (task.fault_info) */
#define KAL42_NOTIFY_PROC 2u    /* bit 1: a process ended without its owner asking (proc.query; Spec S9) */
#define KAL42_NOTIFY_BOOT 4u    /* bit 2, to proc: every server is ready (boot_task; Spec S9) */
#define KAL42_NOTIFY_IRQ 8u     /* bit 3: the interrupt of servers.toml (irq; Spec ST) */
#define KAL42_NOTIFY_ALARM 16u  /* bit 4: the alarm of time.alarm expired (Spec SM, R1; D-218) */
#define KAL42_NOTIFY_BREAK 32u  /* bit 5: console saw the break key (text.break_take; Spec H10, H10d) */

/* 64-bit badge (D-55): kind << 56 | pid << 32 | tid << 16. */
#define KAL42_BADGE(kind, pid, tid) \
    (((uint64_t)(kind) << 56) | ((uint64_t)(pid) << 32) | ((uint64_t)(tid) << 16))
#define KAL42_BADGE_KIND(b) ((uint32_t)((b) >> 56))
#define KAL42_BADGE_PID(b) ((uint32_t)(((b) >> 32) & 0xFFFFFFu))
#define KAL42_BADGE_TID(b) ((uint32_t)(((b) >> 16) & 0xFFFFu))

#ifndef __ASSEMBLER__

/* Boot page of the task, read-only. */
static inline const struct kal42_boot *kal42_boot(void)
{
    return (const struct kal42_boot *)KAL42_BOOT_PAGE;
}

/* TID of the current thread: 0 in servers, 1 in the initial thread of a process. */
uint32_t kal42_tid(void);

/*
 * Body of the threads with tid > 1 (the task defines it). The root task
 * starts those threads at kal42_thread_entry, which prepares the TLS and the
 * IPC buffer and calls this function. If it returns, the thread blocks.
 */
void kal42_thread_main(uint32_t tid);

/* Debug output (seL4_DebugPutChar). */
void kal42_puts(const char *s);
void kal42_put_dec(uint64_t n);
void kal42_put_hex(uint64_t n);

/* Blocks the thread forever. */
void kal42_halt(void) __attribute__((noreturn));

#endif
