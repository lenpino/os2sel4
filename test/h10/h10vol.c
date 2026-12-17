/*
 * H10VOL.EXE (Spec H10, R1, items 3j and 3k; D-339, 5; D-334, 16; U6, U9):
 * a full subdirectory and the slack of the last cluster, in ArcaOS, on the H10
 * copy of the template as E:. The volume ends full, so the output goes to C::
 *   H10VOL > C:\H10R1\VOL.TXT
 * Steps, in this order:
 *   k1  E:\HOLGURA.TXT created and written with 100 bytes.
 *   j1  E:\SUBL created; as many empty files as one cluster of directory
 *       entries holds (bytes per unit / 32, minus «.» and «..»); then one
 *       more: does the subdirectory grow (one free unit less)?
 *   j2  E:\SUBF created and filled the same way, without the extra file.
 *   llenar  The volume is filled with files E:\Lnnn.DAT of decreasing cbFile:
 *       each DosOpen asks for the free units × the unit size; after a
 *       refusal, half of it, down to one unit. It stops when the free units
 *       are 0, when one unit is refused, or after 200 files.
 *   j2  A new empty file in the full E:\SUBF, and one byte written into
 *       an empty file of E:\SUBF: the APIRETs, and the free units after.
 *   k3  E:\HOLGURA.TXT: DosWrite of 1000 bytes at its end (inside the last
 *       cluster); k4: of 2000 more (a new cluster); k5: its size.
 * Every step writes the free units (DosQueryFSInfo level 1) after it.
 */

#include "h10.h"

#define DISK_E 5u
#define MAX_FILL 200u

static unsigned char data[2000];
static char name[40];

static void free_units(const char *caso)
{
    ULONG f = NADA, u = NADA;
    s0_dec(caso, "fsinfo_rc", h10_free(DISK_E, &f, &u));
    s0_dec(caso, "free", f);
    s0_dec(caso, "unit_bytes", u);
}

/* name = prefix + three decimal digits of i + suffix. */
static const char *numbered(const char *prefix, ULONG i, const char *suffix)
{
    ULONG n = 0;
    while (*prefix)
        name[n++] = *prefix++;
    name[n++] = (char)('0' + i / 100 % 10);
    name[n++] = (char)('0' + i / 10 % 10);
    name[n++] = (char)('0' + i % 10);
    while (*suffix)
        name[n++] = *suffix++;
    name[n] = 0;
    return name;
}

static APIRET create(const char *f, ULONG cb, ULONG *fh)
{
    ULONG action;
    return DosOpen(f, fh, &action, cb, FILE_NORMAL, OPEN_ACTION_CREATE_IF_NEW | OPEN_ACTION_FAIL_IF_EXISTS,
                   OPEN_FLAGS_FAIL_ON_ERROR | OPEN_SHARE_DENYNONE | OPEN_ACCESS_READWRITE, 0);
}

/* Creates n empty files <dir>\Fnnn; returns the APIRET of the first failure. */
static APIRET fill_dir(const char *caso, const char *dir, ULONG n)
{
    ULONG i, fh;
    APIRET rc;
    for (i = 0; i < n; i++) {
        rc = create(numbered(h10_cat(dir, "\\F"), i, ""), 0, &fh);
        if (rc != 0) {
            s0_dec(caso, "fill_failed_at", i);
            s0_dec(caso, "fill_rc", rc);
            return rc;
        }
        DosClose(fh);
    }
    s0_dec(caso, "files", n);
    return 0;
}

static void write_at_end(const char *caso, ULONG n)
{
    ULONG fh, action, pos = NADA, w = NADA;
    APIRET rc = DosOpen("E:\\HOLGURA.TXT", &fh, &action, 0, FILE_NORMAL,
                        OPEN_ACTION_OPEN_IF_EXISTS | OPEN_ACTION_FAIL_IF_NEW,
                        OPEN_FLAGS_FAIL_ON_ERROR | OPEN_SHARE_DENYNONE | OPEN_ACCESS_READWRITE, 0);
    s0_dec(caso, "open_rc", rc);
    if (rc != 0)
        return;
    s0_dec(caso, "seek_rc", DosSetFilePtr(fh, 0, FILE_END, &pos));
    s0_dec(caso, "pos", pos);
    s0_dec(caso, "write_rc", DosWrite(fh, data, n, &w));
    s0_hex(caso, "pcb", w);
    s0_dec(caso, "seek2_rc", DosSetFilePtr(fh, 0, FILE_END, &pos));
    s0_dec(caso, "size", pos);
    DosClose(fh);
    free_units(caso);
}

