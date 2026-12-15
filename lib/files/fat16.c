/*
 * PFS of a FAT16 volume, without a cache (Spec H9, «H9b», R2; writing since
 * «H9c», R2). See fat16.h. «p. N» is a page of misc/fatspec.pdf, cited in the rows of
 * docs/fuentes.md that fat16.h names.
 */

#include "fat16.h"

/* Directory entry of 32 bytes (p. 23). */
#define DIR_ENTRADA 32u
#define DIR_ATTR 11u
#define DIR_WRTTIME 22u
#define DIR_WRTDATE 24u
#define DIR_FSTCLUSLO 26u
#define DIR_FILESIZE 28u
#define DIR_POR_SECTOR (BLQ_SECTOR / DIR_ENTRADA)
#define ATTR_ARCHIVE 0x20u
#define ATTR_VOLUME_ID 0x08u
#define ATTR_DIRECTORY 0x10u
#define ATTR_LONG_NAME 0x0Fu        /* p. 26 */
#define ATTR_LONG_NAME_MASK 0x3Fu   /* p. 26 */
#define DIR_LIBRE 0xE5u             /* p. 23 */
#define DIR_KANJI 0x05u             /* p. 23: the real first byte is 0xE5 */

/* FAT16 entries (p. 17 and 18). */
#define FAT16_FIN 0xFFF8u           /* this and above: end of the chain */
#define FAT16_FIN_ESCRITO 0xFFFFu   /* the end mark written (observed: every chain of the template and of H9c R1) */
#define FAT16_LIBRE 0u              /* p. 18 */

/* Date and time of new and rewritten entries (D-325, precision of 9
 * December 2026; D-334, 8): 1 January 1980, 00:00:00. */
#define FECHA_D325 0x0021u
#define HORA_D325 0x0000u

/* Limits of the type rule (p. 15). */
#define CLUSTERS_FAT12 4085u
#define CLUSTERS_FAT32 65525u

/* The short name of «EA DATA. SF» in the directory (fuentes.md, «EA DATA. SF»). */
static const char ea_data_sf[11] = {'E', 'A', ' ', 'D', 'A', 'T', 'A', ' ', ' ', 'S', 'F'};

/* The two modes (D-334, 12). nombre_max is the longest name of the LFS:
 * the PFS itself answers NAME_RANGE for a name outside 8.3, after the
 * illegal bytes and the dots (D-334, 2; observed: H9c R1, a name of 16
 * characters with an illegal byte gives 123, not 206). */
static const struct files_capacidades capacidades_lectura = {
    .solo_lectura = 1,
    .conservacion = FILES_CONSERVA_MAYUSCULAS,   /* observed, H9c R1, case b */
    .comparacion = FILES_COMPARA_ASCII,          /* observed, H9b R1, case 2 */
    .nombre_max = 255u,
    .tam_max = UINT32_MAX,                       /* DIR_FileSize has 32 bits (p. 23) */
};

static const struct files_capacidades capacidades_escritura = {
    .solo_lectura = 0,
    .conservacion = FILES_CONSERVA_MAYUSCULAS,
    .comparacion = FILES_COMPARA_ASCII,
    .nombre_max = 255u,
    .tam_max = UINT32_MAX,
};

static uint32_t le16(const uint8_t *p)
{
    return (uint32_t)p[0] | (uint32_t)p[1] << 8;
}

static uint32_t le32(const uint8_t *p)
{
    return le16(p) | le16(p + 2) << 16;
}

static void poner16(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)v;
    p[1] = (uint8_t)(v >> 8);
}

static void poner32(uint8_t *p, uint32_t v)
{
    poner16(p, v);
    poner16(p + 2, v >> 16);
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
    f->fat_sectores = fatsz16;
    f->num_fats = nfats;
    f->modo = FAT16_MODO_LECTURA;
    return FAT16_OK;
}

/* One sector of buf onto the volume, through the durable escribir of the
 * view (D-323): BLQ_OK only once it is on the medium. A result other than
 * BLQ_OK is kept for COM2 and becomes OS_IO_ERROR (D-332, 3). */
