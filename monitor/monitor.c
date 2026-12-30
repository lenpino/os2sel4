/*
 * VT-x monitor (Spec S4; D-11, D-13, D-18, D-21 to D-23, D-58, D-75, D-87 to
 * D-95). Runs in every OS/2 task and in each of its threads: it asks the
 * personality for the initial state (process.thread_start), writes the GDT
 * through the host window and the VMCS with the cap of its vCPU, and switches
 * between guest and monitor with seL4_VMEnter. Every VMCALL is dispatched
 * with the generated table (D-23); exceptions and unexpected exits are
 * reported with process.exception and the thread does not return to the guest.
 *
 * S8 amendment (R7): the personality service is os2proc; handle-routed APIs
 * go through the route cache of lib/objclient/ (D-123); an INTERNAL status,
 * an undeclared status or a malformed reply from a core service is reported
 * with os2proc.exception, kind = 5, and the thread does not resume (D-92,
 * D-128).
 *
 * Modules: gdt.c (D-88), vmcs.c (D-87), salidas.c (D-89, D-91),
 * paginacion.c (Spec S10, R2; D-205), ldt.c (Spec H6b, R3; D-275, D-277) and
 * lib/guestmem (D-86, D-94). The COM2
 * log lines start with «monitor: ».
 *
 * Spec S10, R2 and R3 (D-204, D-205): the monitor writes the directory and
 * the table of the thread at pgdir of os2proc.thread_start through the host
 * window, enters with CR0.PG = 1, CR4.PSE = 1 and CR3 = pgdir and reads CR3
 * back in every image; with OS2_PAGINACION (s10p image only) it also logs
 * «monitor: paginación tid=<t> cr0=<x> cr3=<x> cr4=<x>». An invalid
 * block (pgdir = 0 included) is an internal error: the thread never enters
 * the guest. lib/guestmem translates the thread-local page tlm to the frame
 * of the block (guestmem_hilo).
 *
 * Spec H6b, R5 and R6 (sections 5 and 7; D-274, D-279): a VMCALL of an
 * entry of a 16-bit map (gen_id16) from 16-bit code (D bit of CS clear) is
 * dispatched with the frame at SS.base + SP + 4 instead of EDX, its 16:16
 * pointers converted with the LDT (gen_monitor_ptr16), and only AX holds the APIRET; an invalid
 * frame, also from 32-bit code, is reported as the #SS that the CPU would
 * have raised. The 32-bit path reads no VMCS field (D-271). The lines of D-21, D-23 and of the
 * exceptions add cs= and the linear address when CS is not the flat code,
 * and the personality gets the linear address (cs16.c).
 */

#include <sel4/sel4.h>
#include <sel4/arch/vmenter.h>

#include "clock.h"
#include "contexto.h"
#include "gen_os2proc_const.h"
#include "marco.h"
#include "cs16.h"
#include "flags.h"
#include "gdt.h"
#include "gen_cspace.h"
#include "gen_dispatch.h"
#include "gen_errors.h"
#include "gen_objects_client.h"
#include "gen_os2proc_client.h"
#include "guestmem.h"
#include "ldt.h"
#include "objclient.h"
#include "paginacion.h"
#include "kal42_boot.h"
#include "os2bloque.h"
#include "os2name.h"
#include "os2tick.h"
#include "salidas.h"
#include "vmcs.h"
#ifdef OS2_PRUEBA_COMPUERTA
#include "compuerta.h"   /* Spec H10, H10d, section 4: the gate, only in the image h10dc */
#endif

/* State of the thread in the monitor. */
struct hilo {
    uint32_t tid;
    seL4_CPtr vcpu;                /* GEN_SLOT_VCPU(tid) (D-95) */
    struct gen_caller yo;          /* {1, pid, tid} */
    uint32_t eip;
    seL4_Word ppc;                 /* primary controls, as seL4 returns them */
    seL4_VCPUContext regs;
    struct vmcs_campo vmcs[VMCS_NCAMPOS];
    unsigned n_vmcs;
    int contexto;                  /* monitor.context loaded a new state (Spec H7b, R1) */
#ifdef OS2_PRUEBA_SENAL
    uint32_t punto;                /* the stop point armed by the guest: 1, 3 or 5 (test image h10de) */
#endif
    uint32_t tib;                  /* the tib of gdt_llenar, set only in preparar (Spec H7b, R1) */
};

/* Spec H10, H10d, section 4 (the gate, test/h10dc): interrupt-window exiting
 * is bit 2 of the primary controls, and its exit has reason 7. */
#define PPC_VENTANA 0x4u
#define RAZON_VENTANA 7u
/* fuentes.md, «H10 R1: Ctrl+C, signal focus…»: XCPT_SIGNAL, with one parameter. */
#define XCPT_SIGNAL 0xC0010003u

static void hex(const char *antes, uint64_t v)
{
    kal42_puts(antes);
    kal42_put_hex(v);
}

/* The thread does not return to the guest: it waits forever on its notification (D-90). */
static void esperar_siempre(void) __attribute__((noreturn));
static void esperar_siempre(void)
{
    kal42_halt();
}

static void informar_en(struct hilo *h, uint32_t eip, uint32_t kind, uint32_t vector, uint32_t error, uint32_t addr,
                        uint32_t esp) __attribute__((noreturn));
static void informar_en(struct hilo *h, uint32_t eip, uint32_t kind, uint32_t vector, uint32_t error, uint32_t addr,
                        uint32_t esp)
{
    uint32_t action, number, nparam, info0, info1, entry;

    /* Kinds 3 to 5 and the second report of a delivery: the reply is not used, the thread does not return. */
    gen_os2proc_exception(kind, vector, error, eip, addr, (uint32_t)h->regs.eax, (uint32_t)h->regs.ebx, esp, 0, 0,
                          &action, &number, &nparam, &info0, &info1, &entry);
    esperar_siempre();
}

/* Spec H10, H10d: the exit with reason 7 after a notification (defined below). */
#ifndef OS2_PRUEBA_COMPUERTA
static void senal(struct hilo *h);
#endif

/* Spec H7b, R2: reports a fault of the guest and delivers it if os2 says so (defined below). */
static void entregar(struct hilo *h, uint32_t eip_lineal, uint32_t kind, uint32_t vector, uint32_t error,
                     uint32_t addr, uint32_t acceso);

static void informar(struct hilo *h, uint32_t kind, uint32_t vector, uint32_t error, uint32_t addr, uint32_t esp)
    __attribute__((noreturn));
static void informar(struct hilo *h, uint32_t kind, uint32_t vector, uint32_t error, uint32_t addr, uint32_t esp)
{
    informar_en(h, h->eip, kind, vector, error, addr, esp);
}

/* vCPU invocation error (S4 decision 4): kind 5 with the seL4 error and the field. */
static void interno(struct hilo *h, const char *donde, int err, uint32_t campo) __attribute__((noreturn));
static void interno(struct hilo *h, const char *donde, int err, uint32_t campo)
{
    kal42_puts("monitor: error de seL4 ");
    kal42_put_dec((uint64_t)err);
    kal42_puts(" en ");
    kal42_puts(donde);
    hex(" campo=", campo);
    kal42_puts("\n");
    informar(h, KIND_INTERNO, (uint32_t)err, campo, 0, 0);
}

static uint32_t leer_vmcs(struct hilo *h, uint32_t campo)
{
    seL4_X86_VCPU_ReadVMCS_t r = seL4_X86_VCPU_ReadVMCS(h->vcpu, campo);

    if (r.error != seL4_NoError)
        interno(h, "ReadVMCS", r.error, campo);
    return (uint32_t)r.value;
}

/* CS at the exit (Spec H6b, section 7); the base is read only when CS is not the flat code. */
static struct cs16_cs leer_cs(struct hilo *h)
{
    struct cs16_cs c = { leer_vmcs(h, VMCS_CS_SELECTOR), 0, h->eip };

    if (!cs16_plano(&c))
        c.base = leer_vmcs(h, VMCS_ES_BASE + 2u * SEG_CS);
    return c;
}

static void escribir(const struct cs16_linea *l)
{
    kal42_puts(l->t);
}

