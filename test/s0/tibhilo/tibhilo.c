/*
 * TIBHILO.EXE (Spec S0, group A; D-40, D-45). Runs on ArcaOS only (D-160).
 * Thread 1 notes its thread block (fs:[0Ch] = address of the TIB2,
 * fs:[4], fs:[8], fs:[14h]), allocates one doubleword of thread-local memory
 * (DosAllocThreadLocalMemory) and writes 0x11111111 in it; thread 2
 * (DosCreateThread) notes the same, reads the doubleword, writes 0x22222222
 * and allocates its own block; thread 1 waits for it (DosWaitThread), reads
 * the doubleword again and allocates a second block. The address of the
 * TIB itself is not readable without more APIs: the distance between blocks
 * is the one between the TIB2 addresses (ENTRADA observes whether the TIB2
 * is at +0x18 of the block).
 *
 * Variant VIVO (argument VIVO; Spec S0, R5): thread 2 notes its block, the
 * tail of its block (fs:[28h] and fs:[2Ch]) and then spins until thread 1
 * frees it; thread 1 calls DosWaitThread with DCWW_NOWAIT on the live
 * thread (caso vivo_nowait), frees it and waits with DCWW_WAIT
 * (vivo_wait). Without the argument the output is the one of R2.
 */

#include "s0.h"

typedef struct {
    ULONG ptib2, pstack, pstacklimit, ordinal, ultid;
} HILO;

static HILO h1, h2;
static ULONG *tlm;
static ULONG visto2, rc2, *tlm2;
static ULONG cola2[2];
static volatile ULONG vivo, en_espera, liberado;

static void notar(HILO *h)
{
    h->ptib2 = s0_fs(0x0C);
    h->pstack = s0_fs(0x04);
    h->pstacklimit = s0_fs(0x08);
    h->ordinal = s0_fs(0x14);
    h->ultid = h->ptib2 ? *(const ULONG *)h->ptib2 : 0;
}

static void escribir(const char *caso, const HILO *h)
{
    s0_hex(caso, "ptib2", h->ptib2);
    s0_hex(caso, "pstack", h->pstack);
    s0_hex(caso, "pstacklimit", h->pstacklimit);
    s0_hex(caso, "ordinal", h->ordinal);
    s0_hex(caso, "ultid", h->ultid);
}

static void __syscall hilo(ULONG arg)
{
    (void)arg;
    notar(&h2);
    if (tlm) {
        visto2 = *tlm;
        *tlm = 0x22222222u;
    }
    rc2 = DosAllocThreadLocalMemory(1, &tlm2);
    if (vivo) {
        cola2[0] = s0_fs(0x28);
        cola2[1] = s0_fs(0x2C);
        en_espera = 1;
        while (!liberado)
            ;
    }
}

ULONG __syscall sonda(const S0_ENTRADA *e)
{
    ULONG tid = 0, *tlm3 = 0;
    APIRET rc;

    vivo = s0_es(s0_args(e->linea), "VIVO");
    s0_ini("TIBHILO");
    notar(&h1);
    rc = DosAllocThreadLocalMemory(1, &tlm);
    s0_dec("tlm1", "apiret", rc);
    if (rc != 0)
        tlm = 0;
    else
        *tlm = 0x11111111u;

    rc = DosCreateThread(&tid, hilo, 0, CREATE_READY | STACK_COMMITTED, 0x10000);
    s0_dec("crear", "apiret", rc);
    s0_dec("crear", "tid", tid);
    if (rc == 0 && vivo) {
        ULONG t = tid;

        while (!en_espera)
            ;
        rc = DosWaitThread(&t, DCWW_NOWAIT);
        s0_dec("vivo_nowait", "apiret", rc);
        liberado = 1;
        t = tid;
        rc = DosWaitThread(&t, DCWW_WAIT);
        s0_dec("vivo_wait", "apiret", rc);
        s0_hex("hilo1", "cola28", s0_fs(0x28));
        s0_hex("hilo1", "cola2c", s0_fs(0x2C));
        s0_hex("hilo2", "cola28", cola2[0]);
        s0_hex("hilo2", "cola2c", cola2[1]);
    } else if (rc == 0) {
        rc = DosWaitThread(&tid, DCWW_WAIT);
        s0_dec("esperar", "apiret", rc);
    }

    escribir("hilo1", &h1);
    escribir("hilo2", &h2);
    s0_hex("derivado", "ptib2_dif", h2.ptib2 - h1.ptib2);
    s0_hex("derivado", "pila_dif", h2.pstack - h1.pstack);

    s0_hex("tlm1", "dir", (ULONG)tlm);
    s0_hex("tlm1", "menos_ptib2", (ULONG)tlm - h1.ptib2);
    s0_hex("tlm1", "visto_hilo2", visto2);
    s0_hex("tlm1", "hilo1_tras_espera", tlm ? *tlm : 0);
    s0_dec("tlm2", "apiret", rc2);
    s0_hex("tlm2", "dir", (ULONG)tlm2);
    rc = DosAllocThreadLocalMemory(1, &tlm3);
    s0_dec("tlm3", "apiret", rc);
    s0_hex("tlm3", "dir", (ULONG)tlm3);
    return 0;
}
