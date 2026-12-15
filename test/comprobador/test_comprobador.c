/*
 * Host tests of the FAT16 consistency checker (Spec H9, «H9c», R2; D-333,
 * 6): the H9 template is consistent, and one mutation per rule gives the
 * finding of that rule. The template is loaded by this test on its own
 * (test/fixtures/h9/plantilla/, indice.txt and sectores.bin), so that the
 * checker shares no code with lib/files or lib/bloques.
 *
 * Layout of the template (fuentes.md, «Regions of the volume…»): the volume
 * starts at disk LBA 63; FAT1 at 64, FAT2 at 315, the root at 566 and the
 * data at 598; 4 sectors per cluster. Root entries: 0 H9A.TXT (cluster 2,
 * 40 bytes), 1 VARIOS.TXT (3 to 13, 22 400 bytes), 2 NOMBRE-L.TXT (14, 42
 * bytes), 3 «EA DATA. SF» (15 and 16, 4096 bytes).
 */

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "comprobador.h"
#include "prueba.h"

int prueba_fallas;
int prueba_checks;

#ifndef PLANTILLA
#define PLANTILLA "test/fixtures/h9/plantilla"
#endif

#define DISCO 257040u
#define BOOT 63u
#define FAT1 64u
#define FAT2 315u
#define RAIZ 566u
#define DATOS 598u

static uint8_t *plantilla, *d;
static struct comp_informe inf;

static void cargar(void)
{
    char ruta[1024], linea[256];
    unsigned long long total = 0, a, n;
    FILE *idx, *bin;

    plantilla = ASIGNADO((uint8_t *)calloc(DISCO, 512));
    d = ASIGNADO((uint8_t *)malloc((size_t)DISCO * 512u));
    snprintf(ruta, sizeof ruta, "%s/indice.txt", PLANTILLA);
    idx = fopen(ruta, "r");
    snprintf(ruta, sizeof ruta, "%s/sectores.bin", PLANTILLA);
    bin = fopen(ruta, "rb");
    if (idx == NULL || bin == NULL) {
        fprintf(stderr, "no se pudo abrir la plantilla en %s\n", PLANTILLA);
        exit(2);
    }
    while (fgets(linea, sizeof linea, idx) != NULL) {
        if (linea[0] == '#' || sscanf(linea, "sectores %llu", &total) == 1)
            continue;
        if (sscanf(linea, "%llu %llu", &a, &n) == 2 &&
            (total != DISCO || a + n > DISCO || fread(plantilla + a * 512u, 512, n, bin) != n)) {
            fprintf(stderr, "plantilla inválida\n");
            exit(2);
        }
    }
    fclose(idx);
    fclose(bin);
}

static void reiniciar(void)
{
    memcpy(d, plantilla, (size_t)DISCO * 512u);
}

static void p16(uint64_t lba, uint32_t off, uint32_t v)
{
    d[lba * 512u + off] = (uint8_t)v;
    d[lba * 512u + off + 1] = (uint8_t)(v >> 8);
}

static void p32(uint64_t lba, uint32_t off, uint32_t v)
{
    p16(lba, off, v & 0xFFFFu);
    p16(lba, off + 2, v >> 16);
}

/* Entry c in both FATs. */
static void fat(uint32_t c, uint32_t v)
{
    p16(FAT1 + c * 2u / 512u, c * 2u % 512u, v);
    p16(FAT2 + c * 2u / 512u, c * 2u % 512u, v);
}

static uint8_t *ent(uint32_t e, uint32_t off)
{
    return d + (uint64_t)RAIZ * 512u + e * 32u + off;
}

static uint32_t comprobar(void)
{
    return comp_comprobar(d + (uint64_t)BOOT * 512u, DISCO - BOOT, &inf);
}

/* Only the finding t, n times. */
#define SOLO(t, n)                                  \
    do {                                            \
        comprobar();                                \
        CHECK_EQ(inf.cuenta[t], n);                 \
        CHECK_EQ(inf.total, n);                     \
        if (inf.total != (n))                       \
            printf("%s", inf.texto);                \
    } while (0)

