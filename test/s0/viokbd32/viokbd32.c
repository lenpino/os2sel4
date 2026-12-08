/*
 * S0 probe VIOKBD32 (group K32; Spec H6, R8): the 32-bit console API of
 * 32TEXT on ArcaOS, through os2char2.dll of IBM (D-270), linked against
 * OS2CHAR2.LIB of scripts/guest.sh (D-268). It observes the provisional
 * values of R7 (docs/fuentes.md, «Valores provisionales de TEXT32»): VKey,
 * ucUniChar and fbStatus of keys pressed by hand, resvd and buf_addr of
 * VIOMODEINFO, the cb rule of VioGetMode above 36, 421 with fAnsi = 2, and
 * an invalid pointer under the exception handler (like PUNTEROS for D-172).
 * It also records the cb rule below 36, KBDINFO, the reads without a key,
 * KbdCharIn with IO_PEEK, and which comes first, the check of the handle or
 * the one of the pointer. ArcaOS only: it does not enter the map of hito 6.
 *
 * Like VIOKBD, S0.CMD runs it with ARCHIVO: the first argument is the
 * output file and handle 1 stays on the screen. The second argument names
 * the variant: none, PNULO, P1000, KNULO, ORDEN, or, for the second run
 * (D-272), TECLAS2 and ESTADO, and, for H8 (R1), TECLASH8. Each variant with an
 * invalid pointer runs in a process of its own, because the handler ends
 * the process (S0_XCPT_SALIDA, 99).
 */

#include "s0.h"
#include "text32.h"

static UCHAR b[64];

static void llenar(void)
{
    s0_llenar(b, 0xEE, sizeof b);
}

static ULONG le16(const UCHAR *p)
{
    return (ULONG)p[0] | (ULONG)p[1] << 8;
}

static ULONG le32(const UCHAR *p)
{
    return le16(p) | le16(p + 2) << 16;
}

static ULONG largo(const char *s)
{
    ULONG n = 0;

    while (s[n])
        n++;
    return n;
}

static void pantalla(const char *s)
{
    VioWrtTTY(s, largo(s), 0);
}

static char nombre[32];

static const char *caso(const char *a, ULONG n)
{
    static const char d[] = "0123456789";
    ULONG i = 0, j;
    char t[12];

    while (a[i] && i < sizeof nombre - 12) {
        nombre[i] = a[i];
        i++;
    }
    j = 0;
    do {
        t[j++] = d[n % 10];
        n /= 10;
    } while (n);
    while (j)
        nombre[i++] = t[--j];
    nombre[i] = 0;
    return nombre;
}

/* VioGetMode with cb: the APIRET, the cb returned and 48 bytes. */
static void modo(ULONG cb)
{
    const char *c = caso("modo_cb", cb);

    llenar();
    b[0] = (UCHAR)cb;
    b[1] = (UCHAR)(cb >> 8);
    s0_dec(c, "apiret", VioGetMode(b, 0));
    s0_dec(c, "cb", le16(b));
    s0_bytes(c, "bytes", b, 48);
}

static void modos(void)
{
    static const ULONG cbs[] = { 0, 1, 2, 3, 13, 15, 34, 35, 36, 37, 38, 39, 40 };
    ULONG i;

    for (i = 0; i < sizeof cbs / sizeof cbs[0]; i++)
        modo(cbs[i]);
    /* The provisional fields, from the full structure. */
    modo(VIOMODEINFO_CB);
    s0_hex4("modo", "resvd", le16(b + VMI_RESVD));
    s0_hex("modo", "buf_addr", le32(b + VMI_BUF_ADDR));
    s0_dec("modo", "filas", le16(b + VMI_ROW));
    s0_dec("modo", "columnas", le16(b + VMI_COL));
}

