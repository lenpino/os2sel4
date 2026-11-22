/*
 * ABI16.EXE and its fault variants (Spec H6b, R6; D-274): the test of the
 * segmented ABI in the image h6ba (test/h6ba/README.md). A 32-bit LX with
 * a USE16 object, like the probe VIOKBD, that calls the real entries of
 * VIOCALLS and KBDCALLS through abi16asm.asm, with known values in every
 * register that the entry must keep. The console of the image logs every
 * text request it receives (OS2_TEXT_REGISTRO).
 *
 * ABI16.EXE makes the valid calls below. For each one it
 * checks the conditions of D-274: A, SP after the return is SP before the
 * call plus n, with n the bytes of the historical signature (4 per 16:16
 * pointer and 2 per USHORT, written here independently of the map); C,
 * EAX is the APIRET with its upper half 0, EBX, ECX, EDX, ESI, EDI, EBP,
 * DS, ES, FS, GS, SS, EFLAGS and DF as before the call, and the instruction
 * after the far call runs; and the canaries around every buffer are intact.
 * Condition B (the values in _Pascal order) is checked by
 * scripts/h6ba_comprobar.py on the log of the console, and here by the
 * values that come back. The report is kept in memory during the calls and
 * written at the end with the 32-bit VioWrtTTY of TEXT32, one line per
 * call; the result is the number of failed checks.
 *
 *   scroll    VioScrollUp(1, 2, 20, 70, 3, pCell, 0), n = 16, stack 1
 *   setpos    VioSetCurPos(7, 33, 0), n = 6, stack 2
 *   getpos    VioGetCurPos(pusRow, pusColumn, 0), n = 10, with the two
 *             outputs in two different selectors; stack 1
 *   getpos2   the same on stack 2
 *   wrtcell   VioWrtCellStr(pch, 8, 3, 5, 0), n = 12, stack 2
 *   readcell  VioReadCellStr(pch, pcb, 3, 5, 0), n = 14, with pch and pcb
 *             in two different selectors; stack 1
 *   tty       VioWrtTTY(pch, 16, 0), n = 8, with the last byte of pch at
 *             offset 0xFFFF of its selector; stack 2
 *   getmode   VioGetMode(pvioModeInfo, 0) with cb = 34, n = 6, stack 1
 *   flush     KbdFlushBuffer(0), n = 2, stack 2
 *
 * The two stacks are two 64 KB objects, with different bases and SP. The
 * fault variants are the same binary under other names, chosen by argv0
 * (D-169), because startup passes no arguments (D-147). They end the
 * process with an exception, since there are no exception handlers until
 * D-105 (hito 7); each one runs in its own process and makes no text
 * request before its fault:
 *   1 ABIFTTY  VioWrtTTY of 16 bytes from offset 0xFFF1: one byte past the
 *              limit of the selector, although the object goes on
 *   2 ABIFSEL  VioGetCurPos with pusRow in a selector without descriptor
 *              (an object only reserved)
 *   3 ABIFLEC  VioGetCurPos with pusRow in a read-only object
 *   4 ABIFSS   VioGetCurPos called from 16-bit code with SS the flat
 *              32-bit stack: an invalid frame (#SS; Spec H6b, R5)
 *   5 ABIFGP   loading in ES, in 16-bit code, the selector of an object
 *              only reserved (#GP)
 *   6 ABIFPF   loading 0x0007 in ES and reading ES:[0]: tile 0 has no
 *              memory (D-275, 4); the monitor sees an EPT violation
 * If the call returns, the variant ends with 99.
 */

#include "abi16.h"
#include "text32.h"

#define K64 0x10000u
#define SP1 0xF000u
#define SP2 0x8000u
#define CANARIO 0xC5u
#define NCAN 16u
#define INFORME_MAX 8192u
#define NO_VOLVIO 99u

struct arg {
    ULONG v, ancho;
};

static UCHAR *pila1, *pila2, *datos_a, *datos_b, *tty, *reservado, *lectura;
static ULONG fallas;

/* Registers of a call that are not defaults (the fault variants). */
static ULONG es_forzado, tocar;

static ULONG sel_de(const void *p)
{
    return ((ULONG)p >> 13) | 7u;
}

