/*
 * Arranque de los hilos de una tarea (Spec S3, "Espacio de direcciones de las
 * tareas"). El hilo inicial entra por _start de sel4runtime; los hilos con
 * tid > 1 entran por os2sel4_thread_entry (thread_entry.S), que llega aquí.
 */

#include <sel4/sel4.h>
#include <sel4runtime.h>

#include "gen_cspace.h"
#include "gen_transport.h"
#include "os2sel4_boot.h"

static __thread uint32_t tid_actual;

/*
 * Lo pone el hilo inicial cuando sel4runtime ya leyó la tabla de programa y
 * preparó su TLS. Los hilos con tid > 1 pueden arrancar antes (la root task
 * los reanuda cuando la personalidad lo pide) y esperan aquí.
 */
static volatile int runtime_listo;

uint32_t os2sel4_tid(void)
{
    return tid_actual;
}

/* Hilo inicial: tid 0 en servidores y 1 en procesos. */
static void __attribute__((constructor)) tid_inicial(void)
{
    tid_actual = os2sel4_boot()->kind == GEN_KIND_SERVER ? 0 : 1;
    runtime_listo = 1;
}

/* Por omisión, una tarea sin hilos adicionales. */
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
 * Entrada de los hilos con tid > 1: la root task fija RIP en este símbolo,
 * RDI = tid y RSP en el tope de la pila del hilo. Está aquí (y no en un .S
 * aparte) para que entre en toda tarea que enlaza este archivo, aunque nada
 * la referencie.
 */
__asm__(".section .text\n"
        ".global os2sel4_thread_entry\n"
        "os2sel4_thread_entry:\n"
        "    xorq %rbp, %rbp\n"
        "    andq $-16, %rsp\n"
        "    call os2sel4_thread_start\n"
        "1:  jmp 1b\n");

/*
 * Llamada desde os2sel4_thread_entry con la pila del hilo. Copia la imagen de
 * TLS en la pila (sel4runtime_write_tls_image), fija la base de TLS y el
 * búfer de IPC y llama al cuerpo del hilo.
 */
void os2sel4_thread_start(uint32_t tid) __attribute__((noreturn));
void os2sel4_thread_start(uint32_t tid)
{
    unsigned vueltas = 0;
    void *tls;

    /* D-93: salvaguarda; en el flujo de D-27 no gira. Más de 1000 vueltas se registran. */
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