static void escribir_registros(struct hilo *h)
{
    seL4_Error err = seL4_X86_VCPU_WriteRegisters(h->vcpu, &h->regs);

    if (err != seL4_NoError)
        interno(h, "WriteRegisters", err, 0);
}

#ifdef OS2_PRUEBA_EPOCA
/*
 * Probe of the epoch pages (Spec S10, R5b; s10p image only): a thread whose
 * EIP of thread_start is SONDA_EPOCA_G writes G, which is read-only in the
 * task; one whose EIP is SONDA_EPOCA_VENTANA writes at the address that G
 * would have in the host window, which is not mapped. The write is the first
 * instruction of monitor_escribir, whose address is logged before it: the
 * VM fault must have that ip and the address written. If the write is
 * accepted, the monitor says so and reports an internal error.
 */
#define SONDA_EPOCA_G 0xE9000000u
#define SONDA_EPOCA_VENTANA 0xE9001000u
/* Case 10 of s10p: the four words of the forced window of lib/guestmem (DIR_ARGS + 0x48 in s10ptest). */
#define PRUEBA_VENTANA 0x3F048u

void monitor_escribir(volatile uint64_t *p);
__asm__(".text\n"
        ".global monitor_escribir\n"
        ".type monitor_escribir, @function\n"
        "monitor_escribir:\n"
        "    movq $1, (%rdi)\n"
        "    ret\n");

static void sonda_epocas(struct hilo *h)
{
    volatile uint64_t *dir;

    if (h->eip == SONDA_EPOCA_G)
        dir = (volatile uint64_t *)KAL42_EPOCH_GLOBAL;
    else if (h->eip == SONDA_EPOCA_VENTANA)
        dir = (volatile uint64_t *)(KAL42_GUEST_WINDOW + KAL42_EPOCH_GLOBAL);
    else
        return;
    kal42_puts("monitor: prueba de épocas tid=");
    kal42_put_dec(h->tid);
    kal42_puts(" g=");
    kal42_put_dec(*(volatile uint64_t *)KAL42_EPOCH_GLOBAL);
    kal42_puts(" dir=");
    kal42_put_hex((uint64_t)(uintptr_t)dir);
    kal42_puts(" ip=");
    kal42_put_hex((uint64_t)(uintptr_t)monitor_escribir);
    kal42_puts("\n");
    monitor_escribir(dir);
    hex("monitor: prueba de épocas: escritura aceptada dir=", (uint64_t)(uintptr_t)dir);
    kal42_puts("\n");
    informar(h, KIND_INTERNO, 0, (uint32_t)(uintptr_t)dir, 0, 0);
}
#endif

/* --- Start (Spec S4, "Arranque de un hilo") --------------------------------------- */

/*
 * Guest paging of the thread (D-205): directory and table through the host
 * window, before the first entry and never again. An invalid block (pgdir = 0
 * included, Spec S10, R3) is an internal error.
 */
static void paginar(struct hilo *h, uint32_t pgdir, uint32_t tlm)
{
    uint8_t *bloque = (uint8_t *)(kal42_boot()->guest_window + pgdir);

    if (pgdir == 0 || paginacion_llenar((uint32_t *)bloque, (uint32_t *)(bloque + PAG_BLOQUE_TABLA), pgdir, tlm,
                          GEN_GUEST_LIMIT_DEFAULT) != 0) {
        hex("monitor: bloque por hilo inválido pgdir=", pgdir);
        hex(" tlm=", tlm);
        kal42_puts("\n");
        informar(h, KIND_INTERNO, 0, pgdir, tlm, 0);
    }
    guestmem_hilo(tlm, pgdir + PAG_BLOQUE_TLM);
    /*
     * Epoch slot of the thread: the index of its TCB (Spec S10, R5b; D-213, B1).
     * h->tid is that index: the root task creates the TCB at hilos[tid] of the
     * task and passes tid to kal42_thread_start (thread 1: tid 1). The
     * personality checks that it is the OS/2 TID (os2exec_thread_start).
     */
    if (guestmem_ranura(h->tid) != 0) {
        kal42_puts("monitor: hilo sin ranura de épocas\n");
        informar(h, KIND_INTERNO, 0, h->tid, 0, 0);
    }
    /*
     * A reused TCB starts with its slot at 0 (Spec S10, R9; D-208, step 4):
     * the previous thread stopped outside any span.
     */
    if (guestmem_epoca_propia() != 0) {
        kal42_puts("monitor: ranura de épocas activa al arrancar\n");
        informar(h, KIND_INTERNO, 0, h->tid, 0, 0);
    }
}

/*
 * Reads CR3 back (D-204); with OS2_PAGINACION it logs the paging registers of
 * the thread.
 */
static void comprobar_paginacion(struct hilo *h, uint32_t pgdir)
{
    uint32_t cr3 = leer_vmcs(h, VMCS_CR3);

#ifdef OS2_PAGINACION
    kal42_puts("monitor: paginación tid=");
    kal42_put_dec(h->tid);
    hex(" cr0=", leer_vmcs(h, VMCS_CR0));
    hex(" cr3=", cr3);
    hex(" cr4=", leer_vmcs(h, VMCS_CR4));
    kal42_puts("\n");
#endif
    if (cr3 != pgdir)
        interno(h, "CR3 releído", 0, VMCS_CR3);
}

/*
 * Spec S11 (D-221, D-223; D-251, precision of 9 November 2026): the transfer
 * window of this slot is zeroed before the first guest entry, after the drain
 * the personality did before reassigning the slot.
 */
static void ventana_cero(uint32_t k)
{
    uint64_t *v = (uint64_t *)GEN_WINDOW_TASK(k);
    uint32_t i;

    for (i = 0; i < GEN_WINDOW_BYTES / sizeof *v; i++)
        v[i] = 0;
}

/*
 * LDT of the process (Spec H6b, R3; D-275, D-277), shared by its monitor
 * threads. ldt_ventana is formed in preparar at every thread start, once the
 * host window is valid (A8.1); the writers of ldt.c are named in A8.2.
 */
static void ceder(void)
{
    seL4_Yield();
}

static uint64_t ahora_ns(void)
{
    os_instant_t t = os_instant(0);

    return clock_now(&t) == OS_OK ? os_instant_v(t) : 0;
}

static struct ldt ldt = { .ceder = ceder, .reloj = ahora_ns };
_Static_assert(GEN_MAX_THREADS <= LDT_DUENOS, "ldt.h: one owner per TCB index");

static void preparar(struct hilo *h, uint32_t esp, uint32_t tib, uint32_t pgdir, uint32_t tlm)
{
    uint64_t *gdt = (uint64_t *)(kal42_boot()->guest_window + gdt_base(h->tid));
    unsigned i;

    ventana_cero(h->tid);

    /* D-88 GDT through the host window; in the EPT it is read-only (D-76). The
     * same tib is kept for monitor.context (gdt_entrada; Spec H7b, R1), set here
     * once per thread start, before the thread can call anything. */
    h->tib = tib;
    gdt_llenar(gdt, tib);
    /* D-277 (1): the pointer to the LDT, formed again at every thread start. */
    ldt.ldt_ventana = (volatile uint64_t *)(kal42_boot()->guest_window + LDT_BASE);
    paginar(h, pgdir, tlm);
    h->n_vmcs = vmcs_inicial(h->tid, h->eip, esp, tib, pgdir, h->vmcs);
    for (i = 0; i < h->n_vmcs; i++) {
        seL4_X86_VCPU_WriteVMCS_t r = seL4_X86_VCPU_WriteVMCS(h->vcpu, h->vmcs[i].campo, h->vmcs[i].valor);

        if (r.error != seL4_NoError)
            interno(h, "WriteVMCS", r.error, h->vmcs[i].campo);
    }
    /* EAX to EDI and EBP set to 0 (D-87). */
    h->regs = (seL4_VCPUContext){ 0 };
    escribir_registros(h);
    h->ppc = leer_vmcs(h, VMCS_PRIMARY_CONTROLS);
    comprobar_paginacion(h, pgdir);
#ifdef OS2_PRUEBA_EPOCA
    sonda_epocas(h);
#endif
}

/*
 * The VM entry failed: VMfail (reason 0xFFFFFFFF) or invalid guest state
 * (33). The instruction error and the state written to the VMCS are logged.
 */
