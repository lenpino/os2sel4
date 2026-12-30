/*
 * Host tests of lib/os2exec/ for startup (Spec S6b, «Pruebas», host tests 5
 * to 7): startup block and its offsets in arranque.h and arranque.inc,
 * thread_start, TIB and environment block byte by byte, global limit, the
 * startup protocol (start_fail, start_done), the creation and termination
 * sequences and the implicit load of DOSCALLS (implementation decision 7).
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "arranque.h"
#include "falso.h"
#include "flags.h"
#include "gen_errors.h"
#include "internas.h"
#include "os2exec.h"
#include "prueba.h"

/* *env of os2exec_thread_start (Spec H7, R2; D-291, 1). */
static uint32_t env_prueba;

static struct os2exec x;
static struct os2exec_error err;

static const char *const bootfs[][2] = {
    { "HELLO.EXE", "HELLO.EXE" }, { "PINI2.EXE", "PINI2.EXE" }, { "PNADA.EXE", "PNADA.EXE" },
    { "PNOMOD.EXE", "PNOMOD.EXE" }, { "INI.DLL", "INI.DLL" }, { "INI2.DLL", "INI2.DLL" },
    { "DOSCALLS.DLL", "DOSCALLS.DLL" }, { "NLS.DLL", "NLS.DLL" },
};

static const struct os2exec_config config = { "monitor", 7, 100, 0, 0, 0, 0, 0, { 0 }, 0, 0, 0 };

static void preparar(void)
{
    unsigned i;

    falso_init();
    for (i = 0; i < sizeof bootfs / sizeof bootfs[0]; i++)
        falso_agregar_fixture(bootfs[i][0], bootfs[i][1]);
    os2exec_init(&x, &falso_ops);
    memset(&err, 0, sizeof err);
}

static enum os_status crear(const char *ruta, const struct os2exec_config *c, struct os2exec_proc **p)
{
    return os2exec_crear(&x, c, ruta, strlen(ruta), p, &err);
}

static uint32_t leer32(uint64_t pid, uint32_t addr)
{
    const uint8_t *m = falso_mem(pid, addr, 4);
    uint32_t v = 0;

    if (m != NULL)
        memcpy(&v, m, 4);
    return v;
}

static int indice(const char *ruta)
{
    uint32_t i;

    for (i = 0; i < x.nmod; i++) {
        if (strcmp(x.mod[i].ruta, ruta) == 0)
            return (int)i;
    }
    return -1;
}

/* Address of the entry routine (EIP) of a registered module. */
static uint32_t eip_de(const char *ruta)
{
    struct lx_ref eip, esp;
    int i = indice(ruta);

    if (i < 0 || lx_start(&x.mod[i].lx, &eip, &esp) != LX_OK)
        return 0;
    return os2exec_base_objeto(&x, (uint32_t)i, eip.obj) + eip.off;
}

/* --- Test 5: offsets of arranque.h and arranque.inc ------------------------------- */

static long valor_inc(const char *texto, const char *nombre)
{
    char patron[64];
    const char *p = texto;
    size_t n;

    snprintf(patron, sizeof patron, "\n%s ", nombre);
    n = strlen(patron);
    while ((p = strstr(p, patron)) != NULL) {
        char num[32];
        size_t k = 0;

        p += n;
        while (*p == ' ')
            p++;
        if (strncmp(p, "equ", 3) != 0)
            continue;
        p += 3;
        while (*p == ' ')
            p++;
        while ((p[k] >= '0' && p[k] <= '9') || (p[k] >= 'A' && p[k] <= 'F') || p[k] == 'h')
            k++;
        if (k == 0 || k >= sizeof num)
            return -1;
        memcpy(num, p, k);
        num[k] = 0;
        return num[k - 1] == 'h' ? strtol(num, NULL, 16) : strtol(num, NULL, 10);
    }
    return -1;
}

static void desplazamientos(void)
{
    static const struct {
        const char *nombre;
        long valor;
    } campos[] = {
        { "ARR_MAGIA", offsetof(struct os2exec_arranque, magia) },
        { "ARR_VERSION", offsetof(struct os2exec_arranque, version) },
        { "ARR_N_INIT", offsetof(struct os2exec_arranque, n_init) },
        { "ARR_EXE_HMOD", offsetof(struct os2exec_arranque, exe_hmod) },
        { "ARR_EXE_ENTRADA", offsetof(struct os2exec_arranque, exe_entrada) },
        { "ARR_EXE_ESP", offsetof(struct os2exec_arranque, exe_esp) },
        { "ARR_ENTORNO", offsetof(struct os2exec_arranque, entorno) },
        { "ARR_LINEA", offsetof(struct os2exec_arranque, linea) },
        { "ARR_INIT", offsetof(struct os2exec_arranque, init) },
        { "ARR_INIT_HMOD", offsetof(struct os2exec_arr_init, hmod) },
        { "ARR_INIT_ENTRADA", offsetof(struct os2exec_arr_init, entrada) },
        { "ARR_INIT_TAM", sizeof(struct os2exec_arr_init) },
        { "ARR_MAX_INIT", OS2EXEC_MAX_INSTANCIAS },
        { "ARR_MAGIA_VALOR", OS2EXEC_ARR_MAGIA },
        { "ARR_VERSION_VALOR", OS2EXEC_ARR_VERSION },
    };
    char texto[8192];
    FILE *f = fopen(ARRANQUE_INC, "r");
    size_t n;
    unsigned i;

    CHECK(f != NULL);
    if (f == NULL)
        return;
    texto[0] = '\n';
    n = fread(texto + 1, 1, sizeof texto - 2, f);
    texto[n + 1] = 0;
    fclose(f);
    for (i = 0; i < sizeof campos / sizeof campos[0]; i++) {
        long v = valor_inc(texto, campos[i].nombre);

        if (v != campos[i].valor)
            printf("  %s: arranque.inc %ld, arranque.h %ld\n", campos[i].nombre, v, campos[i].valor);
        CHECK_EQ(v, campos[i].valor);
    }
    CHECK(memcmp((const char[]){ 'O', 'S', 'B', 'K' }, &(uint32_t){ OS2EXEC_ARR_MAGIA }, 4) == 0);
}

/* --- Test 5: block contents, order of init[] and thread_start ------------------------- */

static void bloque_de_arranque(void)
{
    struct os2exec_proc *p = 0;
    uint32_t eip = 0, esp = 0, tib = 0, pgdir = 0, tlm = 0, b, pid;
    struct lx_entry en;

    preparar();
    CHECK_EQ(crear("PINI2.EXE", &config, &p), OS_OK);
    if (p == 0)
        return;
    pid = (uint32_t)os_procid_v(p->proc);
    /* Load order PINI2, INI2, INI, DOSCALLS (implicit); init order INI, INI2. */
    CHECK_EQ(p->n, 4);
    CHECK_EQ(p->inst[3].mod, indice("DOSCALLS.DLL"));
    CHECK_EQ(p->n_init, 2);
    CHECK_EQ(p->orden[0], os2exec_hmod((uint32_t)indice("INI.DLL")));
    CHECK_EQ(p->orden[1], os2exec_hmod((uint32_t)indice("INI2.DLL")));

    b = p->bloque;
    CHECK(b != 0 && b % 0x10000 == 0);
    CHECK_EQ(leer32(pid, b + 0x00), OS2EXEC_ARR_MAGIA);
    CHECK_EQ(leer32(pid, b + 0x04), 1);
    CHECK_EQ(leer32(pid, b + 0x08), 2);
    CHECK_EQ(leer32(pid, b + 0x0C), os2exec_hmod((uint32_t)indice("PINI2.EXE")));
    CHECK_EQ(leer32(pid, b + 0x10), eip_de("PINI2.EXE"));
    CHECK_EQ(leer32(pid, b + 0x14), 0x20000 + 0x2000);   /* top of the stack object of prog.asm */
    CHECK_EQ(leer32(pid, b + 0x18), p->entorno);
    CHECK_EQ(leer32(pid, b + 0x1C), p->entorno + 2 + 13);   /* after \0\0 and C:\PINI2.EXE\0 */
    CHECK_EQ(leer32(pid, b + 0x20), p->orden[0]);
    CHECK_EQ(leer32(pid, b + 0x24), eip_de("INI.DLL"));
    CHECK_EQ(leer32(pid, b + 0x28), p->orden[1]);
    CHECK_EQ(leer32(pid, b + 0x2C), eip_de("INI2.DLL"));
    CHECK_EQ(leer32(pid, b + 0x30), 0);

    /* thread_start: trampoline, ESP = exe_esp - 4 with [ESP] = block, TIB block. */
    CHECK_EQ(os2exec_thread_start(p, 2, &eip, &esp, &tib, &pgdir, &tlm, &env_prueba), OS_INVALID_ARGUMENT);
    /*
     * (TCB index, OS/2 TID of the TIB) must be the pair of the thread registry
     * (Spec S10, R5b): thread 1 is (1, 1). A registry (1, 2), or another TID
     * in the TIB, gives INTERNAL. Since R7 a registry (2, 1) has no thread
     * with TCB index 1: INVALID_ARGUMENT, as any TCB index without a started
     * thread.
     */
    CHECK_EQ(p->hilos[0].tcb, 1);
    CHECK_EQ(p->hilos[0].tid, 1);
    CHECK_EQ(p->hilos[0].tid_tib, 1);
    CHECK_EQ(leer32(pid, p->tib + 0x18), p->hilos[0].tid_tib);
    p->hilos[0].tid = 2;
    CHECK_EQ(os2exec_thread_start(p, 1, &eip, &esp, &tib, &pgdir, &tlm, &env_prueba), OS_INTERNAL);
    p->hilos[0].tid = 1;
    p->hilos[0].tcb = 2;
    CHECK_EQ(os2exec_thread_start(p, 1, &eip, &esp, &tib, &pgdir, &tlm, &env_prueba), OS_INVALID_ARGUMENT);
    p->hilos[0].tcb = 1;
    p->hilos[0].tid_tib = 2;
    CHECK_EQ(os2exec_thread_start(p, 1, &eip, &esp, &tib, &pgdir, &tlm, &env_prueba), OS_INTERNAL);
    p->hilos[0].tid_tib = 1;
    CHECK_EQ(os2exec_thread_start(p, 1, &eip, &esp, &tib, &pgdir, &tlm, &env_prueba), OS_OK);
    CHECK(lx_entry(&x.mod[indice("DOSCALLS.DLL")].lx, OS2EXEC_ORD_TRAMPOLINE, &en) == LX_OK);
    CHECK_EQ(eip, os2exec_base_objeto(&x, (uint32_t)indice("DOSCALLS.DLL"), en.obj) + en.off);
    CHECK_EQ(esp, 0x22000 - 4);
    CHECK_EQ(leer32(pid, esp), b);
    CHECK_EQ(tib, p->tib);
    /* Per-thread block and thread-local page (Spec S10, R3; D-205, D-206). */
    CHECK_EQ(pgdir, OS2EXEC_BLOQUE_HILO(1));
    CHECK_EQ(tlm, OS2EXEC_TLM);
    CHECK_EQ(os2exec_thread_start(p, 1, &eip, &esp, &tib, &pgdir, &tlm, &env_prueba), OS_INVALID_ARGUMENT);   /* only once */
    CHECK_EQ(os2exec_terminar(&x, p, OS2EXEC_EXIT, 0), OS_OK);
}

/* --- Spec S10, R7: DosCreateThread and DosResumeThread (D-208) ------------------------------- */

/* Number of internal regions of TCB index tcb (GDT, directory and table, thread-local frame). */
static int internas_de(uint64_t pid, uint32_t tcb)
{
    int i, n = 0;

    for (i = 0; i < FALSO_MAX_REGIONES; i++) {
        const struct falso_region *r = &falso_regiones[i];

        if (r->usada && r->proc == pid && r->interna &&
            (r->addr == OS2EXEC_GDT(tcb) || r->addr == OS2EXEC_BLOQUE_HILO(tcb) ||
             r->addr == OS2EXEC_BLOQUE_HILO(tcb) + OS2EXEC_BLOQUE_TLM))
            n++;
    }
    return n;
}

