/*
 * PFS of a FAT16 volume (Spec H9, «H9b», R2; writing since «H9c», R2; free
 * count, start of the search and read cache, Spec SC). See fat16.h. «p. N» is
 * a page of misc/fatspec.pdf, cited in the rows of docs/fuentes.md that
 * fat16.h names.
 */

#include "fat16.h"

/* Directory entry of 32 bytes (p. 23). */
#define DIR_ENTRADA 32u
#define DIR_ATTR 11u
#define DIR_CRTTENTH 13u
#define DIR_CRTTIME 14u
#define DIR_CRTDATE 16u
#define DIR_LSTACCDATE 18u
#define DIR_WRTTIME 22u
#define DIR_WRTDATE 24u
#define DIR_FSTCLUSLO 26u
#define DIR_FILESIZE 28u
#define DIR_POR_SECTOR (BLQ_SECTOR / DIR_ENTRADA)
#define ATTR_READ_ONLY 0x01u
#define ATTR_HIDDEN 0x02u
#define ATTR_SYSTEM 0x04u
#define ATTR_ARCHIVE 0x20u
#define ATTR_VOLUME_ID 0x08u
#define ATTR_DIRECTORY 0x10u
#define ATTR_LONG_NAME 0x0Fu        /* p. 26 */
#define ATTR_LONG_NAME_MASK 0x3Fu   /* p. 26 */
#define DIR_LIBRE 0xE5u             /* p. 23 */
#define LDIR_CHKSUM 13u             /* p. 26 */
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
    .remove_in_use = 0,                          /* the identity is the place of the entry */
};