static void entrada_fallida(struct hilo *h, uint32_t razon, uint64_t calificacion) __attribute__((noreturn));
static void entrada_fallida(struct hilo *h, uint32_t razon, uint64_t calificacion)
{
    seL4_X86_VCPU_ReadVMCS_t e = seL4_X86_VCPU_ReadVMCS(h->vcpu, VMCS_INSTRUCTION_ERROR);
    unsigned i;

    hex("monitor: VM entry falló razón=", razon);
    hex(" calificación=", calificacion);
    kal42_puts(" VMX_DATA_INSTRUCTION_ERROR=");
    kal42_put_dec(e.error == seL4_NoError ? e.value : 0xFFFFFFFFu);
    kal42_puts("\n");
    for (i = 0; i < h->n_vmcs; i++) {
        seL4_X86_VCPU_ReadVMCS_t v = seL4_X86_VCPU_ReadVMCS(h->vcpu, h->vmcs[i].campo);

        hex("monitor: vmcs ", h->vmcs[i].campo);
        hex(" escrito=", h->vmcs[i].valor);
        if (v.error == seL4_NoError)
            hex(" leído=", v.value);
        kal42_puts("\n");
    }
    informar(h, KIND_OTRA, razon, (uint32_t)calificacion, 0, 0);
}

#ifdef OS2_MEDIDAS
/*
 * Latency of the load in the loop (D-201, Spec ST, R6; s9p image only): the
 * instant of the send of DosQuerySysInfo (DOSCALLS.348), taken with lib/clock
 * right before the dispatch and logged after it returns, so that writing on
 * COM2 does not delay the request:
 *   monitor: medida query_sysinfo pid=<n> envio_ns=<t>
 * With «os2: medida query_sysinfo … recepcion_ns=<t>» of the OS/2 server, the
 * wait in the queue is reception − send.
 */
#define EAX_QUERY_SYSINFO ((1u << 16) | 348u)
/* Spec H7, R2 (h7m image): also DosExecPgm (DOSCALLS.283), the start of a load of a child. */
#define EAX_EXEC_PGM ((1u << 16) | 283u)

/* Instant of the send, or 0 if eax is neither DosQuerySysInfo nor DosExecPgm. */
static uint64_t medida_envio(uint32_t eax)
{
    os_instant_t t = os_instant(0);

    return (eax == EAX_QUERY_SYSINFO || eax == EAX_EXEC_PGM) && clock_now(&t) == OS_OK ? os_instant_v(t) : 0;
}

#ifdef OS2_MEDIDAS_DIFERIDAS
/*
 * h7m image (Spec H7, R2): the sends are kept in memory, with the sequence
 * number of this process for each function (seq, from 1, as the OS/2 server
 * counts them), and written right before DosExit is sent, when the server is
 * not loading (medidas_escribir):
 *   monitor: medida exec_pgm pid=<n> seq=<n> envio_ns=<t>
 *   monitor: medida query_sysinfo pid=<n> seq=<n> envio_ns=<t>
 *   monitor: medida perdidas=<n>
 */
#define MEDIDAS_ENVIOS 4096u

static uint64_t m_envio[MEDIDAS_ENVIOS];
static uint8_t m_es_exec[MEDIDAS_ENVIOS];
static uint32_t m_nenvios, m_perdidas, m_seq_exec, m_seq_query;

static void medida_registrar(const struct hilo *h, uint32_t eax, uint64_t envio_ns)
{
    (void)h;
    if (envio_ns == 0)
        return;
    if (eax == EAX_EXEC_PGM)
        m_seq_exec++;
    else
        m_seq_query++;
    if (m_nenvios >= MEDIDAS_ENVIOS) {
        m_perdidas++;
        return;
    }
    m_envio[m_nenvios] = envio_ns;
    m_es_exec[m_nenvios++] = eax == EAX_EXEC_PGM;
}

static void medidas_escribir(const struct hilo *h)
{
    uint32_t i, se = 0, sq = 0;

    for (i = 0; i < m_nenvios; i++) {
        kal42_puts(m_es_exec[i] ? "monitor: medida exec_pgm pid=" : "monitor: medida query_sysinfo pid=");
        kal42_put_dec(h->yo.pid);
        kal42_puts(" seq=");
        kal42_put_dec(m_es_exec[i] ? ++se : ++sq);
        kal42_puts(" envio_ns=");
        kal42_put_dec(m_envio[i]);
        kal42_puts("\n");
    }
    if (m_nenvios != 0 || m_perdidas != 0) {
        kal42_puts("monitor: medida perdidas=");
        kal42_put_dec(m_perdidas);
        kal42_puts("\n");
    }
    m_nenvios = m_perdidas = 0;
}
#else
static void medida_registrar(const struct hilo *h, uint32_t eax, uint64_t envio_ns)
{
    if (envio_ns == 0)
        return;
    kal42_puts(eax == EAX_EXEC_PGM ? "monitor: medida exec_pgm pid=" : "monitor: medida query_sysinfo pid=");
    kal42_put_dec(h->yo.pid);
    kal42_puts(" envio_ns=");
    kal42_put_dec(envio_ns);
    kal42_puts("\n");
}
#endif
#endif

/* --- Exit loop (D-89) ------------------------------------------------------------------ */

/* DOSCALLS.234, DosExit (fuentes.md, «Nombres de las 11 importaciones»). */
#define EAX_DOS_EXIT ((1u << 16) | 234u)
/* DOS_XCPT_END (Spec H7b, R1): os2proc.xcpt_end, without reply, as DosExit. */
#define EAX_DOS_XCPT_END ((1u << 16) | 0xFFF7u)

#ifdef OS2_PRUEBA_SENAL
/*
 * Stop points of the test image h10de (Spec H10, H10d, section 5, level 2;
 * test/h10de/README.md), only in its build: the guest arms P1, P3 or P5 for
 * its thread with DosAcknowledgeSignalException(PRUEBA_MAGIA | point), which
 * the monitor takes without sending it. At the point, the monitor asks os2
 * for one key with the same call (PRUEBA_TECLA) and goes on only when os2 has
 * processed it. P1: after the exit of the next VMCALL, before its request is
 * sent. P3: after its reply, before the VM entry. P5: at the next exit with
 * reason 7, before os2proc.signal_take. Any other value goes to os2.
 */
#define EAX_DOS_ACK ((1u << 16) | 418u)   /* DOSCALLS.418, DosAcknowledgeSignalException (fuentes.md, H7b R0) */
#define PRUEBA_MAGIA 0x5E5E0000u
#define PRUEBA_MASCARA 0xFFFF0000u
#define PRUEBA_TECLA 0x10u

static void prueba_tecla(struct hilo *h, const char *punto)
{
    kal42_puts("monitor: prueba punto=");
    kal42_puts(punto);
    kal42_puts(" tid=");
    kal42_put_dec(h->tid);
    kal42_puts("\n");
    (void)gen_os2proc_ack_signal(PRUEBA_MAGIA | PRUEBA_TECLA);
}

/* 1 if the VMCALL armed a point of the monitor: it is then answered 0 here. */
static int prueba_armar(struct hilo *h, uint32_t eax, uint32_t args)
{
    uint32_t v = 0;

    if (eax != EAX_DOS_ACK || gen_guest_read(args, &v, sizeof v) != 0 || (v & PRUEBA_MASCARA) != PRUEBA_MAGIA)
        return 0;
    v &= 0xFFu;
    if (v != 1u && v != 3u && v != 5u)
        return 0;
    h->punto = v;
    h->regs.eax = 0;
    escribir_registros(h);
    h->eip += LARGO_VMCALL;
    return 1;
}
#endif

/*
 * After DosExit (Spec S10, R9; D-208 and D-210): os2proc.exit has no reply,
 * and the thread never returns to the guest; it waits on its notification
 * until the personality stops it (EXIT_THREAD) or ends the process, as after
 * an exception (D-90). D-207 closed the span before the IPC and no other one
 * opens, so its slot is 0 when task.stop_thread suspends it (D-213, B2): a
 * slot still active is an internal error.
 */
static void tras_exit(struct hilo *h) __attribute__((noreturn));
static void tras_exit(struct hilo *h)
{
    if (guestmem_epoca_propia() != 0) {
        kal42_puts("monitor: ranura de épocas activa tras DosExit\n");
        informar(h, KIND_INTERNO, 0, h->tid, 0, 0);
    }
    esperar_siempre();
}

