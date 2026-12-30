/* Drives, current directories and the resolution of OS/2 paths (Spec H10, H10b). See os2path.h. */

#include "os2path.h"

#define ERROR_INVALID_DRIVE 15u   /* bseerr.h; observed in H10 R1 (DIR.TXT) */
#define DRIVE_C 2u

static int separator(char c)
{
    return c == '\\' || c == '/';
}

/* Bytes that no component may have (the rule of os2name_canonico, Spec S12, R4). */
static int forbidden(unsigned char c)
{
    return c < 0x20u || c == '"' || c == '<' || c == '>' || c == '|' || c == ':';
}

static char upper(char c)
{
    return c >= 'a' && c <= 'z' ? (char)(c - 'a' + 'A') : c;
}

static int mapped(const struct os2path_map *map, uint32_t d)
{
    return d < OS2PATH_DRIVES && map->volume[d] != 0;
}

int os2path_cwd_init(struct os2path_cwd *cwd, const struct os2path_map *map)
{
    uint32_t d, n = 0;

    for (d = 0; d < OS2PATH_DRIVES; d++) {
        cwd->slot[d] = OS2PATH_NO_SLOT;
        if (!mapped(map, d))
            continue;
        if (n == OS2PATH_MAPPED_MAX)
            return 1;
        cwd->slot[d] = (uint8_t)n;
        cwd->len[n++] = 0;
    }
    cwd->drive = DRIVE_C;
    return mapped(map, DRIVE_C) ? 0 : 1;
}

/* The current directory of the letter d: *dir and its length (0 for the root). */
static uint32_t dir_of(const struct os2path_cwd *cwd, uint32_t d, const char **dir)
{
    uint32_t s = cwd->slot[d];

    *dir = s == OS2PATH_NO_SLOT ? "" : cwd->dir[s];
    return s == OS2PATH_NO_SLOT ? 0 : cwd->len[s];
}

/* Drops the last component of the full path out (*k bytes, «X:\» at least). 1, or 0 at the root. */
static int up(const char *out, uint32_t *k)
{
    if (*k <= 3)
        return 0;
    while (*k > 3 && out[*k - 1] != '\\')
        (*k)--;
    if (*k > 3)
        (*k)--;   /* the separator before the dropped component */
    return 1;
}

/*
 * Appends the component c (clen bytes) to the full path out (*k bytes), or
 * applies it if it is «.» or «..». OS2NAME_OK, RUTA above the root, LARGO
 * past the length of a full path.
 */
static enum os2name_motivo add(char *out, uint32_t *k, const char *c, uint32_t clen)
{
    uint32_t i;

    if (clen == 1 && c[0] == '.')
        return OS2NAME_OK;
    if (clen == 2 && c[0] == '.' && c[1] == '.')
        return up(out, k) ? OS2NAME_OK : OS2NAME_RUTA;   /* observed: «..» at the root gives 3 */
    if (*k + (*k > 3) + clen > OS2NAME_CCHMAXPATH - 1u)
        return OS2NAME_LARGO;
    if (*k > 3)
        out[(*k)++] = '\\';
    for (i = 0; i < clen; i++)
        out[(*k)++] = c[i];
    return OS2NAME_OK;
}

enum os2name_motivo os2path_resolve(const struct os2path_map *map, const struct os2path_cwd *cwd, const char *in,
                                    uint32_t n, enum os2path_use use, char *out, uint32_t *out_len)
{
    uint32_t i = 0, d = cwd->drive, k = 3, start, end, last = 0;
    const char *dir;
    uint32_t dlen;
    enum os2name_motivo m;

    if (n >= OS2NAME_CCHMAXPATH)
        return OS2NAME_LARGO;
    if (n >= 2 && in[1] == ':') {
        char l = upper(in[0]);

        if (l < 'A' || l > 'Z')
            return OS2NAME_CARACTER;
        d = (uint32_t)(l - 'A');
        i = 2;
    }
    if (!mapped(map, d))
        return OS2NAME_UNIDAD;
    /* Every byte first: the reasons of a byte come before those of the structure. */
    for (start = i; start < n; start++) {
        if (separator(in[start]))
            continue;
        if (forbidden((unsigned char)in[start]))
            return OS2NAME_CARACTER;
    }
    out[0] = (char)('A' + d);
    out[1] = ':';
    out[2] = '\\';
    if (i < n && separator(in[i])) {
        i++;   /* from the root */
    } else {
        dlen = dir_of(cwd, d, &dir);
        for (k = 0; k < dlen; k++)
            out[3 + k] = dir[k];
        k += 3;
    }
    if (i == n) {
        /* «», «X:», «\» or «X:\»: no name of a file; for a directory, «» is 3 (observed) and the others name it. */
        if (use == OS2PATH_FILE || use == OS2PATH_PATTERN)
            return OS2NAME_VACIO;
        if (n == 0)
            return use == OS2PATH_OBJECT ? OS2NAME_VACIO : OS2NAME_RUTA;
        *out_len = k;
        return OS2NAME_OK;
    }
    for (start = i; start <= n; start = end + 1) {
        for (end = start; end < n && !separator(in[end]); end++)
            ;
        if (end == start)
            return OS2NAME_RUTA;   /* a separator at the end, or two together (observed: «C:\H10R1\A\» gives 3) */
        last = end == n;
        for (i = start; i < end; i++) {
            if (in[i] == '*' || in[i] == '?') {
                if (use == OS2PATH_FILE || use == OS2PATH_OBJECT)
                    return OS2NAME_COMODIN;   /* any position, as os2name_canonico (Spec S12, R4) */
                if (!last || use == OS2PATH_DIRECTORY)
                    return OS2NAME_RUTA;      /* inferred, not observed */
            }
        }
        if (end - start > OS2NAME_CCHMAXPATHCOMP - 1u)
            return OS2NAME_LARGO;
        if (last && use == OS2PATH_FILE &&
            ((end - start == 1 && in[start] == '.') || (end - start == 2 && in[start] == '.' && in[start + 1] == '.')))
            return OS2NAME_DIRECTORIO;
        if ((m = add(out, &k, in + start, end - start)) != OS2NAME_OK)
            return m;
        if (last)
            break;
    }
    if (use != OS2PATH_DIRECTORY && use != OS2PATH_OBJECT && k == 3)
        return OS2NAME_VACIO;   /* «X:\SUB\..»-like names of a pattern that end at the root */
    *out_len = k;
    return OS2NAME_OK;
}