static void ansi(void)
{
    ULONG v = 9, inicial;

    s0_dec("ansi_inicial", "apiret", VioGetAnsi(&v, 0));
    s0_dec("ansi_inicial", "valor", v);
    inicial = v;
    s0_dec("ansi_set2", "apiret", VioSetAnsi(2, 0));
    v = 9;
    s0_dec("ansi_set2", "despues_apiret", VioGetAnsi(&v, 0));
    s0_dec("ansi_set2", "despues", v);
    s0_dec("ansi_restaurar", "apiret", VioSetAnsi(inicial, 0));
}

static void tecla(const char *c, ULONG rc)
{
    s0_dec(c, "apiret", rc);
    s0_bytes(c, "bytes", b, KBDKEYINFO_CB + 4);
    s0_hex4(c, "ucUniChar", le16(b + KKI_UNICHAR));
    s0_hex4(c, "chChar", le16(b + KKI_CHAR));
    s0_hex4(c, "chScan", b[KKI_SCAN]);
    s0_hex4(c, "fbStatus", b[KKI_STATUS]);
    s0_hex4(c, "fsState", le16(b + KKI_STATE));
    s0_hex4(c, "VKey", le16(b + KKI_VKEY));
}

static void estado(ULONG cb)
{
    const char *c = caso("kbdgetstatus_cb", cb);

    llenar();
    b[0] = (UCHAR)cb;
    b[1] = 0;
    s0_dec(c, "apiret", KbdGetStatus(b, 0));
    s0_bytes(c, "bytes", b, 16);
}

/* Without a key in the queue. */
static void vacio(void)
{
    s0_dec("kbdflushbuffer", "apiret", KbdFlushBuffer(0));
    llenar();
    tecla("vacio_nowait", KbdCharIn(b, IO_NOWAIT, 0));
    llenar();
    tecla("vacio_peek", KbdPeek(b, 0));
    llenar();
    tecla("vacio_iopeek", KbdCharIn(b, IO_PEEK, 0));
    llenar();
    s0_dec("charin_wait5", "apiret", KbdCharIn(b, 5, 0));
    estado(KBDINFO_CB);
    estado(12);
    estado(8);
    estado(0);
}

/* The keys pressed by hand: a letter, Intro, an arrow and F1. Intro is
 * peeked first (KbdPeek, then KbdCharIn with IO_PEEK) and then taken without
 * waiting. After each key, a read without waiting shows what is left. */
static void manual(void)
{
    static const char *const teclas[][2] = {
        { "letra_a", "la letra a" },
        { "intro", "Intro" },
        { "flecha_arriba", "la flecha hacia arriba" },
        { "f1", "F1" },
    };
    ULONG i;

    for (i = 0; i < 4; i++) {
        pantalla("\r\nVIOKBD32: pulse ");
        pantalla(teclas[i][1]);
        pantalla(" y nada mas.\r\n");
        KbdFlushBuffer(0);
        if (i == 1) {
            ULONG rc;

            do {
                llenar();
                rc = KbdPeek(b, 0);
            } while (rc == 0 && (b[KKI_STATUS] == 0 || b[KKI_STATUS] == 0xEE));
            tecla("intro_peek", rc);
            llenar();
            tecla("intro_iopeek", KbdCharIn(b, IO_PEEK, 0));
            llenar();
            tecla("intro", KbdCharIn(b, IO_NOWAIT, 0));
        } else {
            llenar();
            tecla(teclas[i][0], KbdCharIn(b, IO_WAIT, 0));
        }
        llenar();
        s0_dec(caso("resto", i), "apiret", KbdCharIn(b, IO_NOWAIT, 0));
        s0_bytes(caso("resto", i), "bytes", b, KBDKEYINFO_CB);
    }
}

/* Variant TECLAS2 (D-272, 2): the other keys of decision 7 without a
 * character or with a VKey to observe, one per question. */