/*
 * Frame of a 16-bit VMCALL (Spec H6b, section 5; D-274, B): the return
 * address and the n bytes of arguments of the entry (gen_frame16). An
 * invalid frame is the #SS that the CPU would have raised (error code 0),
 * reported through the existing path of guest faults; until D-105 it ends
 * the process.
 */
static uint32_t marco16(struct hilo *h, uint32_t n)
{
    int de16 = cs16_es_16(leer_vmcs(h, VMCS_ES_ACCESS + 2u * SEG_CS));
    struct cs16_pila ss = {
        leer_vmcs(h, VMCS_ES_BASE + 2u * SEG_SS),
        leer_vmcs(h, VMCS_ES_LIMIT + 2u * SEG_SS),
        leer_vmcs(h, VMCS_ES_ACCESS + 2u * SEG_SS),
        leer_vmcs(h, VMCS_RSP),
    };
    uint32_t args = 0;

    /* A 16-bit identifier called from 32-bit code is an invalid frame too. */
    if (!de16 || !cs16_marco(&ss, n, &args)) {
        struct cs16_cs c = leer_cs(h);
        struct cs16_linea l;

        cs16_linea_excepcion(&l, KIND_EXCEPCION, VECTOR_SS, 0, &c);
        escribir(&l);
        entregar(h, cs16_lineal(&c), KIND_EXCEPCION, VECTOR_SS, 0, 0, 0);   /* Spec H7b, R2 */
        h->contexto = 1;
    }
    return args;
}

static void vmcall(struct hilo *h)
{
    uint32_t eax = (uint32_t)h->regs.eax, args = (uint32_t)h->regs.edx, r;
    /* D-271 (short path) and D-279 (3): a 32-bit VMCALL reads no VMCS field. */
    int de16 = gen_id16(eax);
#ifdef OS2_MEDIDAS
    uint64_t envio;
#endif

    if (de16) {
        args = marco16(h, gen_frame16(eax));
        if (h->contexto) {
            /* Spec H7b, R2: the #SS of an invalid frame was delivered; the vCPU is at DOS_XCPT_ENTRY. */
            h->contexto = 0;
            return;
        }
    }
    if (!gen_dispatch_known(eax)) {
        struct cs16_cs c = leer_cs(h);
        struct cs16_linea l;

        /* Spec H6, R2: a DLL of the map (a provisional entry) is named with
         * its ordinal, so that the D-23 line identifies the call. */
        cs16_linea_desconocido(&l, eax, gen_dll_name(eax >> 16), &c);
        escribir(&l);
    }
#ifdef OS2_MEDIDAS
    envio = medida_envio(eax);
#endif
#ifdef OS2_MEDIDAS_DIFERIDAS
    if (eax == EAX_DOS_EXIT)
        medidas_escribir(h);
#endif
#ifdef OS2_PRUEBA_SENAL
    if (prueba_armar(h, eax, args))
        return;
    if (h->punto == 1u) {
        h->punto = 0;
        prueba_tecla(h, "P1");
    }
#endif
    r = gen_dispatch(&h->yo, eax, args);
    if (h->contexto) {
        /* monitor.context (Spec H7b, R1): the vCPU already has the state of the
         * CONTEXTRECORD, EIP included; neither EAX nor EIP of the VMCALL apply. */
        h->contexto = 0;
        return;
    }
    h->regs.eax = de16 ? cs16_apiret(r) : r;
#ifdef OS2_MEDIDAS
    medida_registrar(h, eax, envio);
#endif
    /* Sent: unreadable arguments return an error instead. DOS_XCPT_END (Spec
     * H7b, R1) ends the process the same way. */
    if ((eax == EAX_DOS_EXIT || eax == EAX_DOS_XCPT_END) && h->regs.eax == 0)
        tras_exit(h);
    escribir_registros(h);
    h->eip += LARGO_VMCALL;
#ifdef OS2_PRUEBA_SENAL
    if (h->punto == 3u) {
        h->punto = 0;
        prueba_tecla(h, "P3");
    }
#endif
}

static void cpuid(struct hilo *h, uint32_t largo)
{
    uint32_t a = (uint32_t)h->regs.eax, b, c = (uint32_t)h->regs.ecx, d, hoja = a;

    __asm__ volatile("cpuid" : "+a"(a), "=b"(b), "+c"(c), "=d"(d));
    h->regs.eax = a;
    h->regs.ebx = b;
    h->regs.ecx = cpuid_ecx(hoja, c);
    h->regs.edx = d;
    escribir_registros(h);
    h->eip += largo;
}

#ifdef OS2_PRUEBA_COMPUERTA
/* The two ways of the gate to the vCPU (test/h10dc/arch/x86_64/compuerta.h). */
static uint32_t compuerta_leer(void *ctx, uint32_t campo)
{
    return leer_vmcs(ctx, campo);
}

static void compuerta_escribir(void *ctx)
{
    escribir_registros(ctx);
}
#endif

static void bucle(struct hilo *h) __attribute__((noreturn));
static void bucle(struct hilo *h)
{
#ifdef OS2_PRUEBA_COMPUERTA
    const struct compuerta_hilo g = { h->tid, &h->eip, &h->ppc, &h->regs, h, compuerta_leer, compuerta_escribir };
#endif
    for (;;) {
        struct salida s = { 0 };
        struct salida_res r;
        seL4_Word res, badge;
#ifdef OS2_PRUEBA_COMPUERTA
        uint32_t rflags, interrumpibilidad;

        compuerta_entrar(&g);   /* before the message registers of the entry: it may read the VMCS */
#endif

        seL4_SetMR(SEL4_VMENTER_CALL_EIP_MR, h->eip);
        seL4_SetMR(SEL4_VMENTER_CALL_CONTROL_PPC_MR, h->ppc);
        seL4_SetMR(SEL4_VMENTER_CALL_INTERRUPT_INFO_MR, 0);
        res = seL4_VMEnter(&badge);
        h->eip = (uint32_t)seL4_GetMR(SEL4_VMENTER_CALL_EIP_MR);
        h->ppc = seL4_GetMR(SEL4_VMENTER_CALL_CONTROL_PPC_MR);
        if (res != SEL4_VMENTER_RESULT_FAULT) {
#ifdef OS2_PRUEBA_COMPUERTA
            compuerta_notificacion(&g);
#else
            /*
             * Spec H10, H10d, section 4: the notification of the thread (task.notify
             * of os2) asks for the interrupt window, as the gate does. The guest
             * leaves before its next instruction with reason 7 and every register.
             */
            h->ppc |= PPC_VENTANA;
#endif
            continue;   /* notification: re-entered unchanged */
        }
        s.razon = (uint32_t)seL4_GetMR(SEL4_VMENTER_FAULT_REASON_MR);
        s.calificacion = seL4_GetMR(SEL4_VMENTER_FAULT_QUALIFICATION_MR);
        s.largo = (uint32_t)seL4_GetMR(SEL4_VMENTER_FAULT_INSTRUCTION_LEN_MR);
        s.fisica = seL4_GetMR(SEL4_VMENTER_FAULT_GUEST_PHYSICAL_MR);
        h->regs.eax = seL4_GetMR(SEL4_VMENTER_FAULT_EAX);
        h->regs.ebx = seL4_GetMR(SEL4_VMENTER_FAULT_EBX);
        h->regs.ecx = seL4_GetMR(SEL4_VMENTER_FAULT_ECX);
        h->regs.edx = seL4_GetMR(SEL4_VMENTER_FAULT_EDX);
        h->regs.esi = seL4_GetMR(SEL4_VMENTER_FAULT_ESI);
        h->regs.edi = seL4_GetMR(SEL4_VMENTER_FAULT_EDI);
        h->regs.ebp = seL4_GetMR(SEL4_VMENTER_FAULT_EBP);
#ifdef OS2_PRUEBA_COMPUERTA
        rflags = (uint32_t)seL4_GetMR(SEL4_VMENTER_FAULT_RFLAGS_MR);
        interrumpibilidad = (uint32_t)seL4_GetMR(SEL4_VMENTER_FAULT_GUEST_INT_MR);
#endif
        if (s.razon == RAZON_VMFAIL || s.razon == RAZON_ENTRADA_INVALIDA)
            entrada_fallida(h, s.razon, s.calificacion);
        if (salida_es_excepcion(s.razon)) {
            s.info_int = leer_vmcs(h, VMCS_EXIT_INTERRUPT_INFO);
            s.error_int = leer_vmcs(h, VMCS_EXIT_INTERRUPT_ERROR);
        }
#ifdef OS2_PRUEBA_COMPUERTA
        if (compuerta_salida(&g, s.razon, s.largo, rflags, interrumpibilidad, s.info_int))
            continue;
#endif
#ifndef OS2_PRUEBA_COMPUERTA
        if (s.razon == RAZON_VENTANA) {
            senal(h);
            continue;
        }
#endif
        salida_clasificar(&s, &r);
        switch (r.accion) {
        case ACCION_REENTRAR:
            break;
        case ACCION_VMCALL:
            vmcall(h);
            break;
        case ACCION_CPUID:
            cpuid(h, s.largo);
            break;
        case ACCION_EXCEPCION: {
            struct cs16_cs c;
            struct cs16_linea l;

            h->eip += r.avance;   /* INT3 and INTO (Spec H7b, R3) */
            c = leer_cs(h);

            /* D-21: unknown selector; the personality gets the module and the offset. */
            if (r.selector) {
                cs16_linea_selector(&l, r.error, &c);
                escribir(&l);
            } else if (!cs16_plano(&c)) {
                cs16_linea_excepcion(&l, r.kind, r.vector, r.error, &c);
                escribir(&l);
            }
            /* Spec H7b, R2: kinds 1 and 2 may be delivered; the others end the process. */
            if (r.kind == KIND_EXCEPCION || r.kind == KIND_EPT)
                entregar(h, cs16_lineal(&c), r.kind, r.vector, r.error, r.addr, 0);
            else
                informar_en(h, cs16_lineal(&c), r.kind, r.vector, r.error, r.addr, leer_vmcs(h, VMCS_RSP));
        }
        }
    }
}