static ULONG p16(const void *p)
{
    return sel_de(p) << 16 | ((ULONG)p & 0xFFFFu);
}

static void pon16(UCHAR *d, ULONG v)
{
    d[0] = (UCHAR)v;
    d[1] = (UCHAR)(v >> 8);
}

static void pon32(UCHAR *d, ULONG v)
{
    pon16(d, v);
    pon16(d + 2, v >> 16);
}

static ULONG lee16(const UCHAR *d)
{
    return (ULONG)d[0] | (ULONG)d[1] << 8;
}

static ULONG lee32(const UCHAR *d)
{
    return lee16(d) | lee16(d + 2) << 16;
}

/* --- Report ---------------------------------------------------------------------- */

static char informe[INFORME_MAX];
static ULONG largo_informe;

static void inf_txt(const char *s)
{
    while (*s && largo_informe < INFORME_MAX)
        informe[largo_informe++] = *s++;
}

static void inf_hex(const char *k, ULONG v)
{
    static const char d[] = "0123456789abcdef";
    char t[12];
    int n = 0;

    inf_txt(" ");
    inf_txt(k);
    inf_txt("=0x");
    do {
        t[n++] = d[v & 0xFu];
        v >>= 4;
    } while (v);
    while (n && largo_informe < INFORME_MAX)
        informe[largo_informe++] = t[--n];
}

static void inf_dec(const char *k, ULONG v)
{
    char t[10];
    int n = 0;

    inf_txt(" ");
    inf_txt(k);
    inf_txt("=");
    do {
        t[n++] = (char)('0' + v % 10);
        v /= 10;
    } while (v);
    while (n && largo_informe < INFORME_MAX)
        informe[largo_informe++] = t[--n];
}

static void inf_ok(const char *k, int ok)
{
    inf_txt(" ");
    inf_txt(k);
    inf_txt(ok ? "=ok" : "=falla");
    if (!ok)
        fallas++;
}

static void inf_linea(const char *caso)
{
    inf_txt("ABI16 ");
    inf_txt(caso);
}

static void inf_fin(void)
{
    inf_txt("\r\n");
}

/* A mismatch: its own line with the expected and the obtained values. */
static int igual(const char *caso, const char *campo, ULONG esperado, ULONG obtenido)
{
    if (esperado == obtenido)
        return 1;
    inf_linea(caso);
    inf_txt(" falla ");
    inf_txt(campo);
    inf_hex("esperado", esperado);
    inf_hex("obtenido", obtenido);
    inf_fin();
    return 0;
}

/* One VioWrtTTY of TEXT32 per line: every line fits in the log of the console. */
static void escribir_informe(void)
{
    ULONG i = 0, j;

    while (i < largo_informe) {
        for (j = i; j < largo_informe && informe[j] != '\n'; j++)
            ;
        if (j < largo_informe)
            j++;
        VioWrtTTY(informe + i, j - i, 0);
        i = j;
    }
}

/* --- Canaries -------------------------------------------------------------------- */

static void canarios(UCHAR *p, ULONG cb)
{
    ULONG i;

    for (i = 1; i <= NCAN; i++) {
        p[-(long)i] = CANARIO;
        p[cb + i - 1] = CANARIO;
    }
}

static int intactos(const UCHAR *p, ULONG cb)
{
    ULONG i;

    for (i = 1; i <= NCAN; i++) {
        if (p[-(long)i] != CANARIO || p[cb + i - 1] != CANARIO)
            return 0;
    }
    return 1;
}

/* --- The call -------------------------------------------------------------------- */

/* Value of input register j of a call: distinct per register and per call. */
static ULONG valor(ULONG semilla, ULONG j)
{
    return 0x11111111u * (j + 1) ^ semilla << 4;
}

/*
 * Calls entry with the k arguments of a (in the order of the signature) on
 * the stack block pila at sp, with DF = df, and checks A and C. Returns 1 if
 * the call returned (always, for the valid calls).
 */