static const struct files_capacidades capacidades_escritura = {
    .solo_lectura = 0,
    .conservacion = FILES_CONSERVA_MAYUSCULAS,
    .comparacion = FILES_COMPARA_ASCII,
    .nombre_max = 255u,
    .tam_max = UINT32_MAX,
    .remove_in_use = 0,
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

/* --- Metadata of an entry (Spec SG, R2; D-352) ---------------------------------------------- */

/* The neutral flags of DIR_Attr (p. 23); the volume label and the reserved bits show nothing. */
static uint32_t neutral_attrs(uint32_t a)
{
    return (a & ATTR_READ_ONLY ? FILES_ATTR_READONLY : 0) | (a & ATTR_HIDDEN ? FILES_ATTR_HIDDEN : 0) |
           (a & ATTR_SYSTEM ? FILES_ATTR_SYSTEM : 0) | (a & ATTR_DIRECTORY ? FILES_ATTR_DIRECTORY : 0) |
           (a & ATTR_ARCHIVE ? FILES_ATTR_ARCHIVE : 0);
}

/*
 * A date and a time of FAT (p. 25: day in bits 0 to 4, month in 5 to 8, years
 * from 1980 in 9 to 15; units of 2 s in bits 0 to 4, minutes in 5 to 10,
 * hours in 11 to 15) as nanoseconds from 1 January 1970, in *ns: the only place
 * that reads the times of the volume. tenths adds DIR_CrtTimeTenth, units of
 * 10 ms from 0 to 199 (p. 23). 0 if the date or the time does not exist in the
 * calendar, or date is 0, which is a field that nobody wrote (p. 23).
 */
static int fat_time(uint32_t date, uint32_t time, uint32_t tenths, uint64_t *ns)
{
    static const uint16_t before[12] = {0, 31, 59, 90, 120, 151, 181, 212, 243, 273, 304, 334};
    static const uint8_t length[12] = {31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31};
    uint32_t y = date >> 9, m = (date >> 5) & 0xFu, d = date & 0x1Fu, leap, days;   /* y from 1980 */
    uint32_t s = (time & 0x1Fu) * 2u, min = (time >> 5) & 0x3Fu, h = time >> 11;

    leap = y % 4u == 0 && y != 120u;   /* 1980 to 2107: 2100 is not a leap year, 2000 is */
    if (m < 1 || m > 12 || d < 1 || d > length[m - 1] + (m == 2 ? leap : 0u) || s > 59 || min > 59 || h > 23 ||
        tenths > 199)
        return 0;
    /* 3652 days from 1970 to 1980; the leap days of the years before y. */
    days = 3652u + y * 365u + (y + 3u) / 4u - (y > 120u) + before[m - 1] + (m > 2 ? leap : 0u) + d - 1u;
    *ns = ((uint64_t)days * 86400u + h * 3600u + min * 60u + s) * 1000000000u + (uint64_t)tenths * 10000000u;
    return 1;
}

/* The bits of DIR_Attr of the neutral flags a (Spec SG, R3); the directory bit is not a flag that changes. */
static uint32_t fat_attrs(uint32_t a)
{
    return (a & FILES_ATTR_READONLY ? ATTR_READ_ONLY : 0u) | (a & FILES_ATTR_HIDDEN ? ATTR_HIDDEN : 0u) |
           (a & FILES_ATTR_SYSTEM ? ATTR_SYSTEM : 0u) | (a & FILES_ATTR_ARCHIVE ? ATTR_ARCHIVE : 0u);
}

/*
 * The inverse of fat_time (Spec SG, R3), rounded down to 10 ms in tenths and to
 * 2 s in time: the only place that makes them. 0 before 1 January 1980 or after 31
 * December 2107, the range of the format (p. 25).
 */
static int time_to_fat(uint64_t ns, uint32_t *date, uint32_t *time, uint32_t *tenths)
{
    uint64_t s = ns / 1000000000u;
    uint32_t day, sec, y = 0, m = 1, len;

    if (s < 315532800u || s >= 4354819200u)   /* 1 January 1980 and 1 January 2108 */
        return 0;
    day = (uint32_t)(s / 86400u) - 3652u;
    sec = (uint32_t)(s % 86400u);
    for (; day >= (len = y % 4u == 0 && y != 120u ? 366u : 365u); y++)
        day -= len;
    for (; day >= (len = m == 2 ? (y % 4u == 0 && y != 120u ? 29u : 28u) : m == 4 || m == 6 || m == 9 || m == 11 ? 30u
                                                                                                                   : 31u);
         m++)
        day -= len;
    *date = y << 9 | m << 5 | (day + 1u);
    *time = sec / 3600u << 11 | sec / 60u % 60u << 5 | sec % 60u / 2u;
    *tenths = sec % 2u * 100u + (uint32_t)(ns % 1000000000u / 10000000u);
    return 1;
}

/* Bytes of the clusters that a file of size bytes takes. */
static uint64_t allocated_bytes(const struct files_fat16 *f, uint32_t size)
{
    uint32_t c = f->sec_por_cluster * BLQ_SECTOR;

    return ((uint64_t)size + c - 1u) / c * c;
}

/* --- Sectors (Spec SC, 4.3; D-351, 3) -------------------------------------------------- */

/* What the caller of leer_sector reads. Every kind uses a copy that is in memory. */
enum sector_kind {
    SECTOR_META,   /* a FAT or a directory: its copy is kept */
    SECTOR_DATA,   /* data for leer: the last one is kept, in its own buffer */
    SECTOR_ONCE,   /* the scan of FAT1, or data that a write completes: not kept */
};

static void copy_sector(uint8_t *to, const uint8_t *from)
{
    uint32_t i;

    for (i = 0; i < BLQ_SECTOR; i++)
        to[i] = from[i];
}

/* The copy of the sector lba, or 0. */
static struct fat16_copy *find_copy(struct files_fat16 *f, uint32_t lba)
{
    uint32_t i;

    if (f->last_data.lba == lba)
        return &f->last_data;
    for (i = 0; i < FAT16_CACHE_SECTORS; i++) {
        if (f->cache[i].lba == lba)
            return &f->cache[i];
    }
    return 0;
}

/* The element for a new copy: an empty one, or the least recently used. If
 * `now` wraps around, a more recent one may be chosen: only a later read. */
static struct fat16_copy *oldest_copy(struct files_fat16 *f)
{
    struct fat16_copy *o = &f->cache[0];
    uint32_t i;

    for (i = 1; i < FAT16_CACHE_SECTORS; i++) {
        if (f->cache[i].used < o->used)
            o = &f->cache[i];
    }
    return o;
}

/* Forgets every copy; lba 0, the boot sector, is none. */
static void empty_cache(struct files_fat16 *f)
{
    uint32_t i;

    for (i = 0; i < FAT16_CACHE_SECTORS; i++) {
        f->cache[i].lba = 0;
        f->cache[i].used = 0;
    }
    f->last_data.lba = 0;
}

/*
 * One sector of the volume into buf, from its copy in memory if there is one.
 * The only path of every read after the mount. A result of the view other
 * than BLQ_OK is kept for COM2 and becomes OS_IO_ERROR (D-332, 3), whatever
 * its kind; a failed read adds no copy.
 */
static enum os_status leer_sector(struct files_fat16 *f, uint32_t lba, enum sector_kind kind, uint8_t *buf)
{
    struct fat16_copy *k = find_copy(f, lba);

    if (k != 0) {
        k->used = ++f->now;
        copy_sector(buf, k->d);
        return OS_OK;
    }
    if (f->vista->leer(f->vista->ctx, lba, 1, buf, &f->diag) != BLQ_OK) {
        f->fallas++;
        return OS_IO_ERROR;
    }
    if (kind != SECTOR_ONCE) {
        k = kind == SECTOR_DATA ? &f->last_data : oldest_copy(f);
        k->lba = lba;
        k->used = ++f->now;
        copy_sector(k->d, buf);
    }
    return OS_OK;
}

/*
 * One sector of buf onto the volume, through the durable escribir of the
 * view (D-323): BLQ_OK only once it is on the medium. The only path of every
 * write. The copy in memory, if there is one, takes the new bytes only after
 * BLQ_OK, so that it never holds a byte that is not on the disk. Any other
 * result is kept for COM2 and becomes OS_IO_ERROR (D-332, 3); what the disk
 * holds is then in doubt, and every copy is forgotten.
 */
static enum os_status escribir_sector(struct files_fat16 *f, uint32_t lba, const uint8_t *buf)
{
    struct fat16_copy *k;

    if (f->vista->escribir(f->vista->ctx, lba, 1, buf, &f->diag) != BLQ_OK) {
        f->fallas++;
        empty_cache(f);
        return OS_IO_ERROR;
    }
    if ((k = find_copy(f, lba)) != 0)
        copy_sector(k->d, buf);
    return OS_OK;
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
    f->free_known = 0;
    f->free_clusters = 0;
    f->hint = 0;
    f->now = 0;
    empty_cache(f);
    for (i = 0; i < FAT16_IDS_MAX; i++)
        f->ent[i].uses = 0;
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

/* The 11 bytes of DIR_Name of the name n as crear and rename write it: ASCII upper case (H9c R1, case b). */
static enum os_status stored_name(const char *n, uint32_t largo, char corto[11])
{
    enum os_status st = nombre_corto(n, largo, corto);
    uint32_t i;

    for (i = 0; st == OS_OK && i < 11; i++) {
        if (corto[i] >= 'a' && corto[i] <= 'z')
            corto[i] = (char)(corto[i] - 'a' + 'A');
    }
    return st;
}

/* --- Identities (Spec H10, H10b; D-344, 3 and 8) ---------------------------------- */

/* The identity of entry e of the directory whose first cluster is clus0 (0: the root). */
#define IDENTITY(clus0, e) ((uint32_t)(clus0) << 16 | (uint32_t)(e))
/* Entries of a directory (p. 25: at most 65 536). */
#define DIR_ENTRIES_MAX 65536u

/* The element of the identity id, or 0 if the LFS has no use of it. */
static struct fat16_entrada *find_slot(struct files_fat16 *f, uint32_t id)
{
    uint32_t i;

    for (i = 0; i < FAT16_IDS_MAX; i++) {
        if (f->ent[i].uses != 0 && f->ent[i].id == id)
            return &f->ent[i];
    }
    return 0;
}

/* 1 if one more identity fits in the table (an element in use for id, or a free one). */
static int slot_available(struct files_fat16 *f, uint32_t id)
{
    uint32_t i;

    for (i = 0; i < FAT16_IDS_MAX; i++) {
        if (f->ent[i].uses == 0 || f->ent[i].id == id)
            return 1;
    }
    return 0;
}

/*
 * One use of the identity id, whose entry is at (lba, offset) with first
 * cluster primero, size tam and attributes attr: the element of id is
 * updated, or a free one taken. QUOTA_EXCEEDED with the table full.
 */
static enum os_status take_use(struct files_fat16 *f, uint32_t id, uint32_t lba, uint32_t offset, uint32_t primero,
                            uint32_t tam, uint32_t attr)
{
    struct fat16_entrada *s = find_slot(f, id);
    uint32_t i;

    for (i = 0; s == 0 && i < FAT16_IDS_MAX; i++) {
        if (f->ent[i].uses == 0)
            s = &f->ent[i];
    }
    if (s == 0)
        return OS_QUOTA_EXCEEDED;
    s->uses++;
    s->id = id;
    s->lba = lba;
    s->offset = offset;
    s->primero = (uint16_t)primero;
    s->tam = tam;
    s->attr = (uint8_t)attr;
    s->removed = 0;
    s->doubt = 0;
    return OS_OK;
}

/* pfs.h: returns one use of id; the identity is forgotten with the last one. */
static void release_use(void *ctx, uint32_t id)
{
    struct fat16_entrada *s = find_slot(ctx, id);

    if (s != 0)
        s->uses--;
}

/* --- Directories (Spec H10, H10b; D-339, 1 and 7) ------------------------------------ */

/* A position in a directory: the sector that holds entry e (the first of the sector). */
struct dir_pos {
    uint32_t clus0;      /* first cluster of the directory; 0 is the root */
    uint32_t clus;       /* the cluster of the sector (a subdirectory) */
    uint32_t s;          /* sector in the root, or in clus */
    uint32_t e;          /* index of the first entry of the sector */
    uint32_t steps;      /* clusters followed, bounded by CountofClusters */
    uint32_t fat_loaded;    /* the FAT sector in sector_fat (entrada_fat) */
    uint32_t at_end;     /* 1 past the last sector of the directory */
};

static uint32_t lba_cluster(const struct files_fat16 *f, uint32_t c)
{
    return f->datos_inicio + (c - 2u) * f->sec_por_cluster;
}

static enum os_status entrada_fat(struct files_fat16 *f, uint32_t c, uint32_t *fat_loaded, uint32_t *v);

/* The first cluster of the directory dir (FILES_ROOT, or an identity of a directory in use) in *clus0. */
static enum os_status dir_cluster(struct files_fat16 *f, uint32_t dir, uint32_t *clus0)
{
    const struct fat16_entrada *s;

    *clus0 = 0;
    if (dir == FILES_ROOT)
        return OS_OK;
    s = find_slot(f, dir);
    if (s == 0 || s->removed || !(s->attr & ATTR_DIRECTORY))
        return OS_INTERNAL;   /* not reached: the LFS passes a directory that buscar gave */
    if (s->primero < 2 || s->primero > f->clusters + 1)
        return OS_CORRUPT;   /* checked by buscar; a subdirectory starts at a valid cluster (p. 25) */
    *clus0 = s->primero;
    return OS_OK;
}

static void dir_start(struct dir_pos *p, uint32_t clus0)
{
    p->clus0 = clus0;
    p->clus = clus0;
    p->s = 0;
    p->e = 0;
    p->steps = 0;
    p->fat_loaded = 0;
    p->at_end = 0;
}

/* The LBA of the sector of p; NOT_FOUND past the end of the directory. */
static enum os_status dir_lba(const struct files_fat16 *f, const struct dir_pos *p, uint32_t *lba)
{
    if (p->at_end)
        return OS_NOT_FOUND;
    if (p->clus0 == 0) {
        if (p->s >= f->raiz_sectores)
            return OS_NOT_FOUND;
        *lba = f->raiz_inicio + p->s;
    } else {
        *lba = lba_cluster(f, p->clus) + p->s;
    }
    return OS_OK;
}

/*
 * The next sector of the directory. A subdirectory follows its chain in FAT1
 * (p. 15 to 18): a cluster number outside 2 to CountofClusters + 1, a chain
 * longer than the volume, or more than 65 536 entries are CORRUPT.
 */
static enum os_status dir_next(struct files_fat16 *f, struct dir_pos *p)
{
    uint32_t next_clus = 0;
    enum os_status st;

    p->e += DIR_POR_SECTOR;
    p->s++;
    if (p->clus0 == 0 || p->s < f->sec_por_cluster)
        return OS_OK;
    if ((st = entrada_fat(f, p->clus, &p->fat_loaded, &next_clus)) != OS_OK)
        return st;
    if (next_clus >= FAT16_FIN) {
        p->at_end = 1;
        return OS_OK;
    }
    if (next_clus < 2 || next_clus > f->clusters + 1 || ++p->steps >= f->clusters || p->e >= DIR_ENTRIES_MAX)
        return OS_CORRUPT;
    p->clus = next_clus;
    p->s = 0;
    return OS_OK;
}

/* Moves p to the sector that holds entry e; NOT_FOUND if the directory ends before it. */
static enum os_status dir_seek(struct files_fat16 *f, struct dir_pos *p, uint32_t e)
{
    uint32_t lba;
    enum os_status st;

    while (p->e + DIR_POR_SECTOR <= e) {
        if ((st = dir_lba(f, p, &lba)) != OS_OK)
            return st;
        if ((st = dir_next(f, p)) != OS_OK)
            return st;
    }
    return dir_lba(f, p, &lba);
}

/* 1 if the 32 bytes of d are an entry that lookups and enumerations skip (p. 23 and 33). */
static int skipped_entry(const uint8_t *d)
{
    return d[0] == DIR_LIBRE || (d[DIR_ATTR] & ATTR_LONG_NAME_MASK) == ATTR_LONG_NAME ||
           (d[DIR_ATTR] & ATTR_VOLUME_ID) != 0;
}

/*
 * The first cluster, size and attributes of the entry d, checked: a
 * subdirectory starts at a valid cluster and has size 0 for the LFS (p. 25);
 * a file with data starts at a valid cluster (p. 15 and 17), and its size
 * fits in the clusters of the volume. CORRUPT otherwise.
 */
static enum os_status entry_data(const struct files_fat16 *f, const uint8_t *d, uint32_t *clus, uint32_t *tam,
                                    uint32_t *attr)
{
    *clus = le16(d + DIR_FSTCLUSLO);   /* word 0x14 is never read here (D-330) */
    *tam = le32(d + DIR_FILESIZE);
    *attr = d[DIR_ATTR];
    if (*attr & ATTR_DIRECTORY) {
        *tam = 0;
        return *clus < 2 || *clus > f->clusters + 1 ? OS_CORRUPT : OS_OK;
    }
    if (*tam != 0 && (*clus < 2 || *clus > f->clusters + 1 ||
                      (uint64_t)*tam > (uint64_t)f->clusters * f->sec_por_cluster * BLQ_SECTOR))
        return OS_CORRUPT;
    return OS_OK;
}

/*
 * A failed write of the entry of s leaves in doubt what the disk holds: the
 * old entry or the new one. The copy in s is then not used until the entry is
 * read again (I-17). Every operation on an identity in use calls this
 * first. It uses f->sector.
 */
static enum os_status settle(struct files_fat16 *f, struct fat16_entrada *s)
{
    uint32_t clus, tam, at;
    enum os_status st;

    if (!s->doubt)
        return OS_OK;
    if ((st = leer_sector(f, s->lba, SECTOR_META, f->sector)) != OS_OK)
        return st;
    if ((st = entry_data(f, f->sector + s->offset, &clus, &tam, &at)) != OS_OK)
        return st;
    s->primero = (uint16_t)clus;
    s->tam = tam;
    s->attr = (uint8_t)at;
    s->doubt = 0;
    return OS_OK;
}

/* The write of the sector of the entry of s, from f->sector. */
static enum os_status write_entry(struct files_fat16 *f, struct fat16_entrada *s)
{
    enum os_status st = escribir_sector(f, s->lba, f->sector);

    s->doubt = st != OS_OK;
    return st;
}

/* --- Interface: lookup and read -------------------------------------------------- */

/*
 * The directory dir, one sector at a time (p. 22 and 23; a subdirectory
 * along its chain since Spec H10, H10b). Skipped: free entries (0xE5),
 * long-name entries (p. 33, guideline 3, checked first), volume labels
 * (p. 33, guideline 4) and invalid entries (both bits). A subdirectory is
 * found like a file, with FILES_ATTR_DIRECTORY; the LFS refuses to open it
 * (D-334, 5). «.» and «..» are never asked for: the name check refuses them.
 * The first entry with 0 in byte 0 ends the directory.
 */
static enum os_status buscar(void *ctx, uint32_t dir, const char *n, uint32_t largo, uint32_t *id, uint32_t *attr)
{
    struct files_fat16 *f = ctx;
    struct dir_pos p;
    char corto[11];
    uint32_t k, lba = 0, clus0 = 0, clus, tam, at;
    enum os_status st = nombre_corto(n, largo, corto);

    if (st != OS_OK)
        return st;
    if ((st = dir_cluster(f, dir, &clus0)) != OS_OK)
        return st;
    for (dir_start(&p, clus0);; ) {
        if ((st = dir_lba(f, &p, &lba)) != OS_OK)
            return st;   /* NOT_FOUND past the last sector */
        if ((st = leer_sector(f, lba, SECTOR_META, f->sector)) != OS_OK)
            return st;
        for (k = 0; k < DIR_POR_SECTOR; k++) {
            const uint8_t *d = f->sector + k * DIR_ENTRADA;

            if (d[0] == 0)
                return OS_NOT_FOUND;
            if (skipped_entry(d) || !files_nombres_iguales(FILES_COMPARA_ASCII, (const char *)d, 11, corto, 11))
                continue;
            /* «EA DATA. SF» is answered BUSY, unread and uninterpreted (D-330;
             * D-332, precision of 12 December 2026; observed: H9b R1, case 4). */
            if (files_nombres_iguales(FILES_COMPARA_EXACTA, (const char *)d, 11, ea_data_sf, 11))
                return OS_BUSY;
            if ((st = entry_data(f, d, &clus, &tam, &at)) != OS_OK)
                return st;
            *id = IDENTITY(clus0, p.e + k);
            *attr = neutral_attrs(at);
            return take_use(f, *id, lba, k * DIR_ENTRADA, clus, tam, at);
        }
        if ((st = dir_next(f, &p)) != OS_OK)
            return st;
    }
}

/* The element of a file or directory in use (not removed), or 0. */
static struct fat16_entrada *live_slot(struct files_fat16 *f, uint32_t id)
{
    struct fat16_entrada *s = find_slot(f, id);

    return s != 0 && !s->removed ? s : 0;
}

/* The same of a file, or 0. */
static struct fat16_entrada *file_slot(struct files_fat16 *f, uint32_t id)
{
    struct fat16_entrada *s = live_slot(f, id);

    return s != 0 && !(s->attr & ATTR_DIRECTORY) ? s : 0;
}

static uint64_t tam(void *ctx, uint32_t id)
{
    struct fat16_entrada *s = find_slot(ctx, id);

    if (s == 0 || s->removed)
        return 0;
    (void)settle(ctx, s);   /* if it fails, the operation that follows tries again and gives its error */
    return s->tam;
}

/* The FAT1 entry of cluster c (p. 15 and 16), through the sector of the
 * request in progress (*fat_loaded: the sector in sector_fat, or 0). */
static enum os_status entrada_fat(struct files_fat16 *f, uint32_t c, uint32_t *fat_loaded, uint32_t *v)
{
    uint32_t lba = f->reservados + (c * 2u) / BLQ_SECTOR;
    enum os_status st;

    if (*fat_loaded != lba) {
        if ((st = leer_sector(f, lba, SECTOR_META, f->sector_fat)) != OS_OK)
            return st;
        *fat_loaded = lba;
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
    uint32_t bytes_clus = f->sec_por_cluster * BLQ_SECTOR, c, sig, k = 0, fat_loaded = 0, necesarios, doubt;
    uint64_t fin;
    struct fat16_entrada *s = file_slot(f, id);
    enum os_status st;

    if (n == 0)
        return OS_OK;
    doubt = s != 0 && s->doubt;   /* the size that the LFS had may be another one */
    if (s != 0 && (st = settle(f, s)) != OS_OK)
        return st;
    /* pos + n is not added before the check: it could wrap (Spec H10, H10e, section 6). */
    if (s == 0 || pos > s->tam || n > s->tam - pos)
        return doubt ? OS_IO_ERROR : OS_INTERNAL;   /* INTERNAL is not reached: the LFS asks within the size of an id of buscar */
    fin = pos + n;
    necesarios = (uint32_t)(((uint64_t)s->tam + bytes_clus - 1) / bytes_clus);
    c = s->primero;
    for (;;) {
        uint64_t ini = (uint64_t)k * bytes_clus, desde, hasta;

        if (c < 2 || c > f->clusters + 1)
            return OS_CORRUPT;
        desde = pos > ini ? pos : ini;
        hasta = fin < ini + bytes_clus ? fin : ini + bytes_clus;
        while (desde < hasta) {
            uint32_t s = (uint32_t)((desde - ini) / BLQ_SECTOR), en = (uint32_t)((desde - ini) % BLQ_SECTOR), m;

            if ((st = leer_sector(f, lba_cluster(f, c) + s, SECTOR_DATA, f->sector)) != OS_OK)
                return st;
            m = BLQ_SECTOR - en;
            if (m > hasta - desde)
                m = (uint32_t)(hasta - desde);
            for (uint32_t i = 0; i < m; i++)
                buf[desde - pos + i] = f->sector[en + i];
            desde += m;
        }
        if ((st = entrada_fat(f, c, &fat_loaded, &sig)) != OS_OK)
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
    if ((st = leer_sector(f, lba, SECTOR_META, b->d)) != OS_OK)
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
 * The whole chain of the file of s, in every FAT copy, before anything is
 * written (D-334, 13): a size of 0 has first cluster 0 (p. 17); otherwise
 * exactly the clusters the size needs, each 2 to CountofClusters + 1, the
 * last one with an end mark (p. 15 to 18), the same in every copy. *ultimo
 * is the last cluster (0 for none) and *k the number of clusters. A chain
 * longer than the size, which reading tolerates, is CORRUPT for writing:
 * writing produces chains that match the size (Spec H9, «H9c», «Model»).
 */
static enum os_status cadena_exacta(struct files_fat16 *f, const struct fat16_entrada *s, uint32_t *ultimo,
                                    uint32_t *k)
{
    uint32_t c = s->primero, necesarios = clusters_para(f, s->tam), v = 0, i;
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
 * The whole chain of the directory of s, in every FAT copy, before it is freed
 * (Spec SG, R4): an entry has no size of a directory (p. 25), so the chain goes
 * to its end mark, and *k is its number of clusters. CORRUPT for a cluster out
 * of the volume, copies that differ, or more than 65 536 entries.
 */
static enum os_status dir_chain(struct files_fat16 *f, const struct fat16_entrada *s, uint32_t *k)
{
    uint32_t c = s->primero, v = 0;
    enum os_status st;

    for (*k = 0; c < FAT16_FIN; c = v) {
        if (c < 2 || c > f->clusters + 1 || *k * f->sec_por_cluster * DIR_POR_SECTOR >= DIR_ENTRIES_MAX)
            return OS_CORRUPT;
        if ((st = entrada_comun(f, c, &v)) != OS_OK)
            return st;
        (*k)++;
    }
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

/*
 * Finds the free count and the hint, if they are not known, by reading the
 * whole FAT1 once (D-351, 1). A failed read is returned, and both stay
 * unknown. The sectors of the scan do not enter the cache, where they would
 * expel the useful ones.
 */
static enum os_status know_free(struct files_fat16 *f)
{
    uint32_t c, off, n = 0, first = f->clusters + 2u;
    enum os_status st;

    if (f->free_known)
        return OS_OK;
    for (c = 2; c <= f->clusters + 1; c++) {
        off = (c * 2u) % BLQ_SECTOR;
        if ((c == 2 || off == 0) &&
            (st = leer_sector(f, lba_fat(f, 0, c), SECTOR_ONCE, f->sector_fat)) != OS_OK)
            return st;
        if (le16(f->sector_fat + off) != FAT16_LIBRE)
            continue;
        if (n++ == 0)
            first = c;
    }
    f->free_clusters = n;
    f->hint = first;
    f->free_known = 1;
    return OS_OK;
}

/* Frees the chain of k clusters from c in FAT copy `copia` (p. 18); *lowest
 * goes down to the lowest cluster freed. */
static enum os_status liberar_cadena(struct files_fat16 *f, uint32_t copia, uint32_t c, uint32_t k, uint32_t *lowest)
{
    uint32_t sig = 0;
    enum os_status st;

    while (k-- > 0) {
        if ((st = fat_leer(f, &f->fat_a, copia, c, &sig)) != OS_OK)
            return st;
        if ((st = fat_poner(f, &f->fat_a, copia, c, FAT16_LIBRE)) != OS_OK)
            return st;
        if (c < *lowest)
            *lowest = c;
        c = sig;
    }
    return fat_vaciar(f, &f->fat_a);
}

/* --- Writing: data and the directory entry -------------------------------------------- */

/* Writes zeros into the sectors of cluster c from byte desde of it to its end. */
static enum os_status ceros_en_cluster(struct files_fat16 *f, uint32_t c, uint32_t desde)
{
    uint32_t s = desde / BLQ_SECTOR, i;
    enum os_status st;

    if (desde % BLQ_SECTOR != 0) {
        if ((st = leer_sector(f, lba_cluster(f, c) + s, SECTOR_ONCE, f->sector)) != OS_OK)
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
 * Rewrites the directory entry of s with first cluster primero and size
 * tam, the date and time of D-325 in the write fields (D-334, 8), and
 * ARCHIVE, because the data of the file change (Spec SG, 4.8); every other
 * field, word 0x14 among them, keeps its bytes (D-330, D-333, 3).
 */
static enum os_status reescribir_entrada(struct files_fat16 *f, struct fat16_entrada *s, uint32_t primero, uint32_t tam)
{
    uint8_t *d = f->sector + s->offset;
    enum os_status st;

    if ((st = leer_sector(f, s->lba, SECTOR_META, f->sector)) != OS_OK)
        return st;
    poner16(d + DIR_WRTTIME, HORA_D325);
    poner16(d + DIR_WRTDATE, FECHA_D325);
    poner16(d + DIR_FSTCLUSLO, primero);
    poner32(d + DIR_FILESIZE, tam);
    d[DIR_ATTR] |= ATTR_ARCHIVE;
    if ((st = write_entry(f, s)) != OS_OK)
        return st;
    s->primero = (uint16_t)primero;
    s->tam = tam;
    s->attr |= ATTR_ARCHIVE;
    return OS_OK;
}

/*
 * ARCHIVE for a write inside the size, which does not change the entry
 * otherwise (Spec SG, 4.8): one write, only if the attribute is clear, and
 * before the data, so that no failure leaves changed data without it. The date
 * stays.
 */
static enum os_status set_archive(struct files_fat16 *f, struct fat16_entrada *s)
{
    enum os_status st;

    if (s->attr & ATTR_ARCHIVE)
        return OS_OK;
    if ((st = leer_sector(f, s->lba, SECTOR_META, f->sector)) != OS_OK)
        return st;
    f->sector[s->offset + DIR_ATTR] |= ATTR_ARCHIVE;
    if ((st = write_entry(f, s)) == OS_OK)
        s->attr |= ATTR_ARCHIVE;
    return st;
}

/* --- Interface: writing (D-333; D-334) ------------------------------------------------- */

/*
 * Writes 0 into byte 0 of the entry at (lba, offset), the end of its directory
 * (p. 23): the entries after it stay free (BUG-021; every directory since
 * Spec H10, H10b, D-339, 7).
 */
static enum os_status write_end_mark(struct files_fat16 *f, uint32_t lba, uint32_t offset)
{
    enum os_status st;

    if ((st = leer_sector(f, lba, SECTOR_META, f->sector)) != OS_OK)
        return st;
    f->sector[offset] = 0;
    return escribir_sector(f, lba, f->sector);
}

/*
 * The place of the entry after the one at index k of the sector of p, in
 * the same directory: *hay 0 if the directory ends there (the last entry of
 * the root, or of the last cluster of a subdirectory). The request can have
 * used the FAT buffer since p stopped (know_free reads the whole FAT1 through
 * it), so the sector that p says is there is not trusted.
 */
static enum os_status next_entry(struct files_fat16 *f, const struct dir_pos *p, uint32_t lba, uint32_t k,
                                        uint32_t *has_next, uint32_t *next_lba, uint32_t *next_offset)
{
    struct dir_pos q = *p;
    enum os_status st;

    *has_next = 1;
    if (k + 1 < DIR_POR_SECTOR) {
        *next_lba = lba;
        *next_offset = (k + 1) * DIR_ENTRADA;
        return OS_OK;
    }
    q.fat_loaded = 0;
    if ((st = dir_next(f, &q)) != OS_OK)
        return st;
    st = dir_lba(f, &q, next_lba);
    if (st == OS_NOT_FOUND) {
        *has_next = 0;
        return OS_OK;
    }
    *next_offset = 0;
    return st;
}

/* --- Writing: one cluster of a directory (Spec SG, R4; 4.6) ------------------------------ */

/*
 * The cluster that a directory takes, in *c: the first free one, as in crecer.
 * NO_MEMORY, with nothing written, unless the volume has n free ones and, apart
 * from them, the keep bytes of pfs.h.
 */
static enum os_status find_cluster(struct files_fat16 *f, uint32_t n, uint64_t keep, uint32_t *c)
{
    enum os_status st;

    fat_soltar(&f->fat_a);
    fat_soltar(&f->fat_b);
    if ((st = know_free(f)) != OS_OK)
        return st;
    if (f->free_clusters < n || (uint64_t)(f->free_clusters - n) * bytes_por_cluster(f) < keep)
        return OS_NO_MEMORY;
    if ((st = siguiente_libre(f, f->hint, c)) != OS_OK)
        return st;
    return *c == 0 ? OS_NO_MEMORY : OS_OK;
}

/*
 * The cluster c, whose content is written, ends a chain: in FAT1 and then in every
 * other FAT, its end mark first and then its link from the cluster prev (0: none).
 * As in crecer, the free count is unknown until every copy is written.
 */
static enum os_status chain_cluster(struct files_fat16 *f, uint32_t c, uint32_t prev)
{
    uint32_t j;
    enum os_status st;

    f->free_known = 0;
    for (j = 0; j < f->num_fats; j++) {
        fat_soltar(&f->fat_a);
        if ((st = fat_poner(f, &f->fat_a, j, c, FAT16_FIN_ESCRITO)) != OS_OK)
            return st;
        if (prev != 0 && (st = fat_poner(f, &f->fat_a, j, prev, c)) != OS_OK)
            return st;
        if ((st = fat_vaciar(f, &f->fat_a)) != OS_OK)
            return st;
    }
    f->free_clusters--;
    f->hint = c + 1u;
    f->free_known = 1;
    return OS_OK;
}

/* --- Writing: a new entry ------------------------------------------------------------- */

/* The place of a new entry: index k of the sector lba, at p. */
struct free_entry {
    struct dir_pos p;
    uint32_t lba, k;
    uint32_t is_end;     /* 1: the end of the directory, and not a removed entry */
};

/*
 * The first free entry (0xE5 or the end, p. 23) of the directory of first cluster
 * clus0, in *w. DIRECTORY_FULL without one; w->p is then past its last sector.
 */
static enum os_status find_free(struct files_fat16 *f, uint32_t clus0, struct free_entry *w)
{
    enum os_status st;

    for (dir_start(&w->p, clus0);; ) {
        if ((st = dir_lba(f, &w->p, &w->lba)) != OS_OK)
            return st == OS_NOT_FOUND ? OS_DIRECTORY_FULL : st;
        if ((st = leer_sector(f, w->lba, SECTOR_META, f->sector)) != OS_OK)
            return st;
        for (w->k = 0; w->k < DIR_POR_SECTOR; w->k++) {
            uint8_t b = f->sector[w->k * DIR_ENTRADA];

            w->is_end = b == 0;
            if (b == 0 || b == DIR_LIBRE)
                return OS_OK;
        }
        if ((st = dir_next(f, &w->p)) != OS_OK)
            return st;
    }
}

/*
 * One more cluster, of zeros, for the full subdirectory of w (Spec SG, 4.6;
 * D-352, 9), whose first entry becomes w. The volume must have n free
 * clusters, what the whole request takes, and keep bytes more: NO_MEMORY, with
 * nothing written.
 * DIRECTORY_FULL for the root, which has a fixed place (p. 22), and for a
 * directory that would pass 65 536 entries (p. 25).
 */
static enum os_status grow_dir(struct files_fat16 *f, struct free_entry *w, uint32_t n, uint64_t keep)
{
    uint32_t c = 0;
    enum os_status st;

    if (w->p.clus0 == 0 || w->p.e + f->sec_por_cluster * DIR_POR_SECTOR > DIR_ENTRIES_MAX)
        return OS_DIRECTORY_FULL;
    if ((st = find_cluster(f, n, keep, &c)) != OS_OK)
        return st;
    if ((st = ceros_en_cluster(f, c, 0)) != OS_OK)
        return st;
    if ((st = chain_cluster(f, c, w->p.clus)) != OS_OK)
        return st;
    w->p.clus = c;
    w->p.s = 0;
    w->p.at_end = 0;
    w->p.fat_loaded = 0;
    w->k = 0;
    w->is_end = 1;
    return dir_lba(f, &w->p, &w->lba);
}

/*
 * The answer of a request that could not extend a full subdirectory, from the
 * status st of grow_dir: DIRECTORY_FULL if the volume has no free cluster (I-20;
 * D-355, 8; observed: H10 R1 and H10SH R3). With free ones that are not enough
 * apart from keep, NO_MEMORY stays.
 */
static enum os_status no_growth(const struct files_fat16 *f, enum os_status st)
{
    return st == OS_NO_MEMORY && f->free_clusters == 0 ? OS_DIRECTORY_FULL : st;
}

/* pfs.h (Spec H10SH, 5). The root has a fixed place and does not grow (p. 22): its answer does not change. */
static enum os_status entry_fits(void *ctx, uint32_t dir)
{
    struct files_fat16 *f = ctx;
    struct free_entry w;
    uint32_t clus0 = 0;
    enum os_status st = dir_cluster(f, dir, &clus0);

    if (st != OS_OK || clus0 == 0)
        return st;
    if ((st = find_free(f, clus0, &w)) != OS_DIRECTORY_FULL)
        return st;
    fat_soltar(&f->fat_a);
    fat_soltar(&f->fat_b);
    if ((st = know_free(f)) != OS_OK)
        return st;
    return f->free_clusters == 0 ? OS_DIRECTORY_FULL : OS_OK;
}

/* A new entry of 32 bytes (p. 23): the name, the attributes, the date and time of D-325 in the write
 * fields, and the first cluster; every other field 0, the word 0x14 among them. */
static void new_entry(uint8_t *d, const char corto[11], uint32_t attr, uint32_t primero)
{
    uint32_t i;

    for (i = 0; i < DIR_ENTRADA; i++)
        d[i] = 0;
    for (i = 0; i < 11; i++)
        d[i] = (uint8_t)corto[i];
    d[DIR_ATTR] = (uint8_t)attr;
    poner16(d + DIR_WRTTIME, HORA_D325);
    poner16(d + DIR_WRTDATE, FECHA_D325);
    poner16(d + DIR_FSTCLUSLO, primero);
}

/*
 * Writes a new entry at w. If w is the end of the directory and not its last
 * entry, the next entry becomes the end first, in its own write, so that a
 * residual entry after the end stays free; a failure between the two writes
 * leaves the directory as it was (BUG-021; D-339, 7: also across the clusters
 * of a subdirectory).
 */
static enum os_status write_new_entry(struct files_fat16 *f, const struct free_entry *w, const char corto[11],
                                      uint32_t attr, uint32_t primero)
{
    uint32_t has_next = 0, next_lba = 0, next_offset = 0;
    enum os_status st;

    if (w->is_end) {
        if ((st = next_entry(f, &w->p, w->lba, w->k, &has_next, &next_lba, &next_offset)) != OS_OK)
            return st;
        if (has_next && (st = write_end_mark(f, next_lba, next_offset)) != OS_OK)
            return st;
    }
    if ((st = leer_sector(f, w->lba, SECTOR_META, f->sector)) != OS_OK)
        return st;
    new_entry(f->sector + w->k * DIR_ENTRADA, corto, attr, primero);
    return escribir_sector(f, w->lba, f->sector);
}

/*
 * A new empty file in the directory dir (D-333, 3; D-334, 8): its first free
 * entry, the name in ASCII upper case (observed: H9c R1, case b), attribute
 * 0x20, first cluster 0 and size 0 (p. 17). DIRECTORY_FULL without a free entry
 * in the root (D-334, 9); a full subdirectory grows first (D-352, 9), or gives
 * the answer of no_growth. Otherwise only the directory is written. QUOTA_EXCEEDED, before anything is written,
 * with the table of identities full.
 */
static enum os_status crear(void *ctx, uint32_t dir, const char *n, uint32_t largo, uint64_t keep, uint32_t *id)
{
    struct files_fat16 *f = ctx;
    struct free_entry w;
    char corto[11];
    uint32_t clus0 = 0;
    enum os_status st = stored_name(n, largo, corto);

    if (st != OS_OK)
        return st;
    if ((st = dir_cluster(f, dir, &clus0)) != OS_OK)
        return st;
    if ((st = find_free(f, clus0, &w)) != OS_OK && st != OS_DIRECTORY_FULL)
        return st;
    *id = IDENTITY(clus0, w.p.e + (st == OS_OK ? w.k : 0));
    if (!slot_available(f, *id))
        return OS_QUOTA_EXCEEDED;
    if (st == OS_DIRECTORY_FULL && (st = grow_dir(f, &w, 1, keep)) != OS_OK)
        return no_growth(f, st);
    if ((st = write_new_entry(f, &w, corto, ATTR_ARCHIVE, 0)) != OS_OK)
        return st;
    return take_use(f, *id, w.lba, w.k * DIR_ENTRADA, 0, 0, ATTR_ARCHIVE);
}

/*
 * pfs.h (Spec SG, R4; 4.6): a cluster with «.» and «..» (p. 25: the first cluster
 * of the directory, and of its parent, 0 for the root) and zeros; its end mark
 * in FAT1, then in every other FAT; and the entry in the directory dir, last. A
 * failure can leave a lost cluster, or the parent one cluster longer, but never
 * an entry without its directory.
 */
static enum os_status make_dir(void *ctx, uint32_t dir, const char *n, uint32_t largo, uint64_t keep)
{
    static const char dot[11] = {'.', ' ', ' ', ' ', ' ', ' ', ' ', ' ', ' ', ' ', ' '};
    static const char dot_dot[11] = {'.', '.', ' ', ' ', ' ', ' ', ' ', ' ', ' ', ' ', ' '};
    struct files_fat16 *f = ctx;
    struct free_entry w;
    char corto[11];
    uint32_t clus0 = 0, c = 0, i;
    enum os_status st = stored_name(n, largo, corto);

    if (st != OS_OK)
        return st;
    if ((st = dir_cluster(f, dir, &clus0)) != OS_OK)
        return st;
    st = find_free(f, clus0, &w);
    if (st == OS_DIRECTORY_FULL)
        st = no_growth(f, grow_dir(f, &w, 2, keep));   /* the cluster of the parent and the one of the new directory */
    if (st != OS_OK)
        return st;
    if ((st = find_cluster(f, 1, keep, &c)) != OS_OK)
        return st;
    if ((st = ceros_en_cluster(f, c, BLQ_SECTOR)) != OS_OK)
        return st;
    for (i = 0; i < BLQ_SECTOR; i++)
        f->sector[i] = 0;
    new_entry(f->sector, dot, ATTR_DIRECTORY, c);
    new_entry(f->sector + DIR_ENTRADA, dot_dot, ATTR_DIRECTORY, clus0);
    if ((st = escribir_sector(f, lba_cluster(f, c), f->sector)) != OS_OK)
        return st;
    if ((st = chain_cluster(f, c, 0)) != OS_OK)
        return st;
    return write_new_entry(f, &w, corto, ATTR_DIRECTORY, c);
}

/*
 * Grows the file id to nuevo bytes (D-333, 1 and 2; D-334, 7, 14 and 15). After
 * the checks, and only if every cluster it needs is free, in this order:
 * zeros from the old size to the end of its last cluster and in every new
 * cluster; the new chain in FAT1, then its link from the old last cluster;
 * the same entries in every other FAT; the directory entry. NO_MEMORY,
 * with nothing written, if the clusters are not there.
 *
 * The first search starts at the hint (D-351, 1), below which FAT1 has no free
 * cluster: it finds the same cluster as a search from cluster 2. The count
 * and the hint are unknown from before the first write to FAT1 until the whole
 * request has succeeded.
 */
static enum os_status crecer(void *ctx, uint32_t id, uint64_t nuevo)
{
    struct files_fat16 *f = ctx;
    uint32_t ultimo = 0, k = 0, m, i, j, c, primero_nuevo = 0, prev, v = 0;
    struct fat16_entrada *s = file_slot(f, id);
    enum os_status st;

    if (s == 0)
        return OS_INTERNAL;   /* not reached: the LFS passes an id of buscar or crear */
    if ((st = settle(f, s)) != OS_OK)
        return st;
    if (nuevo <= s->tam)
        return OS_OK;
    if (nuevo > UINT32_MAX)
        return OS_NO_MEMORY;   /* DIR_FileSize has 32 bits (p. 23) */
    fat_soltar(&f->fat_a);
    fat_soltar(&f->fat_b);
    if ((st = cadena_exacta(f, s, &ultimo, &k)) != OS_OK)
        return st;
    m = clusters_para(f, nuevo) - k;
    if (m > 0 && (st = know_free(f)) != OS_OK)
        return st;
    /* Every new cluster is found before anything is written (D-334, 14). */
    for (i = 0, c = f->hint; i < m; i++, c++) {
        if ((st = siguiente_libre(f, c, &c)) != OS_OK)
            return st;
        if (c == 0)
            return OS_NO_MEMORY;
        if (i == 0)
            primero_nuevo = c;
    }
    /* Data: the rest of the old last cluster, then the new clusters. */
    if (k > 0 && s->tam % bytes_por_cluster(f) != 0) {
        if ((st = ceros_en_cluster(f, ultimo, s->tam % bytes_por_cluster(f))) != OS_OK)
            return st;
    }
    for (i = 0, c = primero_nuevo; i < m; i++, c++) {
        if ((st = siguiente_libre(f, c, &c)) != OS_OK)
            return st;
        if ((st = ceros_en_cluster(f, c, 0)) != OS_OK)
            return st;
    }
    /* FAT1: the new chain, then the link to it. */
    if (m > 0)
        f->free_known = 0;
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
    if ((st = reescribir_entrada(f, s, k > 0 ? s->primero : primero_nuevo, (uint32_t)nuevo)) != OS_OK)
        return st;
    if (m > 0) {
        f->free_clusters -= m;
        f->hint = prev + 1;   /* the search left no free cluster below the last one taken */
        f->free_known = 1;
    }
    return OS_OK;
}

/*
 * Copies n bytes of buf into the file id at pos (pos <= size, n <= size - pos). The chain
 * is checked whole first (D-334, 13). Then ARCHIVE is set if it was clear (Spec
 * SG, 4.8), and nothing else but data is written: a partial
 * sector is read, changed and written; every byte of a written sector past
 * the size of the file is written as zero (D-334, 7).
 */
static enum os_status escribir(void *ctx, uint32_t id, uint64_t pos, const uint8_t *buf, uint32_t n)
{
    struct files_fat16 *f = ctx;
    uint32_t ultimo = 0, k = 0, c, i, bc = bytes_por_cluster(f), v = 0, doubt;
    uint64_t fin, tam_archivo, desde;
    struct fat16_entrada *s = file_slot(f, id);
    enum os_status st;

    doubt = s != 0 && s->doubt;   /* the size that the LFS had may be another one */
    if (s != 0 && (st = settle(f, s)) != OS_OK)
        return st;
    /* pos + n is not added before the check: it could wrap (Spec H10, H10e, section 6). */
    if (s == 0 || pos > s->tam || n > s->tam - pos)
        return doubt ? OS_IO_ERROR : OS_INTERNAL;   /* INTERNAL is not reached: the LFS writes within the size */
    fin = pos + n;
    if (n == 0)
        return OS_OK;
    fat_soltar(&f->fat_a);
    fat_soltar(&f->fat_b);
    if ((st = cadena_exacta(f, s, &ultimo, &k)) != OS_OK)
        return st;
    tam_archivo = s->tam;
    c = s->primero;
    for (i = 0; i < pos / bc; i++) {
        if ((st = fat_leer(f, &f->fat_a, 0, c, &v)) != OS_OK)
            return st;
        c = v;
    }
    if ((st = set_archive(f, s)) != OS_OK)
        return st;
    for (desde = pos; desde < fin;) {
        uint64_t ini_sector = desde - desde % BLQ_SECTOR;
        uint32_t lba = lba_cluster(f, c) + (uint32_t)((desde % bc) / BLQ_SECTOR), en = (uint32_t)(desde % BLQ_SECTOR);
        uint32_t cuantos = BLQ_SECTOR - en;

        if (cuantos > fin - desde)
            cuantos = (uint32_t)(fin - desde);
        if (cuantos < BLQ_SECTOR && (st = leer_sector(f, lba, SECTOR_ONCE, f->sector)) != OS_OK)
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

/* The word 0x14 of the entry of s (D-330: read only to refuse a replace). */
static enum os_status palabra_ea(struct files_fat16 *f, const struct fat16_entrada *s, uint32_t *v)
{
    enum os_status st = leer_sector(f, s->lba, SECTOR_META, f->sector);

    if (st == OS_OK)
        *v = le16(f->sector + s->offset + 0x14u);
    return st;
}

/*
 * Frees the chain of k clusters from primero in FAT1, then in every other
 * FAT (D-334, 15). Each copy is followed in itself, so a copy left behind
 * by an earlier failure is still freed along its own chain. Called once the
 * directory entry no longer reaches the chain: a failure here leaves lost
 * clusters, never an entry whose chain reaches a free cluster. The free count
 * and the hint, if they were known, are unknown until every copy is written
 * (D-351, 1). cadena_exacta has checked that the k clusters were in use.
 */
static enum os_status liberar_todo(struct files_fat16 *f, uint32_t primero, uint32_t k)
{
    uint32_t j, known = f->free_known, lowest = f->hint;
    enum os_status st;

    if (k == 0)
        return OS_OK;
    f->free_known = 0;
    for (j = 0; j < f->num_fats; j++) {
        fat_soltar(&f->fat_a);
        if ((st = liberar_cadena(f, j, primero, k, &lowest)) != OS_OK)
            return st;
    }
    if (known) {
        f->free_clusters += k;
        f->hint = lowest;
        f->free_known = 1;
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
    struct fat16_entrada *s = file_slot(f, id);
    enum os_status st;

    if (s == 0)
        return OS_INTERNAL;   /* not reached: the LFS passes an id of buscar */
    if ((st = settle(f, s)) != OS_OK)
        return st;
    if ((st = palabra_ea(f, s, &ea)) != OS_OK)
        return st;
    if (ea != 0)
        return OS_ACCESS_DENIED;
    fat_soltar(&f->fat_a);
    fat_soltar(&f->fat_b);
    if ((st = cadena_exacta(f, s, &ultimo, &k)) != OS_OK)
        return st;
    primero = s->primero;
    if ((st = reescribir_entrada(f, s, 0, 0)) != OS_OK)
        return st;
    return liberar_todo(f, primero, k);
}

/*
 * Removes the file id (the undo of crear, and files_remove since Spec SG;
 * D-334, 15), or the empty directory id (Spec SG, R4): its entry free first
 * (p. 23): 0 in every byte if the next entry of its directory ends it, or
 * the entry is the last one of the directory, as the entry was before
 * crear; 0xE5 in byte 0 otherwise. Then its chain freed as in truncar. The
 * use of id stays until the LFS returns it.
 */
static enum os_status quitar(void *ctx, uint32_t id)
{
    struct files_fat16 *f = ctx;
    struct dir_pos p;
    uint32_t ultimo = 0, k = 0, i, lba = 0, fin = 1, has_next = 0, next_lba = 0, next_offset = 0, e = id & 0xFFFFu;
    struct fat16_entrada *s = live_slot(f, id);
    uint8_t *d;
    enum os_status st;

    if (s == 0)
        return OS_INTERNAL;   /* not reached: the LFS passes an id of crear or buscar */
    if ((st = settle(f, s)) != OS_OK)
        return st;
    fat_soltar(&f->fat_a);
    fat_soltar(&f->fat_b);
    st = s->attr & ATTR_DIRECTORY ? dir_chain(f, s, &k) : cadena_exacta(f, s, &ultimo, &k);
    if (st != OS_OK)
        return st;
    dir_start(&p, id >> 16);
    if ((st = dir_seek(f, &p, e)) != OS_OK || (st = dir_lba(f, &p, &lba)) != OS_OK)
        return st == OS_NOT_FOUND ? OS_INTERNAL : st;
    if ((st = next_entry(f, &p, lba, e % DIR_POR_SECTOR, &has_next, &next_lba, &next_offset)) != OS_OK)
        return st;
    if (has_next) {
        if ((st = leer_sector(f, next_lba, SECTOR_META, f->sector)) != OS_OK)
            return st;
        fin = f->sector[next_offset] == 0;
    }
    if ((st = leer_sector(f, s->lba, SECTOR_META, f->sector)) != OS_OK)
        return st;
    d = f->sector + s->offset;
    if (fin) {
        for (i = 0; i < DIR_ENTRADA; i++)
            d[i] = 0;
    } else {
        d[0] = DIR_LIBRE;
    }
    if ((st = escribir_sector(f, s->lba, f->sector)) != OS_OK)
        return st;
    s->removed = 1;
    return liberar_todo(f, s->primero, k);
}

/* --- Interface: enumeration (Spec H10, H10b; D-344, 4) ------------------------------ */

/*
 * The name of the entry d as the program sees it: the main part without its
 * padding, then a dot and the extension without its padding if the extension
 * is not blank (p. 24). Spaces inside a part stay: «EA DATA  SF» is «EA
 * DATA. SF» (observed: H10 R1, FIND.TXT). A first byte 0x05 is 0xE5 (p. 23).
 */
static uint32_t visible_name(const uint8_t *d, char *n)
{
    uint32_t b = 8, x = 3, i, k = 0;

    while (b > 0 && d[b - 1] == ' ')
        b--;
    while (x > 0 && d[8 + x - 1] == ' ')
        x--;
    for (i = 0; i < b; i++)
        n[k++] = (char)(i == 0 && d[0] == DIR_KANJI ? 0xE5 : d[i]);
    if (x > 0) {
        n[k++] = '.';
        for (i = 0; i < x; i++)
            n[k++] = (char)d[8 + i];
    }
    return k;
}

/*
 * pfs.h: the entries of the directory dir from the entry *cursor, in the
 * order of the directory (p. 22). Skipped as in buscar: free entries,
 * long-name entries and volume labels; the first entry with 0 in byte 0 ends
 * the directory. «.» and «..» of a subdirectory are entries like the others
 * (observed: H10 R1, DIR.TXT). The space of a file is its clusters; a
 * directory shows 0 for its size and its space (observed: H10 R1, FIND.TXT,
 * «H10A» size=0 alloc=0). The entry is not checked as buscar checks it: an
 * enumeration shows what the directory holds.
 */
static enum os_status list(void *ctx, uint32_t dir, uint32_t *cursor, struct files_entry *e, uint32_t *end)
{
    struct files_fat16 *f = ctx;
    struct dir_pos p;
    uint32_t k, lba = 0, clus0 = 0;
    enum os_status st;

    *end = 1;
    if ((st = dir_cluster(f, dir, &clus0)) != OS_OK)
        return st;
    dir_start(&p, clus0);
    st = dir_seek(f, &p, *cursor);
    for (;;) {
        if (st == OS_NOT_FOUND)
            return OS_OK;   /* past the last sector */
        if (st != OS_OK || (st = dir_lba(f, &p, &lba)) != OS_OK)
            return st;
        if ((st = leer_sector(f, lba, SECTOR_META, f->sector)) != OS_OK)
            return st;
        for (k = *cursor > p.e ? *cursor - p.e : 0; k < DIR_POR_SECTOR; k++) {
            const uint8_t *d = f->sector + k * DIR_ENTRADA;

            if (d[0] == 0)
                return OS_OK;
            if (skipped_entry(d))
                continue;
            e->attr = neutral_attrs(d[DIR_ATTR]);
            e->size = d[DIR_ATTR] & ATTR_DIRECTORY ? 0 : le32(d + DIR_FILESIZE);
            e->allocated = allocated_bytes(f, (uint32_t)e->size);
            e->written = 0;
            e->valid = fat_time(le16(d + DIR_WRTDATE), le16(d + DIR_WRTTIME), 0, &e->written) ? GEN_FILES_VALID_WRITTEN
                                                                                             : 0;
            e->name_len = visible_name(d, e->name);
            *cursor = p.e + k + 1;
            *end = 0;
            return OS_OK;
        }
        st = dir_next(f, &p);
    }
}

/*
 * pfs.h (Spec SG, R2): the entry of id, as list shows it, with the three times
 * of the volume. The last access has a date only (p. 23): its time is 00:00:00.
 */
static enum os_status stat(void *ctx, uint32_t id, struct files_stat *o)
{
    struct files_fat16 *f = ctx;
    struct fat16_entrada *s = find_slot(f, id);
    const uint8_t *d;
    enum os_status st;

    if (s == 0 || s->removed)
        return OS_INTERNAL;   /* not reached: the LFS asks for an id that it uses */
    if ((st = settle(f, s)) != OS_OK)
        return st;
    if ((st = leer_sector(f, s->lba, SECTOR_META, f->sector)) != OS_OK)
        return st;
    d = f->sector + s->offset;
    o->attr = neutral_attrs(d[DIR_ATTR]);
    o->size = s->tam;
    o->allocated = allocated_bytes(f, s->tam);
    o->created = o->accessed = o->written = 0;
    o->valid = fat_time(le16(d + DIR_CRTDATE), le16(d + DIR_CRTTIME), d[DIR_CRTTENTH], &o->created)
                   ? GEN_FILES_VALID_CREATED : 0;
    o->valid |= fat_time(le16(d + DIR_LSTACCDATE), 0, 0, &o->accessed) ? GEN_FILES_VALID_ACCESSED : 0;
    o->valid |= fat_time(le16(d + DIR_WRTDATE), le16(d + DIR_WRTTIME), 0, &o->written) ? GEN_FILES_VALID_WRITTEN : 0;
    return OS_OK;
}

/* The checksum of the 11 bytes of a short name, which its long-name entries hold (p. 28). */
static uint8_t short_name_sum(const uint8_t *n)
{
    uint32_t i, s = 0;

    for (i = 0; i < 11; i++)
        s = (((s & 1u) << 7) + (s >> 1) + n[i]) & 0xFFu;
    return (uint8_t)s;
}

/*
 * pfs.h (Spec SG, 4.6 and 4.7): ACCESS_DENIED for an entry with extended
 * attributes (its word 0x14 is not 0, D-330), or with a long name: the entry
 * just before it is an active long-name entry with its checksum (p. 27 and 33).
 * An orphan, whose checksum does not agree, refuses nothing. Nothing is written.
 */
static enum os_status can_unlink(void *ctx, uint32_t id)
{
    struct files_fat16 *f = ctx;
    const struct fat16_entrada *s = live_slot(f, id);
    struct dir_pos p;
    uint32_t e = id & 0xFFFFu, lba = 0;
    uint8_t sum;
    const uint8_t *d;
    enum os_status st;

    if (s == 0)
        return OS_INTERNAL;   /* not reached: the LFS passes an id of buscar */
    if ((st = leer_sector(f, s->lba, SECTOR_META, f->sector)) != OS_OK)
        return st;
    d = f->sector + s->offset;
    if (le16(d + 0x14u) != 0)
        return OS_ACCESS_DENIED;
    if (e == 0)
        return OS_OK;
    sum = short_name_sum(d);
    dir_start(&p, id >> 16);
    if ((st = dir_seek(f, &p, e - 1u)) != OS_OK || (st = dir_lba(f, &p, &lba)) != OS_OK)
        return st == OS_NOT_FOUND ? OS_INTERNAL : st;
    if ((st = leer_sector(f, lba, SECTOR_META, f->sector)) != OS_OK)
        return st;
    d = f->sector + (e - 1u) % DIR_POR_SECTOR * DIR_ENTRADA;
    return d[0] != DIR_LIBRE && (d[DIR_ATTR] & ATTR_LONG_NAME_MASK) == ATTR_LONG_NAME && d[LDIR_CHKSUM] == sum
               ? OS_ACCESS_DENIED : OS_OK;
}

/* 1 if d, entry e of a subdirectory, is its «.» or its «..» (p. 25: the first two entries). */
static int dot_entry(const uint8_t *d, uint32_t e)
{
    uint32_t i;

    if (e > 1 || !(d[DIR_ATTR] & ATTR_DIRECTORY) || d[0] != '.' || d[1] != (e == 0 ? ' ' : '.'))
        return 0;
    for (i = 2; i < 11 && d[i] == ' '; i++)
        ;
    return i == 11;
}

/*
 * pfs.h (Spec SG, R4; 4.7): every entry up to the end of the directory id is
 * free, but «.» and «..». ACCESS_DENIED for an active long-name entry or a
 * volume label, which list does not show.
 */
static enum os_status empty(void *ctx, uint32_t id)
{
    struct files_fat16 *f = ctx;
    struct dir_pos p;
    uint32_t k, lba = 0, clus0 = 0;
    enum os_status st = dir_cluster(f, id, &clus0);

    if (st != OS_OK)
        return st;
    for (dir_start(&p, clus0);; ) {
        if ((st = dir_lba(f, &p, &lba)) != OS_OK)
            return st == OS_NOT_FOUND ? OS_OK : st;
        if ((st = leer_sector(f, lba, SECTOR_META, f->sector)) != OS_OK)
            return st;
        for (k = 0; k < DIR_POR_SECTOR; k++) {
            const uint8_t *d = f->sector + k * DIR_ENTRADA;

            if (d[0] == 0)
                return OS_OK;
            if (d[0] != DIR_LIBRE && !dot_entry(d, p.e + k))
                return skipped_entry(d) ? OS_ACCESS_DENIED : OS_NOT_EMPTY;
        }
        if ((st = dir_next(f, &p)) != OS_OK)
            return st;
    }
}

/*
 * pfs.h (Spec SG, R4; 4.4): the high half of id is the first cluster of the
 * directory that holds it. Its «..» gives the first cluster of the directory
 * above (p. 25), and there the entry whose first cluster is that one is the
 * parent. CORRUPT if the «..» or the entry is not there.
 */
static enum os_status parent(void *ctx, uint32_t id, uint32_t *up)
{
    struct files_fat16 *f = ctx;
    struct dir_pos p;
    uint32_t c = id >> 16, above, k, lba = 0, clus, tam, at;
    enum os_status st;

    *up = FILES_ROOT;
    if (c == 0)
        return OS_OK;
    if ((st = leer_sector(f, lba_cluster(f, c), SECTOR_META, f->sector)) != OS_OK)
        return st;
    if (!dot_entry(f->sector + DIR_ENTRADA, 1))
        return OS_CORRUPT;
    above = le16(f->sector + DIR_ENTRADA + DIR_FSTCLUSLO);
    if (above == 1 || above > f->clusters + 1)
        return OS_CORRUPT;
    for (dir_start(&p, above);; ) {
        if ((st = dir_lba(f, &p, &lba)) != OS_OK)
            return st == OS_NOT_FOUND ? OS_CORRUPT : st;
        if ((st = leer_sector(f, lba, SECTOR_META, f->sector)) != OS_OK)
            return st;
        for (k = 0; k < DIR_POR_SECTOR; k++) {
            const uint8_t *d = f->sector + k * DIR_ENTRADA;

            if (d[0] == 0)
                return OS_CORRUPT;
            if (skipped_entry(d) || !(d[DIR_ATTR] & ATTR_DIRECTORY) || (above != 0 && dot_entry(d, p.e + k)) ||
                le16(d + DIR_FSTCLUSLO) != c)
                continue;
            if ((st = entry_data(f, d, &clus, &tam, &at)) != OS_OK)
                return st;
            *up = IDENTITY(above, p.e + k);
            return take_use(f, *up, lba, k * DIR_ENTRADA, clus, tam, at);
        }
        if ((st = dir_next(f, &p)) != OS_OK)
            return st;
    }
}

/* pfs.h (Spec SG, R3; 4.6): one write, the 11 bytes of the name; every other byte of the entry stays. */
static enum os_status rename(void *ctx, uint32_t id, const char *n, uint32_t largo)
{
    struct files_fat16 *f = ctx;
    const struct fat16_entrada *s = live_slot(f, id);
    char corto[11];
    uint32_t i;
    enum os_status st = stored_name(n, largo, corto);

    if (st != OS_OK)
        return st;
    if (s == 0)
        return OS_INTERNAL;   /* not reached: the LFS passes an id of buscar */
    if ((st = leer_sector(f, s->lba, SECTOR_META, f->sector)) != OS_OK)
        return st;
    for (i = 0; i < 11; i++)
        f->sector[s->offset + i] = (uint8_t)corto[i];
    return escribir_sector(f, s->lba, f->sector);
}

/*
 * pfs.h (Spec SG, R3; 4.6): one write of the entry of id. The last access has a
 * date only (p. 23). The directory bit, the volume label and the two reserved
 * bits of DIR_Attr keep their values.
 */
static enum os_status set_stat(void *ctx, uint32_t id, uint32_t mask, const struct files_stat *o)
{
    struct files_fat16 *f = ctx;
    struct fat16_entrada *s = find_slot(f, id);
    uint32_t cd = 0, ct = 0, ch = 0, ad = 0, wd = 0, wt = 0, skip = 0;
    uint8_t *d;
    enum os_status st;

    if (s == 0 || s->removed)
        return OS_INTERNAL;   /* not reached: the LFS asks for an id that it uses */
    if (((mask & GEN_FILES_VALID_CREATED) && !time_to_fat(o->created, &cd, &ct, &ch)) ||
        ((mask & GEN_FILES_VALID_ACCESSED) && !time_to_fat(o->accessed, &ad, &skip, &skip)) ||
        ((mask & GEN_FILES_VALID_WRITTEN) && !time_to_fat(o->written, &wd, &wt, &skip)))
        return OS_INVALID_ARGUMENT;
    if ((st = leer_sector(f, s->lba, SECTOR_META, f->sector)) != OS_OK)
        return st;
    d = f->sector + s->offset;
    if (mask & GEN_FILES_SET_ATTRIBUTES)
        d[DIR_ATTR] = (uint8_t)((d[DIR_ATTR] & ~fat_attrs(FILES_ATTR_ALL)) | fat_attrs(o->attr));
    if (mask & GEN_FILES_VALID_CREATED) {
        d[DIR_CRTTENTH] = (uint8_t)ch;
        poner16(d + DIR_CRTTIME, ct);
        poner16(d + DIR_CRTDATE, cd);
    }
    if (mask & GEN_FILES_VALID_ACCESSED)
        poner16(d + DIR_LSTACCDATE, ad);
    if (mask & GEN_FILES_VALID_WRITTEN) {
        poner16(d + DIR_WRTTIME, wt);
        poner16(d + DIR_WRTDATE, wd);
    }
    if ((st = write_entry(f, s)) == OS_OK)
        s->attr = d[DIR_ATTR];
    return st;
}

/* Bytes of the free clusters of FAT1 (p. 18: entry 0), in *bytes, from the
 * count that the PFS keeps (D-351, 1). The status of a failed read of FAT1,
 * never «no space» (BUG-022); the failure also stays in diag and fallas for
 * COM2. */
static enum os_status libre(void *ctx, uint64_t *bytes)
{
    struct files_fat16 *f = ctx;
    enum os_status st;

    *bytes = 0;
    if ((st = know_free(f)) != OS_OK)
        return st;
    *bytes = (uint64_t)f->free_clusters * bytes_por_cluster(f);
    return OS_OK;
}

/* --- Interface: the read-only mode (D-334, 12) ----------------------------------------- */

static enum os_status crear_lectura(void *ctx, uint32_t dir, const char *n, uint32_t largo, uint64_t keep, uint32_t *id)
{
    (void)keep;
    (void)ctx;
    (void)dir;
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
    pfs->unit = bytes_por_cluster(f);   /* the allocation unit: one cluster */
    pfs->buscar = buscar;
    pfs->tam = tam;
    pfs->leer = leer;
    pfs->crear = escritura ? crear : crear_lectura;
    pfs->entry_fits = escritura ? entry_fits : 0;
    pfs->make_dir = escritura ? make_dir : 0;
    pfs->empty = empty;
    pfs->parent = parent;
    pfs->quitar = escritura ? quitar : quitar_lectura;
    pfs->crecer = escritura ? crecer : crecer_lectura;
    pfs->truncar = escritura ? truncar : truncar_lectura;
    pfs->escribir = escritura ? escribir : escribir_lectura;
    pfs->libre = escritura ? libre : libre_lectura;
    pfs->list = list;
    pfs->stat = stat;
    pfs->can_unlink = can_unlink;
    pfs->rename = escritura ? rename : 0;
    pfs->set_stat = escritura ? set_stat : 0;
    pfs->release = release_use;
}
