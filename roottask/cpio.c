/*
 * Parser de archivos CPIO newc (Spec S3, R3; D-53). Formato: cabecera de 110
 * bytes («070701» y 13 campos de 8 dígitos hexadecimales), nombre con su
 * terminador y datos, cada uno rellenado hasta múltiplo de 4.
 */

#include "cpio.h"

#define CPIO_HDR 110
#define CPIO_CAMPO_FILESIZE 6
#define CPIO_CAMPO_NAMESIZE 11

static const char cpio_magic[6] = { '0', '7', '0', '7', '0', '1' };
static const char cpio_fin[] = "TRAILER!!!";

static size_t alinear4(size_t n)
{
    return (n + 3) & ~(size_t)3;
}

/* Campo i de la cabecera (8 dígitos hexadecimales). Devuelve -1 si no es válido. */
static int64_t campo(const uint8_t *hdr, unsigned i)
{
    const uint8_t *p = hdr + 6 + 8 * i;
    int64_t v = 0;
    unsigned k;

    for (k = 0; k < 8; k++) {
        uint8_t c = p[k];
        int d;

        if (c >= '0' && c <= '9')
            d = c - '0';
        else if (c >= 'a' && c <= 'f')
            d = c - 'a' + 10;
        else if (c >= 'A' && c <= 'F')
            d = c - 'A' + 10;
        else
            return -1;
        v = v * 16 + d;
    }
    return v;
}

static int iguales(const void *a, const void *b, size_t n)
{
    const uint8_t *x = a, *y = b;

    while (n-- > 0) {
        if (*x++ != *y++)
            return 0;
    }
    return 1;
}

int cpio_next(const uint8_t *archive, size_t len, size_t *pos, struct cpio_entry *e)
{
    const uint8_t *hdr;
    int64_t filesize, namesize;
    size_t datos;

    if (*pos >= len)
        return 0;
    if (len - *pos < CPIO_HDR)
        return -1;
    hdr = archive + *pos;
    if (!iguales(hdr, cpio_magic, sizeof cpio_magic))
        return -1;
    filesize = campo(hdr, CPIO_CAMPO_FILESIZE);
    namesize = campo(hdr, CPIO_CAMPO_NAMESIZE);
    if (filesize < 0 || namesize < 1)
        return -1;
    /* El nombre lleva terminador. */
    if ((size_t)namesize > len - *pos - CPIO_HDR || hdr[CPIO_HDR + namesize - 1] != '\0')
        return -1;
    datos = *pos + alinear4(CPIO_HDR + (size_t)namesize);
    if (datos > len || (size_t)filesize > len - datos)
        return -1;

    e->name = (const char *)hdr + CPIO_HDR;
    e->name_len = (size_t)namesize - 1;
    e->data = archive + datos;
    e->size = (size_t)filesize;
    if (e->name_len == sizeof cpio_fin - 1 && iguales(e->name, cpio_fin, e->name_len))
        return 0;
    *pos = alinear4(datos + (size_t)filesize);
    return 1;
}

int cpio_find(const uint8_t *archive, size_t len, const char *name, size_t name_len, struct cpio_entry *e)
{
    size_t pos = 0;
    int r;

    while ((r = cpio_next(archive, len, &pos, e)) == 1) {
        if (e->name_len == name_len && iguales(e->name, name, name_len))
            return 1;
    }
    return r;
}
