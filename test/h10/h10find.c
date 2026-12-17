/*
 * H10FIND.EXE (Spec H10, R1, item 3c; D-339, 1): DosFindFirst, DosFindNext
 * and DosFindClose in ArcaOS. Run with the H10 copy of the template as E::
 *   H10FIND > C:\H10R1\FIND.TXT
 * It creates E:\H10C with A1.TXT (10 bytes), A2.TXT (read-only), B1.DAT
 * (hidden), S1.SYS (system), the directory SUB and SUB\X.TXT.
 * Each entry is one line group: «name=», «attr=», «size=», «alloc=» and
 * «next=» (oNextEntryOffset), in the order the system returns them.
 */

#include "h10.h"

static unsigned char fb[4096];

static void entries(const char *caso, ULONG count, ULONG cb)
{
    const unsigned char *p = fb;
    ULONG i;
    for (i = 0; i < count && p + FF_NAME <= fb + cb; i++) {
        s0_texto(caso, "name", (const char *)p + FF_NAME, p[FF_CCH]);
        s0_hex4(caso, "attr", *(const ULONG *)(p + FF_ATTR));
        s0_dec(caso, "size", *(const ULONG *)(p + FF_SIZE));
        s0_dec(caso, "alloc", *(const ULONG *)(p + FF_ALLOC));
        s0_dec(caso, "next", *(const ULONG *)(p + FF_NEXT));
        if (*(const ULONG *)(p + FF_NEXT) == 0)
            break;
        p += *(const ULONG *)(p + FF_NEXT);
    }
}

/* DosFindFirst with count entries asked and a buffer of cb bytes, then
 * DosFindNext with the same until an error; then DosFindClose, and
 * DosFindNext again on the closed handle. */
static void find(const char *caso, const char *spec, ULONG attr, ULONG count, ULONG cb)
{
    ULONG h = HDIR_CREATE, n = count, calls = 0;
    APIRET rc;
    s0_texto(caso, "spec", spec, 200);
    s0_hex4(caso, "attr_in", attr);
    s0_dec(caso, "count_in", count);
    s0_dec(caso, "cb", cb);
    s0_llenar(fb, 0xEE, sizeof fb);
    rc = DosFindFirst(spec, &h, attr, fb, cb, &n, FIL_STANDARD);
    s0_dec(caso, "first_rc", rc);
    s0_hex(caso, "hdir", h);
    s0_hex(caso, "count", n);
    if (rc != 0)
        return;
    while (rc == 0 && calls < 50) {
        entries(caso, n, cb);
        n = count;
        s0_llenar(fb, 0xEE, sizeof fb);
        rc = DosFindNext(h, fb, cb, &n);
        calls++;
        s0_dec(caso, "next_rc", rc);
        s0_hex(caso, "count", n);
    }
    s0_dec(caso, "close_rc", DosFindClose(h));
    n = count;
    s0_dec(caso, "next_after_close_rc", DosFindNext(h, fb, cb, &n));
}

static void make(const char *name, ULONG attr, ULONG size)
{
    ULONG fh, action, w;
    APIRET rc;
    s0_texto("prep", "file", name, 200);
    rc = DosOpen(name, &fh, &action, 0, attr, OPEN_ACTION_CREATE_IF_NEW | OPEN_ACTION_REPLACE_IF_EXISTS,
                 OPEN_SHARE_DENYNONE | OPEN_ACCESS_READWRITE, 0);
    s0_dec("prep", "file_rc", rc);
    if (rc == 0) {
        if (size != 0)
            s0_dec("prep", "write_rc", DosWrite(fh, "0123456789", size, &w));
        DosClose(fh);
    }
}

ULONG __syscall sonda(const S0_ENTRADA *e)
{
    ULONG h, n;
    (void)e;
    s0_ini("H10FIND");
    s0_dec("prep", "mkdir_rc", DosCreateDir("E:\\H10C", 0));
    s0_dec("prep", "mkdir_rc", DosCreateDir("E:\\H10C\\SUB", 0));
    make("E:\\H10C\\A1.TXT", FILE_NORMAL, 10);
    make("E:\\H10C\\A2.TXT", FILE_READONLY, 3);
    make("E:\\H10C\\B1.DAT", FILE_HIDDEN, 0);
    make("E:\\H10C\\S1.SYS", FILE_SYSTEM, 0);
    make("E:\\H10C\\SUB\\X.TXT", FILE_NORMAL, 1);

    find("c.todo_1", "E:\\H10C\\*", 0x37, 1, sizeof fb);
    find("c.normal_100", "E:\\H10C\\*", FILE_NORMAL, 100, sizeof fb);
    find("c.dirs", "E:\\H10C\\*", FILE_DIRECTORY, 100, sizeof fb);
    find("c.solo_dirs", "E:\\H10C\\*", MUST_HAVE_DIRECTORY, 100, sizeof fb);
    find("c.ocultos", "E:\\H10C\\*", FILE_HIDDEN | FILE_SYSTEM, 100, sizeof fb);
    find("c.raiz", "E:\\*", 0x37, 100, sizeof fb);
    find("c.sub", "E:\\H10C\\SUB\\*", 0x37, 100, sizeof fb);
    find("c.sub_dir", "E:\\H10C\\SUB", 0x37, 100, sizeof fb);
    find("c.punto", "E:\\H10C\\SUB\\.", 0x37, 100, sizeof fb);
    find("c.txt", "E:\\H10C\\*.TXT", FILE_NORMAL, 100, sizeof fb);
    find("c.interroga", "E:\\H10C\\A?.TXT", FILE_NORMAL, 100, sizeof fb);
    find("c.estrella_punto", "E:\\H10C\\*.*", 0x37, 100, sizeof fb);
    find("c.exacto", "E:\\H10C\\A1.TXT", FILE_NORMAL, 100, sizeof fb);
    find("c.minusculas", "e:\\h10c\\a1.txt", FILE_NORMAL, 100, sizeof fb);
    find("c.nada", "E:\\H10C\\NADA.*", 0x37, 100, sizeof fb);
    find("c.nodir", "E:\\NODIR\\*", 0x37, 100, sizeof fb);
    find("c.corto20", "E:\\H10C\\*", FILE_NORMAL, 5, 20);
    find("c.corto36", "E:\\H10C\\*", FILE_NORMAL, 5, 36);
    find("c.corto80", "E:\\H10C\\*", FILE_NORMAL, 5, 80);
    find("c.cero", "E:\\H10C\\*", FILE_NORMAL, 0, sizeof fb);

    /* HDIR_SYSTEM twice: the second DosFindFirst reuses the handle. */
    h = HDIR_SYSTEM;
    n = 1;
    s0_dec("c.sistema", "first1_rc", DosFindFirst("E:\\H10C\\*", &h, FILE_NORMAL, fb, sizeof fb, &n, FIL_STANDARD));
    entries("c.sistema", n, sizeof fb);
    h = HDIR_SYSTEM;
    n = 1;
    s0_dec("c.sistema", "first2_rc", DosFindFirst("E:\\H10C\\SUB\\*", &h, 0x37, fb, sizeof fb, &n, FIL_STANDARD));
    entries("c.sistema", n, sizeof fb);
    n = 1;
    s0_dec("c.sistema", "next_rc", DosFindNext(HDIR_SYSTEM, fb, sizeof fb, &n));
    entries("c.sistema", n, sizeof fb);
    s0_dec("c.sistema", "close_rc", DosFindClose(HDIR_SYSTEM));
    s0_dec("c.cierre_invalido", "close_rc", DosFindClose(0x1234u));
    s0_dec("fin", "ok", 1);
    return 0;
}
