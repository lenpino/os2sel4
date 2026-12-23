/*
 * Host tests of lib/os2hijos (Spec H7, R2; D-286): the cases of HIJOS observed
 * in ArcaOS (docs/investigacion/s0/2026-11-24/ and 2026-11-25b/) on the model
 * of the personality, the release of the tokens when a waiting process ends
 * and when the waiting thread is stopped, the anchors of the tree and their
 * release, DosKillProcess and the limits of the tables.
 */

#include <string.h>

#include "os2hijos.h"
#include "prueba.h"

int prueba_fallas;
int prueba_checks;

static struct os2hijos h;
static uint64_t sig_ficha = 0x100;
static int banco_lleno;

static uint64_t guardar(void *ctx)
{
    (void)ctx;
    return banco_lleno ? 0 : sig_ficha++;
}

static const struct os2hijos_diferir d = { guardar, 0 };
static struct os2hijos_respuesta out, r[OS2HIJOS_ESPERAS + 1];

/* procid of pid n (generation 1). */
static uint64_t P(uint32_t n)
{
    return (1ull << 32) | n;
}

static uint32_t esperar(uint64_t padre, uint32_t accion, uint32_t opcion, uint32_t pid)
{
    return os2hijos_esperar(&h, padre, accion, opcion, pid, &d, &out);
}

static void preparar(void)
{
    os2hijos_init(&h);
    banco_lleno = 0;
    CHECK_EQ(os2hijos_alta(&h, 0, P(1), 1, OS2HIJOS_SIN_MODO), 0);   /* HIJOS of the startup list */
}

static void sincrono(void)
{
    uint32_t n;

    preparar();
    CHECK_EQ(os2hijos_alta(&h, P(1), P(2), 2, OS2HIJOS_EXEC_SYNC), 0);
    os2hijos_ficha_sync(&h, P(2), 0x77);
    /* Not seen by DosWaitChild (inferred). */
    CHECK_EQ(esperar(P(1), 0, OS2HIJOS_DCWW_NOWAIT, 0), OS2HIJOS_ERROR_WAIT_NO_CHILDREN);
    n = os2hijos_fin(&h, P(2), 0, 42, r);
    CHECK_EQ(n, 1);
    CHECK(r[0].ficha == 0x77 && r[0].sync == 1 && r[0].apiret == 0 && r[0].terminate == 0 && r[0].result == 42);
    CHECK_EQ(os2hijos_en_uso(&h), 1);
}

static void asincrono(void)
{
    uint32_t n;

    /* «async»: a WAIT that starts with the child alive ends with 128 at its end (2026-11-25b). */
    preparar();
    CHECK_EQ(os2hijos_alta(&h, P(1), P(2), 2, OS2HIJOS_EXEC_ASYNC), 0);
    CHECK_EQ(esperar(P(1), 0, OS2HIJOS_DCWW_NOWAIT, 2), OS2HIJOS_ERROR_CHILD_NOT_COMPLETE);
    CHECK_EQ(out.terminate, 0);   /* «vivo.nowait_terminate» = 0 */
    CHECK_EQ(esperar(P(1), 0, OS2HIJOS_DCWW_WAIT, 2), OS2HIJOS_DIFERIDA);
    n = os2hijos_fin(&h, P(2), 0, 7, r);
    CHECK_EQ(n, 1);
    CHECK(r[0].sync == 0 && r[0].apiret == OS2HIJOS_ERROR_WAIT_NO_CHILDREN);
    CHECK_EQ(esperar(P(1), 0, OS2HIJOS_DCWW_NOWAIT, 2), OS2HIJOS_ERROR_WAIT_NO_CHILDREN);
    CHECK_EQ(os2hijos_en_uso(&h), 1);
    /* The child already ended before the wait: 128 too. */
    CHECK_EQ(os2hijos_alta(&h, P(1), P(3), 3, OS2HIJOS_EXEC_ASYNC), 0);
    CHECK_EQ(os2hijos_fin(&h, P(3), 0, 7, r), 0);
    CHECK_EQ(esperar(P(1), 0, OS2HIJOS_DCWW_WAIT, 3), OS2HIJOS_ERROR_WAIT_NO_CHILDREN);
}

