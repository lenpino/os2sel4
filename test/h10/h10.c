/*
 * Helpers of the H10 R1 probes (Spec H10, R1; h10.h).
 */

#include "h10.h"

static unsigned char copy_buf[8192];
static char cat_buf[4][300];
static ULONG cat_next;

void __syscall h10_word(const char **p, char *out, ULONG max)
{
    const char *s = *p;
    ULONG n = 0;
    while (*s && *s != ' ') {
        if (n + 1 < max)
            out[n++] = *s;
        s++;
    }
    out[n] = 0;
    while (*s == ' ')
        s++;
    *p = s;
}

ULONG __syscall h10_num(const char *s)
{
    ULONG v = 0;
    while (*s >= '0' && *s <= '9')
        v = v * 10 + (ULONG)(*s++ - '0');
    return v;
}

void __syscall h10_screen(const char *s)
{
    ULONG n = 0, w;
    while (s[n])
        n++;
    DosWrite(2, s, n, &w);
    DosWrite(2, "\r\n", 2, &w);
}

APIRET __syscall h10_write_file(const char *name, const void *p, ULONG n)
{
    ULONG fh, action, w;
    APIRET rc = DosOpen(name, &fh, &action, 0, FILE_NORMAL, OPEN_ACTION_CREATE_IF_NEW | OPEN_ACTION_REPLACE_IF_EXISTS,
                        OPEN_SHARE_DENYNONE | OPEN_ACCESS_READWRITE, 0);
    if (rc != 0)
        return rc;
    rc = n == 0 ? 0 : DosWrite(fh, p, n, &w);
    DosClose(fh);
    return rc;
}

APIRET __syscall h10_copy(const char *from, const char *to)
{
    ULONG in, out, action, got, w;
    APIRET rc = DosOpen(from, &in, &action, 0, FILE_NORMAL, OPEN_ACTION_OPEN_IF_EXISTS | OPEN_ACTION_FAIL_IF_NEW,
                        OPEN_SHARE_DENYNONE | OPEN_ACCESS_READONLY, 0);
    if (rc != 0)
        return rc;
    rc = DosOpen(to, &out, &action, 0, FILE_NORMAL, OPEN_ACTION_CREATE_IF_NEW | OPEN_ACTION_REPLACE_IF_EXISTS,
                 OPEN_SHARE_DENYNONE | OPEN_ACCESS_READWRITE, 0);
    if (rc == 0) {
        while ((rc = DosRead(in, copy_buf, sizeof copy_buf, &got)) == 0 && got != 0)
            if ((rc = DosWrite(out, copy_buf, got, &w)) != 0)
                break;
        DosClose(out);
    }
    DosClose(in);
    return rc;
}

void __syscall h10_dir(const char *caso, const char *campo, ULONG d)
{
    char b[300];
    ULONG n = sizeof b;
    APIRET rc;
    b[0] = 0;
    rc = DosQueryCurrentDir(d, b, &n);
    s0_texto(caso, campo, rc == 0 ? b : "-", sizeof b);
    s0_dec(caso, h10_cat(campo, "_rc"), rc);
}

void __syscall h10_dirs(const char *caso)
{
    ULONG disk = 0, map = 0;
    s0_dec(caso, "disk_rc", DosQueryCurrentDisk(&disk, &map));
    s0_dec(caso, "disk", disk);
    h10_dir(caso, "dir_c", 3);
    h10_dir(caso, "dir_e", 5);
}

APIRET __syscall h10_free(ULONG d, ULONG *free_units, ULONG *unit_bytes)
{
    ULONG fsa[5];   /* FSALLOCATE: id, sectors per unit, units, free units, bytes per sector (USHORT) */
    APIRET rc;
    s0_llenar(fsa, 0, sizeof fsa);
    rc = DosQueryFSInfo(d, FSIL_ALLOC, fsa, 18);
    *free_units = fsa[3];
    *unit_bytes = fsa[1] * (fsa[4] & 0xFFFFu);
    return rc;
}

ULONG __syscall h10_ms(void)
{
    ULONG ms = 0;
    DosQuerySysInfo(QSV_MS_COUNT, QSV_MS_COUNT, &ms, sizeof ms);
    return ms;
}

const char * __syscall h10_cat(const char *a, const char *b)
{
    char *o = cat_buf[cat_next++ & 3];
    ULONG n = 0;
    while (*a && n < sizeof cat_buf[0] - 1)
        o[n++] = *a++;
    while (*b && n < sizeof cat_buf[0] - 1)
        o[n++] = *b++;
    o[n] = 0;
    return o;
}
