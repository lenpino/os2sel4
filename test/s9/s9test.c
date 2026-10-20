/*
 * Native parent of the S9 image (Spec S9, R5; D-197, D-200), launched by proc
 * as a boot process. It names itself as parent with the procid of its boot
 * page. In every round it creates children with proc.create and collects
 * them with proc.wait:
 *   exit       s9hijo ends with proc.exit(42): wait answers EXIT and 42;
 *   falla      s9falla faults: wait answers FAULT and the fault type (5);
 *   inmediato  s9hijo again, waited for only once it is EXITED (proc.query):
 *              wait answers at once and a second wait gives NOT_FOUND;
 *   cancel     s9cancela asks s9srv to cancel the wait of this thread:
 *              wait answers INTERRUPTED, and a new wait collects its exit(7).
 * After the first round and at the end, the counters of s9srv (task.stats,
 * objects.stats and vmctl.stats) must match. Prints «S9 caso <n> OK» per case
 * and «S9 OK <config>», or «S9 FALLA <paso> <valor>».
 */

#include <sel4/sel4.h>

#include "gen_proc_client.h"
#include "gen_s9ctl_client.h"
#include "os2sel4_boot.h"

#define VUELTAS 3
#define KIND_NATIVO 2u
#define EXIT 0u            /* reasons of proc (D-197) */
#define FAULT 1u
#define EXITED 3u          /* state of proc.query */
#define VM_FAULT 5u        /* seL4_Fault_VMFault */
#define ESPERA_MAX 1000u   /* yields waiting for a child to end */

static void falla(const char *paso, uint64_t valor) __attribute__((noreturn));
static void falla(const char *paso, uint64_t valor)
{
    os2sel4_puts("S9 FALLA ");
    os2sel4_puts(paso);
    os2sel4_puts(" ");
    os2sel4_put_hex(valor);
    os2sel4_puts("\n");
    os2sel4_halt();
}

static void exigir(const char *paso, uint32_t st, uint32_t esperado)
{
    if (st != esperado)
        falla(paso, st);
}

static uint32_t largo(const char *s)
{
    uint32_t n = 0;

    while (s[n] != 0)
        n++;
    return n;
}

/* procid of this process, from its boot page (Spec S9): the parent of its children. */
static os_procid_t yo(void)
{
    return os_procid(os2sel4_boot()->procid);
}

static os_procid_t crear(const char *imagen)
{
    os_procid_t hijo = os_procid(0);

    exigir(imagen, gen_proc_create(KIND_NATIVO, imagen, largo(imagen), yo(), &hijo), OS_OK);
    return hijo;
}

static void esperar(const char *paso, os_procid_t hijo, uint32_t st, uint32_t motivo, uint32_t codigo)
{
    uint32_t r = 0xEE, c = 0xEE;

    exigir(paso, gen_proc_wait(hijo, &r, &c), st);
    if (st == OS_OK && (r != motivo || c != codigo))
        falla(paso, (uint64_t)r << 32 | c);
}

struct contadores {
    os_size_t ut;
    uint32_t tareas, handles, tablas, espacios;
    uint64_t usados;
};

static void medir(struct contadores *m)
{
    exigir("s9ctl.medir", gen_s9ctl_medir(&m->ut, &m->tareas, &m->handles, &m->tablas, &m->usados, &m->espacios),
           0);
}

static void caso(unsigned n, const char *nombre)
{
    os2sel4_puts("S9 caso ");
    os2sel4_put_dec(n);
    os2sel4_puts(" ");
    os2sel4_puts(nombre);
    os2sel4_puts(" OK\n");
}

/* One round of the four cases. */
static void vuelta(void)
{
    os_procid_t hijo, padre = os_procid(0);
    uint32_t estado = 0, r, c, i;

    hijo = crear("s9hijo");
    esperar("wait de s9hijo", hijo, OS_OK, EXIT, 42);
    caso(1, "exit");

    hijo = crear("s9falla");
    esperar("wait de s9falla", hijo, OS_OK, FAULT, VM_FAULT);
    caso(2, "falla");

    hijo = crear("s9hijo");
    for (i = 0; i < ESPERA_MAX && estado != EXITED; i++) {
        exigir("query de s9hijo", gen_proc_query(hijo, &estado, &padre, &r, &c), OS_OK);
        if (os_procid_v(padre) != os_procid_v(yo()))
            falla("padre de s9hijo", os_procid_v(padre));
        if (estado != EXITED)
            seL4_Yield();
    }
    if (estado != EXITED)
        falla("s9hijo no termina", estado);
    esperar("wait inmediato", hijo, OS_OK, EXIT, 42);
    esperar("wait repetido", hijo, OS_NOT_FOUND, 0, 0);
    caso(3, "inmediato");

    exigir("s9ctl.registrar", gen_s9ctl_registrar(yo(), os2sel4_tid()), 0);
    hijo = crear("s9cancela");
    esperar("wait cancelado", hijo, OS_INTERRUPTED, 0, 0);
    esperar("wait de s9cancela", hijo, OS_OK, EXIT, 7);
    caso(4, "cancel");
}

int main(void)
{
    struct contadores primera, ultima;
    os_procid_t hijo, q = os_procid(0);
    uint32_t i;

    if (os2sel4_boot()->version != OS2SEL4_BOOT_VERSION || os_procid_index(yo()) != os2sel4_boot()->pid)
        falla("procid de la página de arranque", os2sel4_boot()->procid);
    /* Only the parent may wait: this process has no parent. */
    esperar("wait sobre sí mismo", yo(), OS_ACCESS_DENIED, 0, 0);
    /* A native process may only give itself or 0 as parent (precision of D-197). */
    hijo = crear("s9hijo");
    exigir("parent ajeno", gen_proc_create(KIND_NATIVO, "s9hijo", 6, hijo, &q), OS_ACCESS_DENIED);
    esperar("wait del primer hijo", hijo, OS_OK, EXIT, 42);

    for (i = 0; i < VUELTAS; i++) {
        vuelta();
        if (i == 0)
            medir(&primera);
    }
    medir(&ultima);
    if (os_size_v(primera.ut) != os_size_v(ultima.ut) || primera.tareas != ultima.tareas)
        falla("fuga en task.stats", os_size_v(primera.ut) ^ os_size_v(ultima.ut));
    if (primera.handles != ultima.handles || primera.tablas != ultima.tablas)
        falla("fuga en objects.stats", (uint64_t)primera.handles << 32 | ultima.handles);
    if (primera.usados != ultima.usados || primera.espacios != ultima.espacios)
        falla("fuga en vmctl.stats", primera.usados << 32 | ultima.usados);
    if (ultima.tareas != 1)
        falla("procesos vivos al terminar", ultima.tareas);
    os2sel4_puts("S9 OK " OS2SEL4_CONFIG "\n");
    os2sel4_halt();
}
