/*
 * Host consistency checker of a FAT16 volume (Spec H9, «H9c», R2; D-333, 6;
 * D-334, 10). An implementation of its own, written from the Microsoft FAT
 * specification (misc/fatspec.pdf, rows of docs/fuentes.md after «Microsoft
 * FAT specification, common to every row below»). It shares no code with
 * lib/files/fat16.c or lib/bloques and links neither: it reads the bytes of
 * the volume from memory.
 *
 * It checks: the BPB of a FAT16 volume with 512-byte sectors; FAT[0]; every
 * FAT copy equal to FAT1; every FAT entry a valid value; every entry of the
 * root directory and of its subdirectories (name bytes, attribute bits, the
 * rules of «.» and «..», no repeated name in a directory); every chain (in
 * range, no free or bad cluster inside, an end mark, the length that the
 * size of a file needs, at least one cluster for a subdirectory); no cluster
 * reached twice; and no cluster in use that no entry reaches. Word 0x14 of
 * an entry is not checked (D-330).
 */

#ifndef COMPROBADOR_H
#define COMPROBADOR_H

#include <stddef.h>
#include <stdint.h>

/* Kinds of finding; the report counts each one. */
enum comp_tipo {
    COMP_BPB = 0,        /* the boot sector is not a FAT16 volume this checker reads */
    COMP_FAT0,           /* FAT[0] is not BPB_Media with every other bit set (p. 18) */
    COMP_COPIAS,         /* a FAT copy differs from FAT1 */
    COMP_VALOR,          /* a FAT entry holds 1 or a number past the volume (p. 15 to 18) */
    COMP_ENTRADA,        /* a directory entry breaks the rules of p. 23 to 25 */
    COMP_REPETIDA,       /* two entries of a directory with the same name */
    COMP_CADENA,         /* a chain is out of range, crosses a free or bad cluster or has no end */
    COMP_TAMANO,         /* the chain of a file does not have the clusters its size needs */
    COMP_COMPARTIDO,     /* a cluster reached twice */
    COMP_PERDIDO,        /* a cluster in use that no entry reaches */
    COMP_TIPOS
};

struct comp_informe {
    uint32_t cuenta[COMP_TIPOS];
    uint32_t total;
    uint32_t archivos, directorios, clusteres_usados, clusteres_libres;
    /* The first findings, one line each, for a person to read. */
    char texto[4096];
    size_t largo;
};

/*
 * Checks the volume whose sector 0 (the boot sector) is at vol, with
 * sectores sectors of 512 bytes available. Returns the number of findings
 * (0: consistent) and fills inf.
 */
uint32_t comp_comprobar(const uint8_t *vol, uint64_t sectores, struct comp_informe *inf);

/* Name of a kind, for the report. */
const char *comp_nombre(enum comp_tipo t);

#endif
