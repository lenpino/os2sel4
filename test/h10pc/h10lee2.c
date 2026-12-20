/*
 * H10LEE2.EXE (Spec H10, ArcaOS session before H10c, item 1; R1 report,
 * section 10, item 2): H10LEE of R1 corrected. The cases and their result
 * lines are the ones of test/h10/h10lee.c; what changes is the screen:
 *   - every case shows its instruction, then '>> TYPE NOW' right before
 *     DosRead and '<< done: do not type' right after it, so whoever runs
 *     it knows when keys may be typed;
 *   - d8 (a read of 0 bytes) shows what it waits for, and a new case d8b
 *     takes the line that d8 may leave, so that d9 starts with nothing
 *     pending and observes a line that fills the buffer exactly.
 * The screen is handle 2 and the results go to handle 1; only handle 1 is
 * redirected:
 *   H10LEE2 > C:\H10PC\LEE2.TXT
 */

#include "h10pc.h"

static unsigned char b[300];

static void lee(const char *caso, const char *instr, ULONG cb)
{
    ULONG got = NADA, t0;
    APIRET rc;
    h10_screen(instr);
    h10_screen("   >> TYPE NOW");
    s0_llenar(b, 0xEE, sizeof b);
    s0_dec(caso, "cb", cb);
    t0 = h10_ms();
    rc = DosRead(0, b, cb, &got);
    s0_dec(caso, "rc", rc);
    s0_hex(caso, "pcb", got);
    s0_dec(caso, "ms", h10_ms() - t0);
    if (got != NADA && got <= sizeof b)
        s0_bytes(caso, "bytes", b, got);
    pc_screen2("   << done: do not type. ", caso);
}

ULONG __syscall sonda(const S0_ENTRADA *e)
{
    ULONG type = NADA, attr = NADA, mode = NADA;
    (void)e;
    s0_ini("H10LEE2");
    h10_screen("H10LEE2: start. Type only after a line '>> TYPE NOW'.");
    s0_dec("d.htype", "rc", DosQueryHType(0, &type, &attr));
    s0_hex("d.htype", "type", type);
    s0_hex("d.htype", "attr", attr);
    s0_dec("d.fhstate", "rc", DosQueryFHState(0, &mode));
    s0_hex("d.fhstate", "mode", mode);
    lee("d1.abc", "d1: type abc and press Enter", 128);
    lee("d2.retroceso", "d2: type abcX, press Backspace once, type d and press Enter", 128);
    lee("d3.esc", "d3: type abc, press Esc, type xy and press Enter", 128);
    lee("d4.ctrlz", "d4: press Ctrl+Z, then Enter", 128);
    lee("d5.vacia", "d5: press Enter alone", 128);
    lee("d6.tab", "d6: type a, press Tab, type b and press Enter", 128);
    lee("d7.corto", "d7: type abcdefgh and press Enter (the program reads 4 bytes)", 4);
    lee("d7.siguiente", "d7b: type nothing; if no '<< done' line comes within 5 s, type z and press Enter", 128);
    lee("d8.cero", "d8: a read of 0 bytes. Type nothing; if no '<< done' line comes within 5 s, type z and press Enter",
        0);
    lee("d8.siguiente", "d8b: type nothing; if no '<< done' line comes within 5 s, type y and press Enter", 128);
    lee("d9.exacto", "d9: type abcd and press Enter (the program reads 6 bytes)", 6);
    lee("d9.siguiente", "d9b: type nothing; if no '<< done' line comes within 5 s, type z and press Enter", 128);
    lee("d10.ctrlc", "d10: press Ctrl+C once (if the program ends, note it)", 128);
    h10_screen("H10LEE2: end");
    s0_dec("fin", "ok", 1);
    return 0;
}
