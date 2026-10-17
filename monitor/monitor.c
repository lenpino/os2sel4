/*
 * Monitor VT-x (Spec S4; D-11, D-13, D-18, D-21 a D-23, D-58, D-75, D-87 a
 * D-95). Corre en cada tarea OS/2 y en cada uno de sus hilos: pide a la
 * personalidad el estado inicial (process.thread_start), escribe la GDT por
 * la ventana host y el VMCS con la cap de su vCPU, y alterna entre invitado y
 * monitor con seL4_VMEnter. Cada VMCALL se despacha con la tabla generada
 * (D-23); las excepciones y las salidas no previstas se informan con
 * process.exception y el hilo no vuelve al invitado.
 *
 * S8 amendment (R7): the personality service is os2proc; handle-routed APIs
 * go through the route cache of lib/objclient/ (D-123); an INTERNAL status,
 * an undeclared status or a malformed reply from a core service is reported
 * with os2proc.exception, kind = 5, and the thread does not resume (D-92,
 * D-128).
 *
 * Módulos: gdt.c (D-88), vmcs.c (D-87), salidas.c (D-89, D-91) y
 * lib/guestmem (D-86, D-94). Los registros en COM2 empiezan por «monitor: ».
 */

#include <sel4/sel4.h>
#include <sel4/arch/vmenter.h>

#include "gdt.h"
#include "gen_cspace.h"
#include "gen_dispatch.h"
#include "gen_errors.h"
#include "gen_objects_client.h"
#include "gen_os2proc_client.h"
#include "objclient.h"
#include "os2sel4_boot.h"
#include "salidas.h"
#include "vmcs.h"

/* Estado del hilo en el monitor. */
struct hilo {
    uint32_t tid;
    seL4_CPtr vcpu;                /* GEN_SLOT_VCPU(tid) (D-95) */
    struct gen_caller yo;          /* {1, pid, tid} */
    uint32_t eip;
    seL4_Word ppc;                 /* controles primarios, como los devuelve seL4 */
    seL4_VCPUContext regs;
    struct vmcs_campo vmcs[VMCS_NCAMPOS];
    unsigned n_vmcs;
};

static void hex(const char *antes, uint64_t v)
{
    os2sel4_puts(antes);
    os2sel4_put_hex(v);
}

/* El hilo no vuelve al invitado: espera para siempre en su notificación (D-90). */
static void esperar_siempre(void) __attribute__((noreturn));
static void esperar_siempre(void)
{
    os2sel4_halt();
}

static void informar(struct hilo *h, uint32_t kind, uint32_t vector, uint32_t error, uint32_t addr, uint32_t esp)
    __attribute__((noreturn));
static void informar(struct hilo *h, uint32_t kind, uint32_t vector, uint32_t error, uint32_t addr, uint32_t esp)
{
    gen_os2proc_exception(kind, vector, error, h->eip, addr, (uint32_t)h->regs.eax, (uint32_t)h->regs.ebx, esp);
    esperar_siempre();
}

/* Error de invocación del vCPU (decisión 4 de S4): kind 5 con el error de seL4 y el campo. */
static void interno(struct hilo *h, const char *donde, int err, uint32_t campo) __attribute__((noreturn));
static void interno(struct hilo *h, const char *donde, int err, uint32_t campo)
{
    os2sel4_puts("monitor: error de seL4 ");
    os2sel4_put_dec((uint64_t)err);
    os2sel4_puts(" en ");
    os2sel4_puts(donde);
    hex(" campo=", campo);
    os2sel4_puts("\n");
    informar(h, KIND_INTERNO, (uint32_t)err, campo, 0, 0);
}

static uint32_t leer_vmcs(struct hilo *h, uint32_t campo)
{
    seL4_X86_VCPU_ReadVMCS_t r = seL4_X86_VCPU_ReadVMCS(h->vcpu, campo);

    if (r.error != seL4_NoError)
        interno(h, "ReadVMCS", r.error, campo);
    return (uint32_t)r.value;
}

static void escribir_registros(struct hilo *h)
{
    seL4_Error err = seL4_X86_VCPU_WriteRegisters(h->vcpu, &h->regs);

    if (err != seL4_NoError)
        interno(h, "WriteRegisters", err, 0);
}

