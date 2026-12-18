/*
 * Tests of gen_cspace.h and gen_boot_table.c (Spec S2, amendment S3, E3 to
 * E5; amendment S5): slots of the E4 table with the default limits of
 * idl/servers.toml and contents of the boot table.
 */

#include <stddef.h>
#include <string.h>

#include "gen_boot_table.h"
#include "gen_cspace.h"
#include "gen_transport.h"
#include "kal42_boot.h"
#include "prueba.h"

int prueba_fallas;
int prueba_checks;

static void limites(void)
{
    CHECK_EQ(GEN_CNODE_BITS, 12);
    CHECK_EQ(GEN_CNODE_SLOTS, 4096);
    CHECK_EQ(GEN_MAX_TASKS, 64);
    CHECK_EQ(GEN_MAX_THREADS, 16);
    CHECK_EQ(GEN_TASK_UNTYPED_BITS, 22);
    CHECK_EQ(GEN_POOL_MAX, 1024);
}

static void ranuras_fijas(void)
{
    CHECK_EQ(GEN_SLOT_CNODE, 1);
    CHECK_EQ(GEN_SLOT_VSPACE, 2);
    CHECK_EQ(GEN_SLOT_BOOT, 3);
    CHECK_EQ(GEN_SLOT_ENDPOINT, 4);
    CHECK_EQ(GEN_SLOT_IOPORT, 5);
    /* Spec ST: IRQ in the old reserved slot 7; ranges 2 and later of ioports from 24. */
    CHECK_EQ(GEN_SLOT_IRQ, 7);
    CHECK_EQ(GEN_IOPORT_MAX, 4);
    CHECK_EQ(GEN_SLOT_IOPORT_RANGE(0), 5);
    CHECK_EQ(GEN_SLOT_IOPORT_RANGE(1), 24);
    CHECK_EQ(GEN_SLOT_IOPORT_RANGE(GEN_IOPORT_MAX - 1), 26);
    CHECK(GEN_SLOT_FAULT(GEN_MAX_THREADS - 1) < GEN_SLOT_IOPORT_RANGE(1));
    CHECK(GEN_SLOT_IOPORT_RANGE(GEN_IOPORT_MAX - 1) < GEN_SLOT_SERVER(0, 0));
}

static void ranuras_por_hilo(void)
{
    CHECK_EQ(GEN_SLOT_FAULT(0), 8);
    CHECK_EQ(GEN_SLOT_FAULT(GEN_MAX_THREADS - 1), 23);
    CHECK_EQ(GEN_SLOT_SERVER(0, GEN_SERVER_OS2), 65);
    CHECK_EQ(GEN_SLOT_SERVER(0, GEN_SERVER_ROOT), 68);
    CHECK_EQ(GEN_SLOT_SERVER(1, GEN_SERVER_MEMORY), 82);
    CHECK_EQ(GEN_SLOT_SERVER(GEN_MAX_THREADS - 1, 15), 319);
    CHECK_EQ(GEN_SLOT_NOTIFY(0), 512);
    CHECK_EQ(GEN_SLOT_NOTIFY(GEN_MAX_THREADS - 1), 527);
    /* D-95 (amendment S4): 512 + max_threads + tid. */
    CHECK_EQ(GEN_SLOT_VCPU(0), 512 + GEN_MAX_THREADS);
    CHECK_EQ(GEN_SLOT_VCPU(1), 529);
    CHECK_EQ(GEN_SLOT_VCPU(GEN_MAX_THREADS - 1), 543);
    CHECK(GEN_SLOT_VCPU(GEN_MAX_THREADS - 1) < GEN_SLOT_GUEST_SPACE(0));
}

