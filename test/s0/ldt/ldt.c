/*
 * LDT.EXE (Spec H6b, R0; group D; D-03, D-76, D-273, D-274). Runs on ArcaOS
 * only. Observes, from ring 3 and without reading any memory of OS/2
 * (D-04, D-162), what the LDT of a process holds: for a set of selectors,
 * LAR (access rights) and LSL (limit), and whether ZF was set. Selectors
 * come from the compatibility mapping, (address >> 13) | 7 (docs/fuentes.md,
 * «Transición a 16 bits de las sondas»), except the one of the 16:16_ALIAS
 * object of the probe, which the loader fixes (lib/ldtasm.asm, s0_ptr16).
 *
 * Without arguments (one process): the selectors of section 4 of
 * docs/investigacion/h6b/2026-11-16/README.md. With an argument, one
 * conversion with DOSCALLS 425 (DosFlatToSel) or 426 (DosSelToFlat), whose
 * signature has no source: each one in a process of its own under the
 * exception handler (D-160), with a value in EAX different from the one on
 * the stack, and every register, the flags and the stack bytes removed
 * recorded (ldtasm.asm). Variants:
 *   F2S       EAX and the stack hold two valid addresses of two objects
 *   F2SBORDE  the last byte of a 64 KB tile and the first of the next one
 *   F2SALTO   two addresses that the mapping cannot represent (>= 512 MB)
 *   S2F       EAX and the stack hold the 16:16 of two valid addresses
 *   S2FMAL    two selectors without a descriptor of an object
 *   LDT2      the points «a confirmar» of D-275 (8): the three tiles of a
 *             committed 192 KB object, the last partial tile of a 100 KB
 *             one, the type of objects with PAG_EXECUTE, and the base: the
 *             probe's own bytes read through a tiled selector loaded in ES
 *             and compared with a flat read
 * The result is also measured with LAR and LSL when its halves can be
 * selectors.
 *
 * LDTD.EXE (LDT_DUAL; Spec H6b, R3) is the dual variant: it runs in ArcaOS
 * and in os2sel4, without the exception handler, and writes no address
 * nor any selector taken from one, since the arenas
 * differ: only LAR without the accessed bit, the A bit apart (D-275, 5),
 * LSL, ZF and sizes. Cases:
 *   sldt         the selector that LDTR holds (row «Selector de la LDT»)
 *   the cases of the selectors without argument, and sel_0007 and sel_000F
 *   a4096, a5000 DosAllocMem of 4096 and 5000 bytes with PAG_COMMIT: the
 *                requested size, the committed one (DosQueryMem) and LSL
 *                (condition 3 of the approval of H6b)
 *   c192, c100, exec_lectura, exec_escritura   as in LDT2
 *   entorno      the environment block, from the entry of the EXE: the
 *                bytes DosQueryMem gives from it, those its selector covers
 *                from it, and the relations between them (D-278, 1)
 *   hilo2, hilo3 the stack of a thread measured by the thread itself, with
 *                SLDT from that thread (D-278, 2), and from thread 1 once
 *                it ended; hilo3 tells whether it got the stack selector of
 *                hilo2 (mismo_selector), without writing it
 *   grande       DosAllocMem and DosFreeMem of 32 MB committed (os2sel4
 *                logs the hold of the lock of the LDT)
 *   f2s, f2s_borde, f2s_alto, s2f, s2f_mal   the conversion variants of
 *                LDT with the same inputs, in this process (Spec H6b, R4;
 *                D-276): eax_esperado, the kept registers, CF and the bytes
 *                removed from the stack; the inputs and EAX only where they
 *                are constants; LAR and LSL of both halves of a DosFlatToSel
 *                result (<case>_res_alto, <case>_res_bajo)
 *   base_*       as in LDT2, last: a wrong base faults
 */

#include "s0.h"

#define OBJ_TILE 0x40u
#define K64 0x10000u

/* ldtasm.asm. s0_lar and s0_lsl: LAR and LSL on a selector; *r gets the
 * access rights or the limit; 1 if ZF was set, 0 if not. */
