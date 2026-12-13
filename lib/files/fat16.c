/*
 * PFS of a FAT16 volume, read-only and without a cache (Spec H9, «H9b», R2).
 * See fat16.h. «p. N» is a page of misc/fatspec.pdf, cited in the rows of
 * docs/fuentes.md that fat16.h names.
 */

#include "fat16.h"

/* Directory entry of 32 bytes (p. 23). */
#define DIR_ENTRADA 32u
#define DIR_ATTR 11u
#define DIR_FSTCLUSLO 26u
#define DIR_FILESIZE 28u
#define ATTR_VOLUME_ID 0x08u
#define ATTR_DIRECTORY 0x10u
#define ATTR_LONG_NAME 0x0Fu        /* p. 26 */
#define ATTR_LONG_NAME_MASK 0x3Fu   /* p. 26 */
#define DIR_LIBRE 0xE5u             /* p. 23 */
#define DIR_KANJI 0x05u             /* p. 23: the real first byte is 0xE5 */

/* FAT16 entries (p. 17 and 18). */
#define FAT16_FIN 0xFFF8u           /* this and above: end of the chain */

/* Limits of the type rule (p. 15). */
#define CLUSTERS_FAT12 4085u
#define CLUSTERS_FAT32 65525u

/* The short name of «EA DATA. SF» in the directory (fuentes.md, «EA DATA. SF»). */
static const char ea_data_sf[11] = {'E', 'A', ' ', 'D', 'A', 'T', 'A', ' ', ' ', 'S', 'F'};

static const struct files_capacidades capacidades_fat16 = {
    .solo_lectura = 1,                   /* Spec H9, «H9b»: read-only scope */
    .conservacion = FILES_CONSERVA_ESCRITO,
    .comparacion = FILES_COMPARA_ASCII,  /* observed, H9b R1, case 2 */
    .nombre_max = 12u,                   /* 8 + «.» + 3 (p. 24); a longer name is NAME_RANGE */
    .tam_max = UINT32_MAX,               /* DIR_FileSize has 32 bits (p. 23) */
};

static uint32_t le16(const uint8_t *p)
{
    return (uint32_t)p[0] | (uint32_t)p[1] << 8;
}

static uint32_t le32(const uint8_t *p)
{
    return le16(p) | le16(p + 2) << 16;
}

/* One sector of the volume into buf. A result other than BLQ_OK is kept for
 * COM2 and becomes OS_IO_ERROR (D-332, 3), whatever its kind. */
static enum os_status leer_sector(struct files_fat16 *f, uint32_t lba, uint8_t *buf)
{
    if (f->vista->leer(f->vista->ctx, lba, 1, buf, &f->diag) == BLQ_OK)
        return OS_OK;
    f->fallas++;
    return OS_IO_ERROR;
}

/* --- Mount (p. 9 to 15) ---------------------------------------------------------- */

static int potencia_de_2(uint32_t v)
{
    return v != 0 && (v & (v - 1)) == 0;
}

enum fat16_montaje files_fat16_montar(struct files_fat16 *f, const struct blq_dispositivo *vista,
                                      struct blq_diagnostico *diag)
{
    const uint8_t *b = f->sector;
    struct blq_info info;
    uint32_t i, por_sector, sec_clus, resv, nfats, raiz, tot16, tot32, total, fatsz16, fatsz, raiz_sec;
    uint64_t ocupado;