static void consistente(void)
{
    reiniciar();
    CHECK_EQ(comprobar(), 0);
    if (inf.total != 0)
        printf("%s", inf.texto);
    CHECK_EQ(inf.archivos, 4);
    CHECK_EQ(inf.directorios, 0);
    CHECK_EQ(inf.clusteres_usados, 15);
    CHECK_EQ(inf.clusteres_libres, 64110u - 15u);
}

static void bpb(void)
{
    reiniciar();
    p16(BOOT, 11, 1024);
    SOLO(COMP_BPB, 1);
    reiniciar();
    d[BOOT * 512u + 510] = 0;
    SOLO(COMP_BPB, 1);
    reiniciar();
    p16(BOOT, 19, 0);
    p32(BOOT, 32, 4000);   /* far fewer clusters: FAT12 (p. 15) */
    SOLO(COMP_BPB, 1);
    reiniciar();
    p32(BOOT, 32, DISCO);  /* more sectors than the image */
    SOLO(COMP_BPB, 1);
}

static void tablas(void)
{
    reiniciar();
    p16(FAT1, 0, 0xFFF0);
    p16(FAT2, 0, 0xFFF0);
    SOLO(COMP_FAT0, 1);
    reiniciar();
    p16(FAT2 + 100u, 10, 0x1234);
    SOLO(COMP_COPIAS, 1);
    /* A value that is no cluster: also in use and reached by no entry. */
    reiniciar();
    fat(40, 1);
    comprobar();
    CHECK_EQ(inf.cuenta[COMP_VALOR], 1);
    CHECK_EQ(inf.cuenta[COMP_PERDIDO], 1);
    CHECK_EQ(inf.total, 2);
    /* A bad cluster (0xFFF7) is neither free nor lost (p. 18). */
    reiniciar();
    fat(40, 0xFFF7);
    SOLO(COMP_PERDIDO, 0);
}

static void cadenas(void)
{
    /* The crafted copy X of H9c R1: H9A.TXT on clusters 2, 17 and 18. */
    reiniciar();
    fat(2, 17);
    fat(17, 18);
    fat(18, 0xFFFF);
    SOLO(COMP_TAMANO, 1);
    /* VARIOS.TXT cut to 100 bytes, its chain unchanged. */
    reiniciar();
    p32(RAIZ, 32u + 28u, 100);
    SOLO(COMP_TAMANO, 1);
    /* A lost cluster. */
    reiniciar();
    fat(20, 0xFFFF);
    SOLO(COMP_PERDIDO, 1);
    /* A cluster of VARIOS.TXT shared by NOMBRE-L.TXT; cluster 14 is then lost. */
    reiniciar();
    p16(RAIZ, 2u * 32u + 26u, 3);
    comprobar();
    CHECK_EQ(inf.cuenta[COMP_COMPARTIDO], 1);
    CHECK_EQ(inf.cuenta[COMP_PERDIDO], 1);
    /* A chain into a free cluster, a loop and a number past the volume. */
    reiniciar();
    fat(13, 0);
    comprobar();
    CHECK_EQ(inf.cuenta[COMP_CADENA], 1);
    reiniciar();
    fat(13, 3);
    SOLO(COMP_COMPARTIDO, 1);
    reiniciar();
    fat(13, 64200);
    comprobar();
    CHECK_EQ(inf.cuenta[COMP_VALOR], 1);
    CHECK_EQ(inf.cuenta[COMP_CADENA], 1);
    /* Size 0 with a first cluster (p. 17); cluster 2 is then lost. */
    reiniciar();
    p32(RAIZ, 28u, 0);
    comprobar();
    CHECK_EQ(inf.cuenta[COMP_TAMANO], 1);
    CHECK_EQ(inf.cuenta[COMP_PERDIDO], 1);
}

