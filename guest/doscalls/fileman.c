/*
 * File management in DOSCALLS (Spec SG, R2 to R4; D-352). Open Watcom C, without
 * runtime (-zl). os2 and files do the work, through the private stubs
 * DOS_DELETE_FILE, DOS_STAT_PATH, DOS_STAT_FILE, DOS_MOVE_FILE, DOS_SET_PATH,
 * DOS_SET_FILE, DOS_CREATE_DIR and DOS_DELETE_DIR; this part applies the
 * rules of the levels and buffers of the program, and builds the structures
 * of OS/2 from the neutral metadata (lib/os2name/os2stat):
 *   - DosDelete (259) and DosForceDelete (110): the same call, because there
 *     is no recovery of deleted files [OBS: the same results in R1].
 *   - DosQueryPathInfo (223) and DosQueryFileInfo (279): level 1 only; any
 *     other gives 124 [INF for the levels that ArcaOS has]. The checks come
 *     in this order: level, size of the buffer, name or handle.
 *   - The buffer (Spec SG, 5): under 22 bytes, 111 and nothing written; 22 or
 *     23, those bytes; 24 or more, the 24 of FILESTATUS3. ArcaOS writes 24
 *     bytes always: a declared difference.
 *   - DosMove (271): the two names; os2 and files do the rest.
 *   - DosSetPathInfo (219) and DosSetFileInfo (218), level 1 only: the checks
 *     come in this order [INF]: level (124), size of the buffer (122 under 22
 *     bytes, and nothing is read), options of the first one (0 or DSPI_WRTTHRU,
 *     which changes nothing because every write is durable, D-323; 87), the
 *     attributes and the time (87), name or handle. 22 or 23 bytes are read as
 *     given, with 0 for the missing ones. Date and time 0 change no time. The
 *     attributes change always; DosSetFileInfo adds FILE_ARCHIVED [OBS].
 *   - The two of them change only the last write: the creation and the last
 *     access are accepted and have no effect, as on FAT in ArcaOS [OBS R1,
 *     g.other_fields].
 *   - DosCreateDir (270): peaop2 other than null gives 87, provisional, as in
 *     DosOpen (no extended attributes). DosDeleteDir (226): the name only.
 *   - 206 without a NUL in CCHMAXPATH bytes [INF, the rule of DosOpen].
 */

#include "gen_files_const.h"
#include "os2stat.h"

#ifndef __WATCOMC__
#define __syscall   /* the host tests (test/os2name) */
#endif

#define CCHMAXPATH 260u
#define FIL_STANDARD 1u
#define STATUS3_SIZE 24u      /* FILESTATUS3, bsedos.h */
#define STATUS3_MIN 22u       /* [OBS R1, 3.10] */
#define DSPI_WRTTHRU 0x10u    /* bsedos.h */
#define ERROR_INVALID_FUNCTION 1u
#define ERROR_INVALID_PARAMETER 87u
#define ERROR_BUFFER_OVERFLOW 111u
#define ERROR_INSUFFICIENT_BUFFER 122u
#define ERROR_INVALID_LEVEL 124u
#define ERROR_FILENAME_EXCED_RANGE 206u

/* The neutral metadata, FILE_STAT of api/doscalls.toml: each 64-bit field in two halves, the low one first. */
struct file_stat {
    uint32_t attr, valid;
    uint32_t size[2], allocated[2], created[2], accessed[2], written[2];
};

/* What a call changes, FILE_CHANGE of api/doscalls.toml. */
struct file_change {
    uint32_t mask, attr;
    uint32_t created[2], accessed[2], written[2];
};

uint32_t __syscall DOS_MOVE_FILE(const char *old, uint32_t cb_old, const char *new, uint32_t cb_new);
uint32_t __syscall DOS_SET_PATH(const char *psz, uint32_t cb, const struct file_change *c);
uint32_t __syscall DOS_SET_FILE(uint32_t h, const struct file_change *c);
uint32_t __syscall DOS_DELETE_FILE(const char *psz, uint32_t cb);
uint32_t __syscall DOS_CREATE_DIR(const char *psz, uint32_t cb);
uint32_t __syscall DOS_DELETE_DIR(const char *psz, uint32_t cb);
uint32_t __syscall DOS_STAT_PATH(const char *psz, uint32_t cb, struct file_stat *s);
uint32_t __syscall DOS_STAT_FILE(uint32_t h, struct file_stat *s);

/* The length of s without its NUL, or CCHMAXPATH if there is none in CCHMAXPATH bytes. */
static uint32_t length(const char *s)
{
    uint32_t n = 0;

    while (n < CCHMAXPATH && s[n] != 0)
        n++;
    return n;
}

/* The checks before the name or the handle. */
static uint32_t check(uint32_t level, uint32_t cb)
{
    if (level != FIL_STANDARD)
        return ERROR_INVALID_LEVEL;
    return cb < STATUS3_MIN ? ERROR_BUFFER_OVERFLOW : 0;
}

/* FILESTATUS3 of s in the first cb bytes of buf, at most its size. */
static void put_status3(uint8_t *buf, uint32_t cb, const struct file_stat *s)
{
    uint32_t v[STATUS3_SIZE / 4u], i;

    v[0] = os2stat_time(s->valid & GEN_FILES_VALID_CREATED, s->created[1], s->created[0]);
    v[1] = os2stat_time(s->valid & GEN_FILES_VALID_ACCESSED, s->accessed[1], s->accessed[0]);
    v[2] = os2stat_time(s->valid & GEN_FILES_VALID_WRITTEN, s->written[1], s->written[0]);
    v[3] = os2stat_size(s->size[1], s->size[0]);
    v[4] = os2stat_size(s->allocated[1], s->allocated[0]);
    v[5] = os2stat_attrs(s->attr);
    for (i = 0; i < cb && i < STATUS3_SIZE; i++)
        buf[i] = (uint8_t)(v[i / 4u] >> (i % 4u * 8u));
}

