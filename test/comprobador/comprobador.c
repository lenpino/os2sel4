/*
 * Host consistency checker of a FAT16 volume (Spec H9, «H9c», R2). See
 * comprobador.h. «p. N» is a page of misc/fatspec.pdf.
 */

#include "comprobador.h"

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#define SECTOR 512u
#define MAX_CLUSTERES 65536u   /* a FAT16 volume has fewer than 65 525 clusters (p. 15) */
#define PROFUNDIDAD 16u        /* nesting of subdirectories followed */

/* The geometry of the volume (p. 13 and 14), read by this checker alone. */
struct volumen {
    const uint8_t *b;
    uint64_t sectores;
    uint32_t sec_clus, resv, nfats, raiz_ent, fatsz, total;
    uint32_t raiz_ini, raiz_sec, datos_ini, clusteres;
    uint8_t media;
};

static const char *const nombres[COMP_TIPOS] = {
    "bpb", "fat0", "copias", "valor", "entrada", "repetida", "cadena", "tamano", "compartido", "perdido",
};

static uint8_t marca[MAX_CLUSTERES + 2u];   /* 1: reached by an entry */

const char *comp_nombre(enum comp_tipo t)
{
    return t < COMP_TIPOS ? nombres[t] : "?";
}

static uint32_t u16(const uint8_t *p)
{
    return (uint32_t)p[0] | (uint32_t)p[1] << 8;
}

static uint32_t u32(const uint8_t *p)
{
    return u16(p) | u16(p + 2) << 16;
}

static void hallazgo(struct comp_informe *inf, enum comp_tipo t, const char *fmt, ...)
{
    va_list ap;
    int n;

    inf->cuenta[t]++;
    inf->total++;
    if (inf->largo + 160u >= sizeof inf->texto)
        return;
    n = snprintf(inf->texto + inf->largo, sizeof inf->texto - inf->largo, "%s: ", nombres[t]);
    if (n > 0)
        inf->largo += (size_t)n;
    va_start(ap, fmt);
    n = vsnprintf(inf->texto + inf->largo, sizeof inf->texto - inf->largo, fmt, ap);
    va_end(ap);
    if (n > 0)
        inf->largo += (size_t)n < sizeof inf->texto - inf->largo ? (size_t)n : sizeof inf->texto - inf->largo - 1u;
    if (inf->largo + 1u < sizeof inf->texto) {
        inf->texto[inf->largo++] = '\n';
        inf->texto[inf->largo] = 0;
    }
}

/* FAT entry of cluster c in copy k (p. 15 and 16). */
static uint32_t fat(const struct volumen *v, uint32_t k, uint32_t c)
{
    return u16(v->b + ((uint64_t)v->resv + (uint64_t)k * v->fatsz) * SECTOR + (uint64_t)c * 2u);
}

static const uint8_t *cluster(const struct volumen *v, uint32_t c)
{
    return v->b + ((uint64_t)v->datos_ini + (uint64_t)(c - 2u) * v->sec_clus) * SECTOR;
}

/* --- BPB (p. 9 to 15) -------------------------------------------------------------- */