/* Per-thread state, indexed by tid; gen_internal_error finds the caller here. */
static struct hilo hilos[GEN_MAX_THREADS];

/* Route cache shared by the threads of the process (D-123). */
static struct objclient_ent rutas[GEN_MAX_HANDLES];

/*
 * thread_start (Spec H6b, section 3): the objects of os2proc.ldt_objects from
 * the cursor on, asked without the lock (IPC), then published under it.
 */
#define LOTE_LDT 16u

static void publicar_objetos(struct hilo *h)
{
    struct ldt_objeto lote[LOTE_LDT];
    uint32_t desde = __atomic_load_n(&ldt.cursor, __ATOMIC_ACQUIRE), n, hay, st;

    do {
        for (n = 0; n < LOTE_LDT; n++) {
            struct ldt_objeto *o = &lote[n];

            st = gen_os2proc_ldt_objects(desde, &hay, &o->indice, &o->dir, &o->tam, &o->clase, &o->dueno);
            if (st != 0)
                interno(h, "os2proc.ldt_objects", (int)st, desde);
            if (!hay)
                break;
            desde = o->indice + 1;
        }
        if (ldt_publicar_lista(&ldt, lote, n) != 0)
            interno(h, "ldt_publicar_lista", 0, desde);
    } while (n == LOTE_LDT);
}

/*
 * Address of the environment block of the process (Spec H7, R2; D-291, 1):
 * thread_start gives it to every thread, and it is one value for the whole
 * process. The first thread stores it; another value is an internal error.
 * The conversion monitor.exec_block reads its current content.
 */
static uint32_t entorno_proceso;

static void fijar_entorno(struct hilo *h, uint32_t env)
{
    uint32_t previo = 0;

    if (env == 0)
        interno(h, "os2proc.thread_start env", 0, env);
    if (!__atomic_compare_exchange_n(&entorno_proceso, &previo, env, 0, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE) &&
        previo != env)
        interno(h, "os2proc.thread_start env", 0, env);
}

static void hilo(uint32_t tid) __attribute__((noreturn));
static void hilo(uint32_t tid)
{
    struct hilo *h = &hilos[tid];
    uint32_t esp = 0, tib = 0, pgdir = 0, tlm = 0, env = 0, st;

    h->tid = tid;
    h->vcpu = GEN_SLOT_VCPU(tid);
    h->yo = (struct gen_caller){ GEN_KIND_OS2, kal42_boot()->pid, tid };
#ifdef OS2_PRUEBA_COMPUERTA
    compuerta_inicio_hilo(tid);   /* thread 2 of the gate never returns */
#endif
    st = gen_os2proc_thread_start(&h->eip, &esp, &tib, &pgdir, &tlm, &env);
    if (st != 0) {
        kal42_puts("monitor: os2proc.thread_start devolvió ");
        kal42_put_dec(st);
        kal42_puts("\n");
        esperar_siempre();
    }
    fijar_entorno(h, env);
    preparar(h, esp, tib, pgdir, tlm);
    publicar_objetos(h);
    bucle(h);
}

/* --- Hooks of the generated dispatch (D-23, D-51) --------------------------------------- */

void gen_log_unknown(uint32_t id_dll, uint32_t ordinal)
{
    /* The loop already logged the VMCALL with its EIP (gen_dispatch_known). */
    (void)id_dll;
    (void)ordinal;
}

/* DosSleep(0) (Spec ST, D-191): gives up the rest of the time slice, without IPC. */
void gen_monitor_yield(void)
{
    seL4_Yield();
}

/*
 * Conversion monitor.tick_deadline (ST amendment E1; D-215): DosSleep(msec)
 * with msec > 0 waits with time.wait_until until the first point of the tick
 * grid strictly after now + msec. The clock is read once per request with
 * lib/clock, the same base as time.wait_until (D-190); a clock failure or an
 * overflow returns false, which the dispatch reports as an internal error
 * (kind = 5, D-92) instead of an early wakeup.
 */
bool gen_monitor_tick_deadline(uint32_t msec, gen_word_t *out)
{
    os_instant_t d;

    if (!tick_sleep_deadline(clock_now, msec, &d))
        return false;
    *out = os_instant_v(d);
    return true;
}

/*
 * Conversion monitor.sem_deadline (Spec SM; D-218, D-247): ulTimeout of
 * DosRequestMutexSem to an instant. 0 is SEM_IMMEDIATE_RETURN and 0xFFFFFFFF
 * is SEM_INDEFINITE_WAIT; any other value is the first instant of the clock not
 * before now + ms, with no rounding to the tick (not the rule of DosSleep). The
 * clock is read once per request with lib/clock. A clock failure or an overflow
 * returns false, which the dispatch reports as an internal error (D-92).
 */
bool gen_monitor_sem_deadline(uint32_t ms, gen_word_t *out)
{
    os_instant_t d;

    if (ms == 0u) {
        *out = 0;
        return true;
    }
    if (ms == 0xFFFFFFFFu) {
        *out = UINT64_MAX;
        return true;
    }
    if (!sem_wait_deadline(clock_now, ms, &d))
        return false;
    *out = os_instant_v(d);
    return true;
}

/* lib/os2name and the map share the reasons, in the same order (modelo.py). */
_Static_assert(OS2NAME_OK == GEN_MONITOR_FILE_NAME_OK, "os2name");
_Static_assert(OS2NAME_VACIO == GEN_MONITOR_FILE_NAME_VACIO, "os2name");
_Static_assert(OS2NAME_UNIDAD == GEN_MONITOR_FILE_NAME_UNIDAD, "os2name");
_Static_assert(OS2NAME_RUTA == GEN_MONITOR_FILE_NAME_RUTA, "os2name");
_Static_assert(OS2NAME_COMODIN == GEN_MONITOR_FILE_NAME_COMODIN, "os2name");
_Static_assert(OS2NAME_CARACTER == GEN_MONITOR_FILE_NAME_CARACTER, "os2name");
_Static_assert(OS2NAME_LARGO == GEN_MONITOR_FILE_NAME_LARGO, "os2name");
_Static_assert(OS2NAME_DIRECTORIO == GEN_MONITOR_FILE_NAME_DIRECTORIO, "os2name");
_Static_assert(OS2NAME_FALLA == GEN_MONITOR_FILE_NAME_FALLA, "os2name");