static void con_resultado(void)
{
    /* «asyncres» and «antes»: the result stays until a wait takes it, with the same PID. */
    preparar();
    CHECK_EQ(os2hijos_alta(&h, P(1), P(2), 2, OS2HIJOS_EXEC_ASYNCRESULT), 0);
    CHECK_EQ(esperar(P(1), 0, OS2HIJOS_DCWW_WAIT, 2), OS2HIJOS_DIFERIDA);
    CHECK_EQ(os2hijos_fin(&h, P(2), 0, 9, r), 1);
    CHECK(r[0].apiret == 0 && r[0].result == 9 && r[0].pid == 2);
    CHECK_EQ(os2hijos_alta(&h, P(1), P(3), 3, OS2HIJOS_EXEC_ASYNCRESULT), 0);
    CHECK_EQ(os2hijos_fin(&h, P(3), 0, 5, r), 0);
    CHECK_EQ(esperar(P(1), 0, OS2HIJOS_DCWW_NOWAIT, 3), 0);
    CHECK(out.terminate == 0 && out.result == 5 && out.pid == 3);
    CHECK_EQ(esperar(P(1), 0, OS2HIJOS_DCWW_NOWAIT, 3), OS2HIJOS_ERROR_WAIT_NO_CHILDREN);
    CHECK_EQ(os2hijos_en_uso(&h), 1);
}

static void cualquiera(void)
{
    /* «cualquiera»: two children; pid 0 twice, each with its result; a third gives 128. */
    preparar();
    CHECK_EQ(os2hijos_alta(&h, P(1), P(2), 2, OS2HIJOS_EXEC_ASYNCRESULT), 0);
    CHECK_EQ(os2hijos_alta(&h, P(1), P(3), 3, OS2HIJOS_EXEC_ASYNCRESULT), 0);
    CHECK_EQ(os2hijos_fin(&h, P(3), 0, 12, r), 0);
    CHECK_EQ(os2hijos_fin(&h, P(2), 0, 11, r), 0);
    CHECK_EQ(esperar(P(1), 0, OS2HIJOS_DCWW_WAIT, 0), 0);
    CHECK(out.result == 12 && out.pid == 3);   /* the oldest end first (inferred) */
    CHECK_EQ(esperar(P(1), 0, OS2HIJOS_DCWW_WAIT, 0), 0);
    CHECK(out.result == 11 && out.pid == 2);
    CHECK_EQ(esperar(P(1), 0, OS2HIJOS_DCWW_NOWAIT, 0), OS2HIJOS_ERROR_WAIT_NO_CHILDREN);
    /* A pending pid 0 with an EXEC_ASYNC child that ends and no other child: 128. */
    CHECK_EQ(os2hijos_alta(&h, P(1), P(4), 4, OS2HIJOS_EXEC_ASYNC), 0);
    CHECK_EQ(esperar(P(1), 0, OS2HIJOS_DCWW_WAIT, 0), OS2HIJOS_DIFERIDA);
    CHECK_EQ(os2hijos_fin(&h, P(4), 0, 1, r), 1);
    CHECK_EQ(r[0].apiret, OS2HIJOS_ERROR_WAIT_NO_CHILDREN);
}

static void errores(void)
{
    preparar();
    /* «sin_hijos», «pid_ajeno» and «invalidos». */
    CHECK_EQ(esperar(P(1), 0, OS2HIJOS_DCWW_NOWAIT, 0), OS2HIJOS_ERROR_WAIT_NO_CHILDREN);
    CHECK_EQ(esperar(P(1), 0, OS2HIJOS_DCWW_WAIT, 0), OS2HIJOS_ERROR_WAIT_NO_CHILDREN);
    CHECK_EQ(esperar(P(1), 0, OS2HIJOS_DCWW_NOWAIT, 1), OS2HIJOS_ERROR_WAIT_NO_CHILDREN);
    CHECK_EQ(esperar(P(1), 0, OS2HIJOS_DCWW_NOWAIT, 0x7FFF), OS2HIJOS_ERROR_WAIT_NO_CHILDREN);
    CHECK_EQ(esperar(P(1), 2, OS2HIJOS_DCWW_NOWAIT, 0), OS2HIJOS_ERROR_INVALID_DATA);
    CHECK_EQ(esperar(P(1), 0, 2, 0), OS2HIJOS_ERROR_INVALID_DATA);
    /* A process that the table does not know (not an error of the guest). */
    CHECK_EQ(esperar(P(9), 0, OS2HIJOS_DCWW_NOWAIT, 0), OS2HIJOS_ERROR_WAIT_NO_CHILDREN);
    /* The bank full: 8, nothing kept. */
    CHECK_EQ(os2hijos_alta(&h, P(1), P(2), 2, OS2HIJOS_EXEC_ASYNCRESULT), 0);
    banco_lleno = 1;
    CHECK_EQ(esperar(P(1), 0, OS2HIJOS_DCWW_WAIT, 2), OS2HIJOS_ERROR_NOT_ENOUGH_MEMORY);
    CHECK_EQ(os2hijos_fin(&h, P(2), 0, 3, r), 0);
}