static void manual2(void)
{
    static const char *const teclas[][2] = {
        { "retroceso", "Retroceso (la tecla de borrar hacia atras)" },
        { "tab", "Tab" },
        { "flecha_abajo", "la flecha hacia abajo" },
        { "flecha_izquierda", "la flecha hacia la izquierda" },
        { "flecha_derecha", "la flecha hacia la derecha" },
        { "f2", "F2" },
        { "f3", "F3" },
        { "f4", "F4" },
    };
    ULONG i;

    for (i = 0; i < sizeof teclas / sizeof teclas[0]; i++) {
        pantalla("\r\nVIOKBD32: pulse ");
        pantalla(teclas[i][1]);
        pantalla(" y nada mas.\r\n");
        KbdFlushBuffer(0);
        llenar();
        tecla(teclas[i][0], KbdCharIn(b, IO_WAIT, 0));
        llenar();
        s0_dec(caso("resto2_", i), "apiret", KbdCharIn(b, IO_NOWAIT, 0));
        s0_bytes(caso("resto2_", i), "bytes", b, KBDKEYINFO_CB);
    }
}

/* Variant TECLASH8 (Spec H8, R1, item 6; D-309, 2; D-272): the new keys of
 * the closed list of H8, one per question. Caps Lock and Shift produce no
 * key of their own: they are observed through a letter. Ctrl+C goes last,
 * because ArcaOS may deliver it as a signal (the handler then records it
 * and ends the process). */
static void manual_h8(void)
{
    static const char *const teclas[][2] = {
        { "esc", "Esc" },
        { "f5", "F5" },
        { "f6", "F6" },
        { "f7", "F7" },
        { "f8", "F8" },
        { "f9", "F9" },
        { "f10", "F10" },
        { "f11", "F11" },
        { "f12", "F12" },
        { "inicio", "Inicio (Home)" },
        { "fin", "Fin (End)" },
        { "repag", "RePag (Page Up)" },
        { "avpag", "AvPag (Page Down)" },
        { "insert", "Insert" },
        { "supr", "Supr (Delete, la que borra hacia adelante)" },
        { "shift_a", "Mayusculas+a (sin Bloq Mayus)" },
        { "ctrl_a", "Ctrl+a" },
        { "ctrl_z", "Ctrl+z" },
        { "bloq_a", "Bloq Mayus (para activarlo) y despues la letra a" },
        { "bloq_shift_a", "Mayusculas+a (con Bloq Mayus todavia activo)" },
        { "desbloq_a", "Bloq Mayus (para desactivarlo) y despues la letra a" },
        { "ctrl_c", "Ctrl+c (la ultima; puede terminar la sonda)" },
    };
    ULONG i;

    for (i = 0; i < sizeof teclas / sizeof teclas[0]; i++) {
        pantalla("\r\nVIOKBD32: pulse ");
        pantalla(teclas[i][1]);
        pantalla(" y nada mas.\r\n");
        KbdFlushBuffer(0);
        s0_xcpt_caso(teclas[i][0]);
        llenar();
        tecla(teclas[i][0], KbdCharIn(b, IO_WAIT, 0));
        llenar();
        s0_dec(caso("resto_h8_", i), "apiret", KbdCharIn(b, IO_NOWAIT, 0));
        s0_bytes(caso("resto_h8_", i), "bytes", b, KBDKEYINFO_CB);
    }
}

/* Variant ESTADO (D-272, 4): KbdGetStatus over a zeroed structure, a zeroed
 * one with fsMask 0x0009 (the value observed in 16 bits), a zeroed one with
 * fsMask 0xEEEE, and all 0xEE as in the first run; each with cb 10 and 12.
 * VIOKBD ESTADO does the same in 16 bits. */