ULONG __syscall s0_lar(ULONG sel, ULONG *r);
ULONG __syscall s0_lsl(ULONG sel, ULONG *r);
ULONG __syscall s0_ptr16(void);
ULONG __syscall s0_sldt(void);
void __syscall ldt_llamar(ULONG cual, ULONG eax_in, ULONG pila_in, ULONG *out);
ULONG __syscall ldt_leer(ULONG sel, ULONG off);

static ULONG sel_de(ULONG dir)
{
    return (dir >> 13) | 7u;
}

/* LAR and LSL of one selector, with its case name. */
static void medir(const char *c, ULONG sel)
{
    ULONG r = 0, ok;

#ifdef LDT_DUAL
    /* No selector (it depends on the address), and the A bit apart (D-275, 5). */
    ok = s0_lar(sel, &r);
    s0_dec(c, "lar_zf", ok);
    s0_hex(c, "lar", ok ? r & ~0x100u : 0);
    if (ok)
        s0_dec(c, "lar_a", (r >> 8) & 1u);
#else
    s0_hex4(c, "selector", sel);
    ok = s0_lar(sel, &r);
    s0_dec(c, "lar_zf", ok);
    s0_hex(c, "lar", ok ? r : 0);
#endif
    ok = s0_lsl(sel, &r);
    s0_dec(c, "lsl_zf", ok);
    s0_hex(c, "lsl", ok ? r : 0);
}

static void *reservar(const char *c, ULONG cb, ULONG flag)
{
    void *p = 0;

    s0_dec(c, "apiret", DosAllocMem(&p, cb, flag));
#ifndef LDT_DUAL
    s0_hex(c, "dir", (ULONG)p);
#endif
    return p;
}

static void selectores(void)
{
    static char nombre[16] = "tile_";
    UCHAR local = 0;
    ULONG p16, i, dir;
    void *a, *b, *c, *d, *libre;

    a = reservar("datos", K64, PAG_READ | PAG_WRITE | PAG_COMMIT);
    medir("datos", sel_de((ULONG)a));
    b = reservar("datos_tile", K64, PAG_READ | PAG_WRITE | PAG_COMMIT | OBJ_TILE);
    medir("datos_tile", sel_de((ULONG)b));
    /* 192 KB reserved and not committed: each of its three tiles. */
    c = reservar("reservado", 3 * K64, PAG_READ | PAG_WRITE);
    for (i = 0; c != 0 && i < 3; i++) {
        nombre[5] = (char)('0' + i);
        nombre[6] = 0;
        medir(nombre, sel_de((ULONG)c + i * K64));
    }
    d = reservar("lectura", K64, PAG_READ | PAG_COMMIT);
    medir("lectura", sel_de((ULONG)d));
#ifndef LDT_DUAL
    s0_hex("pila", "dir", (ULONG)&local);
#endif
    medir("pila", sel_de((ULONG)&local));
    p16 = s0_ptr16();
#ifndef LDT_DUAL
    s0_hex("alias16", "ptr16", p16);
#endif
    medir("alias16", p16 >> 16);
    dir = (ULONG)&selectores;
#ifndef LDT_DUAL
    s0_hex("codigo32", "dir", dir);
#endif
    medir("codigo32", sel_de(dir));
    /* A tile without an object: the one of an object just freed. */
    libre = reservar("libre", K64, PAG_READ | PAG_WRITE | PAG_COMMIT);
    if (libre != 0) {
        s0_dec("libre", "free_apiret", DosFreeMem(libre));
        medir("libre", sel_de((ULONG)libre));
    }
    medir("sel_0007", 0x0007);
    medir("sel_000F", 0x000F);
}

/* The tiles of an object of cb bytes, with names <c>_t<i>. */
static void tiles(const char *c, void *p, ULONG cb)
{
    static char nombre[24];
    ULONG i, n;

    for (i = 0; p != 0 && i * K64 < cb; i++) {
        for (n = 0; c[n] && n < sizeof nombre - 4; n++)
            nombre[n] = c[n];
        nombre[n++] = '_';
        nombre[n++] = 't';
        nombre[n++] = (char)('0' + i);
        nombre[n] = 0;
        medir(nombre, sel_de((ULONG)p + i * K64));
    }
}

/* The doubleword at flat address dir, read flat and through its tiled
 * selector: equal if the base of the descriptor is index × 64 KB. */