/* --- Arranque (Spec S4, "Arranque de un hilo") ------------------------------------ */

static void preparar(struct hilo *h, uint32_t esp, uint32_t tib)
{
    uint64_t *gdt = (uint64_t *)(os2sel4_boot()->guest_window + gdt_base(h->tid));
    unsigned i;

    /* GDT de D-88 por la ventana host; en la EPT es de solo lectura (D-76). */
    gdt_llenar(gdt, tib);
    h->n_vmcs = vmcs_inicial(h->tid, h->eip, esp, tib, h->vmcs);
    for (i = 0; i < h->n_vmcs; i++) {
        seL4_X86_VCPU_WriteVMCS_t r = seL4_X86_VCPU_WriteVMCS(h->vcpu, h->vmcs[i].campo, h->vmcs[i].valor);

        if (r.error != seL4_NoError)
            interno(h, "WriteVMCS", r.error, h->vmcs[i].campo);
    }
    /* EAX a EDI y EBP en 0 (D-87). */
    h->regs = (seL4_VCPUContext){ 0 };
    escribir_registros(h);
    h->ppc = leer_vmcs(h, VMCS_PRIMARY_CONTROLS);
}

/*
 * La VM entry falló: VMfail (razón 0xFFFFFFFF) o estado del invitado inválido
 * (33). Se registran el error de la instrucción y el estado escrito en el VMCS.
 */
static void entrada_fallida(struct hilo *h, uint32_t razon, uint64_t calificacion) __attribute__((noreturn));
static void entrada_fallida(struct hilo *h, uint32_t razon, uint64_t calificacion)
{
    seL4_X86_VCPU_ReadVMCS_t e = seL4_X86_VCPU_ReadVMCS(h->vcpu, VMCS_INSTRUCTION_ERROR);
    unsigned i;

    hex("monitor: VM entry falló razón=", razon);
    hex(" calificación=", calificacion);
    os2sel4_puts(" VMX_DATA_INSTRUCTION_ERROR=");
    os2sel4_put_dec(e.error == seL4_NoError ? e.value : 0xFFFFFFFFu);
    os2sel4_puts("\n");
    for (i = 0; i < h->n_vmcs; i++) {
        seL4_X86_VCPU_ReadVMCS_t v = seL4_X86_VCPU_ReadVMCS(h->vcpu, h->vmcs[i].campo);

        hex("monitor: vmcs ", h->vmcs[i].campo);
        hex(" escrito=", h->vmcs[i].valor);
        if (v.error == seL4_NoError)
            hex(" leído=", v.value);
        os2sel4_puts("\n");
    }
    informar(h, KIND_OTRA, razon, (uint32_t)calificacion, 0, 0);
}

/* --- Bucle de salidas (D-89) --------------------------------------------------------- */

static void vmcall(struct hilo *h)
{
    uint32_t eax = (uint32_t)h->regs.eax;

    if (!gen_dispatch_known(eax)) {
        hex("monitor: VMCALL desconocido eax=", eax);
        hex(" eip=", h->eip);
        os2sel4_puts("\n");
    }
    h->regs.eax = gen_dispatch(&h->yo, eax, (uint32_t)h->regs.edx);
    escribir_registros(h);
    h->eip += LARGO_VMCALL;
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

static void bucle(struct hilo *h) __attribute__((noreturn));
static void bucle(struct hilo *h)
{
    for (;;) {
        struct salida s = { 0 };
        struct salida_res r;
        seL4_Word res, badge;

        seL4_SetMR(SEL4_VMENTER_CALL_EIP_MR, h->eip);
        seL4_SetMR(SEL4_VMENTER_CALL_CONTROL_PPC_MR, h->ppc);
        seL4_SetMR(SEL4_VMENTER_CALL_INTERRUPT_INFO_MR, 0);
        res = seL4_VMEnter(&badge);
        h->eip = (uint32_t)seL4_GetMR(SEL4_VMENTER_CALL_EIP_MR);
        h->ppc = seL4_GetMR(SEL4_VMENTER_CALL_CONTROL_PPC_MR);
        if (res != SEL4_VMENTER_RESULT_FAULT)
            continue;   /* notificación: se reentra sin cambios */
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
        if (s.razon == RAZON_VMFAIL || s.razon == RAZON_ENTRADA_INVALIDA)
            entrada_fallida(h, s.razon, s.calificacion);
        if (salida_es_excepcion(s.razon)) {
            s.info_int = leer_vmcs(h, VMCS_EXIT_INTERRUPT_INFO);
            s.error_int = leer_vmcs(h, VMCS_EXIT_INTERRUPT_ERROR);
        }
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
        case ACCION_EXCEPCION:
            if (r.selector) {
                /* D-21: selector desconocido; el módulo y el offset llegan con S6b. */
                hex("monitor: selector ", r.error);
                hex(" eip=", h->eip);
                os2sel4_puts("\n");
            }
            informar(h, r.kind, r.vector, r.error, r.addr, leer_vmcs(h, VMCS_RSP));
        }
    }
}