static void matar(void)
{
    uint64_t m[OS2HIJOS_NODOS];
    uint32_t n;

    /* «vivo»: kill, the wait gets 3 and 0, and a second kill on the collected PID gives 303. */
    preparar();
    CHECK_EQ(os2hijos_alta(&h, P(1), P(2), 2, OS2HIJOS_EXEC_ASYNCRESULT), 0);
    CHECK_EQ(os2hijos_matar(&h, P(1), OS2HIJOS_DKP_PROCESS, 2, m, &n), 0);
    CHECK(n == 1 && m[0] == P(2));
    CHECK_EQ(os2hijos_fin(&h, P(2), 3, 0, r), 0);
    CHECK_EQ(esperar(P(1), 0, OS2HIJOS_DCWW_WAIT, 2), 0);
    CHECK(out.terminate == 3 && out.result == 0 && out.pid == 2);
    CHECK_EQ(os2hijos_matar(&h, P(1), OS2HIJOS_DKP_PROCESS, 2, m, &n), OS2HIJOS_ERROR_INVALID_PROCID);
    CHECK_EQ(os2hijos_matar(&h, P(1), 2, 2, m, &n), OS2HIJOS_ERROR_INVALID_DATA);
    CHECK_EQ(os2hijos_matar(&h, P(1), OS2HIJOS_DKP_PROCESS, 0, m, &n), OS2HIJOS_ERROR_INVALID_PROCID);
    /* The tree: the child and its live descendants. */
    CHECK_EQ(os2hijos_alta(&h, P(1), P(3), 3, OS2HIJOS_EXEC_ASYNCRESULT), 0);
    CHECK_EQ(os2hijos_alta(&h, P(3), P(4), 4, OS2HIJOS_EXEC_ASYNCRESULT), 0);
    CHECK_EQ(os2hijos_alta(&h, P(4), P(5), 5, OS2HIJOS_EXEC_ASYNC), 0);
    CHECK_EQ(os2hijos_matar(&h, P(1), OS2HIJOS_DKP_PROCESSTREE, 3, m, &n), 0);
    CHECK_EQ(n, 3);
    /* A grandchild is not a child. */
    CHECK_EQ(os2hijos_matar(&h, P(1), OS2HIJOS_DKP_PROCESS, 4, m, &n), OS2HIJOS_ERROR_INVALID_PROCID);
}