static enum os_status escribir_sector(struct files_fat16 *f, uint32_t lba, const uint8_t *buf)
{
    if (f->vista->escribir(f->vista->ctx, lba, 1, buf, &f->diag) == BLQ_OK)
        return OS_OK;
    f->fallas++;
    return OS_IO_ERROR;
}

/* --- Names (p. 24, 29 and 30; H9b R1; H9c R1, D-334) ------------------------------- */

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
 * with 0x20. One final dot is dropped first (D-334, 3; observed: H9c R1,
 * «VACIA.» is created as «VACIA»). OS_INVALID_NAME for an illegal byte
 * (p. 24), a first byte 0x20 (p. 24), more than one dot, or an empty main
 * part or extension (D-334, 2; observed: H9c R1, case f); these come before
 * the length (observed: a name of 16 characters with an illegal byte gives
 * 123). OS_NAME_RANGE for a main part over 8 or an extension over 3
 * (observed: H9b R1, case 3, gives 206). Case is kept: the comparison
 * ignores it.
 */
static enum os_status nombre_corto(const char *n, uint32_t largo, char corto[11])
{
    uint32_t i, punto, base, ext;

    if (largo > 0 && n[largo - 1] == '.')
        largo--;
    punto = largo;
    for (i = 0; i < largo; i++) {
        if ((uint8_t)n[i] == '.') {
            if (punto != largo)
                return OS_INVALID_NAME;
            punto = i;
        } else if (ilegal((uint8_t)n[i])) {
            return OS_INVALID_NAME;
        }
    }
    base = punto;
    ext = punto == largo ? 0 : largo - punto - 1;
    if (base == 0 || (punto != largo && ext == 0) || n[0] == ' ')
        return OS_INVALID_NAME;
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

/* --- Interface: lookup and read -------------------------------------------------- */

/* Sector of the root directory that holds entry e, and the offset of e in it. */
static uint32_t sector_de_entrada(const struct files_fat16 *f, uint32_t e)
{
    return f->raiz_inicio + e / DIR_POR_SECTOR;
}

static uint32_t desplazamiento_de_entrada(uint32_t e)
{
    return (e % DIR_POR_SECTOR) * DIR_ENTRADA;
}

/*
 * The root directory, one sector at a time (p. 22 and 23). Skipped: free
 * entries (0xE5), long-name entries (p. 33, guideline 3, checked first),
 * volume labels (p. 33, guideline 4) and invalid entries (both bits). A
 * directory with the name gives ACCESS_DENIED (D-334, 5; observed: H9c R1,
 * case f); subdirectories are not entered (D-318). The first entry with 0
 * in byte 0 ends it.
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
        for (k = 0; k < DIR_POR_SECTOR && e < f->raiz_entradas; k++, e++) {
            const uint8_t *d = f->sector + k * DIR_ENTRADA;
            uint32_t clus, tam;

            if (d[0] == 0)
                return OS_NOT_FOUND;
            if (d[0] == DIR_LIBRE || (d[DIR_ATTR] & ATTR_LONG_NAME_MASK) == ATTR_LONG_NAME ||
                (d[DIR_ATTR] & ATTR_VOLUME_ID) != 0)
                continue;
            if (!files_nombres_iguales(FILES_COMPARA_ASCII, (const char *)d, 11, corto, 11))
                continue;
            if ((d[DIR_ATTR] & ATTR_DIRECTORY) != 0)
                return OS_ACCESS_DENIED;   /* never a file with the name of a directory */
            /* «EA DATA. SF» is answered BUSY, unread and uninterpreted (D-330;
             * D-332, precision of 12 December 2026; observed: H9b R1, case 4). */
            if (files_nombres_iguales(FILES_COMPARA_EXACTA, (const char *)d, 11, ea_data_sf, 11))
                return OS_BUSY;
            clus = le16(d + DIR_FSTCLUSLO);   /* word 0x14 is never read here (D-330) */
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

/* --- Writing: the FAT copies (D-333, 1 and 2) --------------------------------------- */

static uint32_t bytes_por_cluster(const struct files_fat16 *f)
{
    return f->sec_por_cluster * BLQ_SECTOR;
}

static uint32_t clusters_para(const struct files_fat16 *f, uint64_t tam)
{
    return (uint32_t)((tam + bytes_por_cluster(f) - 1) / bytes_por_cluster(f));
}

/* LBA of the sector of FAT copy `copia` (0 is FAT1) that holds the entry of c. */
static uint32_t lba_fat(const struct files_fat16 *f, uint32_t copia, uint32_t c)
{
    return f->reservados + copia * f->fat_sectores + (c * 2u) / BLQ_SECTOR;
}

/* Writes the sector of b if it changed. */
static enum os_status fat_vaciar(struct files_fat16 *f, struct fat16_sector_fat *b)
{
    enum os_status st;