static void ranuras_de_memoria(void)
{
    CHECK_EQ(GEN_SLOT_GUEST_SPACE(1), 1026);
    CHECK_EQ(GEN_SLOT_PROC_VSPACE(1), 1027);
    CHECK_EQ(GEN_SLOT_PROC_VSPACE(GEN_MAX_TASKS - 1), 1151);
    CHECK_EQ(GEN_SLOT_POOL(0), 2048);
    CHECK_EQ(GEN_SLOT_POOL(GEN_POOL_MAX - 1), 3071);
    CHECK(GEN_SLOT_POOL(GEN_POOL_MAX - 1) < GEN_CNODE_SLOTS);
}

/* Amendment S5 (D-82, D-83). */
static void enmienda_s5(void)
{
    CHECK_EQ(GEN_CNODE_BITS_MEMORY, 18);
    CHECK_EQ(GEN_CNODE_BITS_CONSOLE, 12);
    CHECK_EQ(GEN_CNODE_BITS_OS2, 12);
    CHECK_EQ(GEN_LOAD_WINDOW_BITS, 28);
    CHECK_EQ(GEN_SLOT_PERSONALITY_VSPACE, 6);
    CHECK_EQ(GEN_SERVER_PERSONALITY, GEN_SERVER_OS2);
    /* Since Spec ST, time is first (index 0) and memory second. */
    CHECK_EQ(gen_boot_servers[0].cnode_bits, 12);
    CHECK_EQ(gen_boot_servers[0].untyped_bits, GEN_TASK_UNTYPED_BITS);
    CHECK_EQ(gen_boot_servers[1].cnode_bits, 18);
    CHECK_EQ(gen_boot_servers[1].untyped_bits, 24);
    CHECK_EQ(gen_boot_servers[2].cnode_bits, 12);
    CHECK_EQ(gen_boot_servers[2].untyped_bits, GEN_TASK_UNTYPED_BITS);
    CHECK_EQ(gen_boot_servers[3].cnode_bits, 12);
    CHECK_EQ(gen_boot_servers[3].untyped_bits, GEN_TASK_UNTYPED_BITS);
    CHECK_EQ(gen_boot_servers[4].cnode_bits, 12);
    CHECK_EQ(gen_boot_servers[4].untyped_bits, GEN_TASK_UNTYPED_BITS);
}

static void servidores_y_tipos(void)
{
    struct gen_caller c = { GEN_KIND_NATIVE, 1, 2 };

    CHECK_EQ(GEN_SERVER_OS2, 1);
    CHECK_EQ(GEN_SERVER_MEMORY, 2);
    CHECK_EQ(GEN_SERVER_CONSOLE, 3);
    CHECK_EQ(GEN_SERVER_ROOT, 4);
    CHECK_EQ(GEN_SERVER_OBJECTS, 5);  /* amendment S8 (D-124) */
    CHECK_EQ(GEN_KIND_OS2, 1);
    CHECK_EQ(GEN_KIND_NATIVE, 2);
    CHECK_EQ(GEN_KIND_SERVER, 3);
    CHECK_EQ(GEN_KIND_FAULT, 4);
    CHECK_EQ(c.kind, 2);
}