/* Per-thread state, indexed by tid; gen_internal_error finds the caller here. */
static struct hilo hilos[GEN_MAX_THREADS];

/* Route cache shared by the threads of the process (D-123). */
static struct objclient_ent rutas[GEN_MAX_HANDLES];

static void hilo(uint32_t tid) __attribute__((noreturn));
static void hilo(uint32_t tid)
{
    struct hilo *h = &hilos[tid];
    uint32_t esp = 0, tib = 0, st;

    h->tid = tid;
    h->vcpu = GEN_SLOT_VCPU(tid);
    h->yo = (struct gen_caller){ GEN_KIND_OS2, os2sel4_boot()->pid, tid };
    st = gen_os2proc_thread_start(&h->eip, &esp, &tib);
    if (st != 0) {
        os2sel4_puts("monitor: os2proc.thread_start devolvió ");
        os2sel4_put_dec(st);
        os2sel4_puts("\n");
        esperar_siempre();
    }
    preparar(h, esp, tib);
    bucle(h);
}

/* --- Ganchos del despacho generado (D-23, D-51) ----------------------------------------- */

void gen_log_unknown(uint32_t id_dll, uint32_t ordinal)
{
    /* El bucle ya registró la VMCALL con su EIP (gen_dispatch_known). */
    (void)id_dll;
    (void)ordinal;
}

void gen_log_late_fault(uint32_t id_dll, uint32_t ordinal)
{
    hex("monitor: falla tardía dll=", id_dll);
    hex(" ordinal=", ordinal);
    os2sel4_puts("\n");
}

uint32_t gen_raise_exception(uint32_t id_dll, uint32_t ordinal, uint32_t addr)
{
    /* En el MVP ninguna API usa on_bad_pointer = "exception" (D-51). */
    hex("monitor: excepción de puntero sin implementar dll=", id_dll);
    hex(" ordinal=", ordinal);
    hex(" addr=", addr);
    os2sel4_puts("\n");
    return ERROR_INVALID_ADDRESS;
}

/*
 * INTERNAL, an undeclared status or a malformed reply from a core service
 * (D-128): report it as kind 5 with the status in vector and (dll << 16) |
 * ordinal in error, and never return to the guest. Called from gen_dispatch,
 * that is, from vmcall() of the current thread.
 */
uint32_t gen_internal_error(uint32_t id_dll, uint32_t ordinal, uint32_t status)
{
    struct hilo *h = &hilos[os2sel4_tid()];

    hex("monitor: error interno dll=", id_dll);
    hex(" ordinal=", ordinal);
    os2sel4_puts(" estado=");
    os2sel4_put_dec(status);
    os2sel4_puts("\n");
    informar(h, KIND_INTERNO, status, id_dll << 16 | ordinal, 0, 0);
}

/* --- Entradas -------------------------------------------------------------------------- */

void os2sel4_thread_main(uint32_t tid)
{
    hilo(tid);
}

int main(void)
{
    /* Thread 1 sets up the route cache before any other thread exists. */
    objclient_init(rutas, GEN_MAX_HANDLES, gen_objects_query);
    hilo(os2sel4_tid());
}