static int llamar(const char *caso, UCHAR *pila, ULONG sp, ULONG entrada, const struct arg *a, ULONG k,
                  ULONG df, ULONG semilla)
{
    static const ULONG regs[] = { ABI_E_EBX, ABI_E_ECX, ABI_E_EDX, ABI_E_ESI, ABI_E_EDI, ABI_E_EBP };
    static const ULONG salida[] = { ABI_S_EBX, ABI_S_ECX, ABI_S_EDX, ABI_S_ESI, ABI_S_EDI, ABI_S_EBP };
    static const char *const nombres[] = { "ebx", "ecx", "edx", "esi", "edi", "ebp" };
    UCHAR *c = pila + ABI_CTL;
    ULONG i, pos = sp, n = 0, sel[4], ok_r = 1, ok_s = 1, ok_f, df_v;

    /* _Pascal: the last argument at the lowest address. */
    for (i = k; i-- > 0;) {
        if (a[i].ancho == 4)
            pon32(pila + pos, a[i].v);
        else
            pon16(pila + pos, a[i].v);
        pos += a[i].ancho;
        n += a[i].ancho;
    }
    for (i = ABI_S_FLAGS_ANTES; i < ABI_B_VECES; i++)
        c[i] = 0xEE;
    pon32(c + ABI_C_DESTINO, abi_dir16(entrada));
    for (i = 0; i < 6; i++)
        pon32(c + regs[i], valor(semilla, i));
    sel[0] = sel_de(datos_a);
    sel[1] = es_forzado ? es_forzado : sel_de(datos_b);
    sel[2] = sel_de(tty);
    sel[3] = 0;
    for (i = 0; i < 4; i++)
        pon16(c + ABI_E_DS + 2 * i, sel[i]);
    pon16(c + ABI_E_DF, df);
    pon16(c + ABI_E_TOCAR, tocar);
    abi_llamar((ULONG)pila, sp, ABI_PASO);

    inf_linea(caso);
    inf_dec("n", n);
    inf_hex("sp_antes", lee16(c + ABI_S_SP_ANTES));
    inf_hex("sp_despues", lee16(c + ABI_S_SP_DESPUES));
    inf_hex("eax", lee32(c + ABI_S_EAX));
    inf_fin();
    igual(caso, "sp_antes", sp, lee16(c + ABI_S_SP_ANTES));
    igual(caso, "sp_despues", sp + n, lee16(c + ABI_S_SP_DESPUES));
    igual(caso, "eax", 0, lee32(c + ABI_S_EAX));
    for (i = 0; i < 6; i++)
        ok_r &= igual(caso, nombres[i], valor(semilla, i), lee32(c + salida[i]));
    for (i = 0; i < 4; i++)
        ok_s &= igual(caso, "selector", sel[i], lee16(c + ABI_S_DS + 2 * i));
    ok_s &= igual(caso, "ss", sel_de(pila), lee16(c + ABI_S_SS));
    ok_f = igual(caso, "eflags", lee32(c + ABI_S_FLAGS_ANTES), lee32(c + ABI_S_FLAGS));
    df_v = (lee32(c + ABI_S_FLAGS) & ABI_DF) != 0;
    inf_linea(caso);
    inf_ok("registros", ok_r);
    inf_ok("selectores", ok_s);
    inf_dec("df", df_v);
    inf_ok("eflags", ok_f && df_v == df);
    inf_ok("reanudacion", c[ABI_S_MARCA] == ABI_MARCA);
    inf_fin();
    /* The counts of A and C above are on the lines; every mismatch also counts once. */
    if (lee16(c + ABI_S_SP_DESPUES) != sp + n || lee32(c + ABI_S_EAX) != 0 || lee16(c + ABI_S_SP_ANTES) != sp)
        fallas++;
    return 1;
}

#define U16(x) { (x), 2u }

static void caso_scroll(void)
{
    UCHAR *cell = datos_a + 0x100;
    struct arg a[] = { U16(1), U16(2), U16(20), U16(70), U16(3), { 0, 4 }, U16(0) };

    a[5].v = p16(cell);
    canarios(cell, 2);
    cell[0] = 'x';
    cell[1] = 0x1E;
    llamar("scroll", pila1, SP1, ABI_E_SCROLLUP, a, 7, 0, 1);
    inf_linea("scroll");
    inf_ok("canarios", intactos(cell, 2));
    inf_fin();
}

