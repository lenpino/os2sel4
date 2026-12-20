/*
 * H10LIB.EXE (Spec H10, ArcaOS session before H10c, item 2c; D-334, 16; R1
 * report, section 3): the free units that DosQueryFSInfo reports for E:,
 * step by step, against the units that the files of the probe take. At the
 * end of R1, ArcaOS reported 1 free unit while the FAT held 16 free clusters;
 * H9c R3 saw a difference of 1 after a refused cbFile. The probe fills E:
 * and goes last. No keys needed:
 *   H10LIB > C:\H10PC\LIB.TXT
 *   H10LIB q >> C:\H10PC\LIB.TXT      (a single query, after CHKDSK)
 * Every step writes «free» (DosQueryFSInfo level 1), «expected» (the free
 * units of step v0 minus the units that the files of the probe hold, plus
 * the one unit of E:\H10L) and «diff» = expected − free, as a signed decimal
 * in two fields: «diff_sign» (0 for ≥ 0, 1 for < 0) and «diff_abs».
 * The image after the session gives the free clusters of the FAT, to compare
 * with the last «free».
 *   v1  F1.DAT, 10 units and 1 byte written with DosWrite
 *   v2  three DosOpen with cbFile one unit larger than the free space (R2A,
 *       R2B, R2C), each refused or not; a failed creation should hold nothing
 *   v3  DosOpen R3 with cbFile equal to the free space
 *   v4  DosOpen R4 with cbFile one unit less than the free space, closed
 *   v5  R4 deleted
 *   v6  F6.DAT written in chunks of 65536, then 512, then 1 byte, until a
 *       write gives fewer bytes than asked
 *   v7  small files of 1 byte, S00 to S39, until one fails
 *   v8  F6.DAT deleted
 *   v9  F9.DAT written as v6 (the volume filled again by writes only)
 */

#include "h10pc.h"

#define DIRL "E:\\H10L\\"

static ULONG unit, free0, held;
static unsigned char chunk[65536];
static char nm[40];

static const char *f(const char *name)
{
    ULONG n = 0;
    const char *s = DIRL;
    while (*s)
        nm[n++] = *s++;
    while (*name)
        nm[n++] = *name++;
    nm[n] = 0;
    return nm;
}

static ULONG units(ULONG bytes)
{
    return (bytes + unit - 1) / unit;
}

static ULONG query(const char *caso)
{
    ULONG fr = 0, ub = 0, expected;
    APIRET rc = h10_free(5, &fr, &ub);
    s0_dec(caso, "fsinfo_rc", rc);
    s0_dec(caso, "free", fr);
    if (unit != 0) {
        expected = free0 - held;
        s0_dec(caso, "expected", expected);
        s0_dec(caso, "diff_sign", expected < fr);
        s0_dec(caso, "diff_abs", expected >= fr ? expected - fr : fr - expected);
    }
    return fr;
}

/* DosOpen of name with cbFile; closes it at once. Returns the APIRET. */
static APIRET open_cb(const char *caso, const char *name, ULONG cb)
{
    ULONG fh = NADA, action = NADA;
    APIRET rc;
    s0_dec(caso, "cbfile", cb);
    rc = DosOpen(name, &fh, &action, cb, FILE_NORMAL, OPEN_ACTION_CREATE_IF_NEW | OPEN_ACTION_REPLACE_IF_EXISTS,
                 OPEN_RW_DENYNONE, 0);
    s0_dec(caso, "open_rc", rc);
    s0_hex(caso, "action", action);
    if (rc == 0)
        s0_dec(caso, "close_rc", DosClose(fh));
    /* Does the file exist after the call? */
    pc_open(caso, "exists", name, OPEN_R_DENYNONE);
    return rc;
}

/* Writes name until a write gives fewer bytes than asked: chunks of 65536,
 * then 512, then 1. Returns the bytes written. */
static ULONG fill(const char *caso, const char *name)
{
    static const ULONG sizes[3] = {65536u, 512u, 1u};
    ULONG fh, action, total = 0, i, w;
    APIRET rc = DosOpen(name, &fh, &action, 0, FILE_NORMAL, OPEN_ACTION_CREATE_IF_NEW | OPEN_ACTION_REPLACE_IF_EXISTS,
                        OPEN_RW_DENYNONE, 0);
    s0_dec(caso, "open_rc", rc);
    if (rc != 0)
        return 0;
    for (i = 0; i < 3; i++) {
        do {
            w = NADA;
            rc = DosWrite(fh, chunk, sizes[i], &w);
            if (rc == 0 && w != NADA)
                total += w;
        } while (rc == 0 && w == sizes[i]);
        s0_dec(caso, h10_cat("last_rc_", pc_dec(sizes[i])), rc);
        s0_hex(caso, h10_cat("last_pcb_", pc_dec(sizes[i])), w);
    }
    s0_dec(caso, "bytes", total);
    s0_dec(caso, "close_rc", DosClose(fh));
    return total;
}