static void entradas(void)
{
    reiniciar();
    *ent(0, 0) = 'h';   /* lower case (p. 24) */
    SOLO(COMP_ENTRADA, 1);
    reiniciar();
    *ent(0, 2) = '+';
    SOLO(COMP_ENTRADA, 1);
    reiniciar();
    *ent(0, 0) = ' ';
    SOLO(COMP_ENTRADA, 1);
    reiniciar();
    *ent(0, 11) = 0xA0;
    SOLO(COMP_ENTRADA, 1);
    /* 0x05 stands for 0xE5 in byte 0 (p. 23); a free entry and a long-name entry are skipped. */
    reiniciar();
    *ent(0, 0) = 0x05;
    SOLO(COMP_ENTRADA, 0);
    reiniciar();
    memcpy(ent(4, 0), "\xe5" "OLD    TXT", 11);
    p32(RAIZ, 4u * 32u + 28u, 999);
    SOLO(COMP_ENTRADA, 0);
    reiniciar();
    memcpy(ent(4, 0), "AB\0C\0D\0E\0F", 11);
    *ent(4, 11) = 0x0F;
    SOLO(COMP_ENTRADA, 0);
    /* Two entries with one name. */
    reiniciar();
    memcpy(ent(4, 0), "H9A     TXT", 11);
    *ent(4, 11) = 0x20;
    SOLO(COMP_REPETIDA, 1);
    /* A volume label in the root is fine; with data it is not. */
    reiniciar();
    memcpy(ent(4, 0), "ETIQUETA   ", 11);
    *ent(4, 11) = 0x08;
    SOLO(COMP_ENTRADA, 0);
    p32(RAIZ, 4u * 32u + 28u, 5);
    SOLO(COMP_ENTRADA, 1);
}

/* The subdirectory of H9c R1 («MD E:\H9CDIR»): root entry 4, cluster 17. */
static void subdirectorio(void)
{
    uint64_t c17 = DATOS + (17u - 2u) * 4u;

    reiniciar();
    memcpy(ent(4, 0), "H9CDIR     ", 11);
    *ent(4, 11) = 0x10;
    p16(RAIZ, 4u * 32u + 26u, 17);
    fat(17, 0xFFFF);
    memcpy(d + c17 * 512u, ".          ", 11);
    d[c17 * 512u + 11] = 0x10;
    p16(c17, 26, 17);
    memcpy(d + c17 * 512u + 32, "..         ", 11);
    d[c17 * 512u + 32 + 11] = 0x10;
    p16(c17, 32 + 26, 0);
    SOLO(COMP_ENTRADA, 0);
    CHECK_EQ(inf.directorios, 1);
    CHECK_EQ(inf.clusteres_usados, 16);
    /* A file inside it: its cluster is reached, not lost. */
    memcpy(d + c17 * 512u + 64, "DENTRO  TXT", 11);
    d[c17 * 512u + 64 + 11] = 0x20;
    p16(c17, 64 + 26, 18);
    p32(c17, 64 + 28, 10);
    fat(18, 0xFFFF);
    SOLO(COMP_PERDIDO, 0);
    CHECK_EQ(inf.archivos, 5);
    /* «..» that does not name the parent, and a directory with a size. */
    p16(c17, 32 + 26, 5);
    SOLO(COMP_ENTRADA, 1);
    p16(c17, 32 + 26, 0);
    p32(RAIZ, 4u * 32u + 28u, 2048);
    SOLO(COMP_ENTRADA, 1);
}

/*
 * BUG-023: the two cases of the card, on the subdirectory of H9c R1. The
 * control has «.» and «..»; with both removed and the cluster all zero, the
 * first entry is the end of the directory, and the missing entries are
 * findings. Also «.» alone, then «.» deleted (0xE5).
 */
static void subdirectory_without_dots(void)
{
    uint64_t c17 = DATOS + (17u - 2u) * 4u;

    reiniciar();
    memcpy(ent(4, 0), "SUBDIR     ", 11);
    *ent(4, 11) = 0x10;
    p16(RAIZ, 4u * 32u + 26u, 17);
    fat(17, 0xFFFF);
    memset(d + c17 * 512u, 0, 4u * 512u);
    memcpy(d + c17 * 512u, ".          ", 11);
    d[c17 * 512u + 11] = 0x10;
    p16(c17, 26, 17);
    memcpy(d + c17 * 512u + 32, "..         ", 11);
    d[c17 * 512u + 32 + 11] = 0x10;
    SOLO(COMP_ENTRADA, 0);
    CHECK_EQ(inf.directorios, 1);
    /* Both removed: the whole cluster is zero. */
    memset(d + c17 * 512u, 0, 4u * 512u);
    SOLO(COMP_ENTRADA, 2);
    /* «.» without «..». */
    memcpy(d + c17 * 512u, ".          ", 11);
    d[c17 * 512u + 11] = 0x10;
    p16(c17, 26, 17);
    SOLO(COMP_ENTRADA, 1);
    /* «.» deleted. */
    memcpy(d + c17 * 512u + 32, "..         ", 11);
    d[c17 * 512u + 32 + 11] = 0x10;
    d[c17 * 512u] = 0xE5;
    SOLO(COMP_ENTRADA, 1);
}