static int bpb(struct volumen *v, struct comp_informe *inf)
{
    const uint8_t *b = v->b;
    uint32_t bps = u16(b + 11), tot16 = u16(b + 19), tot32 = u32(b + 32);
    uint64_t ocupado;

    if (v->sectores < 1 || b[510] != 0x55 || b[511] != 0xAA) {
        hallazgo(inf, COMP_BPB, "no 0x55 0xAA at bytes 510 and 511 (p. 13)");
        return 0;
    }
    v->sec_clus = b[13];
    v->resv = u16(b + 14);
    v->nfats = b[16];
    v->raiz_ent = u16(b + 17);
    v->media = b[21];
    v->fatsz = u16(b + 22);
    v->total = tot16 != 0 ? tot16 : tot32;
    if (bps != SECTOR || v->sec_clus == 0 || (v->sec_clus & (v->sec_clus - 1u)) != 0 || v->resv == 0 ||
        v->nfats == 0 || v->raiz_ent == 0 || (v->raiz_ent * 32u) % SECTOR != 0 || v->fatsz == 0 || v->total == 0) {
        hallazgo(inf, COMP_BPB, "BPB field out of the rules of p. 9 and 10, or not a 512-byte FAT16 BPB");
        return 0;
    }
    if (v->total > v->sectores) {
        hallazgo(inf, COMP_BPB, "TotSec %u beyond the %llu sectors available (p. 13)", v->total,
                 (unsigned long long)v->sectores);
        return 0;
    }
    v->raiz_sec = v->raiz_ent * 32u / SECTOR;
    v->raiz_ini = v->resv + v->nfats * v->fatsz;            /* p. 22 */
    ocupado = (uint64_t)v->raiz_ini + v->raiz_sec;
    if (ocupado >= v->total) {
        hallazgo(inf, COMP_BPB, "no data region (p. 14)");
        return 0;
    }
    v->datos_ini = (uint32_t)ocupado;                        /* FirstDataSector, p. 14 */
    v->clusteres = (v->total - v->datos_ini) / v->sec_clus;  /* CountofClusters, p. 14 */
    if (v->clusteres < 4085u || v->clusteres >= 65525u) {   /* p. 15 */
        hallazgo(inf, COMP_BPB, "CountofClusters %u is not FAT16 (p. 15)", v->clusteres);
        return 0;
    }
    if ((uint64_t)v->fatsz * SECTOR / 2u < (uint64_t)v->clusteres + 2u) {
        hallazgo(inf, COMP_BPB, "the FAT has fewer entries than CountofClusters + 2 (p. 15)");
        return 0;
    }
    return 1;
}

/* --- FAT (p. 15 to 18) -------------------------------------------------------------- */

static void fats(const struct volumen *v, struct comp_informe *inf)
{
    uint32_t k, c, e;

    if (fat(v, 0, 0) != (0xFF00u | v->media))
        hallazgo(inf, COMP_FAT0, "FAT[0] = 0x%04X, BPB_Media 0x%02X", fat(v, 0, 0), v->media);
    for (k = 1; k < v->nfats; k++) {
        const uint8_t *a = v->b + (uint64_t)v->resv * SECTOR, *b = a + (uint64_t)k * v->fatsz * SECTOR;

        if (memcmp(a, b, (size_t)v->fatsz * SECTOR) != 0) {
            for (c = 0; c < v->fatsz * SECTOR / 2u && fat(v, 0, c) == fat(v, k, c); c++)
                ;
            hallazgo(inf, COMP_COPIAS, "FAT%u differs from FAT1, first at entry %u", k + 1u, c);
        }
    }
    for (c = 2; c <= v->clusteres + 1u; c++) {
        e = fat(v, 0, c);
        if (e == 1u || (e > v->clusteres + 1u && e < 0xFFF7u))
            hallazgo(inf, COMP_VALOR, "cluster %u: entry 0x%04X", c, e);
        else if (e == 0u)
            inf->clusteres_libres++;
    }
}

/* --- Chains --------------------------------------------------------------------------- */

/*
 * Follows the chain from c, marking each cluster; *n is its length. 0 if
 * the chain breaks a rule (reported), 1 if it ends with an end mark.
 */
static int cadena(const struct volumen *v, uint32_t c, const char *quien, uint32_t *n, struct comp_informe *inf)
{
    uint32_t e;

    *n = 0;
    for (;;) {
        if (c < 2u || c > v->clusteres + 1u) {
            hallazgo(inf, COMP_CADENA, "%s: cluster %u out of range after %u clusters", quien, c, *n);
            return 0;
        }
        if (marca[c]) {
            hallazgo(inf, COMP_COMPARTIDO, "%s: cluster %u already reached", quien, c);
            return 0;
        }
        marca[c] = 1;
        (*n)++;
        e = fat(v, 0, c);
        if (e >= 0xFFF8u)
            return 1;
        if (e == 0u || e == 0xFFF7u) {
            hallazgo(inf, COMP_CADENA, "%s: cluster %u is followed by %s", quien, c, e == 0 ? "a free entry" : "a bad cluster");
            return 0;
        }
        c = e;
    }
}

