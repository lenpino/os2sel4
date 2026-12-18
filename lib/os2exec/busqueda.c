/*
 * Search of the EXE of DosExecPgm (Spec H7, R2; cp1.inf, toc:453; D-291, 3;
 * decision 1 of the stop of R2 in the Spec H7): see os2exec.h. Since Spec
 * H10, H10b (D-344, 1), every candidate is resolved against the drives of
 * the caller with lib/os2name/os2path (relative names, «.», «..», another
 * drive, subdirectories; the map of letters of the image), and files says
 * whether it exists. This search is only for the EXE; the DLLs are searched
 * in LIBPATH by the load (Spec H10, H10a; D-343, 7). Since H10a the EXE may
 * be in any volume (D-343, 4).
 */

#include "os2exec.h"
#include "os2path.h"

#define ERROR_FILE_NOT_FOUND 2u   /* bseerr.h; D-203 */

/* 1 if nombre is fully qualified for cp1.inf, toc:453: «:» or «\» in the second position. */
static int calificado(const char *nombre, uint32_t len)
{
    return len >= 2 && (nombre[1] == ':' || nombre[1] == '\\');
}

/*
 * Looks at one candidate (dir, dlen bytes, may be empty, then nombre): 1 and
 * its full OS/2 path in boot if it names a file of a volume, 0 to go on.
 */
static int candidato(struct os2exec *x, const struct os2path_map *mapa, const struct os2path_cwd *cwd,
                     const char *dir, uint32_t dlen, const char *nombre, uint32_t len, char *boot, uint32_t *boot_len)
{
    char c[OS2NAME_CCHMAXPATH], neutra[OS2PATH_NEUTRAL_MAX];
    uint32_t n = 0, full = 0, nlen, d = 0, i, base,
             sep = dlen != 0 && dir[dlen - 1] != '\\' && dir[dlen - 1] != '/' && dir[dlen - 1] != ':';

    if (dlen + sep + len >= sizeof c)
        return 0;   /* longer than CCHMAXPATH: no file of a volume has it */
    for (i = 0; i < dlen; i++)
        c[n++] = dir[i];
    if (sep)
        c[n++] = '\\';
    for (i = 0; i < len; i++)
        c[n++] = nombre[i];
    if (os2path_resolve(mapa, cwd, c, n, OS2PATH_FILE, boot, &full) != OS2NAME_OK)
        return 0;   /* a drive without a volume, or a name that no volume has */
    for (base = full; base > 0 && boot[base - 1] != '\\'; base--)
        ;
    if (full - base >= OS2EXEC_MAX_NOMBRE)
        return 0;   /* a file name that the registry cannot keep */
    if ((nlen = os2path_to_neutral(mapa, boot, full, neutra)) == 0)
        return 0;
    if (x->ops->files_existe(x->ops->ctx, neutra, nlen, &d) != OS_OK || d != 0)
        return 0;
    *boot_len = full;
    return 1;
}

uint32_t os2exec_buscar_exe(struct os2exec *x, const struct os2path_cwd *cwd, const char *nombre, uint32_t len,
                            const char *path, uint32_t path_len, char *boot, uint32_t *boot_len)
{
    struct os2path_map mapa = os2exec_mapa(x);
    struct os2path_cwd inicial;
    uint32_t i, ini;

    *boot_len = 0;
    if (len == 0)
        return ERROR_FILE_NOT_FOUND;
    if (cwd == 0) {
        if (os2path_cwd_init(&inicial, &mapa) != 0)
            return ERROR_FILE_NOT_FOUND;   /* a map without C: (stubgen refuses it) */
        cwd = &inicial;
    }
    /* Fully qualified, or the current directory first. */
    if (candidato(x, &mapa, cwd, "", 0, nombre, len, boot, boot_len))
        return 0;
    if (calificado(nombre, len))
        return ERROR_FILE_NOT_FOUND;
    /* Then every drive:directory of the PATH of the parent, in order. */
    for (ini = 0, i = 0; i <= path_len; i++) {
        if (i < path_len && path[i] != ';')
            continue;
        if (i > ini && candidato(x, &mapa, cwd, path + ini, i - ini, nombre, len, boot, boot_len))
            return 0;
        ini = i + 1;
    }
    return ERROR_FILE_NOT_FOUND;
}