/* A value outside the reasons: the dispatch reports it as an internal error. */
#define FILE_NAME_INTERNAL 0xFFFFu

/*
 * Conversion monitor.file_name (Spec S12, R4; D-116; since Spec H10, H10b,
 * D-344, 1): pszFileName of DosOpen read from the guest with lib/os2name,
 * then resolved by os2 against the drives of the process (os2proc.resolve)
 * to the neutral path of files, at most cap bytes. A failure of the call is
 * an internal error.
 */
uint32_t gen_monitor_file_name(uint32_t addr, uint8_t *buf, uint32_t cap, uint32_t *len)
{
    char nombre[OS2NAME_CCHMAXPATH];
    uint32_t largo = 0, motivo = FILE_NAME_INTERNAL;
    enum os2name_motivo m = os2name_read_raw(gen_guest_read, addr, nombre, &largo);

    if (m != OS2NAME_OK)
        return (uint32_t)m;
    *len = 0;
    if (gen_os2proc_resolve(0u, nombre, largo, &motivo, buf, cap, len) != 0)
        return FILE_NAME_INTERNAL;
    return motivo;
}

_Static_assert(OS2BLOQUE_OK == GEN_MONITOR_EXEC_BLOCK_OK, "os2bloque");
_Static_assert(OS2BLOQUE_LARGO == GEN_MONITOR_EXEC_BLOCK_LARGO, "os2bloque");
_Static_assert(OS2BLOQUE_FALLA == GEN_MONITOR_EXEC_BLOCK_FALLA, "os2bloque");

/*
 * Conversion monitor.exec_block (Spec H7, R2; D-290, D-291): pName, pArg and
 * pEnv of DosExecPgm, and the current environment of the process, into the
 * block of the Spec H7, written into the window of the call (buf) with
 * lib/os2bloque, page by page and never past cap (the window, 16 KB).
 */
uint32_t gen_monitor_exec_block(uint32_t addr, uint32_t addr2, uint32_t addr3, uint8_t *buf, uint32_t cap,
                                uint32_t *len)
{
    uint32_t padre = __atomic_load_n(&entorno_proceso, __ATOMIC_ACQUIRE);

    return (uint32_t)os2bloque_armar(gen_guest_read, addr, addr2, addr3, padre, buf, cap, len);
}

/*
 * Conversion monitor.open_mode (Spec H7, R1; D-281): fsOpenMode of DosOpen,
 * already checked by its bits table, to the neutral mode of objref.open.
 */
bool gen_monitor_open_mode(uint32_t fs_open_mode, gen_word_t *out)
{
    *out = os2name_modo(fs_open_mode);
    return true;
}

/*
 * Conversion monitor.replace_refusal (Spec SG, R3; D-352, 12): ulAttribute of
 * DosOpen to refuse_attrs of objref.open.
 */
bool gen_monitor_replace_refusal(uint32_t attribute, gen_word_t *out)
{
    *out = os2name_replace_refusal(attribute);
    return true;
}

/*
 * Conversion monitor.dup_target (Spec H7, R3; D-287, 4): the target of
 * DosDupHandle, 0xFFFF and 0xFFFFFFFF ask for a new handle.
 */
bool gen_monitor_dup_target(uint32_t destino, gen_word_t *out)
{
    *out = os2name_destino_dup(destino);
    return true;
}

/*
 * Conversion monitor.pipe_size (Spec H7, R4; D-295, 5): cb of DosCreatePipe
 * to the capacity in bytes (lib/os2name).
 */
bool gen_monitor_pipe_size(uint32_t cb, gen_word_t *out)
{
    *out = os2name_tam_pipe(cb);
    return true;
}

void gen_log_late_fault(uint32_t id_dll, uint32_t ordinal)
{
    hex("monitor: falla tardía dll=", id_dll);
    hex(" ordinal=", ordinal);
    kal42_puts("\n");
}

/*
 * Invalid pointer of an API with on_bad_pointer = "exception" (D-172): report
 * it as kind 1 with vector 14, (dll << 16) | ordinal in error and the bad
 * address, and never return to the guest; the server ends the process with
 * motivo=excepcion (until D-105 there are no exception handlers). Called from
 * gen_dispatch, that is, from vmcall() of the current thread.
 */
uint32_t gen_raise_exception(uint32_t id_dll, uint32_t ordinal, uint32_t addr, uint32_t escribe, uint32_t selofs)
{
    struct hilo *h = &hilos[kal42_tid()];
    struct cs16_cs c = leer_cs(h);
    struct cs16_linea l;
    uint32_t acceso = escribe ? GEN_OS2PROC_ACCESS_WRITE : GEN_OS2PROC_ACCESS_READ, lineal = 0;

    /*
     * Spec H7b, R2 (D-279, 2; D-302): a 16:16 pointer. gen_monitor_ptr16, the
     * only reader of the LDT (D-279, 1), says if its selector has a readable
     * descriptor: none is XCPT_SPACE_ACCESS with the selector; one is a limit
     * or a write that it does not allow [PROV for VIOCALLS and KBDCALLS].
     */
    if (selofs != 0) {
        if (gen_monitor_ptr16(selofs, 0, &lineal) == 0) {
            acceso = GEN_OS2PROC_ACCESS_SPACE;
            addr = selofs >> 16;
        } else {
            acceso = GEN_OS2PROC_ACCESS_LIMIT;
        }
    }
    cs16_linea_puntero(&l, id_dll, ordinal, addr, &c);
    escribir(&l);
    entregar(h, cs16_lineal(&c), KIND_EXCEPCION, VECTOR_PF, id_dll << 16 | ordinal, addr, acceso);
    h->contexto = 1;   /* vmcall() neither writes EAX nor advances EIP: the vCPU is at DOS_XCPT_ENTRY */
    return 0;
}

/*
 * INTERNAL, an undeclared status or a malformed reply from a core service
 * (D-128): report it as kind 5 with the status in vector and (dll << 16) |
 * ordinal in error, and never return to the guest. Called from gen_dispatch,
 * that is, from vmcall() of the current thread.
 */
uint32_t gen_internal_error(uint32_t id_dll, uint32_t ordinal, uint32_t status)
{
    struct hilo *h = &hilos[kal42_tid()];

    hex("monitor: error interno dll=", id_dll);
    hex(" ordinal=", ordinal);
    kal42_puts(" estado=");
    kal42_put_dec(status);
    kal42_puts("\n");
    informar(h, KIND_INTERNO, status, id_dll << 16 | ordinal, 0, 0);
}

/* --- monitor.context (Spec H7b, R1, implementation decision 2; D-297, D-299) ----------- */

#define ERROR_INVALID_PARAMETER_CTX 87u   /* APIRET of a rejection: private protocol with DOSCALLS */

/*
 * The descriptor of sel for contexto_construir. GDT: the one that gdt_llenar
 * wrote for this thread, computed with gdt_entrada and the tib of the calling
 * thread, without reading the window (rule A8.1). LDT (TI = 1): none, so the
 * selector is rejected before any descriptor is read [PROV, decision of
 * 1 December 2026: ldt_leer keeps one reader, gen_monitor_ptr16 (D-279, 1;
 * rule A8.2); R2 decides with the contexts of 16-bit code].
 */
static uint64_t descriptor_de(void *arg, uint32_t sel)
{
    const struct hilo *h = arg;
    uint32_t indice = sel >> 3;

    if (sel & 4u)
        return 0;
    if (indice * 8u + 7u > GDT_LIMITE)
        return 0;
    return gdt_entrada(indice, h->tib);
}

static void leer_estado(struct hilo *h, struct ctx_estado *e)
{
    unsigned s;

    e->eax = (uint32_t)h->regs.eax;
    e->ebx = (uint32_t)h->regs.ebx;
    e->ecx = (uint32_t)h->regs.ecx;
    e->edx = (uint32_t)h->regs.edx;
    e->esi = (uint32_t)h->regs.esi;
    e->edi = (uint32_t)h->regs.edi;
    e->ebp = (uint32_t)h->regs.ebp;
    e->eip = h->eip;
    e->esp = leer_vmcs(h, VMCS_RSP);
    e->eflags = leer_vmcs(h, VMCS_RFLAGS);
    for (s = 0; s < CTX_NSEG; s++) {
        e->seg[s].sel = leer_vmcs(h, VMCS_ES_SELECTOR + 2u * s);
        e->seg[s].base = leer_vmcs(h, VMCS_ES_BASE + 2u * s);
        e->seg[s].limite = leer_vmcs(h, VMCS_ES_LIMIT + 2u * s);
        e->seg[s].ar = leer_vmcs(h, VMCS_ES_ACCESS + 2u * s);
    }
}