int os2path_is_device(const char *in, uint32_t n)
{
    return n == 3 && upper(in[0]) == 'C' && upper(in[1]) == 'O' && upper(in[2]) == 'N';
}

uint32_t os2path_to_neutral(const struct os2path_map *map, const char *full, uint32_t len, char *out)
{
    const char *v;
    uint32_t d, k = 0, i;

    if (len < 3 || full[1] != ':' || full[2] != '\\' || upper(full[0]) < 'A' || upper(full[0]) > 'Z')
        return 0;
    d = (uint32_t)(upper(full[0]) - 'A');
    if (!mapped(map, d))
        return 0;
    v = map->volume[d];
    out[k++] = '/';
    for (i = 0; v[i] != 0; i++) {
        if (i == OS2PATH_VOLUME_MAX)
            return 0;
        out[k++] = v[i];
    }
    if (len > 3) {
        if (len - 3 > OS2PATH_DIR_MAX)
            return 0;
        out[k++] = '/';
        for (i = 3; i < len; i++)
            out[k++] = full[i] == '\\' ? '/' : full[i];
    }
    return k;
}

/* The bytes of the component of p that starts at i, without one dot at its end; *next is after its «/». */
static uint32_t component(const char *p, uint32_t len, uint32_t i, uint32_t *next)
{
    uint32_t e = i;

    while (e < len && p[e] != '/')
        e++;
    *next = e + 1;
    return e > i && p[e - 1] == '.' ? e - 1 - i : e - i;
}

int os2path_below(const char *a, uint32_t alen, const char *top, uint32_t tlen)
{
    uint32_t i = 1, j = 1, n, m, next_i, next_j, k;   /* both begin with «/» */

    while (j < tlen) {
        if (i >= alen)
            return 0;
        n = component(a, alen, i, &next_i);
        m = component(top, tlen, j, &next_j);
        if (n != m)
            return 0;
        for (k = 0; k < n; k++) {
            if (upper(a[i + k]) != upper(top[j + k]))
                return 0;
        }
        i = next_i;
        j = next_j;
    }
    return 1;
}

int os2path_ends_in_dots(const char *in, uint32_t n)
{
    uint32_t dots = 0;

    while (n > 0 && in[n - 1] == '.') {
        n--;
        dots++;
    }
    return (dots == 1 || dots == 2) && (n == 0 || separator(in[n - 1]) || (n == 2 && in[1] == ':'));
}

void os2path_set_dir(struct os2path_cwd *cwd, const char *full, uint32_t len)
{
    uint32_t d = (uint32_t)(upper(full[0]) - 'A'), s, i;

    if (d >= OS2PATH_DRIVES || (s = cwd->slot[d]) == OS2PATH_NO_SLOT || len < 3 || len - 3 > OS2PATH_DIR_MAX)
        return;   /* not reached: full comes from os2path_resolve */
    for (i = 3; i < len; i++)
        cwd->dir[s][i - 3] = full[i];
    cwd->len[s] = len - 3;
}

uint32_t os2path_query_dir(const struct os2path_cwd *cwd, uint32_t disk, const char **dir, uint32_t *len)
{
    *dir = "";
    *len = 0;
    if (disk > OS2PATH_DRIVES)
        return ERROR_INVALID_DRIVE;
    *len = dir_of(cwd, disk == 0 ? cwd->drive : disk - 1u, dir);
    return 0;
}

uint32_t os2path_set_disk(struct os2path_cwd *cwd, const struct os2path_map *map, uint32_t disk)
{
    if (disk == 0 || disk > OS2PATH_DRIVES || !mapped(map, disk - 1u))
        return ERROR_INVALID_DRIVE;   /* observed: 0 and 27 give 15; a letter without a volume, inferred */
    cwd->drive = disk - 1u;
    return 0;
}

uint32_t os2path_query_disk(const struct os2path_cwd *cwd)
{
    return cwd->drive + 1u;
}