static void caso_setpos(void)
{
    struct arg a[] = { U16(7), U16(33), U16(0) };

    llamar("setpos", pila2, SP2, ABI_E_SETCURPOS, a, 3, 1, 2);
}

static void caso_getpos(const char *caso, UCHAR *pila, ULONG sp, ULONG df, ULONG semilla)
{
    UCHAR *fila = datos_a + 0x200, *col = datos_b + 0x300;
    struct arg a[] = { { 0, 4 }, { 0, 4 }, U16(0) };

    a[0].v = p16(fila);
    a[1].v = p16(col);
    canarios(fila, 2);
    canarios(col, 2);
    pon16(fila, 0xEEEE);
    pon16(col, 0xEEEE);
    llamar(caso, pila, sp, ABI_E_GETCURPOS, a, 3, df, semilla);
    inf_linea(caso);
    inf_ok("canarios", intactos(fila, 2) && intactos(col, 2));
    inf_dec("fila", lee16(fila));
    inf_dec("columna", lee16(col));
    inf_fin();
    igual(caso, "fila", 7, lee16(fila));
    igual(caso, "columna", 33, lee16(col));
    if (lee16(fila) != 7 || lee16(col) != 33)
        fallas++;
}

static const UCHAR celdas[8] = { 'A', 0x1F, 'B', 0x2F, 'C', 0x3F, 'D', 0x4F };

static void caso_wrtcell(void)
{
    UCHAR *p = datos_a + 0x400;
    struct arg a[] = { { 0, 4 }, U16(8), U16(3), U16(5), U16(0) };
    ULONG i;

    a[0].v = p16(p);
    canarios(p, 8);
    for (i = 0; i < 8; i++)
        p[i] = celdas[i];
    llamar("wrtcell", pila2, SP2, ABI_E_WRTCELLSTR, a, 5, 0, 3);
    inf_linea("wrtcell");
    inf_ok("canarios", intactos(p, 8));
    inf_fin();
}

static void caso_readcell(void)
{
    UCHAR *p = datos_b + 0x500, *pcb = datos_a + 0x600;
    struct arg a[] = { { 0, 4 }, { 0, 4 }, U16(3), U16(5), U16(0) };
    ULONG i, iguales = 1;

    a[0].v = p16(p);
    a[1].v = p16(pcb);
    canarios(p, 8);
    canarios(pcb, 2);
    for (i = 0; i < 8; i++)
        p[i] = 0xEE;
    pon16(pcb, 8);
    llamar("readcell", pila1, SP1, ABI_E_READCELLSTR, a, 5, 1, 4);
    for (i = 0; i < 8; i++)
        iguales &= p[i] == celdas[i];
    inf_linea("readcell");
    inf_ok("canarios", intactos(p, 8) && intactos(pcb, 2));
    inf_ok("celdas", iguales);
    inf_dec("cb", lee16(pcb));
    inf_fin();
    igual("readcell", "cb", 8, lee16(pcb));
    if (lee16(pcb) != 8)
        fallas++;
}

static const char texto_tty[16] = { 'a', 'b', 'c', 'd', 'e', 'f', 'g', 'h', 'i', 'j', 'k', 'l', 'm', 'n', 'o', 'p' };

static void caso_tty(ULONG desde)
{
    UCHAR *p = tty + desde;
    struct arg a[] = { { 0, 4 }, U16(16), U16(0) };
    ULONG i;

    a[0].v = p16(p);
    canarios(p, 16);
    for (i = 0; i < 16; i++)
        p[i] = (UCHAR)texto_tty[i];
    llamar("tty", pila2, SP2, ABI_E_WRTTTY, a, 3, 1, 5);
    inf_linea("tty");
    inf_hex("offset", p16(p) & 0xFFFFu);
    inf_ok("canarios", intactos(p, 16));
    inf_fin();
}

static void caso_getmode(void)
{
    UCHAR *p = datos_b + 0x800;
    struct arg a[] = { { 0, 4 }, U16(0) };
    ULONG i;

    a[0].v = p16(p);
    canarios(p, 34);
    for (i = 0; i < 34; i++)
        p[i] = 0;
    pon16(p, 34);
    llamar("getmode", pila1, SP1, ABI_E_GETMODE, a, 2, 0, 6);
    inf_linea("getmode");
    inf_ok("canarios", intactos(p, 34));
    inf_dec("cb", lee16(p));
    inf_fin();
}

