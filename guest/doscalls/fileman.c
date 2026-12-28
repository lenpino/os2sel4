/*
 * File management in DOSCALLS (Spec SG, R2; D-352). Open Watcom C, without
 * runtime (-zl). os2 and files do the work, through the private stubs
 * DOS_DELETE_FILE, DOS_STAT_PATH and DOS_STAT_FILE; this part applies the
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
#define ERROR_BUFFER_OVERFLOW 111u
#define ERROR_INVALID_LEVEL 124u
#define ERROR_FILENAME_EXCED_RANGE 206u

/* The neutral metadata, FILE_STAT of api/doscalls.toml: each 64-bit field in two halves, the low one first. */
struct file_stat {
    uint32_t attr, valid;
    uint32_t size[2], allocated[2], created[2], accessed[2], written[2];
};

uint32_t __syscall DOS_DELETE_FILE(const char *psz, uint32_t cb);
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