static void hilos(void)
{
    struct os2exec_proc *p = 0;
    struct os2exec_hilo *h, antes[OS2EXEC_MAX_HILOS];
    struct lx_entry en;
    uint32_t tid = 0, eip, esp, tib, pgdir, tlm, t, ord1, regiones;
    uint64_t pid;

    preparar();
    CHECK_EQ(crear("HELLO.EXE", &config, &p), OS_OK);
    pid = os_procid_v(p->proc);
    CHECK_EQ(os2exec_thread_start(p, 1, &eip, &esp, &tib, &pgdir, &tlm, &env_prueba), OS_OK);
    CHECK(lx_entry(&x.mod[indice("DOSCALLS.DLL")].lx, 0xFFF3, &en) == LX_OK);
    CHECK_EQ(p->eip_hilo, os2exec_base_objeto(&x, (uint32_t)indice("DOSCALLS.DLL"), en.obj) + en.off);
    ord1 = leer32(pid, p->tib + 0x14);

    /* Thread 2: STACK_COMMITED, 0x8000 bytes; registry, TIB, stack and internal regions. */
    CHECK_EQ(os2exec_crear_hilo(&x, p, 1, 0x12345, 0xABCD, 2, 0x8000, &tid, &err), 0);
    CHECK_EQ(tid, 2);
    h = os2exec_hilo_de_tcb(p, 2);
    CHECK(h != NULL);
    if (h == NULL)
        return;
    CHECK_EQ(h->tid, 2);
    CHECK_EQ(h->estado, OS2EXEC_HILO_ARRANCADO);
    CHECK_EQ(h->prio, 100);
    CHECK_EQ(falso_prio[2], 100);
    CHECK(falso_arrancados & 1u << 2);
    CHECK_EQ(h->tib, p->tib + 0x30);
    CHECK_EQ(h->tope - h->pila, 0x8000);
    CHECK_EQ(leer32(pid, h->tib + 0x00), OS2EXEC_END_OF_CHAIN);
    CHECK_EQ(leer32(pid, h->tib + 0x04), h->pila);
    CHECK_EQ(leer32(pid, h->tib + 0x08), h->tope);
    CHECK_EQ(leer32(pid, h->tib + 0x0C), h->tib + 0x18);
    CHECK_EQ(leer32(pid, h->tib + 0x10), 20);
    CHECK_EQ(leer32(pid, h->tib + 0x14), ord1 + 1);   /* a new tib_ordinal (D-41) */
    CHECK_EQ(leer32(pid, h->tib + 0x18), 2);          /* tib2_ultid */
    CHECK_EQ(leer32(pid, h->tib + 0x1C), 0x200);      /* tib2_ulpri of the creator */
    CHECK_EQ(leer32(pid, h->tib + 0x20), 20);
    CHECK_EQ(leer32(pid, h->tib + 0x24), 0);
    CHECK_EQ(leer32(pid, h->tib + 0x28), 0);
    CHECK_EQ(leer32(pid, h->tib + 0x2C), 0);
    CHECK_EQ(leer32(pid, p->tib + 0x18), 1);          /* the TIB of thread 1 is untouched */
    CHECK_EQ(leer32(pid, h->tope - 8), 0x12345);      /* pfn, for DOS_THREAD_ENTRY */
    CHECK_EQ(leer32(pid, h->tope - 4), 0xABCD);       /* param */
    CHECK_EQ(internas_de(pid, 2), 3);
    CHECK_EQ(os2exec_thread_start(p, 2, &eip, &esp, &tib, &pgdir, &tlm, &env_prueba), OS_OK);
    CHECK_EQ(eip, p->eip_hilo);
    CHECK_EQ(esp, h->tope - 8);
    CHECK_EQ(tib, h->tib);
    CHECK_EQ(pgdir, OS2EXEC_BLOQUE_HILO(2));
    CHECK_EQ(tlm, OS2EXEC_TLM);
    CHECK_EQ(h->estado, OS2EXEC_HILO_VIVO);
    CHECK_EQ(os2exec_thread_start(p, 2, &eip, &esp, &tib, &pgdir, &tlm, &env_prueba), OS_INVALID_ARGUMENT);
    /* A thread created by thread 2 inherits from thread 2. */
    h->ulpri = 0x0301;
    /*
     * cbStack = 0 gives 87 before any reservation and leaves the registry as
     * it was (precision of D-208 of 1 November 2026); the rest is rounded up
     * to 4 KB (cp1.inf, toc:291).
     */
    memcpy(antes, p->hilos, sizeof antes);
    regiones = (uint32_t)falso_regiones_de(pid);
    tid = 0x77;
    CHECK_EQ(os2exec_crear_hilo(&x, p, 2, 0, 0, 0, 0, &tid, &err), ERROR_INVALID_PARAMETER);
    CHECK_EQ(tid, 0);
    CHECK_EQ(os2exec_crear_hilo(&x, p, 2, 0, 0, 2, 0, &tid, &err), ERROR_INVALID_PARAMETER);
    CHECK_EQ((uint32_t)falso_regiones_de(pid), regiones);
    CHECK(memcmp(antes, p->hilos, sizeof antes) == 0);
    CHECK_EQ(os2exec_crear_hilo(&x, p, 2, 0, 0, 0, 1, &tid, &err), 0);
    CHECK_EQ(tid, 3);
    CHECK_EQ(leer32(pid, p->tib + 2 * 0x30 + 0x1C), 0x0301);
    CHECK_EQ(os2exec_hilo_de_tcb(p, 3)->tope - os2exec_hilo_de_tcb(p, 3)->pila, 0x1000);
    CHECK_EQ(os2exec_crear_hilo(&x, p, 1, 0, 0, 0, 0x1001, &tid, &err), 0);
    CHECK_EQ(os2exec_hilo_de_tcb(p, 4)->tope - os2exec_hilo_de_tcb(p, 4)->pila, 0x2000);

    /* CREATE_SUSPENDED and DosResumeThread: 0 once, then 90; 90 on thread 1; 309 without a thread. */
    CHECK_EQ(os2exec_crear_hilo(&x, p, 1, 0, 0, OS2EXEC_CREATE_SUSPENDED, 0x4000, &tid, &err), 0);
    CHECK_EQ(tid, 5);
    CHECK_EQ(os2exec_hilo_de_tcb(p, 5)->estado, OS2EXEC_HILO_SUSPENDIDO);
    CHECK((falso_arrancados & 1u << 5) == 0);
    CHECK_EQ(os2exec_thread_start(p, 5, &eip, &esp, &tib, &pgdir, &tlm, &env_prueba), OS_INVALID_ARGUMENT);
    CHECK_EQ(os2exec_reanudar_hilo(&x, p, 5, &err), 0);
    CHECK(falso_arrancados & 1u << 5);
    CHECK_EQ(os2exec_reanudar_hilo(&x, p, 5, &err), ERROR_NOT_FROZEN);
    CHECK_EQ(os2exec_reanudar_hilo(&x, p, 1, &err), ERROR_NOT_FROZEN);
    CHECK_EQ(os2exec_reanudar_hilo(&x, p, 2, &err), ERROR_NOT_FROZEN);
    CHECK_EQ(os2exec_reanudar_hilo(&x, p, 999, &err), ERROR_INVALID_THREADID);
    CHECK_EQ(os2exec_reanudar_hilo(&x, p, 0, &err), ERROR_INVALID_THREADID);
    CHECK_EQ(os2exec_reanudar_hilo(&x, p, 6, &err), ERROR_INVALID_THREADID);

    /* Failures: nothing stays reserved and the registry does not change. */
    memcpy(antes, p->hilos, sizeof antes);
    regiones = (uint32_t)falso_regiones_de(pid);
    falso_reserva_falla = OS2EXEC_BLOQUE_HILO(6) + OS2EXEC_BLOQUE_TLM;   /* the last internal region */
    CHECK_EQ(os2exec_crear_hilo(&x, p, 1, 0, 0, 0, 0x1000, &tid, &err), ERROR_NOT_ENOUGH_MEMORY);
    CHECK_EQ(tid, 0);
    falso_reserva_falla = 0;
    CHECK_EQ(os2exec_crear_hilo(&x, p, 1, 0, 0, 0, FALSO_MAX_TAM + 0x1000, &tid, &err), ERROR_NOT_ENOUGH_MEMORY);
    CHECK_EQ(os2exec_crear_hilo(&x, p, 1, 0, 0, 0, 0xFFFFF001u, &tid, &err), ERROR_NOT_ENOUGH_MEMORY);
    falso_hilo_falla = 1;
    CHECK_EQ(os2exec_crear_hilo(&x, p, 1, 0, 0, 0, 0x1000, &tid, &err), ERROR_NOT_ENOUGH_MEMORY);
    falso_hilo_falla = 0;
    CHECK_EQ(os2exec_crear_hilo(&x, p, 7, 0, 0, 0, 0x1000, &tid, &err), OS2EXEC_HILO_INTERNO);   /* unknown creator */
    CHECK_EQ((uint32_t)falso_regiones_de(pid), regiones);
    CHECK_EQ(internas_de(pid, 6), 0);
    CHECK(memcmp(antes, p->hilos, sizeof antes) == 0);

    /* Up to max_threads - 1 threads: TIDs 6 to 15 in order, then 164. */
    for (t = 6; t < GEN_MAX_THREADS; t++) {
        CHECK_EQ(os2exec_crear_hilo(&x, p, 1, 0, 0, 0, 0x1000, &tid, &err), 0);
        CHECK_EQ(tid, t);
        CHECK_EQ(os2exec_hilo_de_tcb(p, t)->tid, t);
    }
    CHECK_EQ(os2exec_crear_hilo(&x, p, 1, 0, 0, 0, 0x1000, &tid, &err), ERROR_MAX_THRDS_REACHED);
    CHECK_EQ(tid, 0);
    CHECK_EQ(os2exec_terminar(&x, p, OS2EXEC_EXIT, 0), OS_OK);
}

/* --- Spec S10, R8: DosWaitThread (D-209) -------------------------------------------------------- */

/* Fake bank of deferred replies: capacidad slots, ocupadas in use; the token is its index + 1. */
static uint32_t banco_capacidad, banco_ocupadas;

static uint64_t guardar(void *ctx)
{
    (void)ctx;
    if (banco_ocupadas == banco_capacidad)
        return 0;
    return ++banco_ocupadas;
}

static const struct os2exec_diferir diferir = { guardar, 0 };

static uint32_t esperar(struct os2exec_proc *p, uint32_t tcb, uint32_t tid, uint32_t option)
{
    return os2exec_esperar_hilo(&x, p, tcb, tid, option, &diferir, &err);
}

/* A process without EXE, with its TIB page (as in s10a) and n threads besides thread 1, TIDs 2 to n + 1. */
static struct os2exec_proc *proceso_con_hilos(uint32_t n, uint32_t flag)
{
    struct os2exec_proc *p = 0;
    uint32_t tid = 0, i;

    CHECK_EQ(os2exec_proc_crear(&x, &config, &p, &err), OS_OK);
    CHECK_EQ(os2mem_objeto_hueco(&p->arena, &p->vm, 0x1000, PAG_READ | PAG_WRITE, &p->tib), 0);
    for (i = 0; i < n; i++) {
        CHECK_EQ(os2exec_crear_hilo(&x, p, 1, 0, 0, flag, 0x1000, &tid, &err), 0);
        CHECK_EQ(tid, i + 2);
    }
    return p;
}

static void esperas(void)
{
    struct os2exec_respuesta r[OS2EXEC_MAX_HILOS];
    uint64_t f[OS2EXEC_MAX_HILOS];
    struct os2exec_proc *p;

    preparar();
    banco_capacidad = GEN_DEFERRED_SLOTS_OS2;
    banco_ocupadas = 0;
    /* Only thread 1: tid = 0 gives 309 at once, with and without DCWW_NOWAIT; on itself and on 999, 309. */
    p = proceso_con_hilos(0, 0);
    CHECK_EQ(esperar(p, 1, 0, 0), ERROR_INVALID_THREADID);
    CHECK_EQ(esperar(p, 1, 0, OS2EXEC_DCWW_NOWAIT), ERROR_INVALID_THREADID);
    CHECK_EQ(esperar(p, 1, 1, 0), ERROR_INVALID_THREADID);
    CHECK_EQ(esperar(p, 1, 999, 0), ERROR_INVALID_THREADID);
    /* Thread 2 alone with thread 1: tid = 0, itself and thread 1 give 309. */
    CHECK_EQ(os2exec_crear_hilo(&x, p, 1, 0, 0, 0, 0x1000, &(uint32_t){ 0 }, &err), 0);
    CHECK_EQ(esperar(p, 2, 0, 0), ERROR_INVALID_THREADID);
    CHECK_EQ(esperar(p, 2, 2, 0), ERROR_INVALID_THREADID);
    CHECK_EQ(esperar(p, 2, 1, 0), ERROR_INVALID_THREADID);
    CHECK_EQ(banco_ocupadas, 0);
    /* Thread 1 on thread 2, alive: 294 with DCWW_NOWAIT, also with tid = 0. */
    CHECK_EQ(esperar(p, 1, 2, OS2EXEC_DCWW_NOWAIT), ERROR_THREAD_NOT_TERMINATED);
    CHECK_EQ(esperar(p, 1, 0, OS2EXEC_DCWW_NOWAIT), ERROR_THREAD_NOT_TERMINATED);
    /* A thread created with CREATE_SUSPENDED counts as alive (D-210). */
    CHECK_EQ(os2exec_crear_hilo(&x, p, 1, 0, 0, OS2EXEC_CREATE_SUSPENDED, 0x1000, &(uint32_t){ 0 }, &err), 0);
    CHECK_EQ(esperar(p, 2, 0, OS2EXEC_DCWW_NOWAIT), ERROR_THREAD_NOT_TERMINATED);
    CHECK_EQ(esperar(p, 2, 3, OS2EXEC_DCWW_NOWAIT), ERROR_THREAD_NOT_TERMINATED);
    CHECK_EQ(banco_ocupadas, 0);
    /* DCWW_WAIT defers; a second wait of the same thread is an internal error; an unknown caller too. */
    CHECK_EQ(esperar(p, 1, 2, 0), OS2EXEC_ESPERA_DIFERIDA);
    CHECK_EQ(banco_ocupadas, 1);
    CHECK_EQ(os2exec_hilo_de_tcb(p, 1)->esperando, 1);
    CHECK_EQ(os2exec_hilo_de_tcb(p, 1)->objetivo, 2);
    CHECK_EQ(esperar(p, 1, 3, 0), OS2EXEC_HILO_INTERNO);
    CHECK_EQ(esperar(p, 9, 2, 0), OS2EXEC_HILO_INTERNO);
    CHECK_EQ(banco_ocupadas, 1);
    /*
     * An option other than 0 and 1 gives 87 before the checks of 309, without
     * a token (precision of D-209 of 2 November 2026).
     */
    CHECK_EQ(esperar(p, 2, 3, 2), ERROR_INVALID_PARAMETER);
    CHECK_EQ(esperar(p, 2, 0, 7), ERROR_INVALID_PARAMETER);
    CHECK_EQ(esperar(p, 2, 2, 0xFFFFFFFFu), ERROR_INVALID_PARAMETER);
    CHECK_EQ(esperar(p, 2, 999, 2), ERROR_INVALID_PARAMETER);
    CHECK_EQ(banco_ocupadas, 1);
    CHECK_EQ(os2exec_hilo_de_tcb(p, 2)->esperando, 0);
    CHECK_EQ(os2exec_terminar(&x, p, OS2EXEC_EXIT, 0), OS_OK);

    /*
     * The end of a thread (D-209, precision of 29 October 2026): every wait for
     * that TID and every wait with tid = 0 get a reply with the TID; the
     * others stay. Threads 1 and 5 wait for any, 2 for 4, 3 for 5 and 4 for
     * any (4 is the one that ends: its own wait stays).
     */
    banco_ocupadas = 0;
    p = proceso_con_hilos(4, 0);
    CHECK_EQ(esperar(p, 1, 0, 0), OS2EXEC_ESPERA_DIFERIDA);   /* token 1 */
    CHECK_EQ(esperar(p, 2, 4, 0), OS2EXEC_ESPERA_DIFERIDA);   /* token 2 */
    CHECK_EQ(esperar(p, 3, 5, 0), OS2EXEC_ESPERA_DIFERIDA);   /* token 3 */
    CHECK_EQ(esperar(p, 4, 0, 0), OS2EXEC_ESPERA_DIFERIDA);   /* token 4 */
    CHECK_EQ(esperar(p, 5, 0, 0), OS2EXEC_ESPERA_DIFERIDA);   /* token 5 */
    CHECK_EQ(os2exec_hilo_termino(p, 4, r), 3);
    CHECK_EQ(r[0].ficha, 1);
    CHECK_EQ(r[1].ficha, 2);
    CHECK_EQ(r[2].ficha, 5);
    CHECK(r[0].tid == 4 && r[1].tid == 4 && r[2].tid == 4);
    CHECK_EQ(os2exec_hilo_de_tcb(p, 1)->esperando, 0);
    CHECK_EQ(os2exec_hilo_de_tcb(p, 3)->esperando, 1);
    CHECK_EQ(os2exec_hilo_de_tcb(p, 4)->esperando, 1);
    /* No later wait sees that end: another end of 4 answers nobody. */
    CHECK_EQ(os2exec_hilo_termino(p, 4, r), 0);
    /* The end of the process: the tokens left, then nothing. */
    CHECK_EQ(os2exec_fichas_proceso(p, f), 2);
    CHECK(f[0] == 3 && f[1] == 4);
    CHECK_EQ(os2exec_fichas_proceso(p, f), 0);
    CHECK_EQ(os2exec_terminar(&x, p, OS2EXEC_EXIT, 0), OS_OK);

    /*
     * A signal interrupts the wait of thread 1 (Spec H10, H10d, rule 6): its
     * token comes out unanswered, the end of its target answers nobody, and
     * the wait of another thread stays.
     */
    banco_ocupadas = 0;
    p = proceso_con_hilos(2, 0);
    CHECK_EQ(esperar(p, 1, 2, 0), OS2EXEC_ESPERA_DIFERIDA);   /* token 1 */
    CHECK_EQ(esperar(p, 3, 2, 0), OS2EXEC_ESPERA_DIFERIDA);   /* token 2 */
    {
        uint64_t ficha = 0;

        CHECK_EQ(os2exec_interrupt_wait_thread(p, 1, &ficha), 1);
        CHECK_EQ(ficha, 1);
        CHECK_EQ(os2exec_hilo_de_tcb(p, 1)->esperando, 0);
        CHECK_EQ(os2exec_interrupt_wait_thread(p, 1, &ficha), 0);   /* no longer pending */
        CHECK_EQ(os2exec_interrupt_wait_thread(p, 9, &ficha), 0);   /* no such thread */
    }
    CHECK_EQ(os2exec_hilo_termino(p, 2, r), 1);
    CHECK_EQ(r[0].ficha, 2);
    /* Thread 1 can wait again after the interruption. */
    CHECK_EQ(esperar(p, 1, 0, 0), OS2EXEC_ESPERA_DIFERIDA);
    CHECK_EQ(os2exec_fichas_proceso(p, f), 1);
    CHECK_EQ(os2exec_terminar(&x, p, OS2EXEC_EXIT, 0), OS_OK);
}

/*
 * The bank of the personality (D-209): os2_max_procs × (max_threads − 1)
 * waits, one per thread of every process, fit; with one slot taken by
 * something else (an implementation error) the last wait gives 8 with the
 * COM2 warning and is not kept.
 */