static void nieto(void)
{
    /* «nieto»: the child ends with 21 and its child lives; the tree of the collected child gives 129. */
    preparar();
    CHECK_EQ(os2hijos_alta(&h, P(1), P(2), 2, OS2HIJOS_EXEC_ASYNCRESULT), 0);
    CHECK_EQ(os2hijos_alta(&h, P(2), P(3), 3, OS2HIJOS_EXEC_ASYNCRESULT), 0);
    CHECK_EQ(esperar(P(1), 0, OS2HIJOS_DCWW_WAIT, 2), OS2HIJOS_DIFERIDA);
    CHECK_EQ(os2hijos_fin(&h, P(2), 0, 21, r), 1);
    CHECK(r[0].apiret == 0 && r[0].result == 21);
    CHECK_EQ(esperar(P(1), OS2HIJOS_DCWA_PROCESSTREE, OS2HIJOS_DCWW_NOWAIT, 2), OS2HIJOS_ERROR_CHILD_NOT_COMPLETE);
    CHECK_EQ(esperar(P(1), 0, OS2HIJOS_DCWW_NOWAIT, 0), OS2HIJOS_ERROR_WAIT_NO_CHILDREN);
    CHECK_EQ(os2hijos_en_uso(&h), 3);   /* HIJOS, the anchor of the child and the grandchild */
    /* A tree wait ends with the grandchild: no result left, 128 (inferred). */
    CHECK_EQ(esperar(P(1), OS2HIJOS_DCWA_PROCESSTREE, OS2HIJOS_DCWW_WAIT, 2), OS2HIJOS_DIFERIDA);
    CHECK_EQ(os2hijos_fin(&h, P(3), 0, 22, r), 1);
    CHECK_EQ(r[0].apiret, OS2HIJOS_ERROR_WAIT_NO_CHILDREN);
    CHECK_EQ(os2hijos_en_uso(&h), 1);   /* the anchor goes with the last descendant */
    /* A tree whose root still has its result: it comes with the end of the last one. */
    CHECK_EQ(os2hijos_alta(&h, P(1), P(4), 4, OS2HIJOS_EXEC_ASYNCRESULT), 0);
    CHECK_EQ(os2hijos_alta(&h, P(4), P(5), 5, OS2HIJOS_EXEC_ASYNCRESULT), 0);
    CHECK_EQ(os2hijos_fin(&h, P(4), 0, 31, r), 0);
    CHECK_EQ(esperar(P(1), OS2HIJOS_DCWA_PROCESSTREE, OS2HIJOS_DCWW_WAIT, 4), OS2HIJOS_DIFERIDA);
    CHECK_EQ(os2hijos_fin(&h, P(5), 0, 32, r), 1);
    CHECK(r[0].apiret == 0 && r[0].result == 31 && r[0].pid == 4);
    CHECK_EQ(os2hijos_en_uso(&h), 1);
}

static void padre_termina(void)
{
    uint64_t f[OS2HIJOS_ESPERAS + 1];

    /* A parent that ends: its waits and its EXEC_SYNC go to be dropped; its children keep running. */
    preparar();
    CHECK_EQ(os2hijos_alta(&h, P(1), P(2), 2, OS2HIJOS_EXEC_ASYNCRESULT), 0);
    CHECK_EQ(os2hijos_alta(&h, P(1), P(3), 3, OS2HIJOS_EXEC_SYNC), 0);
    os2hijos_ficha_sync(&h, P(3), 0x55);
    CHECK_EQ(esperar(P(1), 0, OS2HIJOS_DCWW_WAIT, 2), OS2HIJOS_DIFERIDA);
    CHECK_EQ(os2hijos_fichas_de(&h, P(1), f), 2);
    CHECK(f[1] == 0x55);
    CHECK_EQ(os2hijos_fichas_de(&h, P(1), f), 0);   /* no longer pending */
    CHECK_EQ(os2hijos_fin(&h, P(1), 0, 0, r), 0);
    /* The children end later with nobody to answer, and their nodes go. */
    CHECK_EQ(os2hijos_fin(&h, P(2), 0, 1, r), 0);
    CHECK_EQ(os2hijos_fin(&h, P(3), 0, 1, r), 0);
    CHECK_EQ(os2hijos_en_uso(&h), 0);
    /* A result not collected goes with the end of its parent. */
    preparar();
    CHECK_EQ(os2hijos_alta(&h, P(1), P(2), 2, OS2HIJOS_EXEC_ASYNCRESULT), 0);
    CHECK_EQ(os2hijos_fin(&h, P(2), 0, 1, r), 0);
    CHECK_EQ(os2hijos_en_uso(&h), 2);
    CHECK_EQ(os2hijos_fin(&h, P(1), 0, 0, r), 0);
    CHECK_EQ(os2hijos_en_uso(&h), 0);
    /* The end of a process that the table does not know, or a second end. */
    CHECK_EQ(os2hijos_fin(&h, P(9), 0, 0, r), 0);
}

