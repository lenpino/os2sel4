/*
 * Block of DosExecPgm (Spec H7, R2; D-290, D-291): see os2bloque.h.
 */

#include "os2bloque.h"

/*
 * Copies into buf + *len the bytes from addr up to the terminator: the first
 * NUL (lista = 0) or the first two consecutive zero bytes (lista = 1). Reads
 * page by page and never more than cap - *len bytes; the bytes of the last
 * chunk after the terminator are left in buf, beyond the new *len.
 */
static enum os2bloque_motivo copiar(int (*leer)(uint32_t addr, void *buf, uint32_t n), uint32_t addr, int lista,
                                    uint8_t *buf, uint32_t cap, uint32_t *len)
{
    uint32_t hecho = 0, trozo, k, a;
    int cero = 0;   /* the previous byte of the list was a zero */

    for (;;) {
        a = addr + hecho;
        if (hecho != 0 && a < addr)
            return OS2BLOQUE_FALLA;   /* the address wraps before the terminator */
        if (*len >= cap)
            return OS2BLOQUE_LARGO;
        trozo = OS2BLOQUE_PAGINA - (a & (OS2BLOQUE_PAGINA - 1u));
        if (trozo > cap - *len)
            trozo = cap - *len;
        if (leer(a, buf + *len, trozo) != 0)
            return OS2BLOQUE_FALLA;
        for (k = 0; k < trozo; k++) {
            uint8_t c = buf[*len + k];

            if (c == 0 && (!lista || cero)) {
                *len += k + 1u;
                return OS2BLOQUE_OK;
            }
            cero = c == 0;
        }
        *len += trozo;
        hecho += trozo;
    }
}

/* The empty list «\0\0» (pArg = 0, or no environment address). */
static enum os2bloque_motivo vacia(uint8_t *buf, uint32_t cap, uint32_t *len)
{
    if (cap - *len < 2u)
        return OS2BLOQUE_LARGO;
    buf[(*len)++] = 0;
    buf[(*len)++] = 0;
    return OS2BLOQUE_OK;
}

enum os2bloque_motivo os2bloque_armar(int (*leer)(uint32_t addr, void *buf, uint32_t n), uint32_t nombre,
                                      uint32_t arg, uint32_t env, uint32_t env_padre, uint8_t *buf, uint32_t cap,
                                      uint32_t *len)
{
    enum os2bloque_motivo m;
    uint32_t cabecera = env != 0 ? OS2BLOQUE_ENV_DADO : 0u;

    *len = 0;
    if (cap < OS2BLOQUE_CABECERA)
        return OS2BLOQUE_LARGO;
    buf[0] = (uint8_t)cabecera;
    buf[1] = 0;
    buf[2] = 0;
    buf[3] = 0;
    *len = OS2BLOQUE_CABECERA;
    if ((m = copiar(leer, nombre, 0, buf, cap, len)) != OS2BLOQUE_OK)
        return m;
    m = arg != 0 ? copiar(leer, arg, 1, buf, cap, len) : vacia(buf, cap, len);
    if (m != OS2BLOQUE_OK)
        return m;
    if (env != 0 && (m = copiar(leer, env, 1, buf, cap, len)) != OS2BLOQUE_OK)
        return m;
    return env_padre != 0 ? copiar(leer, env_padre, 1, buf, cap, len) : vacia(buf, cap, len);
}

/* Length of the part at b[pos..n): up to its first NUL, or its two consecutive zeros. 0 if it has none. */
static uint32_t parte(const uint8_t *b, uint32_t pos, uint32_t n, int lista)
{
    uint32_t i;
    int cero = 0;

    for (i = pos; i < n; i++) {
        if (b[i] == 0 && (!lista || cero))
            return i - pos + 1u;
        cero = b[i] == 0;
    }
    return 0;
}

int os2bloque_leer(const uint8_t *b, uint32_t n, struct os2bloque *out)
{
    uint32_t pos = OS2BLOQUE_CABECERA, l;

    if (n < OS2BLOQUE_CABECERA || b[1] != 0 || b[2] != 0 || b[3] != 0 || (b[0] & ~OS2BLOQUE_ENV_DADO) != 0)
        return -1;
    out->env_dado = b[0] & OS2BLOQUE_ENV_DADO;
    if ((l = parte(b, pos, n, 0)) == 0)
        return -1;
    out->nombre = b + pos;
    out->nombre_len = l - 1u;
    pos += l;
    if ((l = parte(b, pos, n, 1)) == 0)
        return -1;
    out->arg = b + pos;
    out->arg_len = l;
    pos += l;
    if (out->env_dado) {
        if ((l = parte(b, pos, n, 1)) == 0)
            return -1;
        out->env = b + pos;
        out->env_len = l;
        pos += l;
    }
    if ((l = parte(b, pos, n, 1)) == 0)
        return -1;
    out->env_padre = b + pos;
    out->env_padre_len = l;
    pos += l;
    if (!out->env_dado) {
        out->env = out->env_padre;
        out->env_len = out->env_padre_len;
    }
    return pos == n ? 0 : -1;
}

int os2bloque_variable(const uint8_t *env, uint32_t env_len, const char *nombre, const uint8_t **valor,
                       uint32_t *valor_len)
{
    uint32_t i = 0, j, k;

    while (i < env_len) {
        for (j = i; j < env_len && env[j] != 0; j++)
            ;
        if (j == env_len || (j == i && i != 0))
            return 0;   /* the final zero of the list */
        for (k = 0; nombre[k] != 0 && i + k < j && env[i + k] == (uint8_t)nombre[k]; k++)
            ;
        if (nombre[k] == 0 && i + k < j && env[i + k] == '=') {
            *valor = env + i + k + 1u;
            *valor_len = j - (i + k + 1u);
            return 1;
        }
        i = j + 1u;
    }
    return 0;
}