static void banco_de_esperas(void)
{
    struct os2exec_proc *ps[OS2EXEC_MAX_PROCS];
    uint64_t f[OS2EXEC_MAX_HILOS];
    uint32_t i, t, n = 0;
    char aviso[64];

    CHECK_EQ(GEN_DEFERRED_SLOTS_OS2, GEN_OS2_MAX_PROCS * (GEN_MAX_THREADS - 1));
    CHECK_EQ(GEN_DEFERRED_SLOTS_OS2, 240);
    for (int lleno = 0; lleno <= 1; lleno++) {
        preparar();
        banco_capacidad = GEN_DEFERRED_SLOTS_OS2;
        banco_ocupadas = lleno;
        for (i = 0; i < OS2EXEC_MAX_PROCS; i++)
            ps[i] = proceso_con_hilos(OS2EXEC_MAX_HILOS - 1, 0);
        for (i = 0; i < OS2EXEC_MAX_PROCS; i++) {
            for (t = 1; t <= OS2EXEC_MAX_HILOS; t++) {
                uint32_t rc = esperar(ps[i], t, 0, 0);

                if (!lleno || i + 1 < OS2EXEC_MAX_PROCS || t < OS2EXEC_MAX_HILOS) {
                    CHECK_EQ(rc, OS2EXEC_ESPERA_DIFERIDA);
                    continue;
                }
                CHECK_EQ(rc, ERROR_NOT_ENOUGH_MEMORY);
                CHECK_EQ(os2exec_hilo_de_tcb(ps[i], t)->esperando, 0);
            }
        }
        CHECK_EQ(banco_ocupadas, GEN_DEFERRED_SLOTS_OS2);
        snprintf(aviso, sizeof aviso, "os2: banco de esperas lleno pid=%u\n",
                 (unsigned)os_procid_index(ps[OS2EXEC_MAX_PROCS - 1]->proc));
        CHECK(strcmp(falso_avisos, lleno ? aviso : "") == 0);
        for (i = 0, n = 0; i < OS2EXEC_MAX_PROCS; i++) {
            n += os2exec_fichas_proceso(ps[i], f);
            CHECK_EQ(os2exec_terminar(&x, ps[i], OS2EXEC_EXIT, 0), OS_OK);
        }
        CHECK_EQ(n, GEN_DEFERRED_SLOTS_OS2 - (uint32_t)lleno);
    }
}

/* --- Spec S10, R9: DosExit(EXIT_THREAD), task.stop_thread and the reuse of slots (D-208, D-210) --- */

static void salida_y_reutilizacion(void)
{
    struct os2exec_respuesta r[OS2EXEC_MAX_HILOS];
    struct os2exec_proc *p;
    struct os2exec_hilo *h;
    uint32_t tid = 0, regiones, n, i, tib;
    uint64_t pid, drop = 1;

    preparar();
    banco_capacidad = GEN_DEFERRED_SLOTS_OS2;
    banco_ocupadas = 0;
    p = proceso_con_hilos(2, 0);   /* T = TID 2 (TCB 2), W = TID 3 (TCB 3) */
    pid = os_procid_v(p->proc);
    tib = os2exec_hilo_de_tcb(p, 2)->tib;
    /* W waits for T (token 1) and thread 1 for any thread (token 2). */
    CHECK_EQ(esperar(p, 3, 2, 0), OS2EXEC_ESPERA_DIFERIDA);
    CHECK_EQ(esperar(p, 1, 0, 0), OS2EXEC_ESPERA_DIFERIDA);
    regiones = (uint32_t)falso_regiones_de(pid);
    CHECK_EQ(os2exec_hilo_salir(&x, p, 1, r, &drop, &err), OS2EXEC_HILO_INTERNO);   /* thread 1: the process path */
    CHECK_EQ(os2exec_hilo_salir(&x, p, 9, r, &drop, &err), OS2EXEC_HILO_INTERNO);   /* not in the registry */
    falso_log[0] = 0;
    n = os2exec_hilo_salir(&x, p, 2, r, &drop, &err);
    /* (2) stopped; (3) both waits answered once with TID 2, time.drop, generation 1. */
    CHECK_EQ(n, 2);
    CHECK(r[0].ficha == 2 && r[0].tid == 2 && r[1].ficha == 1 && r[1].tid == 2);   /* in registry order */
    CHECK_EQ(drop, 0);
    CHECK(strncmp(falso_log, "stop_thread ", 12) == 0);
    CHECK(falso_detenidos(pid) & 1u << 2);
    CHECK(falso_descartados & 1u << 2);
    CHECK_EQ(os2exec_hilo_de_tcb(p, 3)->esperando, 0);
    CHECK_EQ(os2exec_hilo_de_tcb(p, 1)->esperando, 0);
    /* (4) the stack and the three internal regions released, the TIB block in zero; (5) the slot free. */
    CHECK_EQ((uint32_t)falso_regiones_de(pid), regiones - 4);
    CHECK_EQ(internas_de(pid, 2), 0);
    for (i = 0; i < 0x30; i += 4)
        CHECK_EQ(leer32(pid, tib + i), 0);
    CHECK(os2exec_hilo_de_tcb(p, 2) == NULL);
    CHECK_EQ(os2exec_esperar_hilo(&x, p, 3, 2, OS2EXEC_DCWW_NOWAIT, &diferir, &err), ERROR_INVALID_THREADID);
    /* No later end answers those waits again. */
    CHECK_EQ(os2exec_hilo_termino(p, 2, r), 0);

    /*
     * The slot reused: TID 2 and TCB 2 again, the stopped TCB reused by
     * task.create_thread, a new TIB and the generation kept. DosWaitThread on
     * the new TID sees the new thread, not the old one.
     */
    CHECK_EQ(os2exec_crear_hilo(&x, p, 1, 0, 0, 0, 0x1000, &tid, &err), 0);
    CHECK_EQ(tid, 2);
    h = os2exec_hilo_de_tcb(p, 2);
    CHECK(h != NULL);
    if (h == NULL)
        return;
    CHECK_EQ(h->generacion, 1);
    CHECK_EQ((falso_detenidos(pid) & 1u << 2), 0);
    CHECK_EQ(leer32(pid, tib + 0x18), 2);
    CHECK_EQ(os2exec_esperar_hilo(&x, p, 3, 2, OS2EXEC_DCWW_NOWAIT, &diferir, &err), ERROR_THREAD_NOT_TERMINATED);
    CHECK_EQ(esperar(p, 3, 2, 0), OS2EXEC_ESPERA_DIFERIDA);   /* token 3, for the new thread */
    CHECK_EQ(os2exec_hilo_salir(&x, p, 2, r, &drop, &err), 1);
    CHECK(r[0].ficha == 3 && r[0].tid == 2);

    /* The reuse of the slot 100 times: the same TCB and TID, the same regions, generation 102 at the end. */
    regiones = (uint32_t)falso_regiones_de(pid);
    for (i = 0; i < 100; i++) {
        CHECK_EQ(os2exec_crear_hilo(&x, p, 1, 0, 0, 0, 0x1000, &tid, &err), 0);
        CHECK_EQ(tid, 2);
        CHECK_EQ((uint32_t)falso_regiones_de(pid), regiones + 4);
        CHECK_EQ(os2exec_hilo_salir(&x, p, 2, r, &drop, &err), 0);
        CHECK_EQ((uint32_t)falso_regiones_de(pid), regiones);
    }
    CHECK_EQ(os2exec_crear_hilo(&x, p, 1, 0, 0, 0, 0x1000, &tid, &err), 0);
    CHECK_EQ(os2exec_hilo_de_tcb(p, 2)->generacion, 102);
    CHECK_EQ(os2exec_terminar(&x, p, OS2EXEC_EXIT, 0), OS_OK);
}

/* --- Test 6: TIB and environment block byte by byte -------------------------------------- */

static void tib_y_entorno(void)
{
    static const char *const entorno[] = { "A=1", "PATH=C:\\", 0 };
    struct os2exec_config c = config;
    struct os2exec_proc *p = 0, *q = 0;
    uint8_t esperado[OS2EXEC_TIB_BLOQUE] = { 0 };
    const uint8_t *m;
    uint32_t pid;

    preparar();
    CHECK_EQ(crear("HELLO.EXE", &config, &p), OS_OK);
    if (p == 0)
        return;
    pid = (uint32_t)os_procid_v(p->proc);
    /* TIB: END_OF_CHAIN, stack object 2 of hello.exe (0x20000, size 0x106A0). */
    memcpy(esperado + 0x00, &(uint32_t){ 0xFFFFFFFFu }, 4);
    memcpy(esperado + 0x04, &(uint32_t){ 0x20000 }, 4);
    memcpy(esperado + 0x08, &(uint32_t){ 0x20000 + 0x106A0 }, 4);
    {
        /* A named temporary: cppcheck 2.17.1 cannot parse a compound literal with p->tib. */
        uint32_t tib_mas_18 = p->tib + 0x18;
        memcpy(esperado + 0x0C, &tib_mas_18, 4);
    }
    memcpy(esperado + 0x10, &(uint32_t){ 20 }, 4);
    memcpy(esperado + 0x14, &(uint32_t){ 1 }, 4);        /* first tib_ordinal */
    /* TIB2: ultid 1, ulpri 0x0200, version 20, usMCCount 0, fMCForceFlag 0. */
    memcpy(esperado + 0x18, &(uint32_t){ 1 }, 4);
    memcpy(esperado + 0x1C, &(uint32_t){ 0x0200 }, 4);
    memcpy(esperado + 0x20, &(uint32_t){ 20 }, 4);
    /* Block of 0x30 bytes with the tail +0x28..+0x2F in zero (D-165). */
    CHECK_EQ(OS2EXEC_TIB_BLOQUE, 0x30);
    m = falso_mem(pid, p->tib, OS2EXEC_TIB_BLOQUE);
    CHECK(m != NULL && memcmp(m, esperado, OS2EXEC_TIB_BLOQUE) == 0);
    CHECK(p->tib % 0x10000 == 0 && p->tib < x.global.piso);

    /* Empty environment: \0\0, full path (D:\, D-288), argv0 = name as invoked and empty
     * arguments (D-38, D-152, D-169). */
    {
        static const char e[] = "\0\0D:\\HELLO.EXE\0HELLO.EXE\0\0";
        m = falso_mem(pid, p->entorno, sizeof e);
        CHECK(m != NULL && memcmp(m, e, sizeof e) == 0);
        CHECK_EQ(leer32(pid, p->bloque + 0x1C), p->entorno + 15);
    }

    /* With startup_env and the name in lower case: the path is canonical and
     * argv0 keeps the case of the invocation; the tib_ordinal of the second
     * process is new. */
    c.entorno = entorno;
    CHECK_EQ(crear("hello.exe", &c, &q), OS_OK);
    if (q == 0)
        return;
    {
        static const char e[] = "A=1\0PATH=C:\\\0\0D:\\HELLO.EXE\0hello.exe\0\0";
        uint32_t qp = (uint32_t)os_procid_v(q->proc);

        m = falso_mem(qp, q->entorno, sizeof e);
        CHECK(m != NULL && memcmp(m, e, sizeof e) == 0);
        CHECK_EQ(leer32(qp, q->bloque + 0x18), q->entorno);
        CHECK_EQ(leer32(qp, q->bloque + 0x1C), q->entorno + 13 + 14);
        CHECK_EQ(leer32(qp, q->tib + 0x14), 2);
    }
    CHECK_EQ(os2exec_terminar(&x, q, OS2EXEC_EXIT, 0), OS_OK);
    CHECK_EQ(os2exec_terminar(&x, p, OS2EXEC_EXIT, 0), OS_OK);
}

/* --- Spec H7, R2: the child of DosExecPgm (D-290, D-291) ------------------------------------- */

/*
 * The environment block of a child: the lists of the block copied as they are
 * (pEnv and pArg), the resolved path in between (provisional, Spec H7), and
 * no argv0 made from the path; *env of thread_start is the same for every
 * thread (D-291, 1).
 */
static void entorno_del_hijo(void)
{
    static const uint8_t env[] = "X=1\0PATH=D:\\\0\0";
    static const uint8_t args[] = "hijos\0H X 42\0\0";
    static const uint8_t vacia[] = "\0\0";
    struct os2exec_config c = config;
    struct os2exec_proc *p = 0;
    uint32_t eip, esp, tib, pgdir, tlm, tid = 0, env1 = 0, qp;
    const uint8_t *m;

    preparar();
    c.lista_entorno = env;
    c.lista_entorno_len = sizeof env - 1u;
    c.lista_args = args;
    c.lista_args_len = sizeof args - 1u;
    CHECK_EQ(crear("HELLO.EXE", &c, &p), OS_OK);
    if (p == 0)
        return;
    qp = (uint32_t)os_procid_v(p->proc);
    {
        static const char e[] = "X=1\0PATH=D:\\\0\0D:\\HELLO.EXE\0hijos\0H X 42\0\0";

        m = falso_mem(qp, p->entorno, sizeof e - 1u);
        CHECK(m != NULL && memcmp(m, e, sizeof e - 1u) == 0);
        CHECK_EQ(leer32(qp, p->bloque + 0x1C), p->entorno + 14 + 13);
    }
    CHECK_EQ(os2exec_thread_start(p, 1, &eip, &esp, &tib, &pgdir, &tlm, &env1), OS_OK);
    CHECK_EQ(env1, p->entorno);
    CHECK_EQ(os2exec_crear_hilo(&x, p, 1, 0x12345, 0, 0, 0x4000, &tid, &err), 0);
    CHECK_EQ(os2exec_thread_start(p, 2, &eip, &esp, &tib, &pgdir, &tlm, &env_prueba), OS_OK);
    CHECK_EQ(env_prueba, env1);
    CHECK_EQ(os2exec_terminar(&x, p, OS2EXEC_EXIT, 0), OS_OK);
    /* pArg = 0 (the empty list) and the empty environment. */
    c.lista_entorno = vacia;
    c.lista_entorno_len = 2;
    c.lista_args = vacia;
    c.lista_args_len = 2;
    CHECK_EQ(crear("HELLO.EXE", &c, &p), OS_OK);
    if (p == 0)
        return;
    qp = (uint32_t)os_procid_v(p->proc);
    {
        static const char e[] = "\0\0D:\\HELLO.EXE\0\0\0";

        m = falso_mem(qp, p->entorno, sizeof e - 1u);
        CHECK(m != NULL && memcmp(m, e, sizeof e - 1u) == 0);
    }
    CHECK_EQ(os2exec_terminar(&x, p, OS2EXEC_EXIT, 0), OS_OK);
}

static enum os_status falla_busqueda;   /* the status of files of a 21 of the last search */

static uint32_t buscar_en(const struct os2path_cwd *cwd, const char *nombre, const char *path, char *boot)
{
    uint32_t n = 0, r;

    falso_consultas[0] = 0;
    r = os2exec_buscar_exe(&x, cwd, nombre, (uint32_t)strlen(nombre), path, (uint32_t)strlen(path), boot, &n,
                           &falla_busqueda);
    boot[n] = 0;
    return r;
}

static uint32_t buscar(const char *nombre, const char *path, char *boot)
{
    return buscar_en(0, nombre, path, boot);
}

/*
 * The search of the EXE (cp1.inf, toc:453; D-291, 3): current directory, then
 * the PATH of the parent. Since Spec H10, H10b (D-344, 1) the result is the
 * full OS/2 path, and every candidate is resolved against the drives of the
 * caller (0: a process without a change, in C:\).
 */