static void tabla_de_arranque(void)
{
    const struct gen_boot_server *s = gen_boot_servers;
    const uint32_t todos = GEN_CLIENT(GEN_KIND_OS2) | GEN_CLIENT(GEN_KIND_NATIVE) | GEN_CLIENT(GEN_KIND_SERVER);

    CHECK_EQ(GEN_ROOT_ID, GEN_SERVER_ROOT);
    CHECK_EQ(GEN_ROOT_CLIENTS, GEN_CLIENT(GEN_KIND_SERVER));
    /* Amendment S8, Spec S9, Spec ST, Spec S12 and Spec H7 (R4): time, memory, objects, proc,
     * console, files, pipes, personality (D-124, D-125, D-188, D-197, D-256, D-285). */
    CHECK_EQ(GEN_BOOT_NSERVERS, 8);
    CHECK(strcmp(s[0].name, "time") == 0);
    CHECK_EQ(s[0].id, GEN_SERVER_TIME);
    CHECK_EQ(s[0].boot_order, 1);
    CHECK_EQ(s[0].clients, todos);
    CHECK_EQ(s[0].n_ioports, 2);
    CHECK_EQ(s[0].ioports[0].first, 0x40);
    CHECK_EQ(s[0].ioports[0].last, 0x43);
    CHECK_EQ(s[0].ioports[1].first, 0x61);
    CHECK_EQ(s[0].ioports[1].last, 0x61);
    CHECK_EQ(s[0].has_irq, 1);
    CHECK_EQ(s[0].irq_ioapic, 0);
    CHECK_EQ(s[0].irq_pin, 2);
    CHECK_EQ(GEN_IRQ_PIN_TIME, 2);
    CHECK_EQ(s[0].clock_writer, 1);
    CHECK(strcmp(s[1].name, "memory") == 0);
    CHECK_EQ(s[1].id, GEN_SERVER_MEMORY);
    CHECK_EQ(s[1].boot_order, 2);
    CHECK_EQ(s[1].pool_percent, 50);
    CHECK_EQ(s[1].clients, todos);
    CHECK_EQ(s[1].clock_writer, 0);
    CHECK(strcmp(s[2].name, "objects") == 0);
    CHECK_EQ(s[2].id, GEN_SERVER_OBJECTS);
    CHECK_EQ(s[2].boot_order, 3);
    CHECK_EQ(s[2].clients, todos);
    CHECK(strcmp(s[3].name, "proc") == 0);
    CHECK_EQ(s[3].id, GEN_SERVER_PROC);
    CHECK_EQ(s[3].boot_order, 4);
    CHECK_EQ(s[3].clients, GEN_CLIENT(GEN_KIND_NATIVE) | GEN_CLIENT(GEN_KIND_SERVER));
    CHECK(strcmp(s[4].name, "console") == 0);
    CHECK_EQ(s[4].boot_order, 5);
    CHECK_EQ(s[4].n_ioports, 1);
    CHECK_EQ(s[4].ioports[0].first, 0x3F8);
    CHECK_EQ(s[4].ioports[0].last, 0x3FF);
    /* Spec H6, R6: the IRQ 4 of COM1, for the keyboard. */
    CHECK_EQ(s[4].has_irq, 1);
    CHECK_EQ(s[4].irq_ioapic, 0);
    CHECK_EQ(s[4].irq_pin, 4);
    CHECK_EQ(s[4].clients, todos);   /* io for OS/2 threads (S8 decision 42) */
    /* Spec S12, R2: files, with a window and without ports nor IRQ. */
    CHECK(strcmp(s[5].name, "files") == 0);
    CHECK_EQ(s[5].id, GEN_SERVER_FILES);
    CHECK_EQ(s[5].boot_order, 6);
    CHECK_EQ(s[5].n_ioports, 0);
    CHECK_EQ(s[5].has_irq, 0);
    CHECK_EQ(s[5].window, 1);
    CHECK_EQ(s[5].clients, todos);
    /* Spec H7, R4 (D-285): pipes, with a window, without ports nor IRQ. */
    CHECK(strcmp(s[6].name, "pipes") == 0);
    CHECK_EQ(s[6].id, GEN_SERVER_PIPES);
    CHECK_EQ(s[6].boot_order, 7);
    CHECK_EQ(s[6].n_ioports, 0);
    CHECK_EQ(s[6].has_irq, 0);
    CHECK_EQ(s[6].window, 1);
    CHECK_EQ(s[6].clients, todos);
    CHECK(strcmp(s[7].name, "os2") == 0);
    CHECK_EQ(s[7].boot_order, 8);
    CHECK_EQ(s[7].priority, 190);
    CHECK_EQ(s[7].personality, 1);
    CHECK_EQ(s[7].bootfs, 0);   /* Spec H10, H10b: os2 no longer receives the CPIO (closing of H10a) */
    /* Spec S9 (D-199, D-200). */
    CHECK_EQ(GEN_MAX_PROCS, 63);
    CHECK_EQ(GEN_OS2_MAX_PROCS, 16);
    CHECK_EQ(GEN_DEFERRED_SLOTS_PROC, 63);
    CHECK_EQ(GEN_SLOT_DEFERRED(GEN_DEFERRED_SLOTS_PROC - 1), 3134);
    /* Spec S11 (D-223): the console has a window, so it implements proclife. */
    CHECK_EQ(GEN_IMPLEMENTS_PROCLIFE, (1u << GEN_SERVER_MEMORY) | (1u << GEN_SERVER_OBJECTS) | (1u << GEN_SERVER_TIME)
                                      | (1u << GEN_SERVER_CONSOLE) | (1u << GEN_SERVER_FILES) | (1u << GEN_SERVER_PIPES));
    /* Spec ST: one wait per thread of every task, the whole DEFERRED region. */
    CHECK_EQ(GEN_DEFERRED_SLOTS_TIME, GEN_MAX_TASKS * GEN_MAX_THREADS);
    CHECK_EQ(GEN_SLOT_DEFERRED(GEN_DEFERRED_SLOTS_TIME - 1), 4095);
    CHECK_EQ(GEN_MAX_HANDLES, 256);
    CHECK_EQ(GEN_IMPLEMENTS_IO, (1u << GEN_SERVER_CONSOLE) | (1u << GEN_SERVER_FILES) | (1u << GEN_SERVER_PIPES));
    CHECK_EQ(GEN_IMPLEMENTS_OBJREF, (1u << GEN_SERVER_CONSOLE) | (1u << GEN_SERVER_FILES) | (1u << GEN_SERVER_PIPES));
    /* Spec S9 (D-197): notification of every owner server in proc, after VCPU. */
    CHECK_EQ(GEN_SLOT_NOTIFY_OWNER(0), 544);
    CHECK_EQ(GEN_SLOT_NOTIFY_OWNER(15), 559);
    CHECK(GEN_SLOT_VCPU(GEN_MAX_THREADS - 1) < GEN_SLOT_NOTIFY_OWNER(0));
    /* Spec SM, R1 (D-218): notification of every alarm client in time, after those of proc. */
    CHECK_EQ(GEN_SLOT_NOTIFY_ALARM(0), 560);
    CHECK_EQ(GEN_SLOT_NOTIFY_ALARM(15), 575);
    CHECK(GEN_SLOT_NOTIFY_OWNER(15) < GEN_SLOT_NOTIFY_ALARM(0));
}

