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
 */

#include "s0.h"

#define OBJ_TILE 0x40u
#define K64 0x10000u

/* ldtasm.asm. s0_lar and s0_lsl: LAR and LSL on a selector; *r gets the
 * access rights or the limit; 1 if ZF was set, 0 if not. */
ULONG __syscall s0_lar(ULONG sel, ULONG *r);
ULONG __syscall s0_lsl(ULONG sel, ULONG *r);
ULONG __syscall s0_ptr16(void);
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

    s0_hex4(c, "selector", sel);
    ok = s0_lar(sel, &r);
    s0_dec(c, "lar_zf", ok);
    s0_hex(c, "lar", ok ? r : 0);
    ok = s0_lsl(sel, &r);
    s0_dec(c, "lsl_zf", ok);
    s0_hex(c, "lsl", ok ? r : 0);
}

static void *reservar(const char *c, ULONG cb, ULONG flag)
{
    void *p = 0;

    s0_dec(c, "apiret", DosAllocMem(&p, cb, flag));
    s0_hex(c, "dir", (ULONG)p);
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
    s0_hex("pila", "dir", (ULONG)&local);
    medir("pila", sel_de((ULONG)&local));
    p16 = s0_ptr16();
    s0_hex("alias16", "ptr16", p16);
    medir("alias16", p16 >> 16);
    dir = (ULONG)&selectores;
    s0_hex("codigo32", "dir", dir);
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
    s0_hex(c, "dir", dir);
    s0_hex(c, "plano", *(volatile const ULONG *)dir);
    s0_hex(c, "por_selector", ldt_leer(sel_de(dir), dir & 0xFFFFu));
}

static void ldt2(void)
{
    UCHAR *a, *b;
    void *x, *y;
    ULONG i;

    a = reservar("c192", 3 * K64, PAG_READ | PAG_WRITE | PAG_COMMIT);
    tiles("c192", a, 3 * K64);
    b = reservar("c100", 100u * 1024u, PAG_READ | PAG_WRITE | PAG_COMMIT);
    tiles("c100", b, 100u * 1024u);
    x = reservar("exec_lectura", K64, PAG_EXECUTE | PAG_READ | PAG_COMMIT);
    medir("exec_lectura", sel_de((ULONG)x));
    y = reservar("exec_escritura", K64, PAG_EXECUTE | PAG_READ | PAG_WRITE | PAG_COMMIT);
    medir("exec_escritura", sel_de((ULONG)y));
    if (a == 0 || b == 0)
        return;
    /* Known bytes: each one a function of its offset in the object. */
    for (i = 0; i < 3 * K64; i++)
        a[i] = (UCHAR)(i * 7u + (i >> 16) * 31u + 3u);
    for (i = 0; i < 100u * 1024u; i++)
        b[i] = (UCHAR)(i * 13u + 5u);
    s0_xcpt_caso("base");
    base("base_c192_t0", (ULONG)a + 0x10u);
    base("base_c192_t1", (ULONG)a + K64 + 0x1234u);
    base("base_c192_t2", (ULONG)a + 2 * K64 + 0xFFF0u);
    base("base_c100_t1", (ULONG)b + K64 + 0x8FF0u);
}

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
