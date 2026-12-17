/*
 * H10LEE.EXE (Spec H10, R1, item 3d; D-341, 1; U2): DosRead on handle 0 when
 * it is the console, in ArcaOS. It needs the keyboard. The instructions go to
 * the screen (handle 2); the results to handle 1, redirected to a file:
 *   H10LEE > C:\H10R1\LEE.TXT
 * Each case prints «dN: …» on the screen with the keys to press, then calls
 * DosRead once and writes «rc=», «pcb=» (0xEEEEEEEE before the call) and the
 * bytes read in hexadecimal. The echo on the screen is observed by whoever
 * runs it.
 */

#include "h10.h"

static unsigned char b[300];

static void lee(const char *caso, const char *instr, ULONG cb)
{
    ULONG got = NADA, t0;
    APIRET rc;
    if (instr != 0)
        h10_screen(instr);
    s0_llenar(b, 0xEE, sizeof b);
    s0_dec(caso, "cb", cb);
    t0 = h10_ms();
    rc = DosRead(0, b, cb, &got);
    s0_dec(caso, "rc", rc);
    s0_hex(caso, "pcb", got);
    s0_dec(caso, "ms", h10_ms() - t0);
    if (got != NADA && got <= sizeof b)
        s0_bytes(caso, "bytes", b, got);
}

ULONG __syscall sonda(const S0_ENTRADA *e)
{
    ULONG type = NADA, attr = NADA, mode = NADA;
    (void)e;
    s0_ini("H10LEE");
    s0_dec("d.htype", "rc", DosQueryHType(0, &type, &attr));
    s0_hex("d.htype", "type", type);
    s0_hex("d.htype", "attr", attr);
    s0_dec("d.fhstate", "rc", DosQueryFHState(0, &mode));
    s0_hex("d.fhstate", "mode", mode);
    lee("d1.abc", "d1: escriba abc y pulse Enter", 128);
    lee("d2.retroceso", "d2: escriba abcX, pulse Retroceso una vez, escriba d y pulse Enter", 128);
    lee("d3.esc", "d3: escriba abc, pulse Esc, escriba xy y pulse Enter", 128);
    lee("d4.ctrlz", "d4: pulse Ctrl+Z y despues Enter", 128);
    lee("d5.vacia", "d5: pulse solo Enter", 128);
    lee("d6.tab", "d6: escriba a, pulse Tab, escriba b y pulse Enter", 128);
    lee("d7.corto", "d7: escriba abcdefgh y pulse Enter (el programa lee 4 bytes)", 4);
    lee("d7.siguiente", "d7b: no escriba nada; si el programa espera, escriba z y pulse Enter", 128);
    lee("d8.cero", 0, 0);
    lee("d9.exacto", "d9: escriba abcd y pulse Enter (el programa lee 6 bytes)", 6);
    lee("d9.siguiente", "d9b: no escriba nada; si el programa espera, escriba z y pulse Enter", 128);
    lee("d10.ctrlc", "d10: pulse Ctrl+C (si el programa termina, anotelo)", 128);
    h10_screen("H10LEE: fin");
    s0_dec("fin", "ok", 1);
    return 0;
}
