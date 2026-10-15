/*
 * Personalidad de prueba de la imagen S4 (Spec S4, "Pruebas"; solo B). Para
 * cada caso crea una tarea OS/2 con el monitor, mapea código (0x10000, R|X),
 * bloque TIB (0x20000, R|W, tib_version = 20 en +0x10) y pila (0x30000,
 * R|W, ESP = 0x40000), escribe el código por la ventana de carga, arranca el
 * hilo 1 y atiende process (thread_start y exception) hasta recibir la
 * excepción. Comprueba los valores, responde y termina el proceso. Repite la
 * serie tres veces y compara memctl.stats y task.stats entre la primera y la
 * última (sin fugas). Imprime «S4 caso <n> OK» por caso y «S4 OK B», o
 * «S4 FALLA <caso> <motivo>».
 */

#include <sel4/sel4.h>

#include "flags.h"
#include "gen_cspace.h"
#include "gen_errors.h"
#include "gen_memctl_client.h"
#include "gen_process_demux.h"
#include "gen_task_client.h"
#include "os2sel4_boot.h"
#include "transport_sel4.h"

#define PRIO_MONITOR 100
#define IMAGEN "monitor"

#define DIR_CODIGO 0x10000u
#define DIR_TIB 0x20000u
#define DIR_PILA 0x30000u
#define TAM_PILA 0x10000u
#define ESP_INICIAL 0x40000u
#define TIB_VERSION 20u           /* D-40, en +0x10 del bloque */

/* Última excepción recibida (process.exception). */
static struct excepcion {
    int vista;
    struct gen_caller caller;
    uint32_t kind, vector, error, eip, addr, eax, ebx, esp;
} exc;

static uint32_t pid_actual;
static unsigned caso_actual;

static void falla(const char *motivo, uint64_t valor) __attribute__((noreturn));
static void falla(const char *motivo, uint64_t valor)
{
    os2sel4_puts("S4 FALLA ");
    os2sel4_put_dec(caso_actual);
    os2sel4_puts(" ");
    os2sel4_puts(motivo);
    os2sel4_puts(" ");
    os2sel4_put_hex(valor);
    os2sel4_puts("\n");
    os2sel4_halt();
}

static void exigir(const char *motivo, uint32_t st, uint32_t esperado)
{
    if (st != esperado)
        falla(motivo, st);
}

/* --- Servicio process (D-90) ------------------------------------------------------ */

uint32_t process_thread_start(const struct gen_caller *caller, uint32_t *eip, uint32_t *esp, uint32_t *tib)
{
    if (caller->kind != GEN_KIND_OS2)
        return ERROR_ACCESS_DENIED;
    if (caller->pid != pid_actual || caller->tid != 1)
        return ERROR_INVALID_PARAMETER;
    *eip = DIR_CODIGO;
    *esp = ESP_INICIAL;
    *tib = DIR_TIB;
    return 0;
}

uint32_t process_exception(const struct gen_caller *caller, uint32_t kind, uint32_t vector, uint32_t error,
                           uint32_t eip, uint32_t addr, uint32_t eax, uint32_t ebx, uint32_t esp)
{
    if (caller->kind != GEN_KIND_OS2)
        return ERROR_ACCESS_DENIED;
    exc = (struct excepcion){ 1, *caller, kind, vector, error, eip, addr, eax, ebx, esp };
    return 0;
}

void process_exit(const struct gen_caller *caller, uint32_t action, uint32_t result)
{
    (void)caller;
    (void)action;
    (void)result;
}

/*
 * Atiende el endpoint hasta que llega una process.exception. Un aviso de fallo
 * de la root task (el monitor falló en el host) termina la prueba.
 */
static void esperar_excepcion(void)
{
    exc.vista = 0;
    while (!exc.vista) {
        seL4_Word badge;
        seL4_MessageInfo_t info = seL4_Recv(GEN_SLOT_ENDPOINT, &badge);
        uint32_t kind = OS2SEL4_BADGE_KIND(badge);
        struct gen_caller caller;
        struct gen_msg req, rep;

        if (kind == 0) {
            uint32_t fpid = 0, ftid = 0, ftipo = 0, ip_lo = 0, ip_hi = 0, a_lo = 0, a_hi = 0;

            gen_task_fault_info(&fpid, &ftid, &ftipo, &ip_lo, &ip_hi, &a_lo, &a_hi);
            os2sel4_puts("S4 fallo del monitor tipo=");
            os2sel4_put_dec(ftipo);
            os2sel4_puts(" ip=");
            os2sel4_put_hex((uint64_t)ip_hi << 32 | ip_lo);
            os2sel4_puts(" dir=");
            os2sel4_put_hex((uint64_t)a_hi << 32 | a_lo);
            os2sel4_puts("\n");
            falla("fallo del monitor en el host", fpid);
        }
        caller.kind = kind;
        caller.pid = OS2SEL4_BADGE_PID(badge);
        caller.tid = OS2SEL4_BADGE_TID(badge);
        transport_decode(info, &req);
        if ((req.label >> 8) != 3)
            continue;   /* solo process; otro llamador queda sin respuesta */
        if (gen_process_demux(&caller, &req, &rep) == GEN_DEMUX_REPLY)
            seL4_Reply(transport_encode(&rep));
    }
}