    if (!b->sucio)
        return OS_OK;
    if ((st = escribir_sector(f, b->lba, b->d)) != OS_OK)
        return st;
    b->sucio = 0;
    return OS_OK;
}

/* Brings the sector lba into b, writing first the one it held if it changed. */
static enum os_status fat_cargar(struct files_fat16 *f, struct fat16_sector_fat *b, uint32_t lba)
{
    enum os_status st;

    if (b->lba == lba)
        return OS_OK;
    if ((st = fat_vaciar(f, b)) != OS_OK)
        return st;
    b->lba = 0;
    if ((st = leer_sector(f, lba, b->d)) != OS_OK)
        return st;
    b->lba = lba;
    return OS_OK;
}

static void fat_soltar(struct fat16_sector_fat *b)
{
    b->lba = 0;
    b->sucio = 0;
}

/* The entry of c in FAT copy `copia`, through b. */
static enum os_status fat_leer(struct files_fat16 *f, struct fat16_sector_fat *b, uint32_t copia, uint32_t c,
                               uint32_t *v)
{
    enum os_status st = fat_cargar(f, b, lba_fat(f, copia, c));

    if (st == OS_OK)
        *v = le16(b->d + (c * 2u) % BLQ_SECTOR);
    return st;
}

/* Sets the entry of c in FAT copy `copia` to v, through b. */
static enum os_status fat_poner(struct files_fat16 *f, struct fat16_sector_fat *b, uint32_t copia, uint32_t c,
                                uint32_t v)
{
    enum os_status st = fat_cargar(f, b, lba_fat(f, copia, c));

    if (st == OS_OK) {
        poner16(b->d + (c * 2u) % BLQ_SECTOR, v);
        b->sucio = 1;
    }
    return st;
}

/* The entry of c in FAT1 (through fat_a), after checking that every other
 * copy holds the same value (through fat_b): CORRUPT otherwise. */
static enum os_status entrada_comun(struct files_fat16 *f, uint32_t c, uint32_t *v)
{
    uint32_t j, w;
    enum os_status st = fat_leer(f, &f->fat_a, 0, c, v);

    for (j = 1; st == OS_OK && j < f->num_fats; j++) {
        if ((st = fat_leer(f, &f->fat_b, j, c, &w)) == OS_OK && w != *v)
            st = OS_CORRUPT;
    }
    return st;
}

/*
 * The whole chain of the file id, in every FAT copy, before anything is
 * written (D-334, 13): a size of 0 has first cluster 0 (p. 17); otherwise
 * exactly the clusters the size needs, each 2 to CountofClusters + 1, the
 * last one with an end mark (p. 15 to 18), the same in every copy. *ultimo
 * is the last cluster (0 for none) and *k the number of clusters. A chain
 * longer than the size, which reading tolerates, is CORRUPT for writing:
 * writing produces chains that match the size (Spec H9, «H9c», «Model»).
 */
static enum os_status cadena_exacta(struct files_fat16 *f, uint32_t id, uint32_t *ultimo, uint32_t *k)
{
    uint32_t c = f->ent[id].primero, necesarios = clusters_para(f, f->ent[id].tam), v = 0, i;
    enum os_status st;

