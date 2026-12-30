/*
 * The volume disk of the files server (Spec H9, «H9b», «Model», 3). See
 * disco.h. Every line goes to COM2 and starts with «files: disco» or
 * «files: medida».
 */

#include "disco.h"

#include "ata_pio.h"
#include "ata_puertos.h"
#include "bloques.h"
#include "fat16.h"
#include "kal42_boot.h"
#include "particion.h"
#include "submit.h"

#ifdef OS2_FILES_MEDIDA
#include "clock.h"
#endif

/*
 * Spec H10, H10b (D-344, 8): the FAT PFS keeps one element per identity in
 * use. At most every open object and every hold use one at the same time,
 * plus those of one request.
 */
_Static_assert(FILES_MAX_ABIERTOS + FILES_HOLDS + FILES_REQUEST_IDS <= FAT16_IDS_MAX,
               "the identity table of the FAT PFS is smaller than its users");

static struct ata_disco ata;
static struct blq_immediate port;      /* the port driver, which completes at once */
static struct blq_wait_view blocks;    /* and its requests, which may wait (Spec SR, 4.1) */
static struct blq_particion part;
static struct files_fat16 fat;
static uint16_t ident[ATA_ID_PALABRAS];
static uint32_t vol_disco = FILES_MAX_VOLUMENES;
static uint32_t fallas_vistas;

static void dec(const char *nombre, uint64_t v)
{
    kal42_puts(" ");
    kal42_puts(nombre);
    kal42_puts("=");
    kal42_put_dec(v);
}

static void hex(const char *nombre, uint64_t v)
{
    kal42_puts(" ");
    kal42_puts(nombre);
    kal42_puts("=");
    kal42_put_hex(v);
}

/* The record of a failure of the device, as lib/bloques keeps it. */
static void registro(const struct blq_diagnostico *d)
{
    dec("resultado", d->resultado);
    dec("op", d->operacion);
    dec("lba", d->lba);
    dec("n", d->n);
    hex("fase", d->fase);
    hex("estado", d->estado);
    hex("error", d->error);
    dec("hay_error", d->hay_error);
}

/* «files: disco sin montar motivo=<paso> valor=<n>», with the record when there is one. */
static int sin_montar(const char *paso, uint32_t valor, const struct blq_diagnostico *d)
{
    kal42_puts("files: disco sin montar motivo=");
    kal42_puts(paso);
    dec("valor", valor);
    if (d != 0)
        registro(d);
    kal42_puts("\n");
    return 0;
}

#ifdef OS2_FILES_FALLA_MARCA
#include "pfs.h"

/*
 * Injected device failure (Spec H9, «H9c», R3, item 3; image h9c only): a
 * view over the partition that refuses, as the device would, the write of
 * any sector that starts with the 16 bytes of FALLA_MARCA, and passes every
 * other request unchanged. H9CR3.EXE writes that mark at the start of the
 * third chunk of one DosWrite, so that the call reaches DosWrite with
 * IO_ERROR through the real io.write demultiplexer. Nothing else writes it:
 * the cases of H9COS2.EXE and the native client never contain the mark.
 */
static const uint8_t falla_marca[16] = { 'H', '9', 'C', '-', 'F', 'A', 'L', 'L', 'A', '-', 'D', 'I', 'S', 'C', 'O', '!' };
static struct blq_dispositivo falla_vista;
static const struct blq_dispositivo *falla_debajo;

static void falla_info(void *ctx, struct blq_info *info)
{
    (void)ctx;
    falla_debajo->info(falla_debajo->ctx, info);
}

static enum blq_resultado falla_leer(void *ctx, uint64_t lba, uint32_t n, uint8_t *buf, struct blq_diagnostico *diag)
{
    (void)ctx;
    return falla_debajo->leer(falla_debajo->ctx, lba, n, buf, diag);
}

static enum blq_resultado falla_escribir(void *ctx, uint64_t lba, uint32_t n, const uint8_t *buf,
                                         struct blq_diagnostico *diag)
{
    uint32_t s, i;

