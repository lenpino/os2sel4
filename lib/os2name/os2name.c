/* File names and open modes of DosOpen in the OS/2 facade (Spec S12, R4; Spec H7, R1). See os2name.h. */

#include "os2name.h"

#include "gen_doscalls_const.h"
#include "gen_files_const.h"
#include "gen_objref_const.h"

static int separador(char c)
{
    return c == '\\' || c == '/';
}

static int prohibido(unsigned char c)
{
    return c < 0x20u || c == '"' || c == '<' || c == '>' || c == '|' || c == ':';
}

static char mayuscula(char c)
{
    return c >= 'a' && c <= 'z' ? (char)(c - 'a' + 'A') : c;
}

enum os2name_motivo os2name_canonico(const char *in, uint32_t n, char *out, uint32_t *largo)
{
    static const char vol_c[] = OS2NAME_VOLUMEN_C, vol_d[] = OS2NAME_VOLUMEN_D, vol_e[] = OS2NAME_VOLUMEN_E;
    const char *vol = vol_c;
    uint32_t i = 0, k, comp, nvol = sizeof vol_c - 1u;

    if (n >= OS2NAME_CCHMAXPATH)
        return OS2NAME_LARGO;
    if (n >= 2 && in[1] == ':') {
        if (mayuscula(in[0]) == 'D') {
            vol = vol_d;   /* D-288 */
            nvol = sizeof vol_d - 1u;
        } else if (mayuscula(in[0]) == 'E') {
            vol = vol_e;   /* D-332, 7 */
            nvol = sizeof vol_e - 1u;
        } else if (mayuscula(in[0]) != 'C') {
            return (mayuscula(in[0]) >= 'A' && mayuscula(in[0]) <= 'Z') ? OS2NAME_UNIDAD : OS2NAME_CARACTER;
        }
        i = 2;
    }
    /* The current directory is C:\ (D-254, 4), and the root of D:: a relative name is in the root. */
    if (i < n && separador(in[i]))
        i++;
    comp = n - i;
    if (comp == 0)
        return OS2NAME_VACIO;
    for (k = i; k < n; k++) {
        if (separador(in[k]))
            return OS2NAME_RUTA;
        if (in[k] == '*' || in[k] == '?')
            return OS2NAME_COMODIN;
        if (prohibido((unsigned char)in[k]))
            return OS2NAME_CARACTER;
    }
    if (in[i] == '.' && (comp == 1 || (comp == 2 && in[i + 1] == '.')))
        return OS2NAME_DIRECTORIO;
    if (comp > OS2NAME_CCHMAXPATHCOMP - 1u)
        return OS2NAME_LARGO;
    for (k = 0; k < nvol; k++)
        out[k] = vol[k];
    for (k = 0; k < comp; k++)
        out[nvol + k] = in[i + k];   /* as written: the volume applies its rules (D-282) */
    *largo = nvol + comp;
    return OS2NAME_OK;
}

enum os2name_motivo os2name_read_raw(int (*leer)(uint32_t addr, void *buf, uint32_t n), uint32_t addr, char *out,
                                     uint32_t *largo)
{
    uint32_t n = 0, trozo, k;

    while (n < OS2NAME_CCHMAXPATH) {
        if (addr + n < addr)
            return OS2NAME_FALLA;
        trozo = OS2NAME_PAGINA - ((addr + n) & (OS2NAME_PAGINA - 1u));
        if (trozo > OS2NAME_CCHMAXPATH - n)
            trozo = OS2NAME_CCHMAXPATH - n;
        if (leer(addr + n, out + n, trozo) != 0)
            return OS2NAME_FALLA;
        for (k = 0; k < trozo; k++) {
            if (out[n + k] == 0) {
                *largo = n + k;
                return OS2NAME_OK;
            }
        }
        n += trozo;
    }
    return OS2NAME_LARGO;
}

enum os2name_motivo os2name_leer(int (*leer)(uint32_t addr, void *buf, uint32_t n), uint32_t addr, char *out,
                                 uint32_t *largo)
{
    char cad[OS2NAME_CCHMAXPATH];
    uint32_t n = 0;
    enum os2name_motivo m = os2name_read_raw(leer, addr, cad, &n);

    return m != OS2NAME_OK ? m : os2name_canonico(cad, n, out, largo);
}

/* fsOpenMode (docs/fuentes.md, «DosOpen, fsOpenMode»: access in bits 2-0, sharing in bits 6-4, DASD bit 15). */
uint32_t os2name_destino_dup(uint32_t destino)
{
    return destino == 0xFFFFu ? OS2NAME_DUP_NUEVO : destino;
}

uint32_t os2name_tam_pipe(uint32_t cb)
{
    uint32_t t = cb & 0xFFFFu;

    if (t == 0)
        return GEN_DOSCALLS_PIPE_DEFAULT_SIZE;
    return t < GEN_DOSCALLS_PIPE_MAX_SIZE ? t : GEN_DOSCALLS_PIPE_MAX_SIZE;
}

uint32_t os2name_replace_refusal(uint32_t attribute)
{
    return (attribute & 0x2u ? 0u : GEN_FILES_ATTR_HIDDEN) |   /* FILE_HIDDEN */
           (attribute & 0x4u ? 0u : GEN_FILES_ATTR_SYSTEM);    /* FILE_SYSTEM */
}

uint32_t os2name_modo(uint32_t m)
{
    static const uint32_t acceso[3] = { GEN_OBJREF_MODE_READ, GEN_OBJREF_MODE_WRITE,
                                        GEN_OBJREF_MODE_READ | GEN_OBJREF_MODE_WRITE };
    static const uint32_t niega[4] = { GEN_OBJREF_MODE_DENY_READ | GEN_OBJREF_MODE_DENY_WRITE,
                                       GEN_OBJREF_MODE_DENY_WRITE, GEN_OBJREF_MODE_DENY_READ, 0 };
    uint32_t a = m & 0x7u, s = (m >> 4) & 0x7u, r = (m & 0x8000u) ? GEN_OBJREF_MODE_DEVICE : 0;

    if (a <= 2u && s >= 1u && s <= 4u)
        r |= acceso[a] | niega[s - 1u] | GEN_OBJREF_MODE_DENY_REMOVE;   /* Spec SG, 4.3: whatever the sharing */
    return r;
}
