/*
 * H10CB.EXE (Spec H10SH, section 7, R3; D-355, 8; I-20): DosOpen that creates
 * a file with an initial size (cbFile) in a full subdirectory of a volume
 * without space, in ArcaOS, on the disk that H10VOL.EXE left full as E:. The
 * volume is full, so the output goes to C::
 *   H10CB lleno > C:\H10R3\CB1.TXT
 *   H10CB resto > C:\H10R3\CB2.TXT
 *
 * lleno, right after H10VOL. For cbFile 0, 1, one unit, one unit + 1 and
 * 65536: a new file in the full E:\SUBF («s.<cbFile>»), and in the root,
 * which has free entries («r.<cbFile>», the control: it shows the APIRET of
 * the size alone). cbFile 0 in E:\SUBF repeats j2.crear of H10 R1 (82), so
 * it shows that the disk is in the same state.
 *
 * resto, the last program that writes on E:. It deletes E:\HOLGURA.TXT,
 * which has one unit, so clusters are free but not enough for the file and
 * its directory. The cases go from the largest size to 0, because the last
 * ones may succeed and then the directory is not full any more.
 *
 * Every case writes the APIRET, the action, the size of the file if it was
 * created, whether the name exists after a refusal, and the free units before
 * and after. A file that was created is deleted, so that the cases do not
 * depend on each other. It assumes no result. Signatures and constants:
 * docs/fuentes.md, the rows of test/s0/lib/s0.h and test/h10/h10.h.
 */

#include "h10.h"

#define DISK_E 5u

static char caso[24];

static void put_free(const char *c, const char *campo)
{
    ULONG f = NADA, u = NADA;
    APIRET rc = h10_free(DISK_E, &f, &u);
    if (rc != 0)
        s0_dec(c, "fsinfo_rc", rc);
    s0_dec(c, campo, f);
}

/* «<letter>.<n>» in caso. */
static const char *name_case(char letter, ULONG n)
{
    char d[12];
    ULONG k = 0, i = 0;
    do
        d[k++] = (char)('0' + n % 10u);
    while ((n /= 10u) != 0);
    caso[i++] = letter;
    caso[i++] = '.';
    while (k != 0)
        caso[i++] = d[--k];
    caso[i] = 0;
    return caso;
}

static void try_create(char letter, const char *file, ULONG cb)
{
    const char *c = name_case(letter, cb);
    ULONG fh = NADA, action = NADA, size = NADA;
    APIRET rc;

    put_free(c, "free_before");
    rc = DosOpen(file, &fh, &action, cb, FILE_NORMAL, OPEN_ACTION_CREATE_IF_NEW | OPEN_ACTION_FAIL_IF_EXISTS,
                 OPEN_FLAGS_FAIL_ON_ERROR | OPEN_SHARE_DENYNONE | OPEN_ACCESS_READWRITE, 0);
    s0_dec(c, "create_rc", rc);
    if (rc == 0) {
        s0_dec(c, "action", action);
        s0_dec(c, "seek_rc", DosSetFilePtr(fh, 0, FILE_END, &size));
        s0_dec(c, "size", size);
        s0_dec(c, "close_rc", DosClose(fh));
        put_free(c, "free_created");
        s0_dec(c, "delete_rc", DosDelete(file));
    } else {
        /* Nothing must be left: 0 here means that the name exists. */
        rc = DosOpen(file, &fh, &action, 0, FILE_NORMAL, OPEN_ACTION_OPEN_IF_EXISTS | OPEN_ACTION_FAIL_IF_NEW,
                     OPEN_FLAGS_FAIL_ON_ERROR | OPEN_SHARE_DENYNONE | OPEN_ACCESS_READONLY, 0);
        s0_dec(c, "exists_rc", rc);
        if (rc == 0)
            DosClose(fh);
    }
    put_free(c, "free_after");
}

ULONG __syscall sonda(const S0_ENTRADA *e)
{
    const char *p = s0_args(e->linea);
    char mode[16];
    ULONG f = 0, unit = 0, sizes[5], i;

    h10_word(&p, mode, sizeof mode);
    s0_ini("H10CB");
    s0_texto("inicio", "mode", mode, sizeof mode);
    if (h10_free(DISK_E, &f, &unit) != 0 || unit == 0 || (mode[0] != 'l' && mode[0] != 'r')) {
        s0_dec("fin", "ok", 0);
        return 1;
    }
    s0_dec("inicio", "unit_bytes", unit);
    sizes[0] = 0;
    sizes[1] = 1;
    sizes[2] = unit;
    sizes[3] = unit + 1u;
    sizes[4] = 65536u;
    if (mode[0] == 'l') {
        for (i = 0; i < 5; i++)
            try_create('s', "E:\\SUBF\\CB.TXT", sizes[i]);
        for (i = 0; i < 5; i++)
            try_create('r', "E:\\CB.TXT", sizes[i]);
    } else {
        put_free("holgura", "free_before");
        s0_dec("holgura", "delete_rc", DosDelete("E:\\HOLGURA.TXT"));
        put_free("holgura", "free_after");
        for (i = 5; i-- != 0;)
            try_create('s', "E:\\SUBF\\CB.TXT", sizes[i]);
    }
    s0_dec("fin", "ok", 1);
    return 0;
}