static void busqueda_del_exe(void)
{
    char b[OS2EXEC_MAX_RUTA];
    struct os2path_map mapa = os2exec_mapa(&x);
    struct os2path_cwd cwd;
    char full[OS2PATH_FULL_MAX];
    uint32_t flen = 0;

    preparar();
    falso_existentes = ";/bootfs/HIJOS.EXE;/bootfs/OTRO.EXE;/ram/RAM.EXE;/ram/SUB/KID.EXE;/disk/H10/F/SUB/KID.EXE;";
    /* Without a path: C:\ (ram) first, then each entry of PATH, in order. */
    CHECK_EQ(buscar("hijos.exe", "D:\\", b), 0);
    CHECK(strcmp(b, "D:\\hijos.exe") == 0);
    CHECK(strcmp(falso_consultas, "/ram/hijos.exe;/bootfs/hijos.exe;") == 0);
    /* Entries without the final backslash, empty ones and a subdirectory (since H10b, a candidate too). */
    CHECK_EQ(buscar("OTRO.EXE", ";C:\\SUB;;D:", b), 0);
    CHECK(strcmp(falso_consultas, "/ram/OTRO.EXE;/ram/SUB/OTRO.EXE;/bootfs/OTRO.EXE;") == 0);
    CHECK(strcmp(b, "D:\\OTRO.EXE") == 0);
    /* Not in the current directory nor in PATH: 2, after every candidate. */
    CHECK_EQ(buscar("NADA.EXE", "D:\\", b), 2);
    CHECK(strcmp(falso_consultas, "/ram/NADA.EXE;/bootfs/NADA.EXE;") == 0);
    CHECK_EQ(buscar("HIJOS.EXE", "", b), 2);   /* without PATH, only C:\ */
    /* The first hit in ram, before PATH (Spec H10, H10a; D-343, 4). */
    CHECK_EQ(buscar("RAM.EXE", "D:\\", b), 0);
    CHECK(strcmp(b, "C:\\RAM.EXE") == 0);
    CHECK(strcmp(falso_consultas, "/ram/RAM.EXE;") == 0);
    /* Fully qualified (second position «:» or «\\»): only that path, never PATH. */
    CHECK_EQ(buscar("D:\\HIJOS.EXE", "C:\\", b), 0);
    CHECK(strcmp(falso_consultas, "/bootfs/HIJOS.EXE;") == 0);
    CHECK_EQ(buscar("C:\\HIJOS.EXE", "D:\\", b), 2);
    CHECK(strcmp(falso_consultas, "/ram/HIJOS.EXE;") == 0);
    CHECK_EQ(buscar("D:HIJOS.EXE", "C:\\", b), 0);
    CHECK(strcmp(b, "D:\\HIJOS.EXE") == 0);
    /* Any extension is acceptable, and none is added. */
    CHECK_EQ(buscar("HIJOS", "D:\\", b), 2);
    /* A name that no volume can have (a drive without a volume: 15 since the maintenance after H10c,
     * D-203, precision of 21 December 2026), and an empty one. */
    CHECK_EQ(buscar("Q:\\HIJOS.EXE", "D:\\", b), 15);
    CHECK_EQ(buscar("", "D:\\", b), 2);
    /* Spec H10, H10b: relative names and subdirectories, from C:\ and from another current directory. */
    CHECK_EQ(buscar("SUB\\KID.EXE", "", b), 0);
    CHECK(strcmp(b, "C:\\SUB\\KID.EXE") == 0);
    CHECK_EQ(buscar(".\\SUB\\..\\SUB\\KID.EXE", "", b), 0);
    CHECK(strcmp(b, "C:\\SUB\\KID.EXE") == 0);
    CHECK_EQ(os2path_cwd_init(&cwd, &mapa), 0);
    CHECK_EQ(os2path_resolve(&mapa, &cwd, "E:\\H10\\F", 8, OS2PATH_DIRECTORY, full, &flen), OS2NAME_OK);
    os2path_set_dir(&cwd, full, flen);
    CHECK_EQ(os2path_set_disk(&cwd, &mapa, 5), 0);
    CHECK_EQ(buscar_en(&cwd, "SUB\\KID.EXE", "", b), 0);
    CHECK(strcmp(b, "E:\\H10\\F\\SUB\\KID.EXE") == 0);
    CHECK(strcmp(falso_consultas, "/disk/H10/F/SUB/KID.EXE;") == 0);
    CHECK_EQ(buscar_en(&cwd, "..\\F\\SUB\\KID.EXE", "", b), 0);
    CHECK_EQ(buscar_en(&cwd, "C:SUB\\KID.EXE", "", b), 0);
    CHECK(strcmp(b, "C:\\SUB\\KID.EXE") == 0);
    CHECK_EQ(buscar_en(&cwd, "KID.EXE", "C:\\SUB;", b), 0);          /* through PATH */
    CHECK(strcmp(b, "C:\\SUB\\KID.EXE") == 0);
    CHECK_EQ(buscar_en(&cwd, "SUB\\KID", "", b), 2);                 /* no extension is added (H10 R1) */
    CHECK_EQ(buscar_en(&cwd, "..\\..\\..\\KID.EXE", "", b), 2);  /* above the root */
    falso_existentes = "";
}

/*
 * The reason of a search that finds no file (D-203, precisions of 21 and 22
 * December 2026): the search goes on after a candidate that is not a file;
 * then 21 with the full path of the first candidate that failed by the
 * device, or the reason of the first candidate.
 */
static void busqueda_razones(void)
{
    char b[OS2EXEC_MAX_RUTA];

    preparar();
    falso_existentes = ";/bootfs/PROG.EXE;";
    falso_directorios = ";/ram/PROG.EXE;";
    /* A directory with the name of the program in the current directory, the file in PATH: the one of PATH. */
    CHECK_EQ(buscar("PROG.EXE", "D:\\", b), 0);
    CHECK(strcmp(b, "D:\\PROG.EXE") == 0);
    CHECK(strcmp(falso_consultas, "/ram/PROG.EXE;/bootfs/PROG.EXE;") == 0);
    /* Without the file in PATH: 5, the reason of the first candidate; qualified, the only candidate. */
    CHECK_EQ(buscar("PROG.EXE", "", b), 5);
    CHECK_EQ(buscar("PROG.EXE", "E:\\", b), 5);
    CHECK_EQ(buscar("C:\\PROG.EXE", "D:\\", b), 5);
    CHECK(strcmp(falso_consultas, "/ram/PROG.EXE;") == 0);
    /* A wildcard: 206, without a query. */
    CHECK_EQ(buscar("PRO?.EXE", "D:\\", b), 206);
    CHECK_EQ(buscar("D:\\*.EXE", "", b), 206);
    CHECK(strcmp(falso_consultas, "") == 0);
    /* A drive without a volume: 15; a missing directory: 3, relative or qualified. */
    CHECK_EQ(buscar("Q:\\PROG.EXE", "D:\\", b), 15);
    falso_sin_directorio = ";/ram/NODIR/X.EXE;/bootfs/NODIR/X.EXE;";
    CHECK_EQ(buscar("NODIR\\X.EXE", "D:\\", b), 3);
    CHECK(strcmp(falso_consultas, "/ram/NODIR/X.EXE;/bootfs/NODIR/X.EXE;") == 0);
    CHECK_EQ(buscar("C:\\NODIR\\X.EXE", "", b), 3);
    /* The reason is the one of the first candidate: a PATH entry without the directory leaves a 2. */
    falso_sin_directorio = ";/bootfs/NADA.EXE;";
    CHECK_EQ(buscar("NADA.EXE", "D:\\", b), 2);
    /* No .EXE is added (H10 R1). */
    CHECK_EQ(buscar("PROG", "D:\\", b), 2);
    falso_sin_directorio = "";
    falso_directorios = "";

    /* A device failure in a PATH entry: with the file in a later entry, it runs. */
    falso_existe_falla = ";/disk/PROG.EXE;/disk/SUB/PROG.EXE;";
    CHECK_EQ(buscar("PROG.EXE", "E:\\;D:\\", b), 0);
    CHECK(strcmp(b, "D:\\PROG.EXE") == 0);
    CHECK_EQ(falla_busqueda, OS_OK);
    /* Without it: 21 with the full path of the first candidate that failed so, and its status. */
    CHECK_EQ(buscar("PROG.EXE", "E:\\SUB;E:\\", b), 21);
    CHECK(strcmp(b, "E:\\SUB\\PROG.EXE") == 0);
    CHECK_EQ(falla_busqueda, OS_IO_ERROR);
    CHECK(strcmp(falso_consultas, "/ram/PROG.EXE;/disk/SUB/PROG.EXE;/disk/PROG.EXE;") == 0);
    falso_existe_falla_st = OS_CORRUPT;
    CHECK_EQ(buscar("E:\\PROG.EXE", "D:\\", b), 21);
    CHECK(strcmp(b, "E:\\PROG.EXE") == 0);
    CHECK_EQ(falla_busqueda, OS_CORRUPT);
    /* A device failure in the current directory wins over the 2 of the other candidates. */
    falso_existe_falla = ";/ram/NADA.EXE;";
    CHECK_EQ(buscar("NADA.EXE", "D:\\", b), 21);
    CHECK(strcmp(b, "C:\\NADA.EXE") == 0);
    falso_existe_falla = "";
}

/* --- Spec H7, R1: the modules of a process for files (D-288, D-289) ----------------------------- */

static void modulos_para_files(void)
{
    struct os2exec_proc *p = 0, *q = 0;
    char nombre[32];
    uint32_t len = 99, hmod, otro;
    int dos;

    preparar();
    CHECK_EQ(crear("HELLO.EXE", &config, &p), OS_OK);
    if (p == 0)
        return;
    /* One files.hold per instance (EXE and DLLs), read and deny write (0x1 | 0x8), and MODE_DENY_REMOVE (0x20; Spec SG, 4.3), «/bootfs/<NAME>». */
    CHECK_EQ(falso_holds, (int)p->n);
    CHECK_EQ(p->retenciones, p->n);
    CHECK(p->n >= 2);
    CHECK(strncmp(falso_retenciones, "1 41 /bootfs/HELLO.EXE;", 23) == 0);
    CHECK(strstr(falso_retenciones, "1 41 /bootfs/DOSCALLS.DLL;") != NULL);
    /* DosQueryModuleName: D:\<NAME>, upper case, the zero counted in cap. */
    hmod = os2exec_hmod(p->inst[0].mod);
    CHECK_EQ(os2exec_nombre_modulo(&x, p, hmod, nombre, sizeof nombre, &len), 0);
    CHECK_EQ(len, 12);
    CHECK(strcmp(nombre, "D:\\HELLO.EXE") == 0);
    CHECK_EQ(os2exec_nombre_modulo(&x, p, hmod, nombre, 13, &len), 0);
    CHECK_EQ(os2exec_nombre_modulo(&x, p, hmod, nombre, 12, &len), ERROR_BAD_LENGTH);
    CHECK_EQ(len, 0);
    CHECK_EQ(os2exec_nombre_modulo(&x, p, hmod, nombre, 4, &len), ERROR_BAD_LENGTH);
    dos = indice("DOSCALLS.DLL");
    CHECK(dos >= 0);
    CHECK_EQ(os2exec_nombre_modulo(&x, p, os2exec_hmod((uint32_t)dos), nombre, sizeof nombre, &len), 0);
    CHECK(strcmp(nombre, "D:\\DOSCALLS.DLL") == 0);
    CHECK_EQ(os2exec_nombre_modulo(&x, p, 0, nombre, sizeof nombre, &len), ERROR_INVALID_HANDLE);
    CHECK_EQ(os2exec_nombre_modulo(&x, p, x.nmod + 1, nombre, sizeof nombre, &len), ERROR_INVALID_HANDLE);
    /* A module of the registry that p did not load: not one of its modules. */
    CHECK_EQ(crear("PNADA.EXE", &config, &q), OS_OK);
    if (q != 0) {
        otro = os2exec_hmod(q->inst[0].mod);
        CHECK_EQ(os2exec_nombre_modulo(&x, p, otro, nombre, sizeof nombre, &len), ERROR_INVALID_HANDLE);
        CHECK_EQ(os2exec_nombre_modulo(&x, q, otro, nombre, sizeof nombre, &len), 0);
        CHECK(strcmp(nombre, "D:\\PNADA.EXE") == 0);
        CHECK_EQ(os2exec_terminar(&x, q, OS2EXEC_EXIT, 0), OS_OK);
    }
    CHECK_EQ(os2exec_terminar(&x, p, OS2EXEC_EXIT, 0), OS_OK);

    /* A failed hold after others: the process ends (START_FAILED); in os2sel4 its
     * proclife.exit frees the holds taken (D-289, 3). Since Spec H10 (H10a;
     * D-343, 5) every module is held before it is read, so a missing DLL
     * costs the hold of the EXE and one search call; none stays. */
    preparar();
    falso_hold_falla = 2;
    falso_log[0] = 0;
    CHECK_EQ(crear("HELLO.EXE", &config, &p), OS_BUSY);
    CHECK(err.detalle != NULL && strcmp(err.detalle, "files.hold") == 0);
    CHECK_EQ(falso_holds, 2);
    CHECK(strstr(falso_log, "terminate 1 3,0 ") != NULL);
    CHECK(os2exec_proc_de(&x, 1) == 0);
    falso_hold_falla = 0;
    falso_holds = 0;
    CHECK_EQ(crear("PNOMOD.EXE", &config, &p), OS_NOT_FOUND);
    CHECK_EQ(falso_holds, 2);
    CHECK(strcmp(falso_retenciones, "1 41 /bootfs/HELLO.EXE;1 41 /bootfs/DOSCALLS.DLL;"
                                    "2 41 /bootfs/PNOMOD.EXE;2 41 /bootfs/AUSENTE.DLL;") == 0);
    CHECK_EQ(falso_retenidas(0), 0);
}

/* --- Test 7 in lib/os2exec: every private reservation stays below the floor ----------------- */

static void limite_global(void)
{
    struct os2exec_proc *p = 0;
    uint32_t i, base;

    preparar();
    CHECK_EQ(crear("PINI2.EXE", &config, &p), OS_OK);
    if (p == 0)
        return;
    for (i = 0; i < p->arena.n; i++)
        CHECK(p->arena.r[i].base + p->arena.r[i].size <= x.global.piso);
    CHECK(arena_techo(&p->arena) <= x.global.piso);
    /* DosAllocMem of the whole hole below the floor and no more. */
    CHECK_EQ(arena_reservar(&p->arena, ARENA_PRIVADA, x.global.piso - arena_techo(&p->arena) + 0x10000, 0,
                            0x3, ARENA_ORIGEN_ALLOC, &base), 8);
    CHECK_EQ(os2exec_terminar(&x, p, OS2EXEC_EXIT, 0), OS_OK);
}

/* --- Startup protocol (D-150) --------------------------------------------------------------- */

static void protocolo(void)
{
    struct os2exec_proc *p = 0;
    uint32_t eip, esp, tib, pgdir, tlm, mod = 0, bloque, pid;

    /* start_done: once, after thread_start; frees the block. */
    preparar();
    CHECK_EQ(crear("PINI2.EXE", &config, &p), OS_OK);
    if (p == 0)
        return;
    pid = (uint32_t)os_procid_v(p->proc);
    CHECK_EQ(os2exec_start_done(&x, p), OS_INVALID_ARGUMENT);   /* before thread_start */
    CHECK_EQ(os2exec_thread_start(p, 1, &eip, &esp, &tib, &pgdir, &tlm, &env_prueba), OS_OK);
    bloque = p->bloque;
    CHECK(falso_mem(pid, bloque, 4) != NULL);
    CHECK_EQ(os2exec_start_done(&x, p), OS_OK);
    CHECK(falso_mem(pid, bloque, 4) == NULL);
    CHECK_EQ(arena_buscar(&p->arena, bloque), -1);
    CHECK(p->inst[1].inicializada && p->inst[2].inicializada);
    CHECK_EQ(os2exec_start_done(&x, p), OS_INVALID_ARGUMENT);   /* repeated */
    CHECK_EQ(os2exec_start_fail(&x, p, p->orden[0], &mod), OS_INVALID_ARGUMENT);   /* after start_done */
    CHECK_EQ(os2exec_terminar(&x, p, OS2EXEC_EXIT, 0), OS_OK);

    /* start_fail: unknown hmod and hmod without entry routine are rejected. */
    preparar();
    CHECK_EQ(crear("PINI2.EXE", &config, &p), OS_OK);
    if (p == 0)
        return;
    CHECK_EQ(os2exec_start_fail(&x, p, p->orden[0], &mod), OS_INVALID_ARGUMENT);   /* before thread_start */
    CHECK_EQ(os2exec_thread_start(p, 1, &eip, &esp, &tib, &pgdir, &tlm, &env_prueba), OS_OK);
    CHECK_EQ(os2exec_start_fail(&x, p, 77, &mod), OS_INVALID_ARGUMENT);
    CHECK_EQ(os2exec_start_fail(&x, p, os2exec_hmod((uint32_t)indice("DOSCALLS.DLL")), &mod), OS_INVALID_ARGUMENT);
    /* The second one fails: the first stays initialized, the rest do not. */
    CHECK_EQ(p->llamadas, 0);
    CHECK_EQ(os2exec_start_fail(&x, p, p->orden[1], &mod), OS_OK);
    CHECK_EQ(p->llamadas, 2);   /* the failed one and the one before it (D-250, 7) */
    CHECK_EQ(mod, indice("INI2.DLL"));
    CHECK_EQ(p->inst[2].mod, indice("INI.DLL"));
    CHECK(p->inst[2].inicializada);
    CHECK(!p->inst[1].inicializada);   /* INI2 */
    CHECK_EQ(os2exec_start_fail(&x, p, p->orden[1], &mod), OS_INVALID_ARGUMENT);   /* repeated */
    CHECK_EQ(os2exec_start_done(&x, p), OS_INVALID_ARGUMENT);
    CHECK_EQ(os2exec_terminar(&x, p, OS2EXEC_EXIT, 0), OS_OK);
}