static void base(const char *c, ULONG dir)
{
#ifndef LDT_DUAL
    s0_hex(c, "dir", dir);
#endif
    s0_hex(c, "plano", *(volatile const ULONG *)dir);
    s0_hex(c, "por_selector", ldt_leer(sel_de(dir), dir & 0xFFFFu));
}

static UCHAR *ldt2_a, *ldt2_b;

static void ldt2_objetos(void)
{
    void *x, *y;

    ldt2_a = reservar("c192", 3 * K64, PAG_READ | PAG_WRITE | PAG_COMMIT);
    tiles("c192", ldt2_a, 3 * K64);
    ldt2_b = reservar("c100", 100u * 1024u, PAG_READ | PAG_WRITE | PAG_COMMIT);
    tiles("c100", ldt2_b, 100u * 1024u);
    x = reservar("exec_lectura", K64, PAG_EXECUTE | PAG_READ | PAG_COMMIT);
    medir("exec_lectura", sel_de((ULONG)x));
    y = reservar("exec_escritura", K64, PAG_EXECUTE | PAG_READ | PAG_WRITE | PAG_COMMIT);
    medir("exec_escritura", sel_de((ULONG)y));
}

/* The base: known bytes, each one a function of its offset in the object. */
static void ldt2_bases(void)
{
    UCHAR *a = ldt2_a, *b = ldt2_b;
    ULONG i;

    if (a == 0 || b == 0)
        return;
    for (i = 0; i < 3 * K64; i++)
        a[i] = (UCHAR)(i * 7u + (i >> 16) * 31u + 3u);
    for (i = 0; i < 100u * 1024u; i++)
        b[i] = (UCHAR)(i * 13u + 5u);
#ifndef LDT_DUAL
    s0_xcpt_caso("base");
#endif
    base("base_c192_t0", (ULONG)a + 0x10u);
    base("base_c192_t1", (ULONG)a + K64 + 0x1234u);
    base("base_c192_t2", (ULONG)a + 2 * K64 + 0xFFF0u);
    base("base_c100_t1", (ULONG)b + K64 + 0x8FF0u);
}

#ifndef LDT_DUAL
static void ldt2(void)
{
    ldt2_objetos();
    ldt2_bases();
}
#endif

#ifdef LDT_DUAL
/* An object of DosAllocMem of cb bytes: requested, committed (DosQueryMem) and the limit (D-275, 2). */
static void pequeno(const char *c, ULONG cb)
{
    void *p = reservar(c, cb, PAG_READ | PAG_WRITE | PAG_COMMIT);
    ULONG len = K64, fl = 0;

    s0_hex(c, "pedido", cb);
    s0_dec(c, "query_apiret", DosQueryMem(p, &len, &fl));
    s0_hex(c, "comprometido", len);
    medir(c, sel_de((ULONG)p));
}

/* The environment block (D-278, 1), from the entry of the EXE. Its sizes
 * depend on the contents of the environment, which differ between the two
 * systems: they are written, and the comparison uses only the relations
 * «limit + 1 = size of the block» (from the block, by DosQueryMem) and
 * whether the limit ends on a page boundary. */
static void entorno(const char *env)
{
    ULONG dir = (ULONG)env, len = K64, fl = 0, r = 0, ok, alcance;

    s0_dec("entorno", "query_apiret", DosQueryMem((void *)env, &len, &fl));
    s0_hex("entorno", "comprometido", len);
    medir("entorno", sel_de(dir));
    ok = s0_lsl(sel_de(dir), &r);
    alcance = ok ? r + 1u - (dir & 0xFFFFu) : 0;
    s0_hex("entorno", "alcance", alcance);
    s0_dec("entorno", "limite_es_tamano", ok && alcance == len);
    s0_dec("entorno", "limite_en_borde", ok && (r & 0xFFFu) == 0xFFFu);
}

/* What a thread measures from inside, on its own stack (thread 1 waits). */
static volatile ULONG h_corrio, h_sel, h_sldt, h_lar_zf, h_lar, h_lsl_zf, h_lsl;

static void __syscall hilo(ULONG arg)
{
    UCHAR local = 0;
    ULONG sel = sel_de((ULONG)&local), r = 0;

    (void)arg;
    h_lar_zf = s0_lar(sel, &r);
    h_lar = h_lar_zf ? r & ~0x100u : 0;
    h_lsl_zf = s0_lsl(sel, &r);
    h_lsl = h_lsl_zf ? r : 0;
    h_sldt = s0_sldt();
    h_sel = sel;
    h_corrio = 1;
}

