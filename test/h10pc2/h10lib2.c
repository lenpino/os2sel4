/*
 * H10LIB2.EXE (Spec H10, ArcaOS session before H10c, second round; D-334,
 * 16; report docs/investigacion/h10/2026-12-20-pre-h10c/, section 6): the
 * questions that H10LIB left open on a fresh copy of the H9 template as E:.
 *   - The drift: does a refused allocation lower the reported free count by
 *     one also on a volume far from full, and also for a refused write?
 *   - The slack: on a full volume, does a write that grows a file inside its
 *     last cluster work, and what does a write or DosSetFileSize that needs
 *     a new cluster return?
 *   - The count after a reboot (case q after the reboot) and after a delete
 *     (case d).
 * It records the free units that DosQueryFSInfo reports after each step;
 * the image after the session gives the free clusters of the FAT. No keys:
 *   H10LIB2 > C:\H10PC\LIB2.TXT        fills E:
 *   H10LIB2 q <label> >> C:\H10PC\LIB2.TXT   one query, recorded as q.<label>
 *   H10LIB2 d >> C:\H10PC\LIB2.TXT     deletes the fill, then one query
 * Steps:
 *   g1  five DosOpen with cbFile 1000 units larger than the free space, on
 *       the volume almost empty
 *   s   SL1.DAT, SL2.DAT and SL3.DAT, 100 bytes each: one cluster each,
 *       with 1948 bytes of slack
 *   f   FILL.DAT written in chunks of 65536, then 512, then 1 byte, until a
 *       write gives fewer bytes than asked
 *   k1  1 byte appended to SL1 (inside its cluster)
 *   k2  1947 bytes appended to SL1 (its cluster exactly full)
 *   k3  1 byte appended to SL1 (a new cluster)
 *   k4  DosSetFileSize of SL2 to 2048 bytes, k5 to 2049 bytes
 *   k6  2000 bytes written to SL3 at offset 100 (crossing its cluster)
 *   h1  NEW.DAT created, then five writes of 1 byte at offset 0
 *   h2  three DosOpen with cbFile of one unit
 */

#include "h10pc2.h"

#define DIRL "E:\\H10L2\\"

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

static ULONG query(const char *caso)
{
    ULONG fr = 0, ub = 0;
    s0_dec(caso, "fsinfo_rc", h10_free(5, &fr, &ub));
    s0_dec(caso, "free", fr);
    s0_dec(caso, "t", h10_ms());
    return fr;
}

static APIRET open_cb(const char *caso, const char *name, ULONG cb)
{
    ULONG fh = NADA, action = NADA;
    APIRET rc;
    s0_dec(caso, "cbfile", cb);
    rc = DosOpen(name, &fh, &action, cb, FILE_NORMAL, OPEN_ACTION_CREATE_IF_NEW | OPEN_ACTION_REPLACE_IF_EXISTS,
                 OPEN_RW_DENYNONE, 0);
    s0_dec(caso, "open_rc", rc);
    if (rc == 0)
        DosClose(fh);
    pc_open(caso, "exists", name, OPEN_R_DENYNONE);
    query(caso);
    return rc;
}

static ULONG open_rw(const char *name, ULONG flags)
{
    ULONG fh = NADA, action;
    if (DosOpen(name, &fh, &action, 0, FILE_NORMAL, flags, OPEN_RW_DENYNONE, 0) != 0)
        return NADA;
    return fh;
}

/* Writes n bytes of chunk to name at offset at (FILE_BEGIN), or at the end
 * when at is NADA; records the APIRET, the bytes written and the size. */
static void put(const char *caso, const char *name, ULONG at, ULONG n)
{
    ULONG fh = open_rw(name, OPEN_ACTION_OPEN_IF_EXISTS), pos = NADA, w = NADA;
    if (fh == NADA) {
        s0_dec(caso, "open_failed", 1);
        return;
    }
    s0_dec(caso, "seek_rc", at == NADA ? DosSetFilePtr(fh, 0, FILE_END, &pos) : DosSetFilePtr(fh, (long)at, FILE_BEGIN, &pos));
    s0_dec(caso, "pos", pos);
    s0_dec(caso, "asked", n);
    s0_dec(caso, "write_rc", DosWrite(fh, chunk, n, &w));
    s0_hex(caso, "written", w);
    pos = NADA;
    DosSetFilePtr(fh, 0, FILE_END, &pos);
    s0_dec(caso, "size", pos);
    DosClose(fh);
    query(caso);
}