/* Root entry 4 names a subdirectory at cluster 17 with «.» and «..»; returns the LBA of the cluster. */
static uint64_t put_subdirectory(void)
{
    uint64_t c17 = DATOS + (17u - 2u) * 4u;

    reiniciar();
    memcpy(ent(4, 0), "SUBDIR     ", 11);
    *ent(4, 11) = 0x10;
    p16(RAIZ, 4u * 32u + 26u, 17);
    fat(17, 0xFFFF);
    memset(d + c17 * 512u, 0, 4u * 512u);
    memcpy(d + c17 * 512u, ".          ", 11);
    d[c17 * 512u + 11] = 0x10;
    p16(c17, 26, 17);
    memcpy(d + c17 * 512u + 32, "..         ", 11);
    d[c17 * 512u + 32 + 11] = 0x10;
    return c17;
}

/*
 * BUG-023, second review: in each of the first two entries of a
 * subdirectory, a free entry (0xE5), a long-name entry (0x0F), a volume
 * label (0x08) and «.» or «..» with the label bit (0x18) are one finding
 * each. The controls: 0xE5 and a long name after «..», and 0xE5, a long
 * name and a valid label in the root, are no finding.
 */
static void dot_entry_kinds(void)
{
    uint32_t i;

    for (i = 0; i < 2; i++) {
        uint64_t c17;
        uint8_t *e;

        c17 = put_subdirectory();
        e = d + c17 * 512u + i * 32u;
        e[0] = 0xE5;
        SOLO(COMP_ENTRADA, 1);
        c17 = put_subdirectory();
        e = d + c17 * 512u + i * 32u;
        memcpy(e, "AB\0C\0D\0E\0F", 11);
        e[11] = 0x0F;
        SOLO(COMP_ENTRADA, 1);
        c17 = put_subdirectory();
        e = d + c17 * 512u + i * 32u;
        memcpy(e, "ETIQUETA   ", 11);
        e[11] = 0x08;
        p16(c17, i * 32u + 26u, 0);
        SOLO(COMP_ENTRADA, 1);
        c17 = put_subdirectory();
        d[c17 * 512u + i * 32u + 11] = 0x18;
        SOLO(COMP_ENTRADA, 1);
    }
    /* Controls: 0xE5 and a long name after «..». */
    {
        uint64_t c17 = put_subdirectory();

        memcpy(d + c17 * 512u + 64, "\xe5" "OLD    TXT", 11);
        d[c17 * 512u + 64 + 11] = 0x20;
        memcpy(d + c17 * 512u + 96, "AB\0C\0D\0E\0F", 11);
        d[c17 * 512u + 96 + 11] = 0x0F;
        SOLO(COMP_ENTRADA, 0);
        CHECK_EQ(inf.directorios, 1);
    }
    /* Controls: 0xE5, a long name and a valid label in the root. */
    reiniciar();
    memcpy(ent(4, 0), "\xe5" "OLD    TXT", 11);
    *ent(4, 11) = 0x20;
    memcpy(ent(5, 0), "AB\0C\0D\0E\0F", 11);
    *ent(5, 11) = 0x0F;
    memcpy(ent(6, 0), "ETIQUETA   ", 11);
    *ent(6, 11) = 0x08;
    SOLO(COMP_ENTRADA, 0);
}

int main(void)
{
    cargar();
    consistente();
    bpb();
    tablas();
    cadenas();
    entradas();
    subdirectorio();
    subdirectory_without_dots();
    dot_entry_kinds();
    printf("comprobador: %d comprobaciones, %d fallas\n", prueba_checks, prueba_fallas);
    free(plantilla);
    free(d);
    return prueba_fallas == 0 ? 0 : 1;
}