/*
 * Phase 1 of the termination (Spec S13, R1; D-250, 4; D-251, 4 and 5): every
 * thread stopped, thread 1 last, without the end of a thread: TID,
 * generation, stack, TIB and regions stay; the pending waits are handed back
 * to be dropped. Then the restart of thread 1 (D-251, 2 and 3): epoch_clear
 * of its slot, its stopped TCB reused and the termination entry in its
 * thread_start, with the same identity.
 */
static void terminacion_fase1(void)
{
    uint64_t f[OS2EXEC_MAX_HILOS];
    struct os2exec_proc *p = 0;
    uint32_t eip, esp, tib, pgdir, tlm, tid = 0, nf = 99, regiones, i, gen[6];
    uint64_t pid;

    preparar();
    banco_capacidad = GEN_DEFERRED_SLOTS_OS2;
    banco_ocupadas = 0;
    CHECK_EQ(crear("PINI2.EXE", &config, &p), OS_OK);
    if (p == 0)
        return;
    pid = os_procid_v(p->proc);
    CHECK_EQ(p->llamadas, 0);
    CHECK_EQ(os2exec_thread_start(p, 1, &eip, &esp, &tib, &pgdir, &tlm, &env_prueba), OS_OK);
    CHECK_EQ(os2exec_start_done(&x, p), OS_OK);
    CHECK_EQ(p->llamadas, p->n_init);
    /* TIDs 2 to 4 started, TID 5 created with CREATE_SUSPENDED. */
    for (i = 0; i < 3; i++)
        CHECK_EQ(os2exec_crear_hilo(&x, p, 1, 0, 0, 0, 0x1000, &tid, &err), 0);
    CHECK_EQ(os2exec_crear_hilo(&x, p, 1, 0, 0, OS2EXEC_CREATE_SUSPENDED, 0x1000, &tid, &err), 0);
    CHECK_EQ(tid, 5);
    /* Thread 3 waits for thread 2 (token 1) and thread 1 for any thread (token 2). */
    CHECK_EQ(esperar(p, 3, 2, 0), OS2EXEC_ESPERA_DIFERIDA);
    CHECK_EQ(esperar(p, 1, 0, 0), OS2EXEC_ESPERA_DIFERIDA);
    p->hilos[2].generacion = 7;   /* as if TCB 3 had been reused before */
    for (i = 0; i < 5; i++)
        gen[i] = os2exec_hilo_de_tcb(p, i + 1)->generacion;
    regiones = (uint32_t)falso_regiones_de(pid);
    falso_descartados = 0;

    CHECK_EQ(os2exec_detener(&x, p, f, &nf, &err), OS_OK);
    CHECK_EQ(nf, 2);
    CHECK(f[0] == 1 && f[1] == 2);   /* the token of thread 3, then the one of thread 1, stopped last */
    CHECK_EQ(falso_detenidos(pid) & 0x3E, 0x3E);
    CHECK_EQ(falso_descartados & 0x3E, 0x3E);
    for (i = 0; i < 5; i++) {
        const struct os2exec_hilo *h = os2exec_hilo_de_tcb(p, i + 1);

        CHECK(h != NULL);
        if (h == NULL)
            continue;
        CHECK_EQ(h->estado, OS2EXEC_HILO_DETENIDO);
        CHECK_EQ(h->tid, i + 1);
        CHECK_EQ(h->generacion, gen[i]);   /* not the end of a thread (D-251, 4) */
        CHECK_EQ(h->esperando, 0);
        CHECK_EQ(leer32(pid, h->tib + 0x18), i + 1);   /* its TIB block stays */
    }
    CHECK_EQ((uint32_t)falso_regiones_de(pid), regiones);   /* no stack nor region released */
    CHECK_EQ(internas_de(pid, 2), 3);
    /* Stopping again stops nothing more. */
    falso_log[0] = 0;
    CHECK_EQ(os2exec_detener(&x, p, f, &nf, &err), OS_OK);
    CHECK_EQ(nf, 0);
    CHECK(strstr(falso_log, "stop_thread") == NULL);
    /* The stopped slots are not free: no later thread can take them (D-250, 4). */
    CHECK(os2exec_hilo_de_tcb(p, 2) != NULL);

    /* The restart needs DOS_TERM_ENTRY: without it, an internal error. */
    p->eip_term = 0;
    CHECK_EQ(os2exec_reiniciar_uno(&x, p, &err), OS_INTERNAL);
    CHECK_EQ(falso_epocas_limpiadas, 0);
    p->eip_term = 0x1C0F1234;
    falso_epoca_falla = 1;
    CHECK_EQ(os2exec_reiniciar_uno(&x, p, &err), OS_INTERNAL);
    CHECK(err.detalle != NULL && strcmp(err.detalle, "vmctl.epoch_clear") == 0);
    CHECK_EQ(p->hilos[0].estado, OS2EXEC_HILO_DETENIDO);
    falso_epoca_falla = 0;
    falso_arrancados = 0;
    CHECK_EQ(os2exec_reiniciar_uno(&x, p, &err), OS_OK);
    CHECK_EQ(falso_epocas_limpiadas, 1u << 1);
    CHECK_EQ(falso_detenidos(pid) & 1u << 1, 0);   /* TCB 1 reused by task.create_thread */
    CHECK_EQ(falso_arrancados, 1u << 1);
    CHECK_EQ(p->hilos[0].estado, OS2EXEC_HILO_ARRANCADO);
    CHECK_EQ(p->hilos[0].tid, 1);
    CHECK_EQ(p->hilos[0].generacion, gen[0]);
    /* Its thread_start: the termination entry, the top of the stack of the EXE, its own TIB. */
    CHECK_EQ(os2exec_thread_start(p, 1, &eip, &esp, &tib, &pgdir, &tlm, &env_prueba), OS_OK);
    CHECK_EQ(eip, 0x1C0F1234);
    CHECK_EQ(esp, p->esp0 + 4);
    CHECK_EQ(tib, p->hilos[0].tib);
    CHECK_EQ(pgdir, OS2EXEC_BLOQUE_HILO(1));
    /* Once per start; the other threads stay stopped. */
    CHECK_EQ(os2exec_thread_start(p, 1, &eip, &esp, &tib, &pgdir, &tlm, &env_prueba), OS_INVALID_ARGUMENT);
    CHECK_EQ(os2exec_thread_start(p, 2, &eip, &esp, &tib, &pgdir, &tlm, &env_prueba), OS_INVALID_ARGUMENT);
    /*
     * DosWaitThread from a routine (Spec S13, R2; provisional, not observed): a
     * stopped thread answers as one that ended, 309 at once, without a token.
     */
    banco_ocupadas = 0;
    CHECK_EQ(esperar(p, 1, 2, 0), ERROR_INVALID_THREADID);
    CHECK_EQ(esperar(p, 1, 5, OS2EXEC_DCWW_NOWAIT), ERROR_INVALID_THREADID);
    CHECK_EQ(esperar(p, 1, 0, 0), ERROR_INVALID_THREADID);
    CHECK_EQ(esperar(p, 1, 0, OS2EXEC_DCWW_NOWAIT), ERROR_INVALID_THREADID);
    CHECK_EQ(banco_ocupadas, 0);
    CHECK_EQ(p->hilos[0].esperando, 0);
    /* DosResumeThread on a stopped thread too: 309, as for one that ended (Spec S13, R3; provisional). */
    CHECK_EQ(os2exec_reanudar_hilo(&x, p, 5, &err), ERROR_INVALID_THREADID);   /* the suspended one */
    CHECK_EQ(os2exec_reanudar_hilo(&x, p, 2, &err), ERROR_INVALID_THREADID);

    /* An exception inside a routine: thread 1 is stopped and restarted again (D-250, 6). */
    falso_log[0] = 0;
    CHECK_EQ(os2exec_detener(&x, p, f, &nf, &err), OS_OK);
    CHECK_EQ(nf, 0);
    CHECK_EQ(strncmp(falso_log, "stop_thread ", 12), 0);
    CHECK_EQ(p->hilos[0].estado, OS2EXEC_HILO_DETENIDO);
    falso_hilo_falla = 1;   /* task.create_thread fails: D-251 (7) */
    CHECK_EQ(os2exec_reiniciar_uno(&x, p, &err), OS_NO_MEMORY);
    CHECK(err.detalle != NULL && strcmp(err.detalle, "task.create_thread") == 0);
    falso_hilo_falla = 0;
    CHECK_EQ(os2exec_terminar(&x, p, OS2EXEC_EXIT, 0), OS_OK);
}

/*
 * Internal regions of thread tid (Spec S10, R3; D-205): GDT read-only, per-thread
 * block (directory and table, provisionally read-write) and thread-local frame
 * read-write, all committed and INTERNAL; commit and release without the flag
 * are rejected.
 */
static void internas(uint32_t tid)
{
    static const struct {
        uint32_t addr, size, prot;
    } esperadas[] = {
        { 0, OS2EXEC_GDT_TAM, OS2EXEC_PROT_R },
        { 1, OS2EXEC_BLOQUE_TLM, OS2EXEC_PROT_R | OS2EXEC_PROT_W },
        { 2, 0x1000, OS2EXEC_PROT_R | OS2EXEC_PROT_W },
    };
    unsigned i, j;

    for (i = 0; i < 3; i++) {
        uint32_t addr = esperadas[i].addr == 0   ? OS2EXEC_GDT(tid)
                        : esperadas[i].addr == 1 ? OS2EXEC_BLOQUE_HILO(tid)
                                                 : OS2EXEC_BLOQUE_HILO(tid) + OS2EXEC_BLOQUE_TLM;
        const struct falso_region *r = 0;

        for (j = 0; j < FALSO_MAX_REGIONES; j++) {
            if (falso_regiones[j].usada && falso_regiones[j].proc == 1 && falso_regiones[j].addr == addr)
                r = &falso_regiones[j];
        }
        CHECK(r != 0);
        if (r == 0)
            continue;
        CHECK_EQ(r->size, esperadas[i].size);
        CHECK_EQ(r->prot, esperadas[i].prot);
        CHECK(r->comprometida && r->interna);
        CHECK_EQ(falso_ops.commit(0, os_procid(1), addr, 0x1000, OS2EXEC_PROT_R, 0), OS_INVALID_ARGUMENT);
        CHECK_EQ(falso_ops.release(0, os_procid(1), addr, 0), OS_INVALID_ARGUMENT);
    }
}

/* --- Sequences (Spec S8, «Secuencias de la personalidad»; D-133) ------------------------------ */

static void secuencias(void)
{
    struct os2exec_proc *p = 0;

    preparar();
    CHECK_EQ(crear("HELLO.EXE", &config, &p), OS_OK);
    if (p == 0)
        return;
    CHECK(strcmp(falso_log, "create 1 space_create 1 install 1 install 1 install 1 window_create 1 create_thread 1 "
                            "start_thread 1 ") == 0);
    /* 2 EXE objects, TIB, environment, block, GDT, per-thread block (2), 2 of DOSCALLS and NLS,
     * and the LDT (Spec H6b, R3). */
    CHECK_EQ(falso_regiones_de(1), 12);
    CHECK(falso_mem(1, OS2EXEC_GDT(1), OS2EXEC_GDT_TAM) != NULL);
    internas(1);
    falso_log[0] = 0;
    CHECK_EQ(os2exec_terminar(&x, p, OS2EXEC_EXIT, 0), OS_OK);
    CHECK(strcmp(falso_log, "terminate 1 0,0 ") == 0);
    CHECK_EQ(falso_regiones_de(1), 0);
    CHECK_EQ(x.mod[indice("DOSCALLS.DLL")].instancias, 0);
    CHECK(os2exec_proc_de(&x, 1) == 0);

    /* A load failure ends the process through proc with START_FAILED (Spec S9). */
    falso_log[0] = 0;
    CHECK_EQ(crear("PNOMOD.EXE", &config, &p), OS_NOT_FOUND);
    CHECK(strcmp(falso_log, "create 2 space_create 2 terminate 2 3,0 ") == 0);
    CHECK_EQ(falso_regiones_de(2), 0);
    CHECK(strcmp(err.modulo, "AUSENTE.DLL") == 0);

    /* So does a failure of objects.install. */
    falso_log[0] = 0;
    falso_install_falla = 2;
    CHECK_EQ(crear("HELLO.EXE", &config, &p), OS_QUOTA_EXCEEDED);
    CHECK(strcmp(err.detalle, "objects.install") == 0);
    CHECK(strstr(falso_log, "install 3 install 3 terminate 3 3,0 ") != NULL);
    CHECK_EQ(falso_regiones_de(3), 0);
    falso_install_falla = 0;

    /* Spec H7, R3 (D-287, 3): a child inherits from its parent and installs nothing. */
    {
        struct os2exec_config hijo = config;

        hijo.padre = os_procid_make(1, 1);
        falso_log[0] = 0;
        CHECK_EQ(crear("HELLO.EXE", &hijo, &p), OS_OK);
        CHECK(strstr(falso_log, "inherit 4 ") != NULL);
        CHECK(strstr(falso_log, "install") == NULL);
        CHECK_EQ(os2exec_terminar(&x, p, OS2EXEC_EXIT, 0), OS_OK);
        /* A failed inherit ends the child like a failed install (all or nothing in objects). */
        falso_log[0] = 0;
        falso_inherit_falla = 1;
        CHECK_EQ(crear("HELLO.EXE", &hijo, &p), OS_QUOTA_EXCEEDED);
        CHECK(strcmp(err.detalle, "objects.inherit") == 0);
        CHECK(strstr(falso_log, "inherit 5 terminate 5 3,0 ") != NULL);
        CHECK_EQ(falso_regiones_de(5), 0);
        falso_inherit_falla = 0;
    }

    /* task.create fails: nothing else is called. */
    falso_log[0] = 0;
    falso_task_falla = 1;
    CHECK_EQ(crear("HELLO.EXE", &config, &p), OS_INVALID_ARGUMENT);
    CHECK_EQ(falso_log[0], 0);
}

/* --- Limit of processes (Spec S9, R6; D-199) ------------------------------------------------- */

/* os2_max_procs of servers.toml (16) live processes; one more ends with START_FAILED. */
static void limite_de_procesos(void)
{
    struct os2exec_proc *p = 0;
    struct os2exec_error e;
    char esperado[64];
    unsigned i;

    CHECK_EQ(OS2EXEC_MAX_PROCS, GEN_OS2_MAX_PROCS);
    CHECK_EQ(OS2EXEC_MAX_PROCS, 16);
    preparar();
    for (i = 0; i < OS2EXEC_MAX_PROCS; i++)
        CHECK_EQ(os2exec_proc_crear(&x, &config, &p, &e), OS_OK);
    falso_log[0] = 0;
    CHECK_EQ(os2exec_proc_crear(&x, &config, &p, &e), OS_QUOTA_EXCEEDED);
    CHECK(e.detalle != NULL && strcmp(e.detalle, "procesos") == 0);
    CHECK_EQ(e.valor, 16);
    snprintf(esperado, sizeof esperado, "create 17 space_create 17 terminate 17 3,0 ");
    CHECK(strcmp(falso_log, esperado) == 0);
    for (i = 0; i < OS2EXEC_MAX_PROCS; i++)
        CHECK_EQ(os2exec_terminar(&x, &x.procs[i], OS2EXEC_EXIT, 0), OS_OK);
    CHECK_EQ(os2exec_proc_crear(&x, &config, &p, &e), OS_OK);   /* room again */
}