ULONG __syscall sonda(const S0_ENTRADA *e)
{
    ULONG fr, w, fh, action, i, f6, ok;
    static char s[8] = "S00.TXT";
    if (s0_es(s0_args(e->linea), "q")) {
        s0_ini("H10LIB");
        query("q");
        return 0;
    }
    h10_screen("H10LIB: start (no keys needed; it fills E: and may take some minutes)");
    s0_ini("H10LIB");
    s0_llenar(chunk, 'f', sizeof chunk);
    {
        ULONG ub = 0;
        s0_dec("v0", "fsinfo_rc", h10_free(5, &free0, &ub));
        unit = ub;
        s0_dec("v0", "free", free0);
        s0_dec("v0", "unit", unit);
    }
    if (unit == 0)
        return 1;
    s0_dec("v0", "mkdir_rc", DosCreateDir("E:\\H10L", 0));
    held = 1;
    query("v0.dir");

    /* v1 */
    s0_dec("v1", "open_rc", DosOpen(f("F1.DAT"), &fh, &action, 0, FILE_NORMAL, OPEN_ACTION_CREATE_IF_NEW,
                                     OPEN_RW_DENYNONE, 0));
    w = 0;
    s0_dec("v1", "write_rc", DosWrite(fh, chunk, 10 * unit + 1, &w));
    s0_dec("v1", "written", w);
    DosClose(fh);
    held += units(w);
    query("v1");

    /* v2 */
    fr = query("v2.antes");
    if (open_cb("v2a", f("R2A.DAT"), (fr + 1) * unit) == 0)
        held += fr + 1;
    fr = query("v2a");
    if (open_cb("v2b", f("R2B.DAT"), (fr + 1) * unit) == 0)
        held += fr + 1;
    fr = query("v2b");
    if (open_cb("v2c", f("R2C.DAT"), (fr + 1) * unit) == 0)
        held += fr + 1;
    query("v2c");

    /* v3 */
    fr = query("v3.antes");
    if (open_cb("v3", f("R3.DAT"), fr * unit) == 0)
        held += fr;
    query("v3");

    /* v4 and v5 */
    fr = query("v4.antes");
    ok = fr > 1 && open_cb("v4", f("R4.DAT"), (fr - 1) * unit) == 0;
    if (ok)
        held += fr - 1;
    query("v4");
    s0_dec("v5", "delete_rc", DosDelete(f("R4.DAT")));
    if (ok)
        held -= fr - 1;
    query("v5");

    /* v6 */
    f6 = fill("v6", f("F6.DAT"));
    held += units(f6);
    query("v6");

    /* v7: a write that finds no free unit may return 0 with 0 bytes (R1,
     * VOL.TXT, j2.byte), so pcbActual is checked, not only the APIRET. */
    for (i = 0; i < 40; i++) {
        APIRET rc;
        s[1] = (char)('0' + i / 10);
        s[2] = (char)('0' + i % 10);
        rc = DosOpen(f(s), &fh, &action, 0, FILE_NORMAL, OPEN_ACTION_CREATE_IF_NEW | OPEN_ACTION_REPLACE_IF_EXISTS,
                     OPEN_RW_DENYNONE, 0);
        w = NADA;
        if (rc == 0) {
            rc = DosWrite(fh, s, 1, &w);
            DosClose(fh);
        }
        if (rc != 0 || w != 1) {
            s0_dec("v7", "failed_at", i);
            s0_dec("v7", "failed_rc", rc);
            s0_hex("v7", "failed_pcb", w);
            break;
        }
        held++;
    }
    s0_dec("v7", "created", i);
    query("v7");

    /* v8 */
    s0_dec("v8", "delete_rc", DosDelete(f("F6.DAT")));
    held -= units(f6);
    query("v8");

    /* v9 */
    held += units(fill("v9", f("F9.DAT")));
    query("v9");
    s0_dec("fin", "ok", 1);
    h10_screen("H10LIB: end");
    return 0;
}