    *ultimo = 0;
    *k = 0;
    if (necesarios == 0)
        return c == 0 ? OS_OK : OS_CORRUPT;
    for (i = 0; i < necesarios; i++) {
        if (c < 2 || c > f->clusters + 1)
            return OS_CORRUPT;
        if ((st = entrada_comun(f, c, &v)) != OS_OK)
            return st;
        if ((i + 1 < necesarios) == (v >= FAT16_FIN))
            return OS_CORRUPT;   /* an end mark too early, or none at the last cluster */
        *ultimo = c;
        c = v;
    }
    *k = necesarios;
    return OS_OK;
}

/*
 * The first free cluster from c on (first fit, D-333, 2), in *libre; 0 if
 * none is left. A cluster free in FAT1 must be free in every copy: CORRUPT
 * otherwise, before anything is written.
 */
static enum os_status siguiente_libre(struct files_fat16 *f, uint32_t c, uint32_t *libre)
{
    uint32_t v = 0;
    enum os_status st;

    for (*libre = 0; c <= f->clusters + 1; c++) {
        if ((st = fat_leer(f, &f->fat_a, 0, c, &v)) != OS_OK)
            return st;
        if (v != FAT16_LIBRE)
            continue;
        if ((st = entrada_comun(f, c, &v)) != OS_OK)
            return st;
        *libre = c;
        return OS_OK;
    }
    return OS_OK;
}

/* Frees the chain of k clusters from c in FAT copy `copia` (p. 18). */
static enum os_status liberar_cadena(struct files_fat16 *f, uint32_t copia, uint32_t c, uint32_t k)
{
    uint32_t sig = 0;
    enum os_status st;

    while (k-- > 0) {
        if ((st = fat_leer(f, &f->fat_a, copia, c, &sig)) != OS_OK)
            return st;
        if ((st = fat_poner(f, &f->fat_a, copia, c, FAT16_LIBRE)) != OS_OK)
            return st;
        c = sig;
    }
    return fat_vaciar(f, &f->fat_a);
}

/* --- Writing: data and the directory entry -------------------------------------------- */

static uint32_t lba_cluster(const struct files_fat16 *f, uint32_t c)
{
    return f->datos_inicio + (c - 2u) * f->sec_por_cluster;
}

/* Writes zeros into the sectors of cluster c from byte desde of it to its end. */
static enum os_status ceros_en_cluster(struct files_fat16 *f, uint32_t c, uint32_t desde)
{
    uint32_t s = desde / BLQ_SECTOR, i;
    enum os_status st;

    if (desde % BLQ_SECTOR != 0) {
        if ((st = leer_sector(f, lba_cluster(f, c) + s, f->sector)) != OS_OK)
            return st;
        for (i = desde % BLQ_SECTOR; i < BLQ_SECTOR; i++)
            f->sector[i] = 0;
        if ((st = escribir_sector(f, lba_cluster(f, c) + s, f->sector)) != OS_OK)
            return st;
        s++;
    }
    for (i = 0; i < BLQ_SECTOR; i++)
        f->sector[i] = 0;
    for (; s < f->sec_por_cluster; s++) {
        if ((st = escribir_sector(f, lba_cluster(f, c) + s, f->sector)) != OS_OK)
            return st;
    }
    return OS_OK;
}

/*
 * Rewrites the directory entry of id with first cluster primero and size
 * tam, and the date and time of D-325 in the write fields (D-334, 8); every
 * other field, word 0x14 among them, keeps its bytes (D-330, D-333, 3).
 */
static enum os_status reescribir_entrada(struct files_fat16 *f, uint32_t id, uint32_t primero, uint32_t tam)
{
    uint32_t lba = sector_de_entrada(f, id);
    uint8_t *d = f->sector + desplazamiento_de_entrada(id);
    enum os_status st;

    if ((st = leer_sector(f, lba, f->sector)) != OS_OK)
        return st;
    poner16(d + DIR_WRTTIME, HORA_D325);
    poner16(d + DIR_WRTDATE, FECHA_D325);
    poner16(d + DIR_FSTCLUSLO, primero);
    poner32(d + DIR_FILESIZE, tam);
    if ((st = escribir_sector(f, lba, f->sector)) != OS_OK)
        return st;
    f->ent[id].primero = (uint16_t)primero;
    f->ent[id].tam = tam;
    return OS_OK;
}

/* --- Interface: writing (D-333; D-334) ------------------------------------------------- */

static int id_valido(const struct files_fat16 *f, uint32_t id)
{
    return id < FAT16_RAIZ_MAX && id < f->raiz_entradas && f->ent[id].visto;
}

/*
 * Writes 0 into byte 0 of root entry e, the end of the directory (p. 23):
 * the entries after it stay free (BUG-021).
 */
static enum os_status write_end_mark(struct files_fat16 *f, uint32_t e)
{
    uint32_t lba = sector_de_entrada(f, e);
    enum os_status st;