/* --- Casos -------------------------------------------------------------------------- */

struct caso {
    const uint8_t *codigo;
    uint32_t largo;
    void (*verificar)(void);
    const uint8_t *datos;      /* opcional: bytes que se escriben en DIR_ARGS */
    uint32_t n_datos;
};

/* Argumentos de DosAllocMem del caso 8, en la pila (D-22: EDX = bloque). */
#define DIR_ARGS 0x3F000u
#define DIR_PPB (DIR_ARGS + 12)

static void excepcion(uint32_t kind, uint32_t vector)
{
    if (exc.kind != kind || exc.vector != vector)
        falla("kind y vector", (uint64_t)exc.kind << 32 | exc.vector);
}

/* Caso 1 (hito 3): mov eax, 0xFFFF0001 · vmcall · ud2. */
static const uint8_t codigo_1[] = { 0xB8, 0x01, 0x00, 0xFF, 0xFF, 0x0F, 0x01, 0xC1, 0x0F, 0x0B };

static void verificar_1(void)
{
    excepcion(1, 6);
    if (exc.eip != DIR_CODIGO + 8)
        falla("eip", exc.eip);
    if (exc.eax != ERROR_INVALID_FUNCTION)
        falla("eax", exc.eax);
}

/* Caso 2 (TIB): mov eax, fs:[0x10] · ud2. */
static const uint8_t codigo_2[] = { 0x64, 0xA1, 0x10, 0x00, 0x00, 0x00, 0x0F, 0x0B };

static void verificar_2(void)
{
    excepcion(1, 6);
    if (exc.eax != TIB_VERSION)
        falla("eax", exc.eax);
}

/* Caso 3 (límite de FS): mov eax, fs:[0x2E] · ud2. */
static const uint8_t codigo_3[] = { 0x64, 0xA1, 0x2E, 0x00, 0x00, 0x00, 0x0F, 0x0B };

static void verificar_3(void)
{
    excepcion(1, 13);
    if (exc.error != 0 || exc.eip != DIR_CODIGO)
        falla("código de error o eip", (uint64_t)exc.error << 32 | exc.eip);
}

/* Caso 4 (selector de LDT): mov ax, 0x0F · mov ds, ax · ud2. */
static const uint8_t codigo_4[] = { 0x66, 0xB8, 0x0F, 0x00, 0x8E, 0xD8, 0x0F, 0x0B };

static void verificar_4(void)
{
    excepcion(1, 13);
    if (exc.error != 0x0C || exc.eip != DIR_CODIGO + 4)
        falla("código de error o eip", (uint64_t)exc.error << 32 | exc.eip);
}

/* Caso 5 (escritura en código): mov dword [0x10000], 0. */
static const uint8_t codigo_5[] = { 0xC7, 0x05, 0x00, 0x00, 0x01, 0x00, 0x00, 0x00, 0x00, 0x00, 0x0F, 0x0B };

static void verificar_5(void)
{
    excepcion(2, 0);
    if (exc.addr != DIR_CODIGO)
        falla("addr", exc.addr);
}

/* Caso 6 (puntero nulo): mov eax, [0]. */
static const uint8_t codigo_6[] = { 0xA1, 0x00, 0x00, 0x00, 0x00, 0x0F, 0x0B };

static void verificar_6(void)
{
    excepcion(2, 0);
    if (exc.addr != 0)
        falla("addr", exc.addr);
}

/* Caso 7 (CPUID): xor eax, eax · cpuid · ud2. */
static const uint8_t codigo_7[] = { 0x31, 0xC0, 0x0F, 0xA2, 0x0F, 0x0B };

static void verificar_7(void)
{
    excepcion(1, 6);
    if (exc.eax < 1)
        falla("eax", exc.eax);
}

/*
 * Caso 8 (API real): DosAllocMem (DLL 1, ordinal 299) con el bloque de
 * argumentos en 0x3F000 · mov ebx, [ppb] · ud2.
 *   mov eax, 0x0001012B · mov edx, 0x3F000 · vmcall · mov ebx, [0x3F00C] · ud2
 */
static const uint8_t codigo_8[] = { 0xB8, 0x2B, 0x01, 0x01, 0x00, 0xBA, 0x00, 0xF0, 0x03, 0x00, 0x0F, 0x01,
                                    0xC1, 0x8B, 0x1D, 0x0C, 0xF0, 0x03, 0x00, 0x0F, 0x0B };
/* Bloque en el orden de la pila: ppb, cb, flag (api/doscalls.toml). */
static const uint8_t args_8[] = {
    0x0C, 0xF0, 0x03, 0x00,                     /* ppb = 0x3F00C */
    0x00, 0x00, 0x01, 0x00,                     /* cb = 0x10000 */
    PAG_READ | PAG_WRITE | PAG_COMMIT, 0, 0, 0, /* flag */
};