uint32_t __syscall dos_delete(const char *pszFile)
{
    uint32_t n = length(pszFile);

    return n == CCHMAXPATH ? ERROR_FILENAME_EXCED_RANGE : DOS_DELETE_FILE(pszFile, n);
}

uint32_t __syscall dos_create_dir(const char *pszDirName, const void *peaop2)
{
    uint32_t n;

    if (peaop2 != 0)
        return ERROR_INVALID_PARAMETER;
    n = length(pszDirName);
    return n == CCHMAXPATH ? ERROR_FILENAME_EXCED_RANGE : DOS_CREATE_DIR(pszDirName, n);
}

uint32_t __syscall dos_delete_dir(const char *pszDir)
{
    uint32_t n = length(pszDir);

    return n == CCHMAXPATH ? ERROR_FILENAME_EXCED_RANGE : DOS_DELETE_DIR(pszDir, n);
}

uint32_t __syscall dos_query_path_info(const char *pszPathName, uint32_t ulInfoLevel, uint8_t *pInfoBuf,
                                       uint32_t cbInfoBuf)
{
    struct file_stat s;
    uint32_t rc = check(ulInfoLevel, cbInfoBuf), n;

    if (rc != 0)
        return rc;
    n = length(pszPathName);
    if (n == CCHMAXPATH)
        return ERROR_FILENAME_EXCED_RANGE;
    if ((rc = DOS_STAT_PATH(pszPathName, n, &s)) == 0)
        put_status3(pInfoBuf, cbInfoBuf, &s);
    return rc;
}

uint32_t __syscall dos_query_file_info(uint32_t hf, uint32_t ulInfoLevel, uint8_t *pInfo, uint32_t cbInfoBuf)
{
    struct file_stat s;
    uint32_t rc = check(ulInfoLevel, cbInfoBuf);

    if (rc == 0 && (rc = DOS_STAT_FILE(hf, &s)) == 0)
        put_status3(pInfo, cbInfoBuf, &s);
    return rc;
}

uint32_t __syscall dos_move(const char *pszOld, const char *pszNew)
{
    uint32_t n = length(pszOld), m = length(pszNew);

    return n == CCHMAXPATH || m == CCHMAXPATH ? ERROR_FILENAME_EXCED_RANGE : DOS_MOVE_FILE(pszOld, n, pszNew, m);
}

/* The change that FILESTATUS3 asks for, cb bytes at buf, in *c; or the APIRET that refuses it. */
static uint32_t get_change(uint32_t level, const uint8_t *buf, uint32_t cb, uint32_t options, struct file_change *c)
{
    uint32_t v[STATUS3_SIZE / 4u], i;

    if (level != FIL_STANDARD)
        return ERROR_INVALID_LEVEL;
    if (cb < STATUS3_MIN)
        return ERROR_INSUFFICIENT_BUFFER;
    if (options & ~DSPI_WRTTHRU)
        return ERROR_INVALID_PARAMETER;
    for (i = 0; i < STATUS3_SIZE / 4u; i++)
        v[i] = 0;
    for (i = 0; i < cb && i < STATUS3_SIZE; i++)
        v[i / 4u] |= (uint32_t)buf[i] << (i % 4u * 8u);
    c->mask = GEN_FILES_SET_ATTRIBUTES;
    c->created[0] = c->created[1] = c->accessed[0] = c->accessed[1] = c->written[0] = c->written[1] = 0;
    if (!os2stat_neutral_attrs(v[5], &c->attr))
        return ERROR_INVALID_PARAMETER;
    if (v[2] != 0) {   /* FDATE and FTIME of the last write */
        c->mask |= GEN_FILES_VALID_WRITTEN;
        if (!os2stat_neutral_time(v[2] & 0xFFFFu, v[2] >> 16, &c->written[1], &c->written[0]))
            return ERROR_INVALID_PARAMETER;
    }
    return 0;
}

uint32_t __syscall dos_set_path_info(const char *pszPathName, uint32_t ulInfoLevel, const uint8_t *pInfoBuf,
                                     uint32_t cbInfoBuf, uint32_t flOptions)
{
    struct file_change c;
    uint32_t rc = get_change(ulInfoLevel, pInfoBuf, cbInfoBuf, flOptions, &c), n;

    if (rc != 0)
        return rc;
    n = length(pszPathName);
    return n == CCHMAXPATH ? ERROR_FILENAME_EXCED_RANGE : DOS_SET_PATH(pszPathName, n, &c);
}

uint32_t __syscall dos_set_file_info(uint32_t hf, uint32_t ulInfoLevel, const uint8_t *pInfoBuf, uint32_t cbInfoBuf)
{
    struct file_change c;
    struct file_stat s;
    uint32_t rc = get_change(ulInfoLevel, pInfoBuf, cbInfoBuf, 0, &c), q;

    if (rc != 0)
        return rc;
    c.attr |= GEN_FILES_ATTR_ARCHIVE;
    rc = DOS_SET_FILE(hf, &c);
    /* Not supported: 6 for a device or a pipe [OBS], which has no metadata at all, and 1 for a volume that keeps none. */
    if (rc == ERROR_INVALID_FUNCTION && (q = DOS_STAT_FILE(hf, &s)) != 0)
        rc = q;
    return rc;
}