    if ((st = leer_sector(f, lba, f->sector)) != OS_OK)
        return st;
    f->sector[desplazamiento_de_entrada(e)] = 0;
    return escribir_sector(f, lba, f->sector);
}

/*
 * A new empty file (D-333, 3; D-334, 8): the first free entry of the root
 * (0xE5 or the end, p. 23), the name in ASCII upper case (observed: H9c R1,
 * case b), attribute 0x20, byte 0x0C 0, creation and access fields 0, word
 * 0x14 0, the date and time of D-325, first cluster 0 and size 0 (p. 17).
 * DIRECTORY_FULL without a free entry (D-334, 9). Only the directory is
 * written. If the entry taken is the end of the directory and not the last
 * entry of the root, the next entry becomes the end first, in its own write,
 * so that a residual entry after the end stays free; a failure between the
 * two writes leaves the directory as it was (BUG-021).
 */
static enum os_status crear(void *ctx, const char *n, uint32_t largo, uint32_t *id)
{
    struct files_fat16 *f = ctx;
    char corto[11];
    uint32_t s, k, e, i;
    enum os_status st = nombre_corto(n, largo, corto);

    if (st != OS_OK)
        return st;
    for (i = 0; i < 11; i++) {
        if (corto[i] >= 'a' && corto[i] <= 'z')
            corto[i] = (char)(corto[i] - 'a' + 'A');
    }
    for (s = 0, e = 0; s < f->raiz_sectores; s++) {
        if ((st = leer_sector(f, f->raiz_inicio + s, f->sector)) != OS_OK)
            return st;
        for (k = 0; k < DIR_POR_SECTOR && e < f->raiz_entradas; k++, e++) {
            uint8_t *d = f->sector + k * DIR_ENTRADA;

            if (d[0] != 0 && d[0] != DIR_LIBRE)
                continue;
            if (d[0] == 0 && e + 1 < f->raiz_entradas) {
                if ((st = write_end_mark(f, e + 1)) != OS_OK)
                    return st;
                if ((st = leer_sector(f, f->raiz_inicio + s, f->sector)) != OS_OK)
                    return st;
            }
            for (i = 0; i < DIR_ENTRADA; i++)
                d[i] = 0;
            for (i = 0; i < 11; i++)
                d[i] = (uint8_t)corto[i];
            d[DIR_ATTR] = ATTR_ARCHIVE;
            poner16(d + DIR_WRTTIME, HORA_D325);
            poner16(d + DIR_WRTDATE, FECHA_D325);
            if ((st = escribir_sector(f, f->raiz_inicio + s, f->sector)) != OS_OK)
                return st;
            f->ent[e].tam = 0;
            f->ent[e].primero = 0;
            f->ent[e].visto = 1;
            *id = e;
            return OS_OK;
        }
    }
    return OS_DIRECTORY_FULL;
}

/*
 * Grows the file id to nuevo bytes (D-333, 1 and 2; D-334, 7, 14 and 15). After
 * the checks, and only if every cluster it needs is free, in this order:
 * zeros from the old size to the end of its last cluster and in every new
 * cluster; the new chain in FAT1, then its link from the old last cluster;
 * the same entries in every other FAT; the directory entry. NO_MEMORY,
 * with nothing written, if the clusters are not there.
 */
static enum os_status crecer(void *ctx, uint32_t id, uint64_t nuevo)
{
    struct files_fat16 *f = ctx;
    uint32_t ultimo = 0, k = 0, m, i, j, c, primero_nuevo = 0, prev, v = 0;
    enum os_status st;

