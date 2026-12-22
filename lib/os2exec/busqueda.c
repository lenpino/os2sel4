/*
 * Search of the EXE of DosExecPgm (Spec H7, R2; cp1.inf, toc:453; D-291, 3;
 * decision 1 of the stop of R2 in the Spec H7): see os2exec.h. Since Spec
 * H10, H10b (D-344, 1), every candidate is resolved against the drives of
 * the caller with lib/os2name/os2path (relative names, «.», «..», another
 * drive, subdirectories; the map of letters of the image), and files says
 * whether it exists. This search is only for the EXE; the DLLs are searched
 * in LIBPATH by the load (Spec H10, H10a; D-343, 7). Since H10a the EXE may
 * be in any volume (D-343, 4). Since the maintenance after H10c (D-203,
 * precisions of 21 and 22 December 2026), a search that finds no file gives
 * the reason of its first candidate, or 21 if a candidate failed by the
 * device.
 */

#include "gen_errors.h"
#include "os2exec.h"
#include "os2path.h"

/* 1 if nombre is fully qualified for cp1.inf, toc:453: «:» or «\» in the second position. */
static int calificado(const char *nombre, uint32_t len)
{
    return len >= 2 && (nombre[1] == ':' || nombre[1] == '\\');
}

/*
 * The reason of a name that os2path_resolve refuses (D-203, precision of 21
 * December 2026): a drive without a volume gives 15, a wildcard 206, «.» or
 * «..» (a directory in place of the EXE) 5; any other reason keeps the 2 of
 * before, because no observation gives it another value.
 */
static uint32_t razon_de_motivo(enum os2name_motivo m)
{
    switch (m) {
    case OS2NAME_UNIDAD:
        return ERROR_INVALID_DRIVE;
    case OS2NAME_COMODIN:
        return ERROR_FILENAME_EXCED_RANGE;
    case OS2NAME_DIRECTORIO:
        return ERROR_ACCESS_DENIED;
    default:
        return ERROR_FILE_NOT_FOUND;
    }
}

/*
 * The reason of a status of files.exists: a missing directory gives 3, a
 * volume that is not there 15, a device failure or a corrupt volume 21
 * (precision of 22 December 2026); any other status keeps the 2 of before.
 */
static uint32_t razon_de_files(enum os_status st)
{
    switch (st) {
    case OS_PATH_NOT_FOUND:
        return ERROR_PATH_NOT_FOUND;
    case OS_NO_VOLUME:
        return ERROR_INVALID_DRIVE;
    case OS_IO_ERROR:
    case OS_CORRUPT:
        return ERROR_NOT_READY;
    default:
        return ERROR_FILE_NOT_FOUND;
    }
}

/*
 * Looks at one candidate (dir, dlen bytes, may be empty, then nombre): 0 and
 * its full OS/2 path in c (*clen bytes) if it names a file of a volume;
 * otherwise its reason (2, 3, 5, 15, 21 or 206), with the full path in c
 * and the status of files in *st when the reason is 21.
 */
static uint32_t candidato(struct os2exec *x, const struct os2path_map *mapa, const struct os2path_cwd *cwd,
                          const char *dir, uint32_t dlen, const char *nombre, uint32_t len, char *c,
                          uint32_t *clen, enum os_status *st)
{
    char in[OS2NAME_CCHMAXPATH], neutra[OS2PATH_NEUTRAL_MAX];
    uint32_t n = 0, full = 0, nlen, d = 0, i, base,
             sep = dlen != 0 && dir[dlen - 1] != '\\' && dir[dlen - 1] != '/' && dir[dlen - 1] != ':';
    enum os2name_motivo m;

    *clen = 0;
    if (dlen + sep + len >= sizeof in)
        return ERROR_FILE_NOT_FOUND;   /* longer than CCHMAXPATH: no file of a volume has it */
    for (i = 0; i < dlen; i++)
        in[n++] = dir[i];
    if (sep)
        in[n++] = '\\';
    for (i = 0; i < len; i++)
        in[n++] = nombre[i];
    if ((m = os2path_resolve(mapa, cwd, in, n, OS2PATH_FILE, c, &full)) != OS2NAME_OK)
        return razon_de_motivo(m);
    for (base = full; base > 0 && c[base - 1] != '\\'; base--)
        ;
    if (full - base >= OS2EXEC_MAX_NOMBRE)
        return ERROR_FILE_NOT_FOUND;   /* a file name that the registry cannot keep */
    if ((nlen = os2path_to_neutral(mapa, c, full, neutra)) == 0)
        return ERROR_FILE_NOT_FOUND;
    *clen = full;
    *st = x->ops->files_existe(x->ops->ctx, neutra, nlen, &d);
    if (*st != OS_OK)
        return razon_de_files(*st);
    return d != 0 ? ERROR_ACCESS_DENIED : 0;   /* a directory in place of the EXE: 5 */
}

/*
 * Keeps the path of candidate c (clen bytes) in boot when it is a file (r =
 * 0: returns 1) or when it is the first candidate that failed by the device
 * (r = 21: its status goes to *falla).
 */
static int anotar(uint32_t r, const char *c, uint32_t clen, enum os_status st, char *boot, uint32_t *boot_len,
                  enum os_status *falla, int *dispositivo)
{
    uint32_t k;

    if (r != 0 && (r != ERROR_NOT_READY || *dispositivo))
        return 0;
    for (k = 0; k < clen; k++)
        boot[k] = c[k];
    *boot_len = clen;
    *falla = r == 0 ? OS_OK : st;
    *dispositivo |= r != 0;
    return r == 0;
}

uint32_t os2exec_buscar_exe(struct os2exec *x, const struct os2path_cwd *cwd, const char *nombre, uint32_t len,
                            const char *path, uint32_t path_len, char *boot, uint32_t *boot_len,
                            enum os_status *falla)
{
    struct os2path_map mapa = os2exec_mapa(x);
    struct os2path_cwd inicial;
    char c[OS2PATH_FULL_MAX];
    uint32_t i, ini, r, primera, clen = 0;
    enum os_status st = OS_OK;
    int dispositivo = 0;

    *boot_len = 0;
    *falla = OS_OK;
    if (len == 0)
        return ERROR_FILE_NOT_FOUND;
    if (cwd == 0) {
        if (os2path_cwd_init(&inicial, &mapa) != 0)
            return ERROR_FILE_NOT_FOUND;   /* a map without C: (stubgen refuses it) */
        cwd = &inicial;
    }
    /* Fully qualified, or the current directory first. */
    primera = candidato(x, &mapa, cwd, "", 0, nombre, len, c, &clen, &st);
    if (anotar(primera, c, clen, st, boot, boot_len, falla, &dispositivo))
        return 0;
    /* Then every drive:directory of the PATH of the parent, in order; a candidate that is not a file goes on. */
    for (ini = 0, i = 0; !calificado(nombre, len) && i <= path_len; i++) {
        if (i < path_len && path[i] != ';')
            continue;
        if (i > ini) {
            r = candidato(x, &mapa, cwd, path + ini, i - ini, nombre, len, c, &clen, &st);
            if (anotar(r, c, clen, st, boot, boot_len, falla, &dispositivo))
                return 0;
        }
        ini = i + 1;
    }
    return dispositivo ? ERROR_NOT_READY : primera;
}
