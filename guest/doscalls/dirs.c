/*
 * Directories and searches in DOSCALLS (Spec H10, H10b; D-344, 1 and 4).
 * Open Watcom C, without runtime (-zl). The state lives in the OS/2 server
 * (os2proc, through the private stubs DOS_SET_DIR, DOS_QUERY_DIR,
 * DOS_FIND_FIRST and DOS_FIND_NEXT); this part applies the rules of the
 * buffers of the program:
 *   - DosSetCurrentDir (255): the length of pszDir; 206 without a NUL in
 *     CCHMAXPATH bytes [INF, the rule of DosOpen].
 *   - DosQueryCurrentDir (274): a buffer shorter than the directory and its
 *     NUL gives 111 with the length needed in *pcbBuf and the buffer
 *     untouched [OBS H10 R1, DIR.TXT: cb 0, 1 and 5 give 111 and 6]; with
 *     room, the directory and its NUL, and *pcbBuf untouched [INF].
 *   - DosFindFirst (264) and DosFindNext (265): a count of 0 gives 87 [OBS
 *     for DosFindFirst, INF for DosFindNext]; ulInfoLevel other than
 *     FIL_STANDARD gives 87 [INF, provisional]. The records of several calls
 *     are concatenated: each call fills at most CHUNK bytes (one message),
 *     and the last record of a call is linked to the first of the next.
 *     A failure of a later call ends the concatenation without an error; it
 *     comes again in the next DosFindNext. On a failure of the first call
 *     nothing is written, except the count 0 of DosFindNext [OBS: 18 with
 *     count 0].
 */

typedef unsigned long ULONG;
typedef unsigned char UCHAR;

#define CCHMAXPATH 260UL
#define CHUNK 440UL
#define FIL_STANDARD 1UL
#define RECORD_NAME 29UL
#define ERROR_INVALID_PARAMETER 87UL
#define ERROR_BUFFER_OVERFLOW 111UL
#define ERROR_FILENAME_EXCED_RANGE 206UL

ULONG __syscall DOS_SET_DIR(const char *psz, ULONG cb);
ULONG __syscall DOS_QUERY_DIR(ULONG disk, char *buf);
ULONG __syscall DOS_FIND_FIRST(const char *spec, ULONG cb, ULONG hdir, ULONG attr, ULONG room, ULONG max, UCHAR *rec,
                               ULONG *handle, ULONG *count);
ULONG __syscall DOS_FIND_NEXT(ULONG hdir, ULONG room, ULONG max, UCHAR *rec, ULONG *count);

/* The length of s without its NUL, or CCHMAXPATH if there is none in CCHMAXPATH bytes. */
static ULONG length(const char *s)
{
    ULONG n = 0;

    while (n < CCHMAXPATH && s[n] != 0)
        n++;
    return n;
}

static void put32(UCHAR *b, ULONG v)
{
    b[0] = (UCHAR)v;
    b[1] = (UCHAR)(v >> 8);
    b[2] = (UCHAR)(v >> 16);
    b[3] = (UCHAR)(v >> 24);
}

/* The size of a record: 29 bytes, the name and its NUL, a multiple of 4. */
static ULONG record_size(const UCHAR *r)
{
    return (RECORD_NAME + r[28] + 1UL + 3UL) & ~3UL;
}

/* The bytes of n records at r, and the offset of the last one in *last. */
static ULONG records_length(const UCHAR *r, ULONG n, ULONG *last)
{
    ULONG off = 0, i;

    *last = 0;
    for (i = 0; i < n; i++) {
        *last = off;
        off += record_size(r + off);
    }
    return off;
}

ULONG __syscall dos_set_current_dir(const char *pszDir)
{
    ULONG n = length(pszDir);

    return n == CCHMAXPATH ? ERROR_FILENAME_EXCED_RANGE : DOS_SET_DIR(pszDir, n);
}

ULONG __syscall dos_query_current_dir(ULONG disknum, UCHAR *pBuf, ULONG *pcbBuf)
{
    char d[CCHMAXPATH];
    ULONG rc = DOS_QUERY_DIR(disknum, d), n, i;

    if (rc != 0)
        return rc;
    n = length(d) + 1UL;
    if (*pcbBuf < n) {
        *pcbBuf = n;
        return ERROR_BUFFER_OVERFLOW;
    }
    for (i = 0; i < n; i++)
        pBuf[i] = (UCHAR)d[i];
    return 0;
}

/*
 * The calls after the first: DOS_FIND_NEXT while the buffer has room and the
 * count is not reached. buf holds *n records of *off bytes, the last at
 * *last.
 */
static void more(ULONG h, UCHAR *buf, ULONG cb, ULONG max, ULONG *off, ULONG *last, ULONG *n)
{
    ULONG k, len, l;

    while (*n < max && *off < cb) {
        k = 0;
        if (DOS_FIND_NEXT(h, cb - *off < CHUNK ? cb - *off : CHUNK, max - *n, buf + *off, &k) != 0 || k == 0)
            return;
        put32(buf + *last, *off - *last);   /* link the last record to the new ones */
        len = records_length(buf + *off, k, &l);
        *last = *off + l;
        *off += len;
        *n += k;
    }
}

ULONG __syscall dos_find_first(const char *pszFileSpec, ULONG *phdir, ULONG flAttribute, UCHAR *pfindbuf, ULONG cbBuf,
                               ULONG *pcFileNames, ULONG ulInfoLevel)
{
    ULONG max = *pcFileNames, n = 0, h = 0, off, last, rc, len = length(pszFileSpec);

    if (max == 0 || ulInfoLevel != FIL_STANDARD)
        return ERROR_INVALID_PARAMETER;
    if (len == CCHMAXPATH)
        return ERROR_FILENAME_EXCED_RANGE;
    rc = DOS_FIND_FIRST(pszFileSpec, len, *phdir, flAttribute, cbBuf < CHUNK ? cbBuf : CHUNK, max, pfindbuf, &h, &n);
    if (rc != 0)
        return rc;
    off = records_length(pfindbuf, n, &last);
    more(h, pfindbuf, cbBuf, max, &off, &last, &n);
    *phdir = h;
    *pcFileNames = n;
    return 0;
}

ULONG __syscall dos_find_next(ULONG hDir, UCHAR *pfindbuf, ULONG cbfindbuf, ULONG *pcFilenames)
{
    ULONG max = *pcFilenames, n = 0, off, last, rc;

    if (max == 0)
        return ERROR_INVALID_PARAMETER;
    rc = DOS_FIND_NEXT(hDir, cbfindbuf < CHUNK ? cbfindbuf : CHUNK, max, pfindbuf, &n);
    if (rc != 0) {
        *pcFilenames = 0;
        return rc;
    }
    off = records_length(pfindbuf, n, &last);
    more(hDir, pfindbuf, cbfindbuf, max, &off, &last, &n);
    *pcFilenames = n;
    return 0;
}