    if (!id_valido(f, id))
        return OS_INTERNAL;   /* not reached: the LFS passes an id of buscar or crear */
    if (nuevo <= f->ent[id].tam)
        return OS_OK;
    if (nuevo > UINT32_MAX)
        return OS_NO_MEMORY;   /* DIR_FileSize has 32 bits (p. 23) */
    fat_soltar(&f->fat_a);
    fat_soltar(&f->fat_b);
    if ((st = cadena_exacta(f, id, &ultimo, &k)) != OS_OK)
        return st;
    m = clusters_para(f, nuevo) - k;
    /* Every new cluster is found before anything is written (D-334, 14). */
    for (i = 0, c = 2; i < m; i++, c++) {
        if ((st = siguiente_libre(f, c, &c)) != OS_OK)
            return st;
        if (c == 0)
            return OS_NO_MEMORY;
        if (i == 0)
            primero_nuevo = c;
    }
    /* Data: the rest of the old last cluster, then the new clusters. */
    if (k > 0 && f->ent[id].tam % bytes_por_cluster(f) != 0) {
        if ((st = ceros_en_cluster(f, ultimo, f->ent[id].tam % bytes_por_cluster(f))) != OS_OK)
            return st;
    }
    for (i = 0, c = primero_nuevo; i < m; i++, c++) {
        if ((st = siguiente_libre(f, c, &c)) != OS_OK)
            return st;
        if ((st = ceros_en_cluster(f, c, 0)) != OS_OK)
            return st;
    }
    /* FAT1: the new chain, then the link to it. */
    for (i = 0, c = primero_nuevo, prev = 0; i < m; i++, c++) {
        if ((st = siguiente_libre(f, c, &c)) != OS_OK)
            return st;
        if (prev != 0 && (st = fat_poner(f, &f->fat_a, 0, prev, c)) != OS_OK)
            return st;
        if ((st = fat_poner(f, &f->fat_a, 0, c, FAT16_FIN_ESCRITO)) != OS_OK)
            return st;
        prev = c;
    }
    if (m > 0 && ultimo != 0 && (st = fat_poner(f, &f->fat_a, 0, ultimo, primero_nuevo)) != OS_OK)
        return st;
    if ((st = fat_vaciar(f, &f->fat_a)) != OS_OK)
        return st;
    /* The other FATs: the same entries, read from FAT1. */
    for (j = 1; m > 0 && j < f->num_fats; j++) {
        c = ultimo != 0 ? ultimo : primero_nuevo;
        for (i = 0; i < m + (ultimo != 0); i++) {
            if ((st = fat_leer(f, &f->fat_a, 0, c, &v)) != OS_OK)
                return st;
            if ((st = fat_poner(f, &f->fat_b, j, c, v)) != OS_OK)
                return st;
            c = v;
        }
        if ((st = fat_vaciar(f, &f->fat_b)) != OS_OK)
            return st;
    }
    return reescribir_entrada(f, id, k > 0 ? f->ent[id].primero : primero_nuevo, (uint32_t)nuevo);
}

/*
 * Copies n bytes of buf into the file id at pos (pos + n <= size). The chain
 * is checked whole first (D-334, 13). Only data are written: a partial
 * sector is read, changed and written; every byte of a written sector past
 * the size of the file is written as zero (D-334, 7).
 */
static enum os_status escribir(void *ctx, uint32_t id, uint64_t pos, const uint8_t *buf, uint32_t n)
{
    struct files_fat16 *f = ctx;
    uint32_t ultimo = 0, k = 0, c, i, bc = bytes_por_cluster(f), v = 0;
    uint64_t fin = pos + n, tam_archivo, desde;
    enum os_status st;