/* A thread: its stack from inside it (<c>), then from thread 1 once it
 * ended (<despues>). *previo is the stack selector of the previous thread,
 * compared and never written; it gets the one of this thread. */
static void retirada(const char *c, const char *despues, ULONG *previo)
{
    ULONG tid = 0;

    h_corrio = h_sel = h_sldt = h_lar_zf = h_lar = h_lsl_zf = h_lsl = 0;
    s0_dec(c, "create_apiret", DosCreateThread(&tid, hilo, 0, CREATE_READY | STACK_COMMITTED, 0x2000));
    s0_dec(c, "wait_apiret", DosWaitThread(&tid, DCWW_WAIT));
    s0_dec(c, "corrio", h_corrio);
    s0_hex4(c, "sldt", h_sldt);
    s0_dec(c, "lar_zf", h_lar_zf);
    s0_hex(c, "lar", h_lar);
    s0_dec(c, "lsl_zf", h_lsl_zf);
    s0_hex(c, "lsl", h_lsl);
    if (*previo != 0)
        s0_dec(c, "mismo_selector", h_sel == *previo);
    *previo = h_sel;
    medir(despues, h_sel);
}

/* D-276: the result of DosFlatToSel for the address d. */
static ULONG f2s_esperado(ULONG d)
{
    return d >= 0x20000000u ? 0 : ((d >> 13) | 7u) << 16 | (d & 0xFFFFu);
}

/* LAR and LSL of one half of the result of DosFlatToSel, as <c>_<mitad>. */
static void medir_mitad(const char *c, const char *mitad, ULONG sel)
{
    static char nombre[32];
    ULONG n = 0, i;

    for (i = 0; c[i] && n < sizeof nombre - 1; i++)
        nombre[n++] = c[i];
    for (i = 0; mitad[i] && n < sizeof nombre - 1; i++)
        nombre[n++] = mitad[i];
    nombre[n] = 0;
    medir(nombre, sel);
}

/* One call of the conversion variants (Spec H6b, R4; D-276), in one
 * process. An input or a result taken from an address is not written, only
 * whether EAX is the expected one; constant ones (crudo) are written too.
 * Of EFLAGS only CF, the one that D-276 reproduces. */
static void llamada_dual(const char *c, ULONG cual, ULONG eax_in, ULONG pila_in, ULONG esperado, ULONG crudo)
{
    static const char *const regs[] = { "ebx", "ecx", "edx", "esi", "edi", "ebp" };
    ULONG out[9], i;

    for (i = 0; i < 9; i++)
        out[i] = 0xEEEEEEEEu;
    ldt_llamar(cual, eax_in, pila_in, out);
    if (crudo) {
        s0_hex(c, "entrada_eax", eax_in);
        s0_hex(c, "entrada_pila", pila_in);
        s0_hex(c, "eax", out[0]);
    }
    s0_dec(c, "eax_esperado", out[0] == esperado);
    for (i = 0; i < 6; i++)
        s0_hex(c, regs[i], out[i + 1]);
    s0_dec(c, "cf", out[7] & 1u);
    s0_hex(c, "pila_retirada", out[8]);
    if (cual == 0) {
        /* Either half of EAX may be a selector. */
        medir_mitad(c, "_res_alto", out[0] >> 16);
        medir_mitad(c, "_res_bajo", out[0] & 0xFFFFu);
    }
}

/* The variants F2S, F2SBORDE, F2SALTO, S2F and S2FMAL of LDT, with their inputs. */
static void conversiones(void)
{
    void *a = reservar("obj_a", 2 * K64, PAG_READ | PAG_WRITE | PAG_COMMIT);
    void *b = reservar("obj_b", K64, PAG_READ | PAG_WRITE | PAG_COMMIT);
    ULONG pa = (ULONG)a, pb = (ULONG)b;

    llamada_dual("f2s", 0, pa + 0x1234u, pb + 0x5678u, f2s_esperado(pa + 0x1234u), 0);
    llamada_dual("f2s_borde", 0, pa + 0xFFFFu, pa + K64, f2s_esperado(pa + 0xFFFFu), 0);
    llamada_dual("f2s_alto", 0, 0x30000000u, 0x7FFF0000u, 0, 1);
    llamada_dual("s2f", 1, sel_de(pa + 0x1234u) << 16 | 0x1234u, sel_de(pb + 0x5678u) << 16 | 0x5678u,
                 pa + 0x1234u, 0);
    llamada_dual("s2f_mal", 1, 0xFFFF0000u, 0x00070000u, 0x1FFF0000u, 1);
}