/* Boot page (Spec S3; Spec S9, R5: version 2 adds the own procid; Spec ST:
 * version 3 turns the reserved word into counter_mhz; Spec S10, R4: version 4
 * adds the sizes of the pool Untypeds). */
static void pagina_de_arranque(void)
{
    CHECK_EQ(KAL42_BOOT_VERSION, 4);
    CHECK_EQ(offsetof(struct kal42_boot, pool_bits), 80);
    CHECK_EQ(offsetof(struct kal42_boot, counter_mhz), 20);
    CHECK_EQ(KAL42_CLOCK_PAGE + 0x1000, KAL42_BOOT_PAGE);
    CHECK_EQ(offsetof(struct kal42_boot, pid), 8);
    CHECK_EQ(offsetof(struct kal42_boot, guest_window), 64);
    CHECK_EQ(offsetof(struct kal42_boot, procid), 72);
    CHECK_EQ(sizeof(struct kal42_boot), 80 + KAL42_POOL_MAX);
}

int main(void)
{
    PRUEBA(limites);
    PRUEBA(pagina_de_arranque);
    PRUEBA(ranuras_fijas);
    PRUEBA(ranuras_por_hilo);
    PRUEBA(ranuras_de_memoria);
    PRUEBA(enmienda_s5);
    PRUEBA(servidores_y_tipos);
    PRUEBA(tabla_de_arranque);
    return PRUEBA_FIN();
}