    f->vista = vista;
    f->fallas = 0;
    for (i = 0; i < FAT16_RAIZ_MAX; i++)
        f->ent[i].visto = 0;
    if (vista->leer(vista->ctx, 0, 1, f->sector, diag) != BLQ_OK)
        return FAT16_ERROR_DISPOSITIVO;
    if (b[510] != 0x55 || b[511] != 0xAA)
        return FAT16_FIRMA;
    if (!((b[0] == 0xEB && b[2] == 0x90) || b[0] == 0xE9))
        return FAT16_SALTO;
    por_sector = le16(b + 11);
    sec_clus = b[13];
    resv = le16(b + 14);
    nfats = b[16];
    raiz = le16(b + 17);
    tot16 = le16(b + 19);
    fatsz16 = le16(b + 22);
    tot32 = le32(b + 32);
    if (por_sector != BLQ_SECTOR)
        return FAT16_BYTES_SECTOR;
    if (!potencia_de_2(sec_clus))   /* 1 to 128: a byte that is a power of 2 */
        return FAT16_SEC_POR_CLUSTER;
    if (resv == 0)
        return FAT16_RESERVADOS;
    if (nfats == 0)
        return FAT16_NUM_FATS;
    total = tot16 != 0 ? tot16 : tot32;   /* p. 14 */
    if (total == 0)
        return FAT16_TOTAL;
    vista->info(vista->ctx, &info);
    if (total > info.sectores)
        return FAT16_TOTAL_FUERA;
    /* BPB_FATSz32 is at offset 36 only on FAT32 (p. 12); it is read only when
     * BPB_FATSz16 is 0, to apply the type rule as the specification does. */
    fatsz = fatsz16 != 0 ? fatsz16 : le32(b + 36);
    if (fatsz == 0)
        return FAT16_TAM_FAT;
    raiz_sec = (raiz * DIR_ENTRADA + BLQ_SECTOR - 1) / BLQ_SECTOR;   /* RootDirSectors, p. 13 */
    ocupado = (uint64_t)resv + (uint64_t)nfats * fatsz + raiz_sec;
    if (ocupado >= total)
        return FAT16_REGIONES;
    f->clusters = (uint32_t)((total - ocupado) / sec_clus);   /* CountofClusters, p. 14 and 15 */
    if (f->clusters < CLUSTERS_FAT12)
        return FAT16_ES_FAT12;
    if (f->clusters >= CLUSTERS_FAT32)
        return FAT16_ES_FAT32;
    /* From here on, the checks of a FAT16 volume: the type rule comes first,
     * so that a FAT32 BPB (BPB_RootEntCnt 0, its root in the data region)
     * is refused as FAT32 and not as a bad root (BUG-019). RootDirSectors
     * above takes BPB_RootEntCnt as it is. */
    if (raiz == 0 || (raiz * DIR_ENTRADA) % BLQ_SECTOR != 0)
        return FAT16_RAIZ;
    if (raiz > FAT16_RAIZ_MAX)
        return FAT16_RAIZ_GRANDE;
    if (fatsz16 == 0)
        return FAT16_FATSZ16;
    /* Every cluster up to CountofClusters + 1 has its entry in the FAT (p. 15). */
    if ((uint64_t)fatsz16 * (BLQ_SECTOR / 2u) < (uint64_t)f->clusters + 2u)
        return FAT16_FAT_CORTA;
    f->sec_por_cluster = sec_clus;
    f->reservados = resv;
    f->raiz_entradas = raiz;
    f->raiz_inicio = resv + nfats * fatsz16;   /* FirstRootDirSecNum, p. 22 */
    f->raiz_sectores = raiz_sec;
    f->datos_inicio = (uint32_t)ocupado;      /* FirstDataSector, p. 14 */
    f->total = total;
    return FAT16_OK;
}

/* --- Names (p. 24, 29 and 30; H9b R1) --------------------------------------------- */

/* Bytes that are not legal in a short name (p. 24), besides those below 0x20. */
static int ilegal(uint8_t c)
{
    static const char lista[] = "\"*+,./:;<=>?[\\]|";
    uint32_t i;

    if (c < 0x20)
        return 1;
    for (i = 0; lista[i] != 0; i++) {
        if (c == (uint8_t)lista[i])
            return 1;
    }
    return 0;
}

/*
 * The name n as the 11 bytes of DIR_Name (p. 24): a main part of 1 to 8
 * bytes and an optional extension of 1 to 3 after the only dot, each padded
 * with 0x20. OS_INVALID_ARGUMENT for an illegal byte (p. 24), a first byte
 * 0x20 (p. 24), more than one dot, or an empty main part or extension;
 * OS_NAME_RANGE for a main part over 8 or an extension over 3 (observed: H9b
 * R1, case 3, gives 206). Case is kept: the comparison ignores it.
 */
