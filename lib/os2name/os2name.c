/* File names of DosOpen in the OS/2 facade (Spec S12, R4). See os2name.h. */

#include "os2name.h"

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
    uint32_t i = 0, k, comp;

    if (n >= OS2NAME_CCHMAXPATH)
        return OS2NAME_LARGO;
    if (n >= 2 && in[1] == ':') {
        if (mayuscula(in[0]) != 'C')
            return (mayuscula(in[0]) >= 'A' && mayuscula(in[0]) <= 'Z') ? OS2NAME_UNIDAD : OS2NAME_CARACTER;
        i = 2;
    }
    /* The current directory is C:\ (D-254, 4): a relative name is in the root. */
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
    out[0] = '\\';
    for (k = 0; k < comp; k++)
        out[1 + k] = mayuscula(in[i + k]);
    *largo = 1u + comp;
    return OS2NAME_OK;
}

enum os2name_motivo os2name_leer(int (*leer)(uint32_t addr, void *buf, uint32_t n), uint32_t addr, char *out,
                                 uint32_t *largo)
{
    char cad[OS2NAME_CCHMAXPATH];
    uint32_t n = 0, trozo, k;

    while (n < OS2NAME_CCHMAXPATH) {
        if (addr + n < addr)
            return OS2NAME_FALLA;
        trozo = OS2NAME_PAGINA - ((addr + n) & (OS2NAME_PAGINA - 1u));
        if (trozo > OS2NAME_CCHMAXPATH - n)
            trozo = OS2NAME_CCHMAXPATH - n;
        if (leer(addr + n, cad + n, trozo) != 0)
            return OS2NAME_FALLA;
        for (k = 0; k < trozo; k++) {
            if (cad[n + k] == 0)
                return os2name_canonico(cad, n + k, out, largo);
        }
        n += trozo;
    }
    return OS2NAME_LARGO;
}