/* --- Pending release (precision of D-198, BUG-001) ---------------------------------------------- */

static uint32_t instancias_totales(void)
{
    uint32_t i, n = 0;

    for (i = 0; i < x.nmod; i++)
        n += x.mod[i].instancias;
    return n;
}

/*
 * proc.terminate without OK keeps the entry, its regions, the instance
 * counters and the slot; each pass makes one proc.query and touches no
 * thread (the exit routines never run again). CLEANUP_PENDING, an error or
 * RUNNING keep it (RUNNING warns); EXITED or NOT_FOUND free it.
 */
static void liberacion_pendiente(void)
{
    static const struct { enum os_status st; uint32_t estado; } conservan[] = {
        { OS_OK, 2 /* CLEANUP_PENDING */ }, { OS_INTERNAL, 0 }, { OS_ACCESS_DENIED, 0 }, { OS_OK, OS2EXEC_PROC_RUNNING },
    };
    static const struct { enum os_status st; uint32_t estado; } liberan[] = {
        { OS_OK, OS2EXEC_PROC_EXITED }, { OS_NOT_FOUND, 0 },
    };
    struct os2exec_proc *p = 0, *q = 0;
    uint32_t pid, regiones, instancias, arrancados, k, j;
    char esperado[96];

    for (j = 0; j < sizeof liberan / sizeof liberan[0]; j++) {
        preparar();
        CHECK_EQ(crear("HELLO.EXE", &config, &p), OS_OK);
        pid = os_procid_index(p->proc);
        regiones = (uint32_t)falso_regiones_de(os_procid_v(p->proc));
        instancias = instancias_totales();
        CHECK(instancias > 0);
        falso_terminar_st = OS_BUSY;
        CHECK_EQ(os2exec_terminar(&x, p, OS2EXEC_EXIT, 0), OS_BUSY);
        CHECK(os2exec_proc_de(&x, pid) == p);
        CHECK(p->vivo && p->liberando);
        CHECK_EQ((uint32_t)falso_regiones_de(os_procid_v(p->proc)), regiones);
        CHECK_EQ(instancias_totales(), instancias);
        /* The slot is not reused while pending; a termination in os2exec makes no query by itself. */
        falso_terminar_st = OS_OK;
        CHECK_EQ(crear("HELLO.EXE", &config, &q), OS_OK);
        CHECK(q != p);
        CHECK_EQ(os2exec_terminar(&x, q, OS2EXEC_EXIT, 0), OS_OK);
        CHECK_EQ(instancias_totales(), instancias);
        CHECK_EQ(falso_queries, 0);
        arrancados = falso_arrancados;
        for (k = 0; k < sizeof conservan / sizeof conservan[0]; k++) {
            falso_query_st = conservan[k].st;
            falso_query_estado = conservan[k].estado;
            falso_log[0] = 0;
            falso_avisos[0] = 0;
            os2exec_liberar_pendientes(&x);
            CHECK_EQ(falso_queries, (int)k + 1);
            snprintf(esperado, sizeof esperado, "query %llu ", (unsigned long long)os_procid_v(p->proc));
            CHECK(strcmp(falso_log, esperado) == 0);
            CHECK(os2exec_proc_de(&x, pid) == p && p->liberando);
            CHECK_EQ(instancias_totales(), instancias);
            if (conservan[k].estado == OS2EXEC_PROC_RUNNING && conservan[k].st == OS_OK)
                snprintf(esperado, sizeof esperado, "os2: liberacion pendiente con proc RUNNING pid=%u\n", pid);
            else
                esperado[0] = 0;
            CHECK(strcmp(falso_avisos, esperado) == 0);
        }
        falso_query_st = liberan[j].st;
        falso_query_estado = liberan[j].estado;
        falso_avisos[0] = 0;
        os2exec_liberar_pendientes(&x);
        CHECK_EQ(falso_queries, (int)k + 1);
        CHECK(os2exec_proc_de(&x, pid) == 0);
        CHECK(!p->vivo && !p->liberando);
        CHECK_EQ(instancias_totales(), 0);
        snprintf(esperado, sizeof esperado, "os2: liberacion completada pid=%u\n", pid);
        CHECK(strcmp(falso_avisos, esperado) == 0);
        /* No thread was created or started by the passes. */
        CHECK_EQ(falso_arrancados, arrancados);
        /* Nothing pending: the next pass makes no query. */
        os2exec_liberar_pendientes(&x);
        CHECK_EQ(falso_queries, (int)k + 1);
    }
}

/* A startup failure before the slot exists: no entry to keep; the status of proc.terminate goes to COM2. */
static void arranque_fallido_sin_entrada(void)
{
    struct os2exec_proc *p = 0;
    struct os2exec_error e;
    char esperado[96];
    unsigned i;

    preparar();
    for (i = 0; i < OS2EXEC_MAX_PROCS; i++)
        CHECK_EQ(os2exec_proc_crear(&x, &config, &p, &e), OS_OK);
    CHECK_EQ(os2exec_proc_crear(&x, &config, &p, &e), OS_QUOTA_EXCEEDED);
    CHECK_EQ(falso_avisos[0], 0);   /* OK: nothing logged */
    falso_terminar_st = OS_BUSY;
    CHECK_EQ(os2exec_proc_crear(&x, &config, &p, &e), OS_QUOTA_EXCEEDED);
    snprintf(esperado, sizeof esperado, "os2: arranque fallido, proc.terminate estado=%u\n", (unsigned)OS_BUSY);
    CHECK(strcmp(falso_avisos, esperado) == 0);
    CHECK_EQ(falso_queries, 0);
}

/* --- Implicit DOSCALLS (implementation decision 7) --------------------------------------------- */

static void doscalls_implicita(void)
{
    struct os2exec_proc *p = 0;
    uint32_t eip, esp, tib, pgdir, tlm;

    preparar();
    CHECK_EQ(crear("PNADA.EXE", &config, &p), OS_OK);
    if (p == 0)
        return;
    CHECK_EQ(p->n, 2);
    CHECK_EQ(p->inst[1].mod, indice("DOSCALLS.DLL"));
    CHECK_EQ(x.mod[indice("DOSCALLS.DLL")].instancias, 1);
    CHECK_EQ(os2exec_thread_start(p, 1, &eip, &esp, &tib, &pgdir, &tlm, &env_prueba), OS_OK);
    CHECK(eip >= x.mod[indice("DOSCALLS.DLL")].base);
    CHECK_EQ(os2exec_terminar(&x, p, OS2EXEC_EXIT, 0), OS_OK);

    /* Without DOSCALLS.DLL in the bootfs: NOT_FOUND with detail «DOSCALLS». */
    falso_init();
    falso_agregar_fixture("PNADA.EXE", "PNADA.EXE");
    os2exec_init(&x, &falso_ops);
    CHECK_EQ(crear("PNADA.EXE", &config, &p), OS_NOT_FOUND);
    CHECK(err.detalle != NULL && strcmp(err.detalle, "DOSCALLS") == 0);
    CHECK(strcmp(err.modulo, "DOSCALLS.DLL") == 0);
}

/* --- DosQueryMem (Spec S10, R6b; D-237) --------------------------------------------- */

static uint32_t q_len, q_flags;

static uint32_t consultar(const struct os2exec_proc *p, uint32_t addr, uint32_t size)
{
    return os2exec_consultar_mem(&x, p, addr, size, &q_len, &q_flags);
}

static void consulta_mem(void)
{
    struct os2exec_proc *p = 0;
    struct lx_object o;
    uint32_t mod, base, fin, a = 0;
    int r;

    preparar();
    CHECK_EQ(crear("PINI2.EXE", &config, &p), OS_OK);
    if (p == 0)
        return;
    /* An object of the EXE: vsize committed with its LX flags, then reserved up to its 64 KB. */
    mod = (uint32_t)indice("PINI2.EXE");
    CHECK(lx_object(&x.mod[mod].lx, 1, &o) == LX_OK);
    base = os2exec_base_objeto(&x, mod, 1);
    r = arena_contiene(&p->arena, base);
    CHECK(r >= 0);
    if (r < 0)
        return;
    fin = p->arena.r[r].base + p->arena.r[r].size;
    CHECK_EQ(consultar(p, base, 0x100000), 0);
    CHECK_EQ(q_len, o.vsize);
    CHECK_EQ(q_flags, (o.flags & 7) | PAG_COMMIT | PAG_BASE);
    CHECK_EQ(consultar(p, base + o.vsize, 0x100000), 0);
    CHECK_EQ(q_len, fin - base - o.vsize);
    CHECK_EQ(q_flags, (o.flags & 7) | (o.vsize < 0x1000 ? PAG_BASE : 0));
    /* An object of a DLL of the process: shared by class. */
    mod = (uint32_t)indice("INI.DLL");
    CHECK(lx_object(&x.mod[mod].lx, 1, &o) == LX_OK);
    base = os2exec_base_objeto(&x, mod, 1);
    CHECK_EQ(consultar(p, base, 0x100000), 0);
    CHECK_EQ(q_len, o.vsize);
    CHECK_EQ(q_flags, (o.flags & 7) | PAG_COMMIT | PAG_SHARED | PAG_BASE);
    /* The thread-local memory block: 0xAC bytes committed, the rest reserved (TLM). */
    CHECK_EQ(consultar(p, ARENA_TLM + 0x30, 0x10000 - 0x30), 0);
    CHECK_EQ(q_len, 0x7C);
    CHECK_EQ(q_flags, 0x12013);
    CHECK_EQ(consultar(p, ARENA_TLM + 0xA8, 0x10000 - 0xA8), 0);
    CHECK_EQ(q_len, 4);
    CHECK_EQ(consultar(p, ARENA_TLM + 0xAC, 0x10000), 0);
    CHECK_EQ(q_len, 0xFF54);
    CHECK_EQ(q_flags, 0x12003);
    CHECK_EQ(consultar(p, ARENA_TLM + 0x1000, 0xF000), 0);
    CHECK_EQ(q_len, 0xF000);
    CHECK_EQ(q_flags, 0x2003);
    /* DosAllocMem of 0x3000 committed: byte granularity, limited by size (QUERYMEM). */
    CHECK_EQ(os2mem_dos_alloc(&p->arena, &p->vm, 0x3000, PAG_READ | PAG_WRITE | PAG_COMMIT, &a), 0);
    CHECK_EQ(consultar(p, a, 0x10000), 0);
    CHECK_EQ(q_len, 0x3000);
    CHECK_EQ(q_flags, 0x10013);
    CHECK_EQ(consultar(p, a + 0x1003, 0x1000), 0);
    CHECK_EQ(q_len, 0x1000);
    CHECK_EQ(q_flags, 0x13);
    CHECK_EQ(consultar(p, a + 0x2FFF, 1), 0);
    CHECK_EQ(q_len, 1);
    CHECK_EQ(consultar(p, a + 0x3000, 0x1000), 0);
    CHECK_EQ(q_len, 0x1000);
    CHECK_EQ(q_flags, 0x3);
    CHECK_EQ(consultar(p, a + 0xFFFF, 1), 0);
    CHECK_EQ(q_len, 1);
    CHECK_EQ(q_flags, 0x3);
    /* pcb = 0: 87; outside every object: 487, with *len = size and *flags = 0. */
    CHECK_EQ(consultar(p, a, 0), ERROR_INVALID_PARAMETER);
    CHECK_EQ(q_len, 0);
    CHECK_EQ(os2mem_dos_free(&p->arena, &p->vm, a), 0);
    CHECK_EQ(consultar(p, a, 0x1000), ERROR_INVALID_ADDRESS);
    CHECK_EQ(q_len, 0x1000);
    CHECK_EQ(q_flags, 0);
    CHECK_EQ(consultar(p, 0x20000000u, 0x1000), ERROR_INVALID_ADDRESS);
    CHECK_EQ(consultar(p, 0xF0000000u, 0x1000), ERROR_INVALID_ADDRESS);
    CHECK_EQ(os2exec_terminar(&x, p, OS2EXEC_EXIT, 0), OS_OK);
}

void pruebas_arranque(void);

/*
 * The transfer window of a thread (Spec S11, R4; D-221, D-223): created with
 * the thread, a failure undoes everything; drained before the slot is reused;
 * drained before thread 1 restarts for the exit routines (D-251, precision of
 * 9 November 2026), and a failed drain stops the restart.
 */
static void ventana_hilos(void)
{
    uint64_t f[OS2EXEC_MAX_HILOS];
    struct os2exec_proc *p = 0;
    struct os2exec_respuesta r[OS2EXEC_MAX_HILOS];
    uint64_t drop;
    uint32_t eip, esp, tib, pgdir, tlm, tid = 0, nf, regiones;
    uint64_t pid;

    preparar();
    falso_ventanas = falso_drenados = 0;
    CHECK_EQ(crear("PINI2.EXE", &config, &p), OS_OK);
    if (p == 0)
        return;
    pid = os_procid_v(p->proc);
    /* Thread 1 got its window before it started. */
    CHECK_EQ(falso_ventanas, 1u << 1);
    CHECK_EQ(os2exec_thread_start(p, 1, &eip, &esp, &tib, &pgdir, &tlm, &env_prueba), OS_OK);
    CHECK_EQ(os2exec_start_done(&x, p), OS_OK);

    /* A window that fails: 8 and nothing left of the thread. */
    regiones = (uint32_t)falso_regiones_de(pid);
    falso_ventana_falla = 1;
    CHECK_EQ(os2exec_crear_hilo(&x, p, 1, 0, 0, 0, 0x1000, &tid, &err), ERROR_NOT_ENOUGH_MEMORY);
    falso_ventana_falla = 0;
    CHECK_EQ(tid, 0);
    CHECK_EQ((uint32_t)falso_regiones_de(pid), regiones);
    CHECK_EQ(falso_ventanas, 1u << 1);

    /* task.create_thread fails after a new window: the window is undone too. */
    falso_hilo_falla = 1;
    CHECK(os2exec_crear_hilo(&x, p, 1, 0, 0, 0, 0x1000, &tid, &err) != 0);
    falso_hilo_falla = 0;
    CHECK_EQ(falso_ventanas, 1u << 1);
    CHECK_EQ((uint32_t)falso_regiones_de(pid), regiones);

    /* A thread gets its window; ending it drains its slot before the slot is free. */
    CHECK_EQ(os2exec_crear_hilo(&x, p, 1, 0, 0, 0, 0x1000, &tid, &err), 0);
    CHECK_EQ(tid, 2);
    CHECK_EQ(falso_ventanas, 1u << 1 | 1u << 2);
    CHECK_EQ(os2exec_hilo_salir(&x, p, 2, r, &drop, &err), 0);
    CHECK_EQ(falso_drenados, 1u << 2);
    /* The window stays with the slot (D-221): the next thread on it does not make a new one. */
    CHECK_EQ(falso_ventanas, 1u << 1 | 1u << 2);

    /* Termination: the drain of slot 1 is a barrier before the restart (D-251, precision). */
    p->eip_term = 0x1C0F1234;
    CHECK_EQ(os2exec_detener(&x, p, f, &nf, &err), OS_OK);
    falso_drenados = 0;
    falso_drenaje_falla = 1;
    falso_epocas_limpiadas = 0;
    CHECK_EQ(os2exec_reiniciar_uno(&x, p, &err), OS_INTERNAL);
    CHECK(err.detalle != NULL && strcmp(err.detalle, "xfer.drain") == 0);
    CHECK_EQ(falso_epocas_limpiadas, 0);   /* the restart did not go on: D-251 (7) */
    falso_drenaje_falla = 0;
    falso_log[0] = 0;
    CHECK_EQ(os2exec_reiniciar_uno(&x, p, &err), OS_OK);
    CHECK(strstr(falso_log, "xfer_drain") != NULL && strstr(falso_log, "epoch_clear") != NULL &&
          strstr(falso_log, "xfer_drain") < strstr(falso_log, "epoch_clear"));
    CHECK_EQ(falso_drenados, 1u << 1);
    CHECK_EQ(os2exec_terminar(&x, p, OS2EXEC_EXIT, 0), OS_OK);

    /* A failed drain at the end of a thread: internal error, the slot is not freed. */
    preparar();
    falso_ventanas = falso_drenados = 0;
    p = 0;
    CHECK_EQ(crear("PINI2.EXE", &config, &p), OS_OK);
    if (p == 0)
        return;
    CHECK_EQ(os2exec_thread_start(p, 1, &eip, &esp, &tib, &pgdir, &tlm, &env_prueba), OS_OK);
    CHECK_EQ(os2exec_start_done(&x, p), OS_OK);
    CHECK_EQ(os2exec_crear_hilo(&x, p, 1, 0, 0, 0, 0x1000, &tid, &err), 0);
    falso_drenaje_falla = 1;
    CHECK_EQ(os2exec_hilo_salir(&x, p, 2, r, &drop, &err), OS2EXEC_HILO_INTERNO);
    CHECK(err.detalle != NULL && strcmp(err.detalle, "xfer.drain") == 0);
    CHECK(os2exec_hilo_de_tcb(p, 2) != NULL);
    falso_drenaje_falla = 0;
    CHECK_EQ(os2exec_terminar(&x, p, OS2EXEC_EXIT, 0), OS_OK);
}