static void caso_flush(void)
{
    struct arg a[] = { U16(0) };

    llamar("flush", pila2, SP2, ABI_E_FLUSH, a, 1, 0, 7);
}

static UCHAR *reservar(ULONG cb, ULONG flag)
{
    void *p = 0;

    if (DosAllocMem(&p, cb, flag) != 0 || ((ULONG)p & (K64 - 1)) != 0)
        DosExit(EXIT_PROCESS, NO_VOLVIO + 1);
    return p;
}

/* The fault variants, by the name of the program (argv0; D-169): one binary, several names. */
static const char *const variantes[] = { "ABI16", "ABIFTTY", "ABIFSEL", "ABIFLEC", "ABIFSS", "ABIFGP", "ABIFPF" };
#define NVARIANTES (sizeof variantes / sizeof variantes[0])

static char mayuscula(char c)
{
    return c >= 'a' && c <= 'z' ? (char)(c - 'a' + 'A') : c;
}

/* Index of the variant whose name is the base name of argv0 before «.EXE», or 0. */
static ULONG variante(const char *linea)
{
    const char *base = linea, *q;
    ULONG v, i;

    for (q = linea; *q; q++) {
        if (*q == '\\' || *q == '/' || *q == ':')
            base = q + 1;
    }
    for (v = 1; v < NVARIANTES; v++) {
        for (i = 0; variantes[v][i] && mayuscula(base[i]) == variantes[v][i]; i++)
            ;
        if (variantes[v][i] == 0 && (base[i] == 0 || base[i] == '.'))
            return v;
    }
    return 0;
}

static void valida(void)
{
    caso_scroll();
    caso_setpos();
    caso_getpos("getpos", pila1, SP1, 1, 8);
    caso_getpos("getpos2", pila2, SP2, 0, 9);
    caso_wrtcell();
    caso_readcell();
    caso_tty(K64 - 16);
    caso_getmode();
    caso_flush();
    inf_linea("fin");
    inf_dec("fallas", fallas);
    inf_fin();
    escribir_informe();
}

/* A fault variant: it must not return from its call. */
static void falla(ULONG v)
{
    struct arg a[] = { { 0, 4 }, { 0, 4 }, U16(0) };

    a[1].v = p16(datos_b + 0x300);
    switch (v) {
    case 1:
        caso_tty(K64 - 15);
        break;
    case 2:
        a[0].v = p16(reservado);
        llamar("fsel", pila1, SP1, ABI_E_GETCURPOS, a, 3, 0, 10);
        break;
    case 3:
        a[0].v = p16(lectura + 0x10);
        llamar("flec", pila1, SP1, ABI_E_GETCURPOS, a, 3, 0, 11);
        break;
    case 4:
        abi_plano(abi_dir16(ABI_E_GETCURPOS));
        break;
    case 5:
        es_forzado = sel_de(reservado);
        llamar("fgp", pila1, SP1, ABI_E_FLUSH, a + 2, 1, 0, 12);
        break;
    default:
        es_forzado = 0x0007u;
        tocar = 1;
        llamar("fpf", pila1, SP1, ABI_E_FLUSH, a + 2, 1, 0, 13);
        break;
    }
}

ULONG __syscall sonda(const S0_ENTRADA *e)
{
    ULONG v = variante(e->linea);

    pila1 = reservar(K64, PAG_READ | PAG_WRITE | PAG_COMMIT);
    pila2 = reservar(K64, PAG_READ | PAG_WRITE | PAG_COMMIT);
    datos_a = reservar(K64, PAG_READ | PAG_WRITE | PAG_COMMIT);
    datos_b = reservar(K64, PAG_READ | PAG_WRITE | PAG_COMMIT);
    tty = reservar(2 * K64, PAG_READ | PAG_WRITE | PAG_COMMIT);
    reservado = reservar(K64, PAG_READ | PAG_WRITE);
    lectura = reservar(K64, PAG_READ | PAG_COMMIT);
    if (v == 0) {
        valida();
        return fallas;
    }
    falla(v);
    return NO_VOLVIO;
}