    if (!id_valido(f, id) || fin > f->ent[id].tam)
        return OS_INTERNAL;   /* not reached: the LFS writes within the size */
    if (n == 0)
        return OS_OK;
    fat_soltar(&f->fat_a);
    fat_soltar(&f->fat_b);
    if ((st = cadena_exacta(f, id, &ultimo, &k)) != OS_OK)
        return st;
    tam_archivo = f->ent[id].tam;
    c = f->ent[id].primero;
    for (i = 0; i < pos / bc; i++) {
        if ((st = fat_leer(f, &f->fat_a, 0, c, &v)) != OS_OK)
            return st;
        c = v;
    }
    for (desde = pos; desde < fin;) {
        uint64_t ini_sector = desde - desde % BLQ_SECTOR;
        uint32_t lba = lba_cluster(f, c) + (uint32_t)((desde % bc) / BLQ_SECTOR), en = (uint32_t)(desde % BLQ_SECTOR);
        uint32_t cuantos = BLQ_SECTOR - en;

        if (cuantos > fin - desde)
            cuantos = (uint32_t)(fin - desde);
        if (cuantos < BLQ_SECTOR && (st = leer_sector(f, lba, f->sector)) != OS_OK)
            return st;
        for (i = 0; i < cuantos; i++)
            f->sector[en + i] = buf[desde - pos + i];
        for (i = 0; i < BLQ_SECTOR; i++) {
            if (ini_sector + i >= tam_archivo)
                f->sector[i] = 0;
        }
        if ((st = escribir_sector(f, lba, f->sector)) != OS_OK)
            return st;
        desde += cuantos;
        if (desde < fin && desde % bc == 0) {
            if ((st = fat_leer(f, &f->fat_a, 0, c, &v)) != OS_OK)
                return st;
            c = v;
        }
    }
    return OS_OK;
}

/* The word 0x14 of the entry of id (D-330: read only to refuse a replace). */
static enum os_status palabra_ea(struct files_fat16 *f, uint32_t id, uint32_t *v)
{
    enum os_status st = leer_sector(f, sector_de_entrada(f, id), f->sector);

    if (st == OS_OK)
        *v = le16(f->sector + desplazamiento_de_entrada(id) + 0x14u);
    return st;
}

/*
 * Frees the chain of k clusters from primero in FAT1, then in every other
 * FAT (D-334, 15). Each copy is followed in itself, so a copy left behind
 * by an earlier failure is still freed along its own chain. Called once the
 * directory entry no longer reaches the chain: a failure here leaves lost
 * clusters, never an entry whose chain reaches a free cluster.
 */
static enum os_status liberar_todo(struct files_fat16 *f, uint32_t primero, uint32_t k)
{
    uint32_t j;
    enum os_status st;

    for (j = 0; k > 0 && j < f->num_fats; j++) {
        fat_soltar(&f->fat_a);
        if ((st = liberar_cadena(f, j, primero, k)) != OS_OK)
            return st;
    }
    return OS_OK;
}

/*
 * Truncates the file id to 0 bytes, for a replace (D-334, 15): the entry
 * with first cluster 0 and size 0 first, then the chain freed in FAT1, then
 * in every other FAT. A file whose word 0x14 is not 0 is refused with
 * ACCESS_DENIED and nothing is written (D-334, 6, provisional). No request
 * of R2 truncates to a size other than 0, so no release keeps part of a
 * chain.
 */
static enum os_status truncar(void *ctx, uint32_t id)
{
    struct files_fat16 *f = ctx;
    uint32_t ultimo = 0, k = 0, ea = 0, primero;
    enum os_status st;

    if (!id_valido(f, id))
        return OS_INTERNAL;   /* not reached: the LFS passes an id of buscar */
    if ((st = palabra_ea(f, id, &ea)) != OS_OK)
        return st;
    if (ea != 0)
        return OS_ACCESS_DENIED;
    fat_soltar(&f->fat_a);
    fat_soltar(&f->fat_b);
    if ((st = cadena_exacta(f, id, &ultimo, &k)) != OS_OK)
        return st;
    primero = f->ent[id].primero;
    if ((st = reescribir_entrada(f, id, 0, 0)) != OS_OK)
        return st;
    return liberar_todo(f, primero, k);
}

/*
 * Removes the file id (the undo of crear; D-334, 15): its entry free first
 * (p. 23): 0 in every byte if the next entry ends the directory, as the
 * entry was before crear; 0xE5 in byte 0 otherwise. Then its chain freed
 * as in truncar.
 */
static enum os_status quitar(void *ctx, uint32_t id)
{
    struct files_fat16 *f = ctx;
    uint32_t ultimo = 0, k = 0, i, lba, fin = 1;
    uint8_t *d;
    enum os_status st;

