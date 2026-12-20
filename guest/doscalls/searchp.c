/*
 * DosSearchPath (DOSCALLS.228; Spec H10, H10b; D-344, 5). Open Watcom C,
 * without runtime (-zl). As cp1.inf (toc:1514 to toc:1522) describes, it
 * builds a name for every entry of the path and «issues DosFindFirst» on it;
 * no new operation of the OS/2 server. Rules, observed in H10 R1 (EXEC.TXT)
 * unless marked:
 *   - SEARCH_CUR_DIRECTORY (1): the current directory first; without it, the
 *     current directory is not searched [OBS sp_actual, sp_actual_no].
 *   - SEARCH_ENVIRONMENT (2): pszPathOrName names a variable of the
 *     environment of the process; 203 if it is not there [OBS sp_entorno_no].
 *   - Entries separated by «;»; an empty entry is the current directory, as
 *     «.» [OBS sp_vacios: «;;C:\H10R1\F\SUB;» finds the file of the current
 *     directory C:\H10R1], and a relative entry is relative to it [OBS
 *     sp_punto, sp_relativo]; a «\» at the end of an entry is not doubled
 *     [OBS sp_barra_final]; pszFilename may hold a subdirectory [OBS
 *     sp_nombre_ruta] or a wildcard, and the result is then the pattern [OBS
 *     sp_comodin]; a drive in pszFilename makes every candidate invalid [OBS
 *     sp_nombre_abs: 2].
 *   - The result is the full path of the candidate: the drive in upper case,
 *     «.» and «..» applied, each component as written [OBS sp_minusculas,
 *     sp_relativo]. A buffer too short for it and its NUL gives 111 [OBS
 *     sp_corto]; no candidate found gives 2 [OBS sp_noexiste].
 *   - DosFindFirst with attributes 0 [INF]; another bit of flag than the
 *     three of bsedos.h gives 87 [INF, from the return list].
 */

typedef unsigned long ULONG;
typedef unsigned char UCHAR;

#define CCHMAXPATH 260UL
#define SEARCH_CUR_DIRECTORY 0x01UL
#define SEARCH_ENVIRONMENT 0x02UL
#define SEARCH_IGNORENETERRS 0x04UL
#define HDIR_CREATE 0xFFFFFFFFUL
#define FIL_STANDARD 1UL
#define ERROR_FILE_NOT_FOUND 2UL
#define ERROR_INVALID_PARAMETER 87UL
#define ERROR_BUFFER_OVERFLOW 111UL
#define ERROR_ENVVAR_NOT_FOUND 203UL

ULONG __syscall DosQueryCurrentDisk(ULONG *pdisknum, ULONG *plogical);
ULONG __syscall dos_query_current_dir(ULONG disknum, UCHAR *pBuf, ULONG *pcbBuf);
ULONG __syscall dos_find_first(const char *pszFileSpec, ULONG *phdir, ULONG flAttribute, UCHAR *pfindbuf,
                               ULONG cbBuf, ULONG *pcFileNames, ULONG ulInfoLevel);
ULONG __syscall DosFindClose(ULONG hDir);

/*
 * The environment of the process: trampolin.asm writes here, in step 2, the
 * address that the startup block gives to the EXE (D-37, D-38). Defined in
 * C so that the test link of scripts/stubgen.sh, without the trampoline,
 * resolves it.
 */
#pragma aux dos_environment "*";   /* the name as written, for trampolin.asm */
const char *dos_environment = 0;

static UCHAR find_buf[300];

static int separator(char c)
{
    return c == '\\' || c == '/';
}

static char upper(char c)
{
    return c >= 'a' && c <= 'z' ? (char)(c - 'a' + 'A') : c;
}

/*
 * Appends the components of s (n bytes) to the full path out (*k bytes, at
 * least «X:\»): «.» is skipped, «..» drops one, empty ones are skipped. 0
 * above the root or past CCHMAXPATH - 1.
 */
static int add(char *out, ULONG *k, const char *s, ULONG n)
{
    ULONG i = 0, start, len, j;

    while (i < n) {
        while (i < n && separator(s[i]))
            i++;
        start = i;
        while (i < n && !separator(s[i]))
            i++;
        len = i - start;
        if (len == 0 || (len == 1 && s[start] == '.'))
            continue;
        if (len == 2 && s[start] == '.' && s[start + 1] == '.') {
            if (*k <= 3)
                return 0;
            while (*k > 3 && out[*k - 1] != '\\')
                (*k)--;
            if (*k > 3)
                (*k)--;
            continue;
        }
        if (*k + 1 + len >= CCHMAXPATH)
            return 0;
        if (*k > 3)
            out[(*k)++] = '\\';
        for (j = 0; j < len; j++)
            out[(*k)++] = s[start + j];
    }
    return 1;
}

