/*
 * Personalidad de prueba de la imagen S5 (Spec S5, "Pruebas"). Tras
 * task.ready recorre la secuencia de creación y terminación de la
 * personalidad (task y memctl) con s5probe y termina con «S5 OK <config>» o
 * «S5 FALLA <paso> <valor>» en COM2.
 *
 * En A no hay VT-x: task.create(1, …) y memctl.proc_create(1) dan 87. En B,
 * cycle(10) comprueba además que memctl.stats y task.stats no cambian entre
 * la primera vuelta y la última (sin fugas).
 */

#include <sel4/sel4.h>

#include "flags.h"
#include "gen_cspace.h"
#include "gen_errors.h"
#include "gen_memctl_client.h"
#include "gen_task_client.h"
#include "os2sel4_boot.h"
#include "s5.h"

#ifdef CONFIG_VTX
#define CON_VTX 1
#else
#define CON_VTX 0   /* configuración A */
#endif

#define VUELTAS 10
#define PRIO_PROBE 100
#define IMAGEN "s5probe"

static void falla(const char *paso, uint64_t valor) __attribute__((noreturn));
static void falla(const char *paso, uint64_t valor)
{
    os2sel4_puts("S5 FALLA ");
    os2sel4_puts(paso);
    os2sel4_puts(" ");
    os2sel4_put_hex(valor);
    os2sel4_puts("\n");
    os2sel4_halt();
}

/* La llamada debe devolver esperado. */
static void exigir(const char *paso, uint32_t st, uint32_t esperado)
{
    if (st != esperado)
        falla(paso, st);
}

/* Espera el aviso de fallo de la root task (bit 0 de la notificación ligada). */
static void esperar_fallo(void)
{
    seL4_Word bits = 0;

    while (!(bits & OS2SEL4_NOTIFY_FAULT))
        seL4_Wait(GEN_SLOT_NOTIFY(0), &bits);
}

struct contadores {
    uint32_t libres, usados, procs;   /* memctl.stats */
    uint32_t ut_lo, ut_hi, tareas;    /* task.stats */
};

static void contar(struct contadores *c)
{
    exigir("memctl.stats", gen_memctl_stats(&c->libres, &c->usados, &c->procs), 0);
    exigir("task.stats", gen_task_stats(&c->ut_lo, &c->ut_hi, &c->tareas), 0);
}

/* Una vuelta del ciclo de la personalidad con s5probe. */
static void vuelta(void)
{
    uint32_t pid = 0, off = 0, i;
    uint32_t fpid = 0, ftid = 0, ftipo = 0, ip_lo, ip_hi, dir_lo = 0, dir_hi = 0;
    volatile uint32_t *v;

    exigir("task.create", gen_task_create(GEN_KIND_OS2, IMAGEN, sizeof IMAGEN - 1, &pid), 0);
    exigir("memctl.proc_create", gen_memctl_proc_create(pid), 0);
    exigir("memctl.proc_create repetido", gen_memctl_proc_create(pid), ERROR_INVALID_PARAMETER);
    exigir("memctl.map", gen_memctl_map(pid, S5_OBJ_DIR, S5_OBJ_SIZE, PAG_READ | PAG_WRITE), 0);
    exigir("memctl.load_map", gen_memctl_load_map(pid, S5_OBJ_DIR, S5_OBJ_SIZE, &off), 0);
    if (off % 0x1000 != 0 || off + S5_OBJ_SIZE > (1u << GEN_LOAD_WINDOW_BITS))
        falla("offset de load_map", off);
    v = (volatile uint32_t *)(OS2SEL4_LOAD_WINDOW + off);
    for (i = 0; i < S5_OBJ_SIZE / 4; i++) {
        if (v[i] != 0)
            falla("objeto en cero", i);
        v[i] = S5_PATRON(i);
    }
    exigir("memctl.load_unmap", gen_memctl_load_unmap(pid), 0);
    exigir("task.create_thread", gen_task_create_thread(pid, 1, PRIO_PROBE), 0);
    exigir("task.start_thread", gen_task_start_thread(pid, 1), 0);
    esperar_fallo();
    exigir("task.fault_info", gen_task_fault_info(&fpid, &ftid, &ftipo, &ip_lo, &ip_hi, &dir_lo, &dir_hi), 0);
    if (fpid != pid || ftid != 1 || ftipo != seL4_Fault_VMFault)
        falla("fallo de s5probe", (uint64_t)fpid << 32 | ftipo);
    if (((uint64_t)dir_hi << 32 | dir_lo) != OS2SEL4_GUEST_WINDOW)
        falla("dirección del fallo", (uint64_t)dir_hi << 32 | dir_lo);
    exigir("task.quiesce", gen_task_quiesce(pid), 0);
    exigir("memctl.proc_destroy", gen_memctl_proc_destroy(pid), 0);
    exigir("task.destroy", gen_task_destroy(pid), 0);
    exigir("memctl.load_unmap sin estado", gen_memctl_load_unmap(pid), ERROR_INVALID_PARAMETER);
}

static void iguales(const struct contadores *a, const struct contadores *b)
{
    if (a->libres != b->libres || a->usados != b->usados || a->procs != b->procs)
        falla("fuga en memctl.stats", (uint64_t)a->libres << 32 | b->libres);
    if (a->ut_lo != b->ut_lo || a->ut_hi != b->ut_hi || a->tareas != b->tareas)
        falla("fuga en task.stats", (uint64_t)a->ut_lo << 32 | b->ut_lo);
}

int main(void)
{
    struct contadores inicio, primera, ultima;
    uint32_t pid = 0, i;

    gen_task_ready();
    contar(&inicio);
    if (inicio.usados != 0 || inicio.procs != 0 || inicio.libres == 0)
        falla("memctl.stats al arrancar", (uint64_t)inicio.usados << 32 | inicio.procs);
    if (CON_VTX) {
        for (i = 0; i < VUELTAS; i++) {
            vuelta();
            if (i == 0)
                contar(&primera);
        }
        contar(&ultima);
        iguales(&primera, &ultima);
        if (ultima.usados != 0 || ultima.procs != 0)
            falla("memctl.stats al terminar", (uint64_t)ultima.usados << 32 | ultima.procs);
    } else {
        exigir("task.create en A", gen_task_create(GEN_KIND_OS2, IMAGEN, sizeof IMAGEN - 1, &pid),
               ERROR_INVALID_PARAMETER);
        exigir("memctl.proc_create en A", gen_memctl_proc_create(1), ERROR_INVALID_PARAMETER);
    }
    os2sel4_puts("S5 OK " OS2SEL4_CONFIG "\n");
    os2sel4_halt();
}