static void escribir_vmcs(struct hilo *h, uint32_t campo, uint64_t valor)
{
    seL4_X86_VCPU_WriteVMCS_t r = seL4_X86_VCPU_WriteVMCS(h->vcpu, campo, valor);

    if (r.error != seL4_NoError)
        interno(h, "WriteVMCS contexto", r.error, campo);
}

/* (d) Applies the state that contexto_construir built and validated whole. */
static void aplicar_estado(struct hilo *h, const struct ctx_estado *a, const struct ctx_estado *n)
{
    unsigned s;

    for (s = 0; s < CTX_NSEG; s++) {
        if (n->seg[s].sel == a->seg[s].sel && n->seg[s].base == a->seg[s].base &&
            n->seg[s].limite == a->seg[s].limite && n->seg[s].ar == a->seg[s].ar)
            continue;
        escribir_vmcs(h, VMCS_ES_SELECTOR + 2u * s, n->seg[s].sel);
        escribir_vmcs(h, VMCS_ES_BASE + 2u * s, n->seg[s].base);
        escribir_vmcs(h, VMCS_ES_LIMIT + 2u * s, n->seg[s].limite);
        escribir_vmcs(h, VMCS_ES_ACCESS + 2u * s, n->seg[s].ar);
    }
    escribir_vmcs(h, VMCS_RSP, n->esp);
    escribir_vmcs(h, VMCS_RFLAGS, n->eflags);
    h->regs.eax = n->eax;
    h->regs.ebx = n->ebx;
    h->regs.ecx = n->ecx;
    h->regs.edx = n->edx;
    h->regs.esi = n->esi;
    h->regs.edi = n->edi;
    h->regs.ebp = n->ebp;
    escribir_registros(h);
    h->eip = n->eip;
}

/*
 * Loads the CONTEXTRECORD at pctx into the vCPU of the calling thread: (a)
 * reads it whole with gen_guest_read (D-86, D-94), (b) and (c)
 * contexto_construir validates what ContextFlags asks for and builds the
 * state, (d) it is applied only if everything passed. A rejection (an
 * unreadable record or an invalid selector) is the only reason to refuse:
 * the vCPU does not change, a line is logged and DOSCALLS ends the process
 * [PROV, D-299]. Only registers of the calling thread, never a state of a
 * higher privilege (decision 2, point 8). Called from gen_dispatch, that is,
 * from vmcall() of the current thread.
 */
static uint32_t cargar_contexto(uint32_t pctx)
{
    struct hilo *h = &hilos[kal42_tid()];
    uint8_t r[CTX_TAM];
    struct ctx_estado actual, nuevo;
    int res;

    if (gen_guest_read(pctx, r, CTX_TAM) != 0) {
        hex("monitor: contexto rechazado motivo=ilegible dir=", pctx);
        kal42_puts("\n");
        return ERROR_INVALID_PARAMETER_CTX;
    }
    leer_estado(h, &actual);
    res = contexto_construir(r, &actual, descriptor_de, h, &nuevo);
    if (res != CTX_OK) {
        kal42_puts("monitor: contexto rechazado motivo=selector seg=");
        kal42_puts(contexto_nombre_seg(res - CTX_RECHAZO));
        kal42_puts("\n");
        return ERROR_INVALID_PARAMETER_CTX;
    }
    aplicar_estado(h, &actual, &nuevo);
    h->contexto = 1;
    return 0;
}

uint32_t gen_monitor_context(uint32_t pctx)
{
    return cargar_contexto(pctx);
}

/*
 * monitor.signal_return (Spec H10, H10d, rule 5): the return of a handler of
 * signal. The context is loaded first, as monitor.context; only then os2 is
 * told, so a signal that becomes eligible at the return finds the program
 * state already in the vCPU, and its notification is attended at the next
 * VM entry, at depth 1. A rejected context does not tell os2: DOSCALLS ends
 * the process (D-299).
 */
uint32_t gen_monitor_signal_return(uint32_t pctx, uint32_t signal)
{
    uint32_t r = cargar_contexto(pctx), st;

    if (r != 0)
        return r;
    st = gen_os2proc_signal_return(signal);
    if (st != 0)
        interno(&hilos[kal42_tid()], "os2proc.signal_return", (int)st, signal);
    return 0;
}

/* --- Delivery of an exception (Spec H7b, R2; D-297, D-299) ----------------------------- */

_Static_assert(MARCO_ENTREGAR == GEN_OS2PROC_ACTION_DELIVER && MARCO_TERMINAR == GEN_OS2PROC_ACTION_TERMINATE,
               "the actions of marco.h are those of the IDL");

#define LIMITE_ENTRADA PAG_GDT_REGION   /* DOS_XCPT_ENTRY is below the system region (D-205) [PROPIA] */

static void poner_dato(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)v;
    p[1] = (uint8_t)(v >> 8);
    p[2] = (uint8_t)(v >> 16);
    p[3] = (uint8_t)(v >> 24);
}

static const char *motivo_marco(int m)
{
    switch (m) {
    case MARCO_SS_INUTILIZABLE: return "ss";
    case MARCO_SP_CORTO: return "sp";
    case MARCO_LIMITE: return "limite";
    case MARCO_4G: return "4g";
    case MARCO_MEMORIA: return "memoria";
    default: return "?";
    }
}

/*
 * Reports a fault of the guest with os2proc.exception and applies the reply
 * (D-297; section 7 of the spec):
 *   - a seL4 error of the report is logged and the thread does not return,
 *     without a second report (D-58);
 *   - a malformed reply is reported once as an internal error (kind 5, D-92);
 *   - ACTION_TERMINATE: the thread does not return;
 *   - ACTION_DELIVER: the frame (marco.h) below SS:SP of the fault, checked
 *     with marco_ubicar and written whole with gen_guest_write (D-86, D-94);
 *     if it cannot be written, one report of kind 7 with the number [PROV,
 *     D-299] and the thread does not return, with the vCPU unchanged. Else the
 *     vCPU enters DOS_XCPT_ENTRY with ESP = the frame, DF unchanged [OBS PILA]
 *     and TF clear [PROPIA]; a fault in code that is not the flat one (16-bit)
 *     runs the handler with the flat CS, SS, DS and ES of the GDT and FS = the
 *     TIB of the thread; a flat fault keeps its segments [OBS PILA].
 * At most two IPC per fault (D-297, 3). Returns only after a delivery.
 */
static void entrar_marco(struct hilo *h, uint32_t eip_lineal, uint32_t number, uint32_t nparam, uint32_t info0,
                         uint32_t info1, uint32_t entry, uint32_t addr);

static void entregar(struct hilo *h, uint32_t eip_lineal, uint32_t kind, uint32_t vector, uint32_t error,
                     uint32_t addr, uint32_t acceso)
{
    uint32_t insn = 0, pexchain = 0, action = 0, number = 0, nparam = 0, info0 = 0, info1 = 0, entry = 0, st;
    uint8_t datos[GEN_OS2PROC_DATOS_LEN];

    if (gen_guest_read(eip_lineal, &insn, sizeof insn) != 0)
        insn = 0;
    if (gen_guest_read(h->tib, &pexchain, sizeof pexchain) != 0)
        pexchain = 0;
    poner_dato(datos + GEN_OS2PROC_DATOS_INSN_OFF, insn);
    poner_dato(datos + GEN_OS2PROC_DATOS_ACCESO_OFF, acceso);
    poner_dato(datos + GEN_OS2PROC_DATOS_PEXCHAIN_OFF, pexchain);
    st = gen_os2proc_exception(kind, vector, error, eip_lineal, addr, (uint32_t)h->regs.eax, (uint32_t)h->regs.ebx,
                               leer_vmcs(h, VMCS_RSP), datos, sizeof datos, &action, &number, &nparam, &info0, &info1,
                               &entry);
    if (st != 0) {
        kal42_puts("monitor: informe de excepción falló estado=");
        kal42_put_dec(st);
        kal42_puts("\n");
        esperar_siempre();
    }
    if (!marco_respuesta_valida(action, number, nparam, entry, LIMITE_ENTRADA)) {
        hex("monitor: respuesta de excepción mal formada accion=", action);
        hex(" numero=", number);
        hex(" nparam=", nparam);
        hex(" entrada=", entry);
        kal42_puts("\n");
        informar_en(h, eip_lineal, KIND_INTERNO, action, number, entry, 0);
    }
    if (action == GEN_OS2PROC_ACTION_TERMINATE)
        esperar_siempre();
    entrar_marco(h, eip_lineal, number, nparam, info0, info1, entry, addr);
}

