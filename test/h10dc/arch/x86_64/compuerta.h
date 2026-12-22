/*
 * The gate of H10d in the monitor (Spec H10, H10d, section 4; D-348, 7):
 * only the image h10dc builds it, with OS2_PRUEBA_COMPUERTA. The monitor
 * calls these hooks from its loop of exits (monitor/monitor.c); they reach
 * the vCPU only through the two functions of struct compuerta_hilo, which
 * the monitor gives (rule A5 of docs/reglas-arquitectura.toml).
 *
 * The mechanism under test: at every notification (seL4_VMEnter ends with
 * SEL4_VMENTER_RESULT_NOTIF) the monitor enters again with interrupt-window
 * exiting (bit 2 of the primary controls); the exit with reason 7 gives
 * every register, and the bit is cleared before the next entry. Around it,
 * the instrumentation of the test: notifications from thread 2 of the
 * monitor (time.wait_for and seL4_Signal), the gate VMCALLs of h10dc.h, the
 * comparison of every captured context and the counters of H10DC_CONTADORES.
 */

#pragma once

#include <stdint.h>
#include <sel4/sel4.h>

struct compuerta_hilo {
    uint32_t tid;
    uint32_t *eip;
    seL4_Word *ppc;
    seL4_VCPUContext *regs;
    void *ctx;
    uint32_t (*leer_vmcs)(void *ctx, uint32_t campo);
    void (*escribir_registros)(void *ctx);
};

/* At the start of every monitor thread: thread 2 sends the notifications and never returns. */
void compuerta_inicio_hilo(uint32_t tid);

/* Before every seL4_VMEnter: a notification of the gate is signalled here, with the state it must find. */
void compuerta_entrar(const struct compuerta_hilo *g);

/* seL4_VMEnter ended with a notification: request the window. */
void compuerta_notificacion(const struct compuerta_hilo *g);

/*
 * A fault exit, with the reason, the instruction length, RFLAGS and the
 * interruptibility of the fault message and the interruption info of an
 * exception. Returns 1 if the gate handled it (reason 7, a gate VMCALL, the
 * #DB of TF, the planned #PF): the monitor enters again; 0 otherwise.
 */
int compuerta_salida(const struct compuerta_hilo *g, uint32_t razon, uint32_t largo, uint32_t rflags,
                     uint32_t interrumpibilidad, uint32_t info_int);