static enum os_status nombre_corto(const char *n, uint32_t largo, char corto[11])
{
    uint32_t i, punto = largo, base, ext;

    for (i = 0; i < largo; i++) {
        if ((uint8_t)n[i] == '.') {
            if (punto != largo)
                return OS_INVALID_ARGUMENT;
            punto = i;
        } else if (ilegal((uint8_t)n[i])) {
            return OS_INVALID_ARGUMENT;
        }
    }
    base = punto;
    ext = punto == largo ? 0 : largo - punto - 1;
    if (base == 0 || (punto != largo && ext == 0) || n[0] == ' ')
        return OS_INVALID_ARGUMENT;
    if (base > 8 || ext > 3)
        return OS_NAME_RANGE;
    for (i = 0; i < 11; i++)
        corto[i] = ' ';
    for (i = 0; i < base; i++)
        corto[i] = n[i];
    for (i = 0; i < ext; i++)
        corto[8 + i] = n[punto + 1 + i];
    if ((uint8_t)corto[0] == DIR_LIBRE)
        corto[0] = (char)DIR_KANJI;   /* p. 23 */
    return OS_OK;
}

/* --- Interface -------------------------------------------------------------------- */

/*
 * The root directory, one sector at a time (p. 22 and 23). Skipped: free
 * entries (0xE5), long-name entries (p. 33, guideline 3, checked first),
 * volume labels and directories (p. 33, guideline 4; D-318, root only) and
 * invalid entries (both bits). The first entry with 0 in byte 0 ends it.
 */
static enum os_status buscar(void *ctx, const char *n, uint32_t largo, uint32_t *id)
{
    struct files_fat16 *f = ctx;
    char corto[11];
    uint32_t s, k, e;
    enum os_status st = nombre_corto(n, largo, corto);

    if (st != OS_OK)
        return st;
    for (s = 0, e = 0; s < f->raiz_sectores; s++) {
        if ((st = leer_sector(f, f->raiz_inicio + s, f->sector)) != OS_OK)
            return st;
        for (k = 0; k < BLQ_SECTOR / DIR_ENTRADA && e < f->raiz_entradas; k++, e++) {
            const uint8_t *d = f->sector + k * DIR_ENTRADA;
            uint32_t clus, tam;

            if (d[0] == 0)
                return OS_NOT_FOUND;
            if (d[0] == DIR_LIBRE || (d[DIR_ATTR] & ATTR_LONG_NAME_MASK) == ATTR_LONG_NAME ||
                (d[DIR_ATTR] & (ATTR_DIRECTORY | ATTR_VOLUME_ID)) != 0)
                continue;
            if (!files_nombres_iguales(FILES_COMPARA_ASCII, (const char *)d, 11, corto, 11))
                continue;
            /* «EA DATA. SF» is answered BUSY, unread and uninterpreted (D-330;
             * D-332, precision of 12 December 2026; observed: H9b R1, case 4). */
            if (files_nombres_iguales(FILES_COMPARA_EXACTA, (const char *)d, 11, ea_data_sf, 11))
                return OS_BUSY;
            clus = le16(d + DIR_FSTCLUSLO);   /* word 0x14 is never read (D-330) */
            tam = le32(d + DIR_FILESIZE);
            /* A file with data starts at a valid cluster (p. 15 and 17), and
             * its size fits in the clusters of the volume. */
            if (tam != 0 && (clus < 2 || clus > f->clusters + 1 ||
                             (uint64_t)tam > (uint64_t)f->clusters * f->sec_por_cluster * BLQ_SECTOR))
                return OS_CORRUPT;
            f->ent[e].tam = tam;
            f->ent[e].primero = (uint16_t)clus;
            f->ent[e].visto = 1;
            *id = e;
            return OS_OK;
        }
    }
    return OS_NOT_FOUND;
}

static uint64_t tam(void *ctx, uint32_t id)
{
    const struct files_fat16 *f = ctx;

    return id < FAT16_RAIZ_MAX && f->ent[id].visto ? f->ent[id].tam : 0;
}