static void verificar_8(void)
{
    excepcion(1, 6);
    if (exc.eax != 0)
        falla("eax", exc.eax);
    if (exc.ebx < 0x10000u || exc.ebx % 0x10000u != 0)
        falla("ebx", exc.ebx);
}

/* Caso 9 (puntero inválido): DosAllocMem con EDX = 0 · ud2. */
static const uint8_t codigo_9[] = { 0xB8, 0x2B, 0x01, 0x01, 0x00, 0x31, 0xD2, 0x0F, 0x01, 0xC1, 0x0F, 0x0B };

static void verificar_9(void)
{
    excepcion(1, 6);
    if (exc.eax != ERROR_INVALID_ADDRESS)
        falla("eax", exc.eax);
}

#define CASO(n) { codigo_##n, sizeof codigo_##n, verificar_##n, 0, 0 }

static const struct caso casos[] = {
    CASO(1), CASO(2), CASO(3), CASO(4), CASO(5), CASO(6), CASO(7),
    { codigo_8, sizeof codigo_8, verificar_8, args_8, sizeof args_8 },
    CASO(9),
};

#define NCASOS (sizeof casos / sizeof casos[0])
#define VUELTAS 3

/* Escribe n bytes en [dir, dir + n) del proceso por la ventana de carga. */
static void cargar(uint32_t dir, const uint8_t *datos, uint32_t n, uint32_t tam)
{
    uint32_t off = 0, i;
    volatile uint8_t *v;

    exigir("memctl.load_map", gen_memctl_load_map(pid_actual, dir, tam, &off), 0);
    v = (volatile uint8_t *)(OS2SEL4_LOAD_WINDOW + off);
    for (i = 0; i < n; i++)
        v[i] = datos[i];
    exigir("memctl.load_unmap", gen_memctl_load_unmap(pid_actual), 0);
}

static void correr(unsigned n)
{
    const struct caso *c = &casos[n - 1];
    static const uint8_t tib[0x14] = { [0x10] = TIB_VERSION };

    caso_actual = n;
    exigir("task.create", gen_task_create(GEN_KIND_OS2, IMAGEN, sizeof IMAGEN - 1, &pid_actual), 0);
    exigir("memctl.proc_create", gen_memctl_proc_create(pid_actual), 0);
    exigir("memctl.map código", gen_memctl_map(pid_actual, DIR_CODIGO, 0x1000, PAG_READ | PAG_EXECUTE), 0);
    exigir("memctl.map TIB", gen_memctl_map(pid_actual, DIR_TIB, 0x1000, PAG_READ | PAG_WRITE), 0);
    exigir("memctl.map pila", gen_memctl_map(pid_actual, DIR_PILA, TAM_PILA, PAG_READ | PAG_WRITE), 0);
    cargar(DIR_CODIGO, c->codigo, c->largo, 0x1000);
    cargar(DIR_TIB, tib, sizeof tib, 0x1000);
    if (c->datos != 0)
        cargar(DIR_ARGS, c->datos, c->n_datos, 0x1000);
    exigir("task.create_thread", gen_task_create_thread(pid_actual, 1, PRIO_MONITOR), 0);
    exigir("task.start_thread", gen_task_start_thread(pid_actual, 1), 0);
    esperar_excepcion();
    if (exc.caller.pid != pid_actual || exc.caller.tid != 1)
        falla("llamador de exception", exc.caller.pid);
    c->verificar();
    exigir("task.quiesce", gen_task_quiesce(pid_actual), 0);
    exigir("memctl.proc_destroy", gen_memctl_proc_destroy(pid_actual), 0);
    exigir("task.destroy", gen_task_destroy(pid_actual), 0);
    os2sel4_puts("S4 caso ");
    os2sel4_put_dec(n);
    os2sel4_puts(" OK\n");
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

int main(void)
{
    struct contadores primera = { 0 }, ultima;
    unsigned v, n;

    gen_task_ready();
    for (v = 0; v < VUELTAS; v++) {
        for (n = 1; n <= NCASOS; n++)
            correr(n);
        if (v == 0)
            contar(&primera);
    }
    contar(&ultima);
    caso_actual = 0;
    if (primera.libres != ultima.libres || primera.usados != ultima.usados || primera.procs != ultima.procs)
        falla("fuga en memctl.stats", (uint64_t)primera.libres << 32 | ultima.libres);
    if (primera.ut_lo != ultima.ut_lo || primera.ut_hi != ultima.ut_hi || primera.tareas != ultima.tareas)
        falla("fuga en task.stats", (uint64_t)primera.ut_lo << 32 | ultima.ut_lo);
    if (ultima.usados != 0 || ultima.procs != 0)
        falla("memctl.stats al terminar", (uint64_t)ultima.usados << 32 | ultima.procs);
    os2sel4_puts("S4 OK " OS2SEL4_CONFIG "\n");
    os2sel4_halt();
}