static void setsize(const char *caso, const char *name, ULONG n)
{
    ULONG fh = open_rw(name, OPEN_ACTION_OPEN_IF_EXISTS), pos = NADA;
    if (fh == NADA) {
        s0_dec(caso, "open_failed", 1);
        return;
    }
    s0_dec(caso, "asked", n);
    s0_dec(caso, "setsize_rc", DosSetFileSize(fh, n));
    DosSetFilePtr(fh, 0, FILE_END, &pos);
    s0_dec(caso, "size", pos);
    DosClose(fh);
    query(caso);
}

static ULONG fill(const char *caso, const char *name)
{
    static const ULONG sizes[3] = {65536u, 512u, 1u};
    ULONG fh = open_rw(name, OPEN_ACTION_CREATE_IF_NEW | OPEN_ACTION_REPLACE_IF_EXISTS), total = 0, i, w;
    APIRET rc;
    if (fh == NADA) {
        s0_dec(caso, "open_failed", 1);
        return 0;
    }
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
    DosClose(fh);
    query(caso);
    return total;
}

ULONG __syscall sonda(const S0_ENTRADA *e)
{
    const char *p = s0_args(e->linea);
    static char word[16], label[24];
    ULONG fr, ub = 0, i;
    h10_word(&p, word, sizeof word);
    if (s0_es(word, "q")) {
        h10_word(&p, label, sizeof label);
        s0_ini("H10LIB2");
        query(h10_cat("q.", label));
        return 0;
    }
    if (s0_es(word, "d")) {
        s0_ini("H10LIB2");
        s0_dec("d", "delete_rc", DosDelete(f("FILL.DAT")));
        query("d");
        return 0;
    }
    h10_screen("H10LIB2: start (no keys needed; it fills E: and may take some minutes)");
    s0_ini("H10LIB2");
    s0_llenar(chunk, 'g', sizeof chunk);
    fr = 0;
    s0_dec("v0", "fsinfo_rc", h10_free(5, &fr, &ub));
    s0_dec("v0", "free", fr);
    s0_dec("v0", "unit", ub);
    if (ub != 2048) {
        h10_screen("H10LIB2: E: does not have units of 2048 bytes; stop");
        return 1;
    }
    s0_dec("v0", "mkdir_rc", DosCreateDir("E:\\H10L2", 0));
    query("v0.dir");

    for (i = 0; i < 5; i++) {
        const char *c = h10_cat("g1.", pc_dec(i + 1));
        fr = query(h10_cat(c, ".antes"));
        open_cb(c, f("G1.DAT"), (fr + 1000) * ub);
    }

    for (i = 0; i < 3; i++) {
        static char sl[8] = "SL1.DAT";
        sl[2] = (char)('1' + i);
        s0_dec("s", h10_cat("create_", pc_dec(i + 1)), h10_write_file(f(sl), chunk, 100));
    }
    query("s");

    fill("f", f("FILL.DAT"));

    put("k1", f("SL1.DAT"), NADA, 1);
    put("k2", f("SL1.DAT"), NADA, 1947);
    put("k3", f("SL1.DAT"), NADA, 1);
    setsize("k4", f("SL2.DAT"), 2048);
    setsize("k5", f("SL2.DAT"), 2049);
    put("k6", f("SL3.DAT"), 100, 2000);

    {
        ULONG fh = open_rw(f("NEW.DAT"), OPEN_ACTION_CREATE_IF_NEW | OPEN_ACTION_REPLACE_IF_EXISTS);
        s0_dec("h1", "created", fh != NADA);
        if (fh != NADA)
            DosClose(fh);
        query("h1.0");
        for (i = 0; i < 5; i++)
            put(h10_cat("h1.", pc_dec(i + 1)), f("NEW.DAT"), 0, 1);
    }
    for (i = 0; i < 3; i++)
        open_cb(h10_cat("h2.", pc_dec(i + 1)), f("H2.DAT"), ub);
    s0_dec("fin", "ok", 1);
    h10_screen("H10LIB2: end");
    return 0;
}