ULONG __syscall sonda(const S0_ENTRADA *e)
{
    ULONG f = 0, unit = 0, per_dir, fh, size, files = 0, w;
    APIRET rc;
    (void)e;
    s0_ini("H10VOL");
    s0_llenar(data, 'h', sizeof data);
    free_units("inicio");
    if (h10_free(DISK_E, &f, &unit) != 0 || unit < 64) {
        s0_dec("fin", "ok", 0);
        return 1;
    }
    per_dir = unit / 32u - 2u;
    s0_dec("inicio", "entries_per_cluster", per_dir);

    /* k1 */
    s0_dec("k1", "create_rc", rc = create("E:\\HOLGURA.TXT", 0, &fh));
    if (rc == 0) {
        w = NADA;
        s0_dec("k1", "write_rc", DosWrite(fh, data, 100, &w));
        s0_hex("k1", "pcb", w);
        DosClose(fh);
    }
    free_units("k1");

    /* j1: the subdirectory may grow. */
    s0_dec("j1", "mkdir_rc", DosCreateDir("E:\\SUBL", 0));
    free_units("j1.mkdir");
    fill_dir("j1", "E:\\SUBL", per_dir);
    free_units("j1.lleno");
    s0_dec("j1.extra", "create_rc", rc = create("E:\\SUBL\\EXTRA", 0, &fh));
    if (rc == 0)
        DosClose(fh);
    free_units("j1.extra");

    /* j2: a full subdirectory, then a full volume. */
    s0_dec("j2", "mkdir_rc", DosCreateDir("E:\\SUBF", 0));
    fill_dir("j2", "E:\\SUBF", per_dir);
    free_units("j2.lleno");

    h10_free(DISK_E, &f, &unit);
    size = f * unit;
    while (files < MAX_FILL && f != 0 && size >= unit) {
        rc = create(numbered("E:\\L", files, ".DAT"), size, &fh);
        s0_dec("llenar", "cbfile", size);
        s0_dec("llenar", "rc", rc);
        if (rc == 0) {
            DosClose(fh);
            files++;
            h10_free(DISK_E, &f, &unit);
            size = f * unit;
        } else if (size == unit)
            break;
        else
            size = (size / unit / 2u > 0 ? size / unit / 2u : 1u) * unit;
    }
    s0_dec("llenar", "files", files);
    free_units("llenar");

    s0_dec("j2.crear", "create_rc", rc = create("E:\\SUBF\\NUEVO", 0, &fh));
    if (rc == 0)
        DosClose(fh);
    free_units("j2.crear");
    s0_dec("j2.raiz", "create_rc", rc = create("E:\\RAIZ.TXT", 0, &fh));
    if (rc == 0)
        DosClose(fh);
    free_units("j2.raiz");
    {
        ULONG action, w2 = NADA;
        rc = DosOpen("E:\\SUBF\\F000", &fh, &action, 0, FILE_NORMAL, OPEN_ACTION_OPEN_IF_EXISTS | OPEN_ACTION_FAIL_IF_NEW,
                     OPEN_FLAGS_FAIL_ON_ERROR | OPEN_SHARE_DENYNONE | OPEN_ACCESS_READWRITE, 0);
        s0_dec("j2.byte", "open_rc", rc);
        if (rc == 0) {
            s0_dec("j2.byte", "write_rc", DosWrite(fh, data, 1, &w2));
            s0_hex("j2.byte", "pcb", w2);
            DosClose(fh);
        }
        free_units("j2.byte");
    }

    write_at_end("k3", 1000);
    write_at_end("k4", 2000);
    free_units("k5");
    s0_dec("fin", "ok", 1);
    return 0;
}
