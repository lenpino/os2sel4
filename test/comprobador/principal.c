/*
 * comprobador: the host consistency checker of a FAT16 volume on a disk
 * image (Spec H9, «H9c», R2; D-333, 6). See comprobador.h.
 *
 * Usage: comprobador IMAGEN [--inicio LBA]
 * Without --inicio, the volume starts at the LBA of entry 1 of the MBR
 * (bytes 454 to 457 of sector 0), unless sector 0 is itself a boot sector
 * (its first byte 0xEB or 0xE9, p. 9). Prints the findings and a summary
 * line; exits with 0 if there is none, 1 with findings and 2 if the image
 * cannot be read.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "comprobador.h"

int main(int argc, char **argv)
{
    static struct comp_informe inf;
    unsigned long long inicio = 0;
    int dado = 0, i;
    long largo;
    uint8_t *img;
    FILE *f;

    if (argc < 2) {
        fprintf(stderr, "uso: %s IMAGEN [--inicio LBA]\n", argv[0]);
        return 2;
    }
    for (i = 2; i + 1 < argc; i += 2) {
        if (strcmp(argv[i], "--inicio") == 0) {
            inicio = strtoull(argv[i + 1], NULL, 0);
            dado = 1;
        }
    }
    f = fopen(argv[1], "rb");
    if (f == NULL || fseek(f, 0, SEEK_END) != 0 || (largo = ftell(f)) < 512 || fseek(f, 0, SEEK_SET) != 0) {
        fprintf(stderr, "comprobador: no se puede leer %s\n", argv[1]);
        return 2;
    }
    img = malloc((size_t)largo);
    if (img == NULL || fread(img, 1, (size_t)largo, f) != (size_t)largo) {
        fprintf(stderr, "comprobador: no se puede leer %s\n", argv[1]);
        return 2;
    }
    fclose(f);
    if (!dado && img[0] != 0xEB && img[0] != 0xE9)
        inicio = (unsigned long long)img[454] | (unsigned long long)img[455] << 8 |
                 (unsigned long long)img[456] << 16 | (unsigned long long)img[457] << 24;
    if (inicio * 512u >= (unsigned long long)largo) {
        fprintf(stderr, "comprobador: el volumen empieza fuera de la imagen\n");
        return 2;
    }
    comp_comprobar(img + inicio * 512u, ((unsigned long long)largo - inicio * 512u) / 512u, &inf);
    fputs(inf.texto, stdout);
    printf("comprobador: %s inicio=%llu hallazgos=%u archivos=%u directorios=%u usados=%u libres=%u", argv[1],
           inicio, inf.total, inf.archivos, inf.directorios, inf.clusteres_usados, inf.clusteres_libres);
    for (i = 0; i < COMP_TIPOS; i++) {
        if (inf.cuenta[i])
            printf(" %s=%u", comp_nombre((enum comp_tipo)i), inf.cuenta[i]);
    }
    printf("\n");
    free(img);
    return inf.total == 0 ? 0 : 1;
}
