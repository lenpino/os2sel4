/*
 * Thread start of a task (Spec S3, "Espacio de direcciones de las tareas").
 * The initial thread enters through the sel4runtime _start; threads with
 * tid > 1 enter through os2sel4_thread_entry (thread_entry.S), which ends here.
 */

#include <sel4/sel4.h>
#include <sel4runtime.h>

#include "gen_cspace.h"
#include "gen_transport.h"
#include "os2sel4_boot.h"

static __thread uint32_t tid_actual;

/*
 * Set by the initial thread once sel4runtime has read the program table and
 * prepared its TLS. Threads with tid > 1 may start earlier (the root task
 * resumes them when the personality asks) and wait here.
 */
static volatile int runtime_listo;

uint32_t os2sel4_tid(void)
{
    return tid_actual;
}

/* Initial thread: tid 0 in servers and 1 in processes. */
static void __attribute__((constructor)) tid_inicial(void)
{
    tid_actual = os2sel4_boot()->kind == GEN_KIND_SERVER ? 0 : 1;
    runtime_listo = 1;
}

/* By default, a task without additional threads. */
void __attribute__((weak)) os2sel4_thread_main(uint32_t tid)
{
    (void)tid;
}

void os2sel4_halt(void)
{
    for (;;)
        seL4_Wait(GEN_SLOT_NOTIFY(tid_actual), 0);
}

/*
 * Entry of the threads with tid > 1: the root task sets RIP to this symbol,
 * RDI = tid and RSP to the top of the thread stack. It lives here (and not in
 * a separate .S) so that it goes into every task that links this file, even
 * if nothing references it.
 */
__asm__(".section .text\n"
        ".global os2sel4_thread_entry\n"
        "os2sel4_thread_entry:\n"
        "    xorq %rbp, %rbp\n"
        "    andq $-16, %rsp\n"
        "    call os2sel4_thread_start\n"
        "1:  jmp 1b\n");

/*
 * Called from os2sel4_thread_entry on the thread stack. Copies the TLS image
 * to the stack (sel4runtime_write_tls_image), sets the TLS base and the IPC
 * buffer and calls the thread body.
 */
void os2sel4_thread_start(uint32_t tid) __attribute__((noreturn));
void os2sel4_thread_start(uint32_t tid)
{
    unsigned vueltas = 0;
    void *tls;

    /* D-93: safeguard; in the D-27 flow it does not spin. More than 1000 rounds are logged. */
    while (!runtime_listo) {
        if (++vueltas == 1000)
            os2sel4_puts("boot: un hilo esperó más de 1000 vueltas a sel4runtime\n");
        seL4_Yield();
    }
    tls = __builtin_alloca(sel4runtime_get_tls_size());

    sel4runtime_set_tls_base(sel4runtime_write_tls_image(tls));
    seL4_SetIPCBuffer((seL4_IPCBuffer *)OS2SEL4_IPC_BUFFER(tid));
    tid_actual = tid;
    os2sel4_thread_main(tid);
    os2sel4_halt();
}