/* The full path of the entry e (n bytes) and the name, in out with its NUL: 1, or 0 if it has none. */
static int full_path(const char *e, ULONG n, const char *name, char *out)
{
    ULONG disk = 0, logical = 0, k = 3, cb = CCHMAXPATH, nlen = 0;
    char d[CCHMAXPATH];

    if (n >= 2 && e[1] == ':') {
        if (upper(e[0]) < 'A' || upper(e[0]) > 'Z')
            return 0;
        disk = (ULONG)(upper(e[0]) - 'A' + 1);
        e += 2;
        n -= 2;
    } else if (DosQueryCurrentDisk(&disk, &logical) != 0) {
        return 0;
    }
    out[0] = (char)('A' + disk - 1);
    out[1] = ':';
    out[2] = '\\';
    if (n == 0 || !separator(e[0])) {
        /* With room, DosQueryCurrentDir leaves cb as it was: the length is that of the string. */
        if (dos_query_current_dir(disk, (UCHAR *)d, &cb) != 0)
            return 0;
        for (cb = 0; cb < CCHMAXPATH && d[cb] != 0; cb++)
            ;
        if (!add(out, &k, d, cb))
            return 0;
    }
    while (name[nlen] != 0 && nlen < CCHMAXPATH)
        nlen++;
    if (!add(out, &k, e, n) || !add(out, &k, name, nlen))
        return 0;
    out[k] = 0;
    return 1;
}

/* 1 if DosFindFirst finds the full path p. */
static int exists(const char *p)
{
    ULONG h = HDIR_CREATE, count = 1;

    if (dos_find_first(p, &h, 0, find_buf, sizeof find_buf, &count, FIL_STANDARD) != 0)
        return 0;
    DosFindClose(h);
    return 1;
}

/* The value of the variable name in the environment of the process, or 0. */
static const char *variable(const char *name)
{
    const char *e = dos_environment;
    ULONG i;

    if (e == 0)
        return 0;
    while (*e != 0) {
        for (i = 0; name[i] != 0 && upper(e[i]) == upper(name[i]); i++)
            ;
        if (name[i] == 0 && e[i] == '=')
            return e + i + 1;
        while (*e != 0)
            e++;
        e++;
    }
    return 0;
}

/* Copies the result p to pBuf: 0, or 111 if it does not fit with its NUL. */
static ULONG result(const char *p, UCHAR *pBuf, ULONG cbBuf)
{
    ULONG n = 0, i;

    while (p[n] != 0)
        n++;
    if (n + 1 > cbBuf)
        return ERROR_BUFFER_OVERFLOW;
    for (i = 0; i <= n; i++)
        pBuf[i] = (UCHAR)p[i];
    return 0;
}

ULONG __syscall dos_search_path(ULONG flag, const char *pszPathOrName, const char *pszFilename, UCHAR *pBuf,
                                ULONG cbBuf)
{
    const char *path = pszPathOrName;
    char c[CCHMAXPATH];
    ULONG i, start;

    if (flag & ~(SEARCH_CUR_DIRECTORY | SEARCH_ENVIRONMENT | SEARCH_IGNORENETERRS))
        return ERROR_INVALID_PARAMETER;
    if (flag & SEARCH_ENVIRONMENT) {
        if ((path = variable(pszPathOrName)) == 0)
            return ERROR_ENVVAR_NOT_FOUND;
    }
    if ((flag & SEARCH_CUR_DIRECTORY) && full_path(".", 1, pszFilename, c) && exists(c))
        return result(c, pBuf, cbBuf);
    for (i = 0, start = 0;; i++) {
        if (path[i] != 0 && path[i] != ';')
            continue;
        if (full_path(path + start, i - start, pszFilename, c) && exists(c))   /* empty: the current directory */
            return result(c, pBuf, cbBuf);
        if (path[i] == 0)
            break;
        start = i + 1;
    }
    return ERROR_FILE_NOT_FOUND;
}