static void dual(const S0_ENTRADA *e)
{
    void *g;
    ULONG previo = 0;

    s0_hex4("sldt", "selector", s0_sldt());
    selectores();
    pequeno("a4096", 4096);
    pequeno("a5000", 5000);
    entorno(e->entorno);
    ldt2_objetos();
    retirada("hilo2", "hilo2_fin", &previo);
    retirada("hilo3", "hilo3_fin", &previo);   /* the slot of hilo2, reused */
    g = reservar("grande", 0x2000000u, PAG_READ | PAG_WRITE | PAG_COMMIT);
    if (g != 0)
        s0_dec("grande", "free_apiret", DosFreeMem(g));
    conversiones();
    ldt2_bases();
}

ULONG __syscall sonda(const S0_ENTRADA *e)
{
    s0_ini("LDTD");
    dual(e);
    s0_dec("fin", "ok", 1);
    return 0;
}
#else
static void llamada(const char *c, ULONG cual, ULONG eax_in, ULONG pila_in)
{
    static const char *const regs[] = { "eax", "ebx", "ecx", "edx", "esi", "edi", "ebp", "eflags", "pila_retirada" };
    ULONG out[9], i;

    s0_hex(c, "entrada_eax", eax_in);
    s0_hex(c, "entrada_pila", pila_in);
    for (i = 0; i < 9; i++)
        out[i] = 0xEEEEEEEEu;
    ldt_llamar(cual, eax_in, pila_in, out);
    for (i = 0; i < 9; i++)
        s0_hex(c, regs[i], out[i]);
    if (cual == 0) {
        /* Either half of EAX may be a selector. */
        medir("res_alto", out[0] >> 16);
        medir("res_bajo", out[0] & 0xFFFFu);
    }
}

static void conversion(const char *v)
{
    void *a, *b;
    ULONG pa, pb;

    if (s0_es(v, "LDT2")) {
        s0_xcpt_caso(v);
        ldt2();
        return;
    }
    a = reservar("obj_a", 2 * K64, PAG_READ | PAG_WRITE | PAG_COMMIT);
    b = reservar("obj_b", K64, PAG_READ | PAG_WRITE | PAG_COMMIT);
    pa = (ULONG)a;
    pb = (ULONG)b;
    s0_xcpt_caso(v);
    if (s0_es(v, "F2SBORDE"))
        llamada("f2s_borde", 0, pa + 0xFFFFu, pa + K64);
    else if (s0_es(v, "F2SALTO"))
        llamada("f2s_alto", 0, 0x30000000u, 0x7FFF0000u);
    else if (s0_es(v, "F2S"))
        llamada("f2s", 0, pa + 0x1234u, pb + 0x5678u);
    else if (s0_es(v, "S2FMAL"))
        llamada("s2f_mal", 1, 0xFFFF0000u, 0x00070000u);
    else if (s0_es(v, "S2F"))
        llamada("s2f", 1, sel_de(pa + 0x1234u) << 16 | 0x1234u, sel_de(pb + 0x5678u) << 16 | 0x5678u);
}

ULONG __syscall sonda(const S0_ENTRADA *e)
{
    EXCEPTIONREGISTRATIONRECORD reg;
    const char *arg = s0_args(e->linea);

    s0_ini("LDT");
    s0_texto("ctx", "variante", arg[0] ? arg : "SELECTORES", 10);
    reg.prev_structure = 0;
    reg.ExceptionHandler = s0_xcpt_manejador;
    s0_xcpt_caso("ldt");
    s0_dec("manejador", "apiret", DosSetExceptionHandler(&reg));
    if (arg[0])
        conversion(arg);
    else
        selectores();
    DosUnsetExceptionHandler(&reg);
    s0_dec("fin", "ok", 1);
    return 0;
}
#endif