static void estado_r8(void)
{
    static const char *const nombres[] = { "estado_cero_cb", "estado_mascara9_cb", "estado_mascaraee_cb",
                                           "estado_todoee_cb" };
    static const ULONG cbs[] = { KBDINFO_CB, 12 };
    const char *c;
    ULONG i, j;

    for (i = 0; i < 4; i++)
        for (j = 0; j < 2; j++) {
            if (i == 3)
                llenar();
            else
                s0_llenar(b, 0, sizeof b);
            if (i == 1)
                b[KI_MASK] = 0x09;
            if (i == 2)
                b[KI_MASK] = b[KI_MASK + 1] = 0xEE;
            b[KI_CB] = (UCHAR)cbs[j];
            b[KI_CB + 1] = 0;
            c = caso(nombres[i], cbs[j]);
            s0_dec(c, "apiret", KbdGetStatus(b, 0));
            s0_bytes(c, "bytes", b, 16);
        }
}

/* Invalid pointers: each variant in its own process (D-160). */
static void puntero(const char *v)
{
    ULONG k = 0;

    s0_xcpt_caso(v);
    if (s0_es(v, "PNULO"))
        s0_dec("pnulo", "apiret", VioGetCurPos(0, &k, 0));
    else if (s0_es(v, "P1000"))
        s0_dec("p1000", "apiret", VioGetMode((UCHAR *)0x1000, 0));
    else if (s0_es(v, "KNULO"))
        s0_dec("knulo", "apiret", KbdCharIn(0, IO_NOWAIT, 0));
    else if (s0_es(v, "ORDEN"))
        /* 436 if the handle is checked first, an exception if the pointer is. */
        s0_dec("orden", "apiret", VioGetCurPos(0, 0, 1));
}

ULONG __syscall sonda(const S0_ENTRADA *e)
{
    static char ruta[260];
    static const UCHAR blanco[2] = { ' ', 0x07 };
    EXCEPTIONREGISTRATIONRECORD reg;
    const char *arg = s0_args(e->linea), *variante;
    ULONG h = 0, accion, n = 0, tipo = 0, attr = 0;

    while (arg[n] && arg[n] != ' ' && n < sizeof ruta - 1) {
        ruta[n] = arg[n];
        n++;
    }
    ruta[n] = 0;
    while (arg[n] == ' ')
        n++;
    variante = arg + n;
    if (ruta[0] == 0)
        return 1;
    if (DosOpen(ruta, &h, &accion, 0, FILE_NORMAL, OPEN_ACTION_CREATE_IF_NEW | OPEN_ACTION_REPLACE_IF_EXISTS,
                OPEN_SHARE_DENYNONE | OPEN_ACCESS_READWRITE, 0) != 0)
        return 1;
    s0_salida(h);
    s0_ini("VIOKBD32");
    s0_texto("ctx", "variante", variante[0] ? variante : "AUTO", 8);
    s0_dec("htype1", "apiret", DosQueryHType(1, &tipo, &attr));
    s0_hex("htype1", "tipo", tipo);
    s0_hex("htype1", "attr", attr);

    s0_xcpt_caso("viokbd32");
    reg.prev_structure = 0;
    reg.ExceptionHandler = s0_xcpt_manejador;
    s0_dec("manejador", "apiret", DosSetExceptionHandler(&reg));

    if (s0_es(variante, "ESTADO")) {
        s0_xcpt_caso("estado");
        estado_r8();
    } else if (s0_es(variante, "TECLAS2")) {
        s0_xcpt_caso("teclas2");
        manual2();
    } else if (s0_es(variante, "TECLASH8")) {
        s0_xcpt_caso("teclash8");
        manual_h8();
    } else if (variante[0]) {
        puntero(variante);
    } else {
        s0_xcpt_caso("modo");
        modos();
        s0_xcpt_caso("ansi");
        ansi();
        s0_xcpt_caso("vacio");
        vacio();
        s0_xcpt_caso("manual");
        manual();
        /* The screen left blank with the cursor at the origin. */
        VioScrollUp(0, 0, 0xFFFFu, 0xFFFFu, 0xFFFFu, blanco, 0);
        VioSetCurPos(0, 0, 0);
    }
    DosUnsetExceptionHandler(&reg);
    s0_dec("fin", "ok", 1);
    return 0;
}