/* --- Directories (p. 23 to 25) ------------------------------------------------------------ */

/* A byte that a short name may hold (p. 24); 0x05 only in byte 0 (p. 23). */
static int byte_legal(uint8_t c, uint32_t i)
{
    static const char ilegales[] = "\"*+,./:;<=>?[\\]|";

    if (c == 0x05u)
        return i == 0;
    if (c < 0x20u || (c >= 'a' && c <= 'z'))   /* lower case is not allowed (p. 24) */
        return 0;
    return strchr(ilegales, c) == NULL;
}

static void nombre_texto(const uint8_t *d, char *t)
{
    uint32_t i, k = 0;

    for (i = 0; i < 11; i++) {
        if (i == 8)
            t[k++] = '.';
        t[k++] = (char)(d[i] >= 0x20u && d[i] < 0x7Fu ? d[i] : '?');
    }
    t[k] = 0;
}

static void directorio(const struct volumen *v, uint32_t primero, uint32_t padre, uint32_t nivel,
                       struct comp_informe *inf);

/*
 * The entries of one directory: n entries at e[], in the root (primero 0)
 * or in the subdirectory whose first cluster is primero, child of padre.
 */
static void entradas(const struct volumen *v, const uint8_t *const *bloque, uint32_t nbloques, uint32_t por_bloque,
                     uint32_t primero, uint32_t padre, uint32_t nivel, struct comp_informe *inf)
{
    uint32_t total = nbloques * por_bloque, i, j, k;

    for (i = 0; i < total; i++) {
        const uint8_t *d = bloque[i / por_bloque] + (i % por_bloque) * 32u;
        uint32_t attr = d[11], clus = u16(d + 26), tam = u32(d + 28), n = 0, bc = v->sec_clus * SECTOR;
        char t[16];

        /* «.» and «..» open a subdirectory (p. 25). They are checked before
         * an end, a free entry or a long name is accepted, so a subdirectory
         * whose first entry is 0 is a finding (BUG-023). Each is a
         * directory, not a volume label: the bit 0x08 is a finding too, one
         * per entry. */
        if (primero != 0 && i < 2) {
            static const char punto[11] = {'.', ' ', ' ', ' ', ' ', ' ', ' ', ' ', ' ', ' ', ' '};
            static const char puntos[11] = {'.', '.', ' ', ' ', ' ', ' ', ' ', ' ', ' ', ' ', ' '};

            if (memcmp(d, i == 0 ? punto : puntos, 11) != 0 || !(attr & 0x10u) || (attr & 0x08u) ||
                clus != (i == 0 ? primero : padre))
                hallazgo(inf, COMP_ENTRADA, "subdirectory at cluster %u: entry %u is not «%s» (p. 25)", primero,
                         i, i == 0 ? "." : "..");
            else if ((attr & 0xC0u) != 0)
                hallazgo(inf, COMP_ENTRADA, "subdirectory at cluster %u: entry %u: reserved attribute bits "
                         "0x%02X (p. 23)", primero, i, attr);
            continue;
        }
        if (d[0] == 0)
            return;   /* the end of the directory (p. 23) */
        if (d[0] == 0xE5u || (attr & 0x3Fu) == 0x0Fu)
            continue;   /* free, or a long-name entry (p. 26) */
        nombre_texto(d, t);
        if ((attr & 0xC0u) != 0)
            hallazgo(inf, COMP_ENTRADA, "%s: reserved attribute bits 0x%02X (p. 23)", t, attr);
        if (attr & 0x08u) {   /* a volume label: the root only, no data (p. 23) */
            if (primero != 0 || clus != 0 || tam != 0)
                hallazgo(inf, COMP_ENTRADA, "%s: volume label outside the root or with data", t);
            continue;
        }
        for (j = 0; j < 11; j++) {
            if (!byte_legal(d[j], j) || (j == 0 && d[j] == 0x20u)) {
                hallazgo(inf, COMP_ENTRADA, "%s: byte %u (0x%02X) not legal in a short name (p. 24)", t, j, d[j]);
                break;
            }
        }
        for (k = 0; k < i; k++) {
            const uint8_t *o = bloque[k / por_bloque] + (k % por_bloque) * 32u;

            if (o[0] != 0xE5u && (o[11] & 0x3Fu) != 0x0Fu && !(o[11] & 0x08u) && memcmp(o, d, 11) == 0) {
                hallazgo(inf, COMP_REPETIDA, "%s: the name of an earlier entry", t);
                break;
            }
        }
        if (attr & 0x10u) {   /* a subdirectory: size 0, a chain of its own (p. 23 and 25) */
            inf->directorios++;
            if (tam != 0)
                hallazgo(inf, COMP_ENTRADA, "%s: directory with size %u", t, tam);
            if (clus == 0) {
                hallazgo(inf, COMP_ENTRADA, "%s: directory without a cluster", t);
                continue;
            }
            if (cadena(v, clus, t, &n, inf) && nivel < PROFUNDIDAD)
                directorio(v, clus, primero, nivel + 1u, inf);
            continue;
        }
        inf->archivos++;
        if (tam == 0) {   /* a file of length 0 has first cluster 0 (p. 17) */
            if (clus != 0)
                hallazgo(inf, COMP_TAMANO, "%s: size 0 with first cluster %u (p. 17)", t, clus);
            continue;
        }
        if (cadena(v, clus, t, &n, inf) && n != (uint32_t)(((uint64_t)tam + bc - 1u) / bc))
            hallazgo(inf, COMP_TAMANO, "%s: %u clusters for %u bytes", t, n, tam);
    }
}