/*
 * LDT of the process in the personality (Spec H6b, R3; D-275): the list of
 * os2proc.ldt_objects, the pages of the LDT region and DosAllocMem and
 * DosFreeMem with the LDT.
 */
static void ldt_lista(void)
{
    struct os2exec_proc *p = 0;
    struct os2exec_ldt_obj o;
    uint32_t i, n, tid = 0, dir = 0, sz = 0, primero = 0, codigo = 0, lectura = 0, datos = 0;
    struct os2exec_hilo *h;

    preparar();
    CHECK_EQ(crear("HELLO.EXE", &config, &p), OS_OK);
    if (p == 0)
        return;
    /* Index 0: the selector 0x0007 (D-275, 4), read-only, of the process; page 0 committed. */
    CHECK(os2exec_ldt_objeto(p, 0, &i, &o));
    CHECK_EQ(i, 0);
    CHECK_EQ(o.dir, 0);
    CHECK_EQ(o.tam, 0x10000);
    CHECK_EQ(o.clase, OS2EXEC_LDT_LECTURA);
    CHECK_EQ(o.dueno, 0);
    CHECK(p->ldt_paginas & 1u);
    /* The objects of the 3 modules (2 + 2 + 1), the TIB reservation and the environment; not the startup block. */
    n = p->ldt_siguiente;
    CHECK_EQ(n, 1 + 5 + 2);
    for (i = 1; i < n; i++) {
        o = p->ldt[i];
        CHECK_EQ(o.dueno, 0);
        CHECK(o.dir != p->bloque);
        codigo += o.clase == OS2EXEC_LDT_CODIGO;
        lectura += o.clase == OS2EXEC_LDT_LECTURA;
        datos += o.clase == OS2EXEC_LDT_DATOS;
        /* Every object has the page of its strip committed. */
        CHECK(p->ldt_paginas & 1u << (o.dir / OS2EXEC_LDT_FRANJA));
        /* D-278 (1): the environment block, exact to the byte (not a whole page). */
        if (o.dir == p->entorno) {
            CHECK(o.tam != 0 && o.tam % 0x1000u != 0);
            sz = o.tam;
        }
    }
    CHECK(sz != 0);   /* the environment is listed */
    CHECK(codigo >= 3);   /* the code object of each module */
    CHECK_EQ(codigo + lectura + datos, n - 1);
    CHECK(p->ldt_paginas & 1u << (0x1E000000u / OS2EXEC_LDT_FRANJA) || p->ldt_paginas != 1u);
    /* A thread: its stack, owned by its TCB index; nothing more. */
    CHECK_EQ(os2exec_crear_hilo(&x, p, 1, 0x12345, 0, 0, 0x3000, &tid, &err), 0);
    h = os2exec_hilo_de_tcb(p, 2);
    CHECK(h != NULL);
    CHECK_EQ(p->ldt_siguiente, n + 1);
    if (h != NULL) {
        o = p->ldt[n];
        CHECK_EQ(o.dir, h->pila);
        CHECK_EQ(o.tam, 0x3000);
        CHECK_EQ(o.clase, OS2EXEC_LDT_DATOS);
        CHECK_EQ(o.dueno, 2);
    }
    /* desde drops the entries below it, and never goes past the end. */
    CHECK(os2exec_ldt_objeto(p, n, &i, &o));
    CHECK_EQ(i, n);
    CHECK_EQ(p->ldt_primero, n);
    CHECK(os2exec_ldt_objeto(p, 0, &i, &o));   /* an older desde does not bring them back */
    CHECK_EQ(i, n);
    CHECK(!os2exec_ldt_objeto(p, n + 5, &i, &o));
    CHECK_EQ(p->ldt_primero, n + 1);
    /* DosAllocMem with PAG_COMMIT: the pages of its strips, before the reply. */
    p->ldt_paginas = primero = 0;   /* as if none were committed yet */
    CHECK_EQ(os2exec_dos_alloc(&x, p, 0x1800001u, PAG_READ | PAG_WRITE | PAG_COMMIT, &dir), 0);
    CHECK(p->ldt_paginas != primero);
    for (i = dir / OS2EXEC_LDT_FRANJA; i <= (dir + 0x1800000u) / OS2EXEC_LDT_FRANJA; i++)
        CHECK(p->ldt_paginas & 1u << i);
    CHECK_EQ(p->ldt_paginas >> ((dir + 0x1800000u) / OS2EXEC_LDT_FRANJA + 1), 0);
    /* DosFreeMem: the committed bytes; 0 on an error. */
    CHECK_EQ(os2exec_dos_free(p, dir, &sz), 0);
    CHECK_EQ(sz, 0x1801000u);   /* rounded to pages */
    CHECK_EQ(os2exec_dos_free(p, dir, &sz), ERROR_INVALID_ADDRESS);
    CHECK_EQ(sz, 0);
    /* Only reserved: no descriptors, size 0. */
    CHECK_EQ(os2exec_dos_alloc(&x, p, 0x1000, PAG_READ, &dir), 0);
    CHECK_EQ(os2exec_dos_free(p, dir, &sz), 0);
    CHECK_EQ(sz, 0);
    /* A full list: QUOTA_EXCEEDED, and deshacer drops only the last entry. */
    n = p->ldt_siguiente;
    p->ldt_primero = n - OS2EXEC_LDT_OBJETOS + 1;
    CHECK_EQ(os2exec_ldt_agregar(&x, p, 0x100000, 0x1000, OS2EXEC_LDT_DATOS, 0), OS_OK);
    CHECK_EQ(os2exec_ldt_agregar(&x, p, 0x110000, 0x1000, OS2EXEC_LDT_DATOS, 0), OS_QUOTA_EXCEEDED);
    os2exec_ldt_deshacer(p);
    CHECK_EQ(p->ldt_siguiente, n);
    /* Above 512 MB: nothing listed. */
    CHECK_EQ(os2exec_ldt_agregar(&x, p, 0x20000000u, 0x1000, OS2EXEC_LDT_DATOS, 0), OS_OK);
    CHECK_EQ(p->ldt_siguiente, n);
    CHECK_EQ(os2exec_terminar(&x, p, OS2EXEC_EXIT, 0), OS_OK);
}

/* --- Spec H10, H10a: the load through files (D-343, 1, 4 to 7, and its precision) ------- */

static struct os2exec_ops ops_h10a;

/* preparar with LIBPATH (0: the root of the bootfs) and a reserve of tam bytes. */
static void preparar_h10a(const char *const *libpath, uint32_t tam)
{
    preparar();
    ops_h10a = falso_ops;
    ops_h10a.libpath = libpath;
    ops_h10a.reserva_tam = tam;
    os2exec_init(&x, &ops_h10a);
}

static int vivos(void)
{
    int i, n = 0;

    for (i = 0; i < (int)OS2EXEC_MAX_PROCS; i++)
        n += x.procs[i].vivo;
    return n;
}

/* files.read calls for the file nombre in chunks of trozo bytes. */
static uint32_t trozos(const char *nombre, uint32_t trozo)
{
    size_t tam = 0;

    CHECK(falso_archivo(nombre, &tam) != NULL);
    return (uint32_t)((tam + trozo - 1) / trozo);
}

/*
 * A load that fails after proc.create: the status and the detail, the class
 * for DosExecPgm, the process ended with START_FAILED, and no hold, process
 * or byte of the reserve beyond uso left behind.
 */
#define SIN_USO 0xFFFFFFFFu   /* falla_sin_rastro: the use of the reserve is checked by the caller */

static void falla_sin_rastro(const char *ruta, enum os_status st, const char *detalle,
                             enum os2exec_clase_fallo clase, uint32_t uso)
{
    struct os2exec_proc *p = 0;

    falso_log[0] = 0;
    CHECK_EQ(crear(ruta, &config, &p), st);
    CHECK(err.detalle != NULL && strcmp(err.detalle, detalle) == 0);
    if (err.detalle != NULL && strcmp(err.detalle, detalle) != 0)
        printf("  detalle: %s\n", err.detalle);
    CHECK_EQ(os2exec_clase_fallo(&err), clase);
    CHECK(strstr(falso_log, " 3,0 ") != NULL);   /* terminate with START_FAILED */
    CHECK_EQ(falso_retenidas(0), 0);
    CHECK_EQ(vivos(), 0);
    if (uso != SIN_USO)
        CHECK_EQ(x.reserva_uso, uso);
}

static void carga_por_files(void)
{
    static const char *const lp_ed[] = { "E:\\", "D:\\", 0 };
    static const char *const lp_de[] = { "D:\\", "E:\\", 0 };
    static const char *const lp_d[] = { "D:\\", 0 };
    static const char *const malos[] = { "MALO.EXE", "PNOMOD.EXE", "PNOORD.EXE", "HELLO.EXE" };
    struct os2exec_proc *p = 0, *q = 0;
    char nombre[40];
    uint32_t len = 0, uso, nmod, k, lecturas;
    int inv_e, inv_d, i;

    /* Every module is read whole through its hold, in chunks of at most 440 bytes. */
    preparar_h10a(0, FALSO_RESERVA);
    CHECK_EQ(crear("HELLO.EXE", &config, &p), OS_OK);
    if (p == 0)
        return;
    CHECK_EQ((uint32_t)falso_lecturas,
             trozos("HELLO.EXE", 440) + trozos("DOSCALLS.DLL", 440) + trozos("NLS.DLL", 440));
    CHECK_EQ(x.lecturas, (uint32_t)falso_lecturas);
    CHECK_EQ(p->retenciones, p->n);                 /* one hold per module */
    CHECK_EQ(falso_retenidas(os_procid_v(p->proc)), (int)p->n);
    CHECK(x.reserva_uso > 0 && x.reserva_pico == x.reserva_uso);
    uso = x.reserva_uso;
    /* A second instance of the same EXE reads nothing: its bytes and those of its DLLs are there. */
    lecturas = x.lecturas;
    CHECK_EQ(crear("HELLO.EXE", &config, &q), OS_OK);
    if (q == 0)
        return;
    CHECK_EQ(x.lecturas, lecturas);
    CHECK_EQ(x.reserva_uso, uso);
    CHECK_EQ(falso_retenidas(os_procid_v(q->proc)), (int)q->n);   /* held on behalf of q too */
    /* The bytes of the EXE go with its last instance; the DLLs keep theirs (precision of D-343). */
    CHECK_EQ(os2exec_terminar(&x, p, OS2EXEC_EXIT, 0), OS_OK);
    CHECK_EQ(x.reserva_uso, uso);
    CHECK_EQ(os2exec_terminar(&x, q, OS2EXEC_EXIT, 0), OS_OK);
    CHECK(x.reserva_uso < uso);
    CHECK(x.mod[indice("HELLO.EXE")].datos == 0);
    CHECK(x.mod[indice("DOSCALLS.DLL")].datos != 0);
    CHECK_EQ(falso_retenidas(0), 0);
    /* The next load reads the EXE again, and only the EXE. */
    lecturas = x.lecturas;
    CHECK_EQ(crear("HELLO.EXE", &config, &p), OS_OK);
    CHECK_EQ(x.lecturas - lecturas, trozos("HELLO.EXE", 440));
    CHECK_EQ(x.reserva_uso, uso);
    CHECK_EQ(os2exec_terminar(&x, p, OS2EXEC_EXIT, 0), OS_OK);
    /* Chunks of 7 bytes: the same load, more calls. */
    preparar_h10a(0, FALSO_RESERVA);
    falso_trozo = 7;
    CHECK_EQ(crear("HELLO.EXE", &config, &p), OS_OK);
    CHECK_EQ((uint32_t)falso_lecturas, trozos("HELLO.EXE", 7) + trozos("DOSCALLS.DLL", 7) + trozos("NLS.DLL", 7));
    CHECK_EQ(os2exec_terminar(&x, p, OS2EXEC_EXIT, 0), OS_OK);

    /* Failures after proc.create: one release point, nothing left (D-343, 5). */
    preparar_h10a(0, FALSO_RESERVA);
    falso_agregar("MALO.EXE", (const uint8_t *)"MZ esto no es LX", 16);
    falso_agregar_fixture("PNOORD.EXE", "PNOORD.EXE");
    /* A writer on the EXE: BUSY from files.hold before any read; DosExecPgm gives 32. */
    falso_escritores = ";/bootfs/HELLO.EXE;";
    falla_sin_rastro("HELLO.EXE", OS_BUSY, "files.hold", OS2EXEC_FALLO_COMPARTIDO, 0);
    CHECK_EQ(falso_lecturas, 0);
    /* I-10: the module is the EXE, with its drive, so pObjname gets its full path. */
    CHECK_EQ(err.is_exe, 1);
    CHECK(strcmp(err.modulo, "HELLO.EXE") == 0 && err.unidad == 'D' && err.dir_len == 0);
    /* A writer on a DLL: the same class; DOSCALLS.DLL, read before, stays registered (D-157). */
    falso_escritores = ";/bootfs/NLS.DLL;";
    falla_sin_rastro("HELLO.EXE", OS_BUSY, "files.hold", OS2EXEC_FALLO_COMPARTIDO, SIN_USO);
    CHECK_EQ(err.is_exe, 0);   /* I-10: a DLL, whose pObjname is not observed */
    CHECK(indice("DOSCALLS.DLL") >= 0 && indice("NLS.DLL") < 0);
    CHECK_EQ(x.reserva_uso, (x.mod[indice("DOSCALLS.DLL")].datos_tam + 7u) & ~7u);
    falso_escritores = "";
    uso = x.reserva_uso;
    /* An invalid LX, a missing DLL and a missing import. */
    falla_sin_rastro("MALO.EXE", OS_INVALID_ARGUMENT, "LX", OS2EXEC_FALLO_FORMATO, uso);
    CHECK_EQ(err.is_exe, 1);   /* since the maintenance after H10c, every failure of the EXE sets it */
    falla_sin_rastro("PNOMOD.EXE", OS_NOT_FOUND, "módulo", OS2EXEC_FALLO_MODULO, uso);
    CHECK(strcmp(err.modulo, "AUSENTE.DLL") == 0);
    uso = x.reserva_uso;
    falla_sin_rastro("PNOORD.EXE", OS_NOT_FOUND, "ordinal", OS2EXEC_FALLO_IMPORTACION, uso);
    /* A failure of the device during the read, and a file that ends before its size. */
    uso = x.reserva_uso;
    falso_lecturas = 0;
    falso_lectura_falla = 2;
    falla_sin_rastro("HELLO.EXE", OS_IO_ERROR, "files.read", OS2EXEC_FALLO_LECTURA, uso);
    falso_lectura_st = OS_CORRUPT;
    falso_lecturas = 0;
    falso_lectura_falla = 1;
    falla_sin_rastro("HELLO.EXE", OS_CORRUPT, "files.read", OS2EXEC_FALLO_LECTURA, uso);
    falso_lectura_falla = 0;
    falso_lectura_corta = 1;
    falla_sin_rastro("HELLO.EXE", OS_IO_ERROR, "files.read", OS2EXEC_FALLO_LECTURA, uso);
    falso_lectura_corta = 0;
    /* The creation of the process fails: no hold is taken (they come after proc.create). */
    falso_holds = 0;
    falso_task_falla = 1;
    CHECK(crear("HELLO.EXE", &config, &p) != OS_OK);
    falso_task_falla = 0;
    CHECK_EQ(falso_holds, 0);
    CHECK_EQ(falso_retenidas(0), 0);
    /* Many failed creations in a row exhaust nothing (precision of D-343, 5). */
    CHECK_EQ(crear("HELLO.EXE", &config, &p), OS_OK);
    CHECK_EQ(os2exec_terminar(&x, p, OS2EXEC_EXIT, 0), OS_OK);
    nmod = x.nmod;
    uso = x.reserva_uso;
    for (k = 0; k < 300; k++) {
        falso_escritores = k % 4 == 3 ? ";/bootfs/NLS.DLL;" : "";
        falso_install_falla = k % 8 == 7;
        CHECK(crear(malos[k % 4], &config, &p) != OS_OK);
    }
    falso_escritores = "";
    falso_install_falla = 0;
    CHECK_EQ(x.nmod, nmod);
    CHECK_EQ(x.reserva_uso, uso);
    CHECK_EQ(falso_retenidas(0), 0);
    CHECK_EQ(vivos(), 0);
    for (i = 0; i < FALSO_MAX_REGIONES; i++)
        CHECK(!falso_regiones[i].usada);
    CHECK_EQ(crear("HELLO.EXE", &config, &p), OS_OK);
    CHECK_EQ(os2exec_terminar(&x, p, OS2EXEC_EXIT, 0), OS_OK);

    /* A full reserve: NO_MEMORY (DosExecPgm 8, provisional), nothing left. */
    preparar_h10a(0, 4096);
    falla_sin_rastro("HELLO.EXE", OS_NO_MEMORY, "reserva de módulos", OS2EXEC_FALLO_MEMORIA, 0);

    /* LIBPATH (D-343, 7): an EXE of E: and its DLL of E:, on their drive. */
    preparar_h10a(lp_ed, FALSO_RESERVA);
    falso_agregar_fixture("PINV.EXE", "/disk/PINV.EXE");
    falso_agregar_fixture("INV.DLL", "/disk/INV.DLL");
    falso_agregar_fixture("NOMB.DLL", "NOMB.DLL");   /* INV imports it: a DLL of E: that needs one of D: */
    p = 0;
    CHECK_EQ(crear("/disk/PINV.EXE", &config, &p), OS_OK);
    if (p != 0) {
        static const char e[] = "\0\0E:\\PINV.EXE\0";
        const uint8_t *m = falso_mem(os_procid_v(p->proc), p->entorno, sizeof e - 1u);

        inv_e = indice("INV.DLL");
        CHECK(inv_e >= 0 && x.mod[inv_e].unidad == 'E');
        CHECK_EQ(x.mod[p->inst[0].mod].unidad, 'E');
        CHECK_EQ(os2exec_nombre_modulo(&x, p, os2exec_hmod(p->inst[0].mod), nombre, sizeof nombre, &len), 0);
        CHECK(strcmp(nombre, "E:\\PINV.EXE") == 0);
        CHECK_EQ(os2exec_nombre_modulo(&x, p, os2exec_hmod((uint32_t)inv_e), nombre, sizeof nombre, &len), 0);
        CHECK(strcmp(nombre, "E:\\INV.DLL") == 0);
        CHECK_EQ(os2exec_nombre_modulo(&x, p, os2exec_hmod((uint32_t)indice("DOSCALLS.DLL")), nombre,
                                       sizeof nombre, &len), 0);
        CHECK(strcmp(nombre, "D:\\DOSCALLS.DLL") == 0);   /* found in the second entry */
        CHECK(m != NULL && memcmp(m, e, sizeof e - 1u) == 0);
        CHECK(strstr(falso_retenciones, "/disk/INV.DLL;") != NULL);
        CHECK(strstr(falso_retenciones, "/disk/DOSCALLS.DLL;") != NULL);   /* the first entry, not found */
        CHECK_EQ(os2exec_terminar(&x, p, OS2EXEC_EXIT, 0), OS_OK);
    }
    /* Identity is the file: another INV.DLL in D: is another module, chosen by the order of LIBPATH. */
    falso_agregar_fixture("INV.DLL", "INV.DLL");
    ops_h10a.libpath = lp_de;
    p = 0;
    CHECK_EQ(crear("/disk/PINV.EXE", &config, &p), OS_OK);
    if (p != 0) {
        inv_d = -1;
        for (k = 0; k < x.nmod; k++) {
            if (strcmp(x.mod[k].ruta, "INV.DLL") == 0 && x.mod[k].unidad == 'D')
                inv_d = (int)k;
        }
        CHECK(inv_d >= 0 && inv_d != indice("INV.DLL"));
        CHECK_EQ(os2exec_terminar(&x, p, OS2EXEC_EXIT, 0), OS_OK);
    }
    /* Without E: in LIBPATH the DLL of E: is not found by name. */
    preparar_h10a(lp_d, FALSO_RESERVA);
    falso_agregar_fixture("PINV.EXE", "/disk/PINV.EXE");
    falso_agregar_fixture("INV.DLL", "/disk/INV.DLL");
    falla_sin_rastro("/disk/PINV.EXE", OS_NOT_FOUND, "módulo", OS2EXEC_FALLO_MODULO, 0);
    CHECK(strcmp(err.modulo, "INV.DLL") == 0);
    /* An EXE path of a volume that the loader does not know is not a module path. */
    CHECK_EQ(crear("/cd/PINV.EXE", &config, &p), OS_INVALID_ARGUMENT);
    CHECK_EQ(falso_retenidas(0), 0);
}