/* The FAT1 entry of cluster c (p. 15 and 16), through the sector of the
 * request in progress (*cargado: the sector in sector_fat, or 0). */
static enum os_status entrada_fat(struct files_fat16 *f, uint32_t c, uint32_t *cargado, uint32_t *v)
{
    uint32_t lba = f->reservados + (c * 2u) / BLQ_SECTOR;
    enum os_status st;

    if (*cargado != lba) {
        if ((st = leer_sector(f, lba, f->sector_fat)) != OS_OK)
            return st;
        *cargado = lba;
    }
    *v = le16(f->sector_fat + (c * 2u) % BLQ_SECTOR);
    return OS_OK;
}

/*
 * Follows the chain of the file in FAT1 from its first cluster to the end
 * mark, and copies the bytes [pos, pos + n) of the clusters it passes
 * (p. 13 to 18). Every cluster number must be 2 to CountofClusters + 1
 * (p. 15): 0, 1, 0xFFF7 (bad, p. 18) and any number past the volume are
 * CORRUPT. The chain is bounded by CountofClusters, so a loop is CORRUPT;
 * a chain that ends before the size of the file is CORRUPT. The whole chain
 * is followed on every request, so that a loop is found whatever pos is.
 */
static enum os_status leer(void *ctx, uint32_t id, uint64_t pos, uint8_t *buf, uint32_t n)
{
    struct files_fat16 *f = ctx;
    uint32_t bytes_clus = f->sec_por_cluster * BLQ_SECTOR, c, sig, k = 0, cargado = 0, necesarios;
    uint64_t fin = pos + n;
    enum os_status st;

    if (n == 0)
        return OS_OK;
    if (id >= FAT16_RAIZ_MAX || !f->ent[id].visto || fin > f->ent[id].tam)
        return OS_INTERNAL;   /* not reached: the LFS asks within the size of an id of buscar */
    necesarios = (uint32_t)(((uint64_t)f->ent[id].tam + bytes_clus - 1) / bytes_clus);
    c = f->ent[id].primero;
    for (;;) {
        uint64_t ini = (uint64_t)k * bytes_clus, desde, hasta;

        if (c < 2 || c > f->clusters + 1)
            return OS_CORRUPT;
        desde = pos > ini ? pos : ini;
        hasta = fin < ini + bytes_clus ? fin : ini + bytes_clus;
        while (desde < hasta) {
            uint32_t s = (uint32_t)((desde - ini) / BLQ_SECTOR), en = (uint32_t)((desde - ini) % BLQ_SECTOR), m;

            if ((st = leer_sector(f, f->datos_inicio + (c - 2u) * f->sec_por_cluster + s, f->sector)) != OS_OK)
                return st;
            m = BLQ_SECTOR - en;
            if (m > hasta - desde)
                m = (uint32_t)(hasta - desde);
            for (uint32_t i = 0; i < m; i++)
                buf[desde - pos + i] = f->sector[en + i];
            desde += m;
        }
        if ((st = entrada_fat(f, c, &cargado, &sig)) != OS_OK)
            return st;
        k++;
        if (sig >= FAT16_FIN)
            break;
        if (k >= f->clusters)
            return OS_CORRUPT;   /* one more cluster than the volume has */
        c = sig;
    }
    return k < necesarios ? OS_CORRUPT : OS_OK;
}

static uint64_t libre(void *ctx)
{
    (void)ctx;
    return 0;   /* read-only: nothing is written (Spec H9, «H9b») */
}

void files_fat16_pfs(struct files_fat16 *f, struct files_pfs *pfs)
{
    pfs->cap = &capacidades_fat16;
    pfs->ctx = f;
    pfs->buscar = buscar;
    pfs->crear = 0;
    pfs->quitar = 0;
    pfs->tam = tam;
    pfs->leer = leer;
    pfs->crecer = 0;
    pfs->truncar = 0;
    pfs->escribir = 0;
    pfs->libre = libre;
}