#define MAX_BLOQUES 4096u

static void directorio(const struct volumen *v, uint32_t primero, uint32_t padre, uint32_t nivel,
                       struct comp_informe *inf)
{
    static const uint8_t *bloques[PROFUNDIDAD + 2u][MAX_BLOQUES];
    const uint8_t **b = bloques[nivel];
    uint32_t n = 0, c = primero;

    if (primero == 0) {   /* the root: a fixed region (p. 22) */
        for (n = 0; n < v->raiz_sec; n++)
            b[n] = v->b + ((uint64_t)v->raiz_ini + n) * SECTOR;
        entradas(v, b, n, SECTOR / 32u, 0, 0, nivel, inf);
        return;
    }
    /* A subdirectory: its clusters, already checked by cadena. */
    while (n < MAX_BLOQUES) {
        b[n++] = cluster(v, c);
        c = fat(v, 0, c);
        if (c >= 0xFFF8u || c < 2u || c > v->clusteres + 1u)
            break;
    }
    entradas(v, b, n, v->sec_clus * SECTOR / 32u, primero, padre, nivel, inf);
}

/* --- Entry point ------------------------------------------------------------------------ */

uint32_t comp_comprobar(const uint8_t *vol, uint64_t sectores, struct comp_informe *inf)
{
    struct volumen v;
    uint32_t c, e;

    memset(inf, 0, sizeof *inf);
    memset(&v, 0, sizeof v);
    memset(marca, 0, sizeof marca);
    v.b = vol;
    v.sectores = sectores;
    if (!bpb(&v, inf))
        return inf->total;
    fats(&v, inf);
    directorio(&v, 0, 0, 0, inf);
    for (c = 2; c <= v.clusteres + 1u; c++) {
        e = fat(&v, 0, c);
        if (marca[c])
            inf->clusteres_usados++;
        else if (e != 0u && e != 0xFFF7u)
            hallazgo(inf, COMP_PERDIDO, "cluster %u in use (0x%04X) and reached by no entry", c, e);
    }
    return inf->total;
}