/*
 * D-203, precisions of 21 and 22 December 2026 (maintenance after H10c): 191
 * or 193 by the first bytes, 21 for IO_ERROR or CORRUPT in files.hold and
 * files.read, a directory in place of a DLL, the APIRET and pObjname of
 * DosExecPgm (os2exec_apiret_fallo) and the line of COM2 of a 21; no hold is
 * left after a failure (falla_sin_rastro).
 */
static void apiret_y_objeto(uint32_t apiret, const char *obj)
{
    char o[OS2EXEC_MAX_RUTA];
    uint32_t n = 0;

    CHECK_EQ(os2exec_apiret_fallo(&err, o, &n), apiret);
    if (obj == NULL) {
        CHECK_EQ(n, OS2EXEC_SIN_OBJETO);
        return;
    }
    CHECK(n != OS2EXEC_SIN_OBJETO && n == strlen(obj) && memcmp(o, obj, n) == 0);
    if (n == OS2EXEC_SIN_OBJETO || n != strlen(obj) || memcmp(o, obj, n) != 0)
        printf("  objeto: %.*s, se espera %s\n", n == OS2EXEC_SIN_OBJETO ? 0 : (int)n, o, obj);
}

static void linea_dispositivo(const char *esperada)
{
    char ruta[OS2EXEC_MAX_RUTA], linea[160];
    uint32_t n = os2exec_ruta_fallo(&err, ruta);

    CHECK_EQ(os2exec_linea_dispositivo(err.detalle, err.estado, ruta, n, linea, sizeof linea), strlen(esperada));
    CHECK(strcmp(linea, esperada) == 0);
    if (strcmp(linea, esperada) != 0)
        printf("  línea: %s, se espera %s\n", linea, esperada);
}

static void fallas_d203(void)
{
    static const char *const lp_ed[] = { "E:\\", "D:\\", 0 };
    static const struct {
        const char *nombre;
        const char *datos;
        size_t tam;
        uint32_t apiret;
    } firmas[] = {
        { "FLX.EXE", "LX\0\0\0\0\0\0", 8, 193 }, { "FNE.EXE", "NE\0\0\0\0\0\0", 8, 193 },
        { "FMZ.EXE", "MZ", 2, 193 }, { "FUNO.EXE", "M", 1, 193 }, { "FA.EXE", "a", 1, 193 },
        { "FCERO.EXE", "", 0, 193 },
        { "FABC.EXE", "abcdefghijklmnop", 16, 191 }, { "FZM.EXE", "ZM\0\0", 4, 191 },
        { "FMX.EXE", "Mx\0\0", 4, 191 },
    };
    struct os2exec_proc *p = 0;
    char ruta[16];
    uint32_t uso, i, lecturas_exe;
    char linea[8];

    /* 193 for a file that starts with MZ, LX or NE, or of 0 or 1 byte (M or another, as «a»); 191 for another
     * of 2 bytes or more: the full path of the EXE in pObjname. */
    preparar_h10a(lp_ed, FALSO_RESERVA);
    for (i = 0; i < sizeof firmas / sizeof firmas[0]; i++)
        falso_agregar(firmas[i].nombre, (const uint8_t *)firmas[i].datos, firmas[i].tam);
    uso = x.reserva_uso;
    for (i = 0; i < sizeof firmas / sizeof firmas[0]; i++) {
        falla_sin_rastro(firmas[i].nombre, OS_INVALID_ARGUMENT, "LX",
                         firmas[i].apiret == 191 ? OS2EXEC_FALLO_FIRMA : OS2EXEC_FALLO_FORMATO, uso);
        CHECK_EQ(err.is_exe, 1);
        snprintf(ruta, sizeof ruta, "D:\\%s", firmas[i].nombre);
        apiret_y_objeto(firmas[i].apiret, ruta);
    }
    /* The same rule for a DLL, whose pObjname is its name without extension. */
    falso_agregar("AUSENTE.DLL", (const uint8_t *)"abcdefgh", 8);
    falla_sin_rastro("PNOMOD.EXE", OS_INVALID_ARGUMENT, "LX", OS2EXEC_FALLO_FIRMA, SIN_USO);
    CHECK_EQ(err.is_exe, 0);
    CHECK(strcmp(err.modulo, "AUSENTE.DLL") == 0);
    apiret_y_objeto(191, "AUSENTE");

    /* A directory in place of a DLL: the search goes on to the next entry of LIBPATH. */
    preparar_h10a(lp_ed, FALSO_RESERVA);
    falso_directorios = ";/disk/NLS.DLL;";
    CHECK_EQ(crear("HELLO.EXE", &config, &p), OS_OK);
    CHECK(strstr(falso_retenciones, "/disk/NLS.DLL;") != NULL && strstr(falso_retenciones, "/bootfs/NLS.DLL;") != NULL);
    if (p != 0)
        CHECK_EQ(os2exec_terminar(&x, p, OS2EXEC_EXIT, 0), OS_OK);
    /* Without another entry that has it: not found, 2 with the name of the module. */
    falso_directorios = ";/disk/AUSENTE.DLL;";
    falla_sin_rastro("PNOMOD.EXE", OS_NOT_FOUND, "módulo", OS2EXEC_FALLO_MODULO, SIN_USO);
    apiret_y_objeto(2, "AUSENTE");
    falso_directorios = "";

    /* IO_ERROR and CORRUPT in files.hold: 21, for the EXE (its full path) and for a DLL (its name). */
    preparar_h10a(lp_ed, FALSO_RESERVA);
    falso_hold_st = OS_IO_ERROR;
    falso_hold_falla = 1;
    falla_sin_rastro("HELLO.EXE", OS_IO_ERROR, "files.hold", OS2EXEC_FALLO_LECTURA, 0);
    CHECK_EQ(err.is_exe, 1);
    apiret_y_objeto(21, "D:\\HELLO.EXE");
    linea_dispositivo("files.hold IO_ERROR D:\\HELLO.EXE");
    falso_hold_st = OS_CORRUPT;
    falso_holds = 0;
    falso_hold_falla = 2;
    falla_sin_rastro("HELLO.EXE", OS_CORRUPT, "files.hold", OS2EXEC_FALLO_LECTURA, SIN_USO);
    CHECK_EQ(err.is_exe, 0);
    apiret_y_objeto(21, err.modulo[0] == 'N' ? "NLS" : "DOSCALLS");
    CHECK(strstr(err.modulo, ".DLL") != NULL);
    falso_hold_falla = 0;
    falso_hold_st = OS_BUSY;
    /* A hold refused by a writer stays 32: the full path of the EXE, the name of a DLL (x9). */
    falso_escritores = ";/bootfs/NLS.DLL;";
    falla_sin_rastro("HELLO.EXE", OS_BUSY, "files.hold", OS2EXEC_FALLO_COMPARTIDO, SIN_USO);
    apiret_y_objeto(32, "NLS");
    falso_escritores = ";/bootfs/HELLO.EXE;";
    falla_sin_rastro("HELLO.EXE", OS_BUSY, "files.hold", OS2EXEC_FALLO_COMPARTIDO, SIN_USO);
    apiret_y_objeto(32, "D:\\HELLO.EXE");
    falso_escritores = "";

    /* IO_ERROR and CORRUPT in files.read: 21, distinct from memory, for the EXE and for a DLL. */
    preparar_h10a(lp_ed, FALSO_RESERVA);
    uso = x.reserva_uso;
    falso_lecturas = 0;
    falso_lectura_falla = 1;
    falla_sin_rastro("HELLO.EXE", OS_IO_ERROR, "files.read", OS2EXEC_FALLO_LECTURA, uso);
    apiret_y_objeto(21, "D:\\HELLO.EXE");
    linea_dispositivo("files.read IO_ERROR D:\\HELLO.EXE");
    lecturas_exe = trozos("HELLO.EXE", 440);
    falso_lectura_st = OS_CORRUPT;
    falso_lecturas = 0;
    falso_lectura_falla = (int)lecturas_exe + 1;   /* the first read after the EXE: a DLL */
    falla_sin_rastro("HELLO.EXE", OS_CORRUPT, "files.read", OS2EXEC_FALLO_LECTURA, SIN_USO);
    CHECK_EQ(err.is_exe, 0);
    CHECK(strstr(err.modulo, ".DLL") != NULL);
    falso_lectura_falla = 0;
    falso_lectura_st = OS_IO_ERROR;
    /* Another status of files.read (a broken protocol) is not a device: 8, as before. */
    falso_lectura_st = OS_NOT_FOUND;
    falso_lecturas = 0;
    falso_lectura_falla = 1;
    falla_sin_rastro("HELLO.EXE", OS_NOT_FOUND, "files.read", OS2EXEC_FALLO_OTRO, SIN_USO);
    apiret_y_objeto(8, NULL);
    falso_lectura_falla = 0;
    falso_lectura_st = OS_IO_ERROR;

    /* The line of COM2: cut at its capacity, always with a zero. */
    CHECK_EQ(os2exec_linea_dispositivo("files.read", OS_IO_ERROR, "E:\\X.EXE", 8, linea, sizeof linea), 7);
    CHECK(strcmp(linea, "files.r") == 0);
    CHECK_EQ(os2exec_linea_dispositivo("files.exists", OS_CORRUPT, "C:\\A", 4, linea, 0), 0);
    /* A limit and memory have no pObjname. */
    err.estado = OS_QUOTA_EXCEEDED;
    err.detalle = "procesos";
    apiret_y_objeto(89, NULL);
    err.estado = OS_NO_MEMORY;
    apiret_y_objeto(8, NULL);
    CHECK_EQ(falso_retenidas(0), 0);
}

void pruebas_arranque(void)
{
    PRUEBA(desplazamientos);
    PRUEBA(bloque_de_arranque);
    PRUEBA(tib_y_entorno);
    PRUEBA(limite_global);
    PRUEBA(protocolo);
    PRUEBA(terminacion_fase1);
    PRUEBA(secuencias);
    PRUEBA(limite_de_procesos);
    PRUEBA(liberacion_pendiente);
    PRUEBA(arranque_fallido_sin_entrada);
    PRUEBA(doscalls_implicita);
    PRUEBA(consulta_mem);
    PRUEBA(hilos);
    PRUEBA(esperas);
    PRUEBA(banco_de_esperas);
    PRUEBA(salida_y_reutilizacion);
    PRUEBA(ventana_hilos);
    PRUEBA(ldt_lista);
    PRUEBA(modulos_para_files);
    PRUEBA(entorno_del_hijo);
    PRUEBA(busqueda_del_exe);
    PRUEBA(busqueda_razones);
    PRUEBA(carga_por_files);
    PRUEBA(fallas_d203);
}