    (void)ctx;
    for (s = 0; s < n; s++) {
        for (i = 0; i < sizeof falla_marca && buf[s * BLQ_SECTOR + i] == falla_marca[i]; i++)
            ;
        if (i == sizeof falla_marca) {
            blq_diagnosticar(diag, BLQ_ERROR_DISPOSITIVO, BLQ_OP_ESCRIBIR, lba + s, 1, BLQ_FASE_DISPOSITIVO, 0, 0, 0);
            kal42_puts("files: disco falla inyectada");
            dec("lba", lba + s);
            kal42_puts("\n");
            return BLQ_ERROR_DISPOSITIVO;
        }
    }
    return falla_debajo->escribir(falla_debajo->ctx, lba, n, buf, diag);
}

static enum blq_resultado falla_vaciar(void *ctx, struct blq_diagnostico *diag)
{
    (void)ctx;
    return falla_debajo->vaciar(falla_debajo->ctx, diag);
}

/*
 * Injected lack of space in a later chunk (Spec H9, «H9c», R3, item 3; image
 * h9c only): the PFS of disk, wrapped, answers NO_MEMORY to every crecer of
 * the file TARDE.TXT beyond 32 768 bytes, without calling fat16.c, so nothing
 * changes on the volume, as crecer itself does without clusters (D-334, 14).
 * The third chunk of a DosWrite of 40 000 bytes then ends the call with
 * NO_MEMORY through the real LFS, io.write demultiplexer, monitor and
 * DosWrite stub. It stands for another writer that took the last cluster
 * between the chunks: two OS/2 threads of the same priority do not
 * interleave there, because seL4 gives the CPU back to the caller of files
 * when files replies (observed in R3; report, section «DosWrite end to end»).
 * Every other operation goes to fat16.c unchanged.
 */
#define TARDE_LIMITE 32768u
static const char tarde_nombre[] = "TARDE.TXT";
static struct files_pfs tarde_real;
static uint32_t tarde_id = 0xFFFFFFFFu;

static void tarde_recordar(enum os_status st, const char *n, uint32_t largo, const uint32_t *id)
{
    if (st == OS_OK && files_nombres_iguales(FILES_COMPARA_ASCII, n, largo, tarde_nombre, sizeof tarde_nombre - 1u))
        tarde_id = *id;
}

static enum os_status tarde_buscar(void *ctx, uint32_t dir, const char *n, uint32_t largo, uint32_t *id,
                                   uint32_t *attr)
{
    enum os_status st = tarde_real.buscar(ctx, dir, n, largo, id, attr);

    tarde_recordar(st, n, largo, id);
    return st;
}

static enum os_status tarde_crear(void *ctx, uint32_t dir, const char *n, uint32_t largo, uint64_t keep, uint32_t *id)
{
    enum os_status st = tarde_real.crear(ctx, dir, n, largo, keep, id);

    tarde_recordar(st, n, largo, id);
    return st;
}

static enum os_status tarde_crecer(void *ctx, uint32_t id, uint64_t tam)
{
    if (id == tarde_id && tam > TARDE_LIMITE) {
        kal42_puts("files: disco sin espacio inyectado");
        dec("tam", tam);
        kal42_puts("\n");
        return OS_NO_MEMORY;
    }
    return tarde_real.crecer(ctx, id, tam);
}

static void tarde_envolver(struct files_pfs *pfs)
{
    tarde_real = *pfs;
    pfs->buscar = tarde_buscar;
    pfs->crear = tarde_crear;
    pfs->crecer = tarde_crecer;
}

static void falla_envolver(const struct blq_dispositivo *debajo)
{
    falla_debajo = debajo;
    falla_vista.ctx = 0;
    falla_vista.info = falla_info;
    falla_vista.leer = falla_leer;
    falla_vista.escribir = falla_escribir;
    falla_vista.vaciar = falla_vaciar;
}
#endif

