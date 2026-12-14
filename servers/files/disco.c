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

#ifdef OS2_FILES_MEDIDA
#include "clock.h"
#endif

static struct ata_disco ata;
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

int files_disco_montar(struct files_fs *fs)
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
    m = blq_particion_abrir(&part, &ata.dispositivo, &e, &d);
    if (m != BLQ_MBR_OK)
        return sin_montar("mbr", m, m == BLQ_MBR_ERROR_DISPOSITIVO ? &d : 0);
    f = files_fat16_montar(&fat, &part.vista, &d);
    if (f != FAT16_OK)
        return sin_montar("fat16", f, f == FAT16_ERROR_DISPOSITIVO ? &d : 0);
    files_fat16_pfs(&fat, FAT16_MODO_LECTURA, &pfs);   /* D-334 (12): read-only until R3 of H9c */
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

void files_disco_fallas(void)
{
    if (vol_disco == FILES_MAX_VOLUMENES || fat.fallas == fallas_vistas)
        return;
    fallas_vistas = fat.fallas;
    kal42_puts("files: disco falla");
    dec("fallas", fat.fallas);
    registro(&fat.diag);
    kal42_puts("\n");
}

#ifdef OS2_FILES_MEDIDA
/* --- Measurements of D-324 (h9bn only) --------------------------------------------------- */

#define MEDIDAS_MAX 512u

static uint64_t medidas[MEDIDAS_MAX];
static uint32_t medidas_op[MEDIDAS_MAX];
static uint32_t n_medidas, perdidas;

int files_disco_ruta(const uint8_t *nombre, uint32_t largo)
{
    static const char prefijo[] = "/disk/";
    uint32_t i;

    if (largo < sizeof prefijo - 1u)
        return 0;
    for (i = 0; i < sizeof prefijo - 1u; i++) {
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
    uint32_t i;

    if (n_medidas == 0 && perdidas == 0)
        return;
    for (i = 0; i < n_medidas; i++) {
        kal42_puts(medidas_op[i] == 0 ? "files: medida op=open" : "files: medida op=read");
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