static void cancelar(void)
{
    uint64_t f[OS2HIJOS_ESPERAS + 1];

    /* A waiting thread stopped by the termination of its process: the token goes, no reply later. */
    preparar();
    CHECK_EQ(os2hijos_alta(&h, P(1), P(2), 2, OS2HIJOS_EXEC_ASYNCRESULT), 0);
    CHECK_EQ(esperar(P(1), 0, OS2HIJOS_DCWW_WAIT, 0), OS2HIJOS_DIFERIDA);
    CHECK_EQ(os2hijos_fichas_de(&h, P(1), f), 1);
    CHECK_EQ(os2hijos_fin(&h, P(2), 0, 1, r), 0);   /* no reply to the dropped token */
}

/*
 * A signal interrupts a DosWaitChild (Spec H10, H10d, rule 6): the wait goes
 * without a reply, the child's end answers no one and leaves its result for
 * the next wait; the EXEC_SYNC is never interrupted; a token that is not
 * pending gives 0.
 */
static void interrumpir(void)
{
    uint64_t ficha;

    preparar();
    CHECK_EQ(os2hijos_alta(&h, P(1), P(2), 2, OS2HIJOS_EXEC_ASYNCRESULT), 0);
    CHECK_EQ(esperar(P(1), 0, OS2HIJOS_DCWW_WAIT, 2), OS2HIJOS_DIFERIDA);
    ficha = sig_ficha - 1;
    CHECK_EQ(os2hijos_interrupt(&h, ficha), 1);
    CHECK_EQ(os2hijos_interrupt(&h, ficha), 0);     /* no longer pending */
    CHECK_EQ(os2hijos_fin(&h, P(2), 0, 7, r), 0);   /* no reply to the interrupted wait */
    CHECK_EQ(esperar(P(1), 0, OS2HIJOS_DCWW_WAIT, 2), 0);   /* the result stays for the next wait */
    CHECK(out.result == 7 && out.pid == 2);
    /* The EXEC_SYNC of a DosExecPgm: its token is not a wait of the table. */
    CHECK_EQ(os2hijos_alta(&h, P(1), P(3), 3, OS2HIJOS_EXEC_SYNC), 0);
    os2hijos_ficha_sync(&h, P(3), 0x99);
    CHECK_EQ(os2hijos_interrupt(&h, 0x99), 0);
    CHECK_EQ(os2hijos_fin(&h, P(3), 0, 5, r), 1);
    CHECK(r[0].ficha == 0x99 && r[0].sync == 1);
    /* Two waits of two threads: only the one interrupted goes. */
    CHECK_EQ(os2hijos_alta(&h, P(1), P(4), 4, OS2HIJOS_EXEC_ASYNC), 0);
    CHECK_EQ(esperar(P(1), 0, OS2HIJOS_DCWW_WAIT, 4), OS2HIJOS_DIFERIDA);
    CHECK_EQ(esperar(P(1), 0, OS2HIJOS_DCWW_WAIT, 4), OS2HIJOS_DIFERIDA);
    ficha = sig_ficha - 2;
    CHECK_EQ(os2hijos_interrupt(&h, ficha), 1);
    CHECK_EQ(os2hijos_fin(&h, P(4), 0, 1, r), 1);
    CHECK(r[0].ficha == sig_ficha - 1);
}

static void limites(void)
{
    uint32_t i;

    preparar();
    for (i = 2; i <= OS2HIJOS_NODOS; i++)
        CHECK_EQ(os2hijos_alta(&h, P(1), P(i), i, OS2HIJOS_EXEC_ASYNC), 0);
    CHECK_EQ(os2hijos_alta(&h, P(1), P(OS2HIJOS_NODOS + 1), OS2HIJOS_NODOS + 1, OS2HIJOS_EXEC_ASYNC), -1);
    CHECK_EQ(os2hijos_alta(&h, P(1), P(2), 2, OS2HIJOS_EXEC_ASYNC), -1);   /* the same procid twice */
    os2hijos_init(&h);
    CHECK_EQ(os2hijos_alta(&h, P(1), P(2), 2, OS2HIJOS_EXEC_ASYNC), -1);   /* an unknown parent */
}

int main(void)
{
    PRUEBA(sincrono);
    PRUEBA(asincrono);
    PRUEBA(con_resultado);
    PRUEBA(cualquiera);
    PRUEBA(errores);
    PRUEBA(matar);
    PRUEBA(nieto);
    PRUEBA(padre_termina);
    PRUEBA(cancelar);
    PRUEBA(interrumpir);
    PRUEBA(limites);
    return PRUEBA_FIN();
}