#ifdef OS2_FILES_FALLA_LECTURA
/*
 * Injected failure of a read (Spec H10, H10a; D-343, 8; image h10a only): a
 * view over the partition that refuses, as the device would, the read of any
 * sector that starts with the 16 bytes of LECTURA_MARCA, and passes every
 * other request unchanged. Only E:\FALLA.EXE of the disk of h10a carries the
 * mark, at the start of its second sector (scripts/h10a.py), so its load
 * meets the failure in the middle of the read, after the hold.
 */
static const uint8_t lectura_marca[16] = { 'H', '1', '0', 'A', '-', 'F', 'A', 'L', 'L', 'A', '-', 'L', 'E', 'E', 'R', '!' };
static struct blq_dispositivo lectura_vista;
static const struct blq_dispositivo *lectura_debajo;

static void lectura_info(void *ctx, struct blq_info *info)
{
    (void)ctx;
    lectura_debajo->info(lectura_debajo->ctx, info);
}

static enum blq_resultado lectura_leer(void *ctx, uint64_t lba, uint32_t n, uint8_t *buf,
                                       struct blq_diagnostico *diag)
{
    enum blq_resultado r;
    uint32_t s, i;

    (void)ctx;
    if ((r = lectura_debajo->leer(lectura_debajo->ctx, lba, n, buf, diag)) != BLQ_OK)
        return r;
    for (s = 0; s < n; s++) {
        for (i = 0; i < sizeof lectura_marca && buf[s * BLQ_SECTOR + i] == lectura_marca[i]; i++)
            ;
        if (i == sizeof lectura_marca) {
            blq_diagnosticar(diag, BLQ_ERROR_DISPOSITIVO, BLQ_OP_LEER, lba + s, 1, BLQ_FASE_DISPOSITIVO, 0, 0, 0);
            kal42_puts("files: disco falla de lectura inyectada");
            dec("lba", lba + s);
            kal42_puts("\n");
            return BLQ_ERROR_DISPOSITIVO;
        }
    }
    return BLQ_OK;
}

static enum blq_resultado lectura_escribir(void *ctx, uint64_t lba, uint32_t n, const uint8_t *buf,
                                           struct blq_diagnostico *diag)
{
    (void)ctx;
    return lectura_debajo->escribir(lectura_debajo->ctx, lba, n, buf, diag);
}

static enum blq_resultado lectura_vaciar(void *ctx, struct blq_diagnostico *diag)
{
    (void)ctx;
    return lectura_debajo->vaciar(lectura_debajo->ctx, diag);
}

static void lectura_envolver(const struct blq_dispositivo *debajo)
{
    lectura_debajo = debajo;
    lectura_vista.ctx = 0;
    lectura_vista.info = lectura_info;
    lectura_vista.leer = lectura_leer;
    lectura_vista.escribir = lectura_escribir;
    lectura_vista.vaciar = lectura_vaciar;
}
#endif

int files_disco_montar(struct files_fs *fs, const struct blq_waiter *waiter)
{
    struct ata_puertos io;
    struct blq_diagnostico d;
    struct blq_mbr_entrada e;
    struct files_pfs pfs;
    enum blq_resultado r;
    enum blq_mbr m;
    enum fat16_montaje f;
    enum os_status st;

    ata_puertos_sel4(&io);
    r = ata_iniciar(&ata, &io, ident, &d);
    if (r != BLQ_OK)
        return sin_montar("identify", r, &d);
    kal42_puts("files: disco identify");
    dec("sectores", ata.sectores);
    kal42_puts("\n");
    /* The only use of the raw device (D-331, precision of 11 December 2026). */
    blq_immediate_init(&port, &ata.dispositivo);
    blq_wait_view_init(&blocks, &port.async, waiter);
    m = blq_particion_abrir(&part, &blocks.device, &e, &d);
    if (m != BLQ_MBR_OK)
        return sin_montar("mbr", m, m == BLQ_MBR_ERROR_DISPOSITIVO ? &d : 0);
#ifdef OS2_FILES_FALLA_MARCA
    falla_envolver(&part.vista);
    f = files_fat16_montar(&fat, &falla_vista, &d);
#elif defined(OS2_FILES_FALLA_LECTURA)
    lectura_envolver(&part.vista);
    f = files_fat16_montar(&fat, &lectura_vista, &d);
#else
    f = files_fat16_montar(&fat, &part.vista, &d);
#endif
    if (f != FAT16_OK)
        return sin_montar("fat16", f, f == FAT16_ERROR_DISPOSITIVO ? &d : 0);
    /* D-334 (12): read/write since R3 of H9c, in every image that mounts disk
     * (h9b, h9bn, h9c and h9cn); production does not build this file. */
    files_fat16_pfs(&fat, FAT16_MODO_ESCRITURA, &pfs);
#ifdef OS2_FILES_FALLA_MARCA
    tarde_envolver(&pfs);
#endif
    st = files_montar(fs, "disk", 4, &pfs, &vol_disco);
    if (st != OS_OK) {
        vol_disco = FILES_MAX_VOLUMENES;
        return sin_montar("files_montar", st, 0);
    }
    kal42_puts("files: disco montado volumen=disk");
    dec("inicio", part.inicio);
    dec("sectores", part.sectores);
    dec("clusters", fat.clusters);
    dec("raiz", fat.raiz_inicio);
    dec("datos", fat.datos_inicio);
    kal42_puts("\n");
    return 1;
}