/*
 * The frame (marco.h) below SS:SP of the program, checked with marco_ubicar
 * and written whole with gen_guest_write (D-86, D-94); if it cannot be
 * written, one report of kind 7 with the number [PROV, D-299] and the thread
 * does not return, with the vCPU unchanged. Else the vCPU enters entry with
 * ESP = the frame, DF unchanged [OBS PILA], TF clear [PROPIA] and RF as it is
 * (D-349, 3); code that is not the flat one (16-bit) runs the handler with the
 * flat CS, SS, DS and ES of the GDT and FS = the TIB of the thread; flat code
 * keeps its segments [OBS PILA]. For an exception and, since Spec H10
 * (H10d), for a signal.
 */
static void entrar_marco(struct hilo *h, uint32_t eip_lineal, uint32_t number, uint32_t nparam, uint32_t info0,
                         uint32_t info1, uint32_t entry, uint32_t addr)
{
    struct ctx_estado act, nuevo;
    uint8_t buf[MARCO_TAM];
    uint32_t f = 0;
    int m;

    leer_estado(h, &act);
    m = marco_ubicar(&act.seg[CTX_SS], act.esp, MARCO_TAM, &f);
    if (m == MARCO_OK) {
        marco_llenar(buf, f, &act, eip_lineal, number, nparam, info0, info1);
        if (gen_guest_write(f, buf, MARCO_TAM) != 0)
            m = MARCO_MEMORIA;
    }
    if (m != MARCO_OK) {
        kal42_puts("monitor: marco invalido motivo=");
        kal42_puts(motivo_marco(m));
        hex(" ss_base=", act.seg[CTX_SS].base);
        hex(" esp=", act.esp);
        kal42_puts("\n");
        informar_en(h, eip_lineal, GEN_OS2PROC_KIND_INVALID_FRAME, number, 0, addr, 0);
    }
    nuevo = act;
    nuevo.eip = entry;
    nuevo.esp = f;
    nuevo.eflags &= ~EFL_TF;
    if (act.seg[CTX_CS].sel != SEL_CODIGO) {
        nuevo.seg[CTX_CS] = contexto_segmento(SEL_CODIGO, gdt_entrada(SEL_CODIGO >> 3, h->tib));
        nuevo.seg[CTX_DS] = nuevo.seg[CTX_ES] = contexto_segmento(SEL_DATOS, gdt_entrada(SEL_DATOS >> 3, h->tib));
        nuevo.seg[CTX_FS] = contexto_segmento(SEL_TIB, gdt_entrada(SEL_TIB >> 3, h->tib));
    }
    if (act.seg[CTX_SS].sel != SEL_DATOS)
        nuevo.seg[CTX_SS] = contexto_segmento(SEL_DATOS, gdt_entrada(SEL_DATOS >> 3, h->tib));
    aplicar_estado(h, &act, &nuevo);
}

#ifndef OS2_PRUEBA_COMPUERTA   /* the gate image keeps its own NOTIF (Spec H10, H10d, d1) */
/*
 * The exit with reason 7 that a notification asked for (Spec H10, H10d,
 * sections 1 and 4): the window is closed, and os2proc.signal_take says
 * whether there is a signal. Nothing: the guest goes on at the same
 * instruction, with its registers. A signal: the frame of XCPT_SIGNAL with
 * one parameter, the type, and ExceptionAddress = the linear EIP where the
 * program was, then DOS_SIGNAL_ENTRY. The monitor decides nothing: it only
 * delivers what os2 orders. A second signal that os2 made eligible inside
 * signal_take is attended at the next VM entry, after this frame (rule 4).
 */
static void senal(struct hilo *h)
{
    uint32_t deliver = 0, sig = 0, entry = 0, st;
    struct cs16_cs c;

    h->ppc &= ~(seL4_Word)PPC_VENTANA;
#ifdef OS2_PRUEBA_SENAL
    if (h->punto == 5u) {
        h->punto = 0;
        prueba_tecla(h, "P5");
    }
#endif
    st = gen_os2proc_signal_take(&deliver, &sig, &entry);
    if (st != 0)
        interno(h, "os2proc.signal_take", (int)st, 0);
    if (deliver == 0)
        return;
    if (deliver != 1 || !marco_respuesta_valida(MARCO_ENTREGAR, XCPT_SIGNAL, 1, entry, LIMITE_ENTRADA)) {
        hex("monitor: respuesta de senal mal formada deliver=", deliver);
        hex(" entrada=", entry);
        kal42_puts("\n");
        informar_en(h, h->eip, KIND_INTERNO, deliver, sig, entry, 0);
    }
    c = leer_cs(h);
    entrar_marco(h, cs16_lineal(&c), XCPT_SIGNAL, 1, sig, 0, entry, 0);
}
#endif

/* --- Hooks of the LDT (Spec H6b, R3; D-275, 9; rule A8.2) ------------------------------ */

/*
 * Conversion of a 16:16 pointer of a 16-bit entry (Spec H6b, section 5;
 * D-279, 1): its descriptor, read without the lock with ldt_leer, gives the
 * linear address and the bytes to the end of the segment.
 */
uint32_t gen_monitor_ptr16(uint32_t selofs, int escribe, uint32_t *lineal)
{
    return ldt_alcance(ldt_leer(&ldt, selofs >> 16), selofs & 0xFFFFu, escribe, lineal);
}

#define EXIT_THREAD 0u   /* fuentes.md, «DosExit»: action = 0 ends the thread */

#ifdef OS2_LDT_MEDIDA
/* Spec H6b, R3: the longest hold of the lock, logged after an object of 16 MB or more. */
static void medida_ldt(const char *op, uint32_t size, uint64_t ns)
{
    if (size < 0x1000000u)
        return;
    kal42_puts("monitor: ldt cerrojo ");
    kal42_puts(op);
    kal42_puts(" bytes=");
    kal42_put_dec(size);
    kal42_puts(" ns=");
    kal42_put_dec(ns);
    kal42_puts("\n");
}
#endif

void gen_monitor_ldt_alloc(uint32_t addr, uint32_t size, uint32_t flags)
{
    /* D-275 (1) and (3): only committed objects; data by PAG_WRITE, also with PAG_EXECUTE. */
    if (!(flags & PAG_COMMIT))
        return;
    ldt_publicar(&ldt, addr, size, (flags & PAG_WRITE) ? LDT_DATOS : LDT_LECTURA);
#ifdef OS2_LDT_MEDIDA
    medida_ldt("publicar", size, ldt.max_publicar);
#endif
}

void gen_monitor_ldt_free(uint32_t addr, uint32_t size)
{
    ldt_retirar(&ldt, addr, size);
#ifdef OS2_LDT_MEDIDA
    medida_ldt("retirar", size, ldt.max_retirar);
#endif
}

void gen_monitor_ldt_exit(uint32_t action)
{
    if (action == EXIT_THREAD)
        ldt_retirar_hilo(&ldt, kal42_tid());
}

/* --- Entries --------------------------------------------------------------------------- */

void kal42_thread_main(uint32_t tid)
{
    hilo(tid);
}

int main(void)
{
    /* Thread 1 sets up the route cache before any other thread exists. */
    objclient_init(rutas, GEN_MAX_HANDLES, gen_objects_query);
#ifdef OS2_PRUEBA_EPOCA
    guestmem_prueba(PRUEBA_VENTANA);
#endif
    hilo(kal42_tid());
}