    if (!id_valido(f, id))
        return OS_INTERNAL;   /* not reached: the LFS passes an id of crear */
    fat_soltar(&f->fat_a);
    fat_soltar(&f->fat_b);
    if ((st = cadena_exacta(f, id, &ultimo, &k)) != OS_OK)
        return st;
    if (id + 1 < f->raiz_entradas) {
        if ((st = leer_sector(f, sector_de_entrada(f, id + 1), f->sector)) != OS_OK)
            return st;
        fin = f->sector[desplazamiento_de_entrada(id + 1)] == 0;
    }
    lba = sector_de_entrada(f, id);
    if ((st = leer_sector(f, lba, f->sector)) != OS_OK)
        return st;
    d = f->sector + desplazamiento_de_entrada(id);
    if (fin) {
        for (i = 0; i < DIR_ENTRADA; i++)
            d[i] = 0;
    } else {
        d[0] = DIR_LIBRE;
    }
    if ((st = escribir_sector(f, lba, f->sector)) != OS_OK)
        return st;
    f->ent[id].visto = 0;
    return liberar_todo(f, f->ent[id].primero, k);
}

/* Bytes of the free clusters of FAT1 (p. 18: entry 0), in *bytes. The
 * status of a failed read of FAT1, never «no space» (BUG-022); the failure
 * also stays in diag and fallas for COM2. */
static enum os_status libre(void *ctx, uint64_t *bytes)
{
    struct files_fat16 *f = ctx;
    uint32_t c, v = 0, n = 0;
    enum os_status st;

    *bytes = 0;
    fat_soltar(&f->fat_a);
    for (c = 2; c <= f->clusters + 1; c++) {
        if ((st = fat_leer(f, &f->fat_a, 0, c, &v)) != OS_OK)
            return st;
        if (v == FAT16_LIBRE)
            n++;
    }
    *bytes = (uint64_t)n * bytes_por_cluster(f);
    return OS_OK;
}

/* --- Interface: the read-only mode (D-334, 12) ----------------------------------------- */

static enum os_status crear_lectura(void *ctx, const char *n, uint32_t largo, uint32_t *id)
{
    (void)ctx;
    (void)n;
    (void)largo;
    (void)id;
    return OS_ACCESS_DENIED;
}

static enum os_status quitar_lectura(void *ctx, uint32_t id)
{
    (void)ctx;
    (void)id;
    return OS_ACCESS_DENIED;
}

static enum os_status crecer_lectura(void *ctx, uint32_t id, uint64_t nuevo)
{
    (void)ctx;
    (void)id;
    (void)nuevo;
    return OS_ACCESS_DENIED;
}

static enum os_status truncar_lectura(void *ctx, uint32_t id)
{
    (void)ctx;
    (void)id;
    return OS_ACCESS_DENIED;
}

static enum os_status escribir_lectura(void *ctx, uint32_t id, uint64_t pos, const uint8_t *buf, uint32_t n)
{
    (void)ctx;
    (void)id;
    (void)pos;
    (void)buf;
    (void)n;
    return OS_ACCESS_DENIED;
}

static enum os_status libre_lectura(void *ctx, uint64_t *bytes)
{
    (void)ctx;
    *bytes = 0;   /* nothing is written */
    return OS_OK;
}

void files_fat16_pfs(struct files_fat16 *f, uint32_t modo, struct files_pfs *pfs)
{
    int escritura = modo == FAT16_MODO_ESCRITURA;

    f->modo = escritura ? FAT16_MODO_ESCRITURA : FAT16_MODO_LECTURA;
    fat_soltar(&f->fat_a);
    fat_soltar(&f->fat_b);
    pfs->cap = escritura ? &capacidades_escritura : &capacidades_lectura;
    pfs->ctx = f;
    pfs->buscar = buscar;
    pfs->tam = tam;
    pfs->leer = leer;
    pfs->crear = escritura ? crear : crear_lectura;
    pfs->quitar = escritura ? quitar : quitar_lectura;
    pfs->crecer = escritura ? crecer : crecer_lectura;
    pfs->truncar = escritura ? truncar : truncar_lectura;
    pfs->escribir = escritura ? escribir : escribir_lectura;
    pfs->libre = escritura ? libre : libre_lectura;
}