void files_disco_fallas(uint32_t vol)
{
    if (vol != vol_disco || fat.fallas == fallas_vistas)
        return;
    fallas_vistas = fat.fallas;
    kal42_puts("files: disco falla");
    dec("fallas", fat.fallas);
    registro(&fat.diag);
    kal42_puts("\n");
}

#ifdef OS2_FILES_MEDIDA
/* --- Measurements of D-324 (h9bn and h9cm) --------------------------------------------------- */

#define MEDIDAS_MAX 2048u   /* the requests of h9cm, about 950 (test/h9cm/h9cmc.c) */

static uint64_t medidas[MEDIDAS_MAX];
static uint32_t medidas_op[MEDIDAS_MAX];
static uint32_t n_medidas, perdidas;

int files_disco_hold(const struct files_fs *fs, uint32_t hold)
{
    uint32_t i = FILES_RETENCION_INDICE(hold);

    return i < FILES_HOLDS && fs->ret[i].usado && !fs->ret[i].ended && fs->ret[i].vol == vol_disco;
}

int files_disco_ruta(const uint8_t *nombre, uint32_t largo)
{
    static const char prefijo[] = "/disk";
    const uint32_t n = sizeof prefijo - 1u;
    uint32_t i;

    if (largo < n || (largo > n && nombre[n] != '/'))
        return 0;
    for (i = 0; i < n; i++) {
        if (nombre[i] != (uint8_t)prefijo[i])
            return 0;
    }
    return 1;
}

int files_disco_handle(const struct files_fs *fs, uint32_t pid, os_handle_t h)
{
    os_objid_t obj;
    uint64_t k;

    if (vol_disco == FILES_MAX_VOLUMENES || objref_validar(&fs->refs, pid, h, 0, &obj) != OS_OK)
        return 0;
    k = os_objid_v(obj);
    return k < FILES_MAX_ABIERTOS && fs->ab[k].usado && fs->ab[k].vol == vol_disco;
}

void files_disco_medir(uint32_t op, uint64_t ciclos)
{
    if (n_medidas == MEDIDAS_MAX) {
        perdidas++;
        return;
    }
    medidas_op[n_medidas] = op;
    medidas[n_medidas++] = ciclos;
}

void files_disco_medidas(void)
{
    static const char *const nombres[] = { "open", "read", "write", "list" };   /* enum files_medida_op */
    uint32_t i;

    if (n_medidas == 0 && perdidas == 0)
        return;
    for (i = 0; i < n_medidas; i++) {
        kal42_puts("files: medida op=");
        kal42_puts(nombres[medidas_op[i]]);
        dec("ciclos", medidas[i]);
        kal42_puts("\n");
    }
    kal42_puts("files: medida fin");
    dec("muestras", n_medidas);
    dec("perdidas", perdidas);
    kal42_puts("\n");
    n_medidas = 0;
    perdidas = 0;
}
#endif
