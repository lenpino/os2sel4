/*
 * Host test of the propagation of a write on the FAT16 volume up to the OS/2
 * facade (Spec H9, «H9c», R2, review of 14 December 2026, item 4; D-128;
 * D-224, 3; D-255; D-334, 13 and 14).
 *
 * The guest calls DosWrite through the dispatch that stubgen generates from
 * the real DOSCALLS map (out/gen/monitor/gen_dispatch.c), with the fakes of
 * test/host/ for the guest memory, the transport and the route cache. The
 * fake transport answers io.write with the real LFS (lib/files/files.c) over
 * the real FAT16 PFS (lib/files/fat16.c) on the template of
 * test/fixtures/h9/plantilla/ in RAM. The responder does what the generated
 * demultiplexer of the files server does for io.write
 * (out/gen/servers/files/gen_io_demux.c, through kal42_ipc_io_write of
 * servers/files/servidor.c): the buffer from the window or from the message,
 * files_escribir with the total and the offset of the chunk, and the reply
 * {status, written}.
 *
 * Checked: the APIRET of DosWrite and the value of pcbActual in the guest
 * for a call of 40000 bytes, sent in three chunks through the window
 * (16384, 16384 and 7232 bytes): a complete call; a call that does not fit
 * (D-255, 1); lack of space in a later chunk, from crecer and from the path
 * of D-255 (5) (112); a failure of the device in a later chunk (29); a
 * corrupt chain in the first and in a later chunk (26). With a status other
 * than OK, the monitor writes no output (D-128; D-224, 3): pcbActual keeps
 * what the guest had, because neither 26, 29 nor 112 is in the on_error
 * list of pcbActual (api/doscalls.toml: 5 and 109).
 *
 * UBSan only, like test/host/test_text32.c: the window is at a fixed
 * address that falls in the shadow memory of ASan.
 */

#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>

#include "bloques.h"
#include "falso_guest.h"
#include "falso_objclient.h"
#include "falso_transporte.h"
#include "fat16.h"
#include "files.h"
#include "gen_cspace.h"
#include "gen_dispatch.h"
#include "gen_errors.h"
#include "gen_guest.h"
#include "particion.h"
#include "prueba.h"

int prueba_fallas;
int prueba_checks;

#ifndef PLANTILLA
#define PLANTILLA "test/fixtures/h9/plantilla"
#endif

/* The template (test_fat16_escritura.c): FAT1 at LBA 64, FAT2 at 315, root
 * at 566; clusters of 2048 bytes; 64 110 clusters, 2 to 16 in use. */
#define DISCO 257040u
#define FAT1 64u
#define FAT2 315u
#define RAIZ 566u
#define CLUSTERS 64110u
#define BC 2048u

#define ARGS 0x00100000u
#define DATOS 0x00200000u
#define SALIDA 0x00290000u
#define DOSCALLS 1u
#define INDICE 5u            /* the HFILE, the index of the handle (D-124) */
#define CB 40000u            /* three chunks of the window of 16384 bytes */
#define LLENO 0xEEEEEEEEu    /* pcbActual before the call */

#define PIDS 4u
#define RANURAS 2u

static const struct gen_caller llamador = { GEN_KIND_OS2, 1, 1 };   /* PID index 1, slot 1 */
static const os_procid_t P1 = { 0x100000001ull };
static const os_procid_t P2 = { 0x100000002ull };
static int n_internos;

/* ---- the hooks of the monitor that the generated dispatch links */

void gen_log_unknown(uint32_t id_dll, uint32_t ordinal)
{
    (void)id_dll;
    (void)ordinal;
}

void gen_log_late_fault(uint32_t id_dll, uint32_t ordinal)
{
    (void)id_dll;
    (void)ordinal;
}

void gen_monitor_yield(void)
{
}

void gen_monitor_ldt_alloc(uint32_t addr, uint32_t size, uint32_t flags)
{
    (void)addr;
    (void)size;
    (void)flags;
}

void gen_monitor_ldt_free(uint32_t addr, uint32_t size)
{
    (void)addr;
    (void)size;
}

void gen_monitor_ldt_exit(uint32_t action)
{
    (void)action;
}

uint32_t gen_monitor_context(uint32_t pctx)
{
    (void)pctx;
    return 0;
}

/* Spec H10, H10d, d2, part 2 c: the return of a signal handler, not used here. */
uint32_t gen_monitor_signal_return(uint32_t pctx, uint32_t signal)
{
    (void)pctx;
    (void)signal;
    return 0;
}

uint32_t gen_monitor_ptr16(uint32_t selofs, int escribe, uint32_t *lineal)
{
    (void)selofs;
    (void)escribe;
    (void)lineal;
    return 0;
}

bool gen_monitor_tick_deadline(uint32_t msec, gen_word_t *out)
{
    (void)msec;
    (void)out;
    return false;
}

bool gen_monitor_sem_deadline(uint32_t ms, gen_word_t *out)
{
    (void)ms;
    (void)out;
    return false;
}

bool gen_monitor_open_mode(uint32_t fs_open_mode, gen_word_t *out)
{
    *out = fs_open_mode;
    return false;
}
bool gen_monitor_replace_refusal(uint32_t a, gen_word_t *out) { *out = a; return true; }

bool gen_monitor_dup_target(uint32_t destino, gen_word_t *out)
{
    *out = destino;
    return false;
}

bool gen_monitor_pipe_size(uint32_t cb, gen_word_t *out)
{
    *out = cb;
    return false;
}

uint32_t gen_monitor_file_name(uint32_t addr, uint8_t *buf, uint32_t cap, uint32_t *len)
{
    (void)addr;
    (void)buf;
    (void)cap;
    (void)len;
    return GEN_MONITOR_FILE_NAME_FALLA;
}

uint32_t gen_monitor_exec_block(uint32_t addr, uint32_t addr2, uint32_t addr3, uint8_t *buf, uint32_t cap,
                                uint32_t *len)
{
    (void)addr;
    (void)addr2;
    (void)addr3;
    (void)buf;
    (void)cap;
    (void)len;
    return GEN_MONITOR_EXEC_BLOCK_FALLA;
}

uint32_t gen_raise_exception(uint32_t id_dll, uint32_t ordinal, uint32_t addr, uint32_t escribe, uint32_t selofs)
{
    (void)id_dll;
    (void)ordinal;
    (void)addr;
    (void)escribe;
    (void)selofs;
    return 0xDEADu;
}

uint32_t gen_internal_error(uint32_t id_dll, uint32_t ordinal, uint32_t status)
{
    (void)id_dll;
    (void)ordinal;
    (void)status;
    n_internos++;
    return 0xBEEFu;
}

/* ---- the disk in RAM, the template and the LFS */

struct ram {
    uint8_t *d;
    unsigned escrituras;
    unsigned falla_n;   /* the falla_n-th write fails; 0: none */
};

static struct ram ram;
static uint8_t *plantilla;

static void ram_info(void *ctx, struct blq_info *info)
{
    (void)ctx;
    info->sectores = DISCO;
    info->bytes = BLQ_SECTOR;
}

static enum blq_resultado ram_leer(void *ctx, uint64_t lba, uint32_t n, uint8_t *buf, struct blq_diagnostico *diag)
{
    struct ram *r = ctx;
    enum blq_resultado res = blq_rango(DISCO, BLQ_OP_LEER, lba, n, diag);

    if (res == BLQ_OK)
        memcpy(buf, r->d + lba * BLQ_SECTOR, (size_t)n * BLQ_SECTOR);
    return res;
}

static enum blq_resultado ram_escribir(void *ctx, uint64_t lba, uint32_t n, const uint8_t *buf,
                                       struct blq_diagnostico *diag)
{
    struct ram *r = ctx;
    enum blq_resultado res;

    r->escrituras++;
    if (r->falla_n != 0 && r->escrituras == r->falla_n) {
        blq_diagnosticar(diag, BLQ_ERROR_DISPOSITIVO, BLQ_OP_ESCRIBIR, lba, n, BLQ_FASE_DISPOSITIVO, 0x51, 0x10, 1);
        return BLQ_ERROR_DISPOSITIVO;
    }
    res = blq_rango(DISCO, BLQ_OP_ESCRIBIR, lba, n, diag);
    if (res == BLQ_OK)
        memcpy(r->d + lba * BLQ_SECTOR, buf, (size_t)n * BLQ_SECTOR);
    return res;
}

static enum blq_resultado ram_vaciar(void *ctx, struct blq_diagnostico *diag)
{
    (void)ctx;
    (void)diag;
    return BLQ_OK;
}

static const struct blq_dispositivo disco = {&ram, ram_info, ram_leer, ram_escribir, ram_vaciar};

static void leer_plantilla(void)
{
    char ruta[1024], linea[256];
    unsigned long long total = 0, a, n;
    FILE *idx, *bin;

    plantilla = ASIGNADO((uint8_t *)calloc(DISCO, BLQ_SECTOR));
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
            (total != DISCO || a + n > DISCO || fread(plantilla + a * BLQ_SECTOR, BLQ_SECTOR, n, bin) != n)) {
            fprintf(stderr, "plantilla inválida\n");
            exit(2);
        }
    }
    fclose(idx);
    fclose(bin);
}

static struct blq_particion part;
static struct blq_mbr_entrada mbr;
static struct blq_diagnostico diag;
static struct files_fat16 fat;
static uint32_t vigente[PIDS];
static struct files_reserva reserva[PIDS * RANURAS];
static struct files_fs fs;
static struct files_pfs pfs;
static uint32_t vol;

static void poner16(uint64_t lba, uint32_t off, uint32_t v)
{
    ram.d[lba * BLQ_SECTOR + off] = (uint8_t)v;
    ram.d[lba * BLQ_SECTOR + off + 1] = (uint8_t)(v >> 8);
}

static void fat_ambas(uint32_t c, uint32_t v)
{
    poner16(FAT1 + c * 2u / BLQ_SECTOR, c * 2u % BLQ_SECTOR, v);
    poner16(FAT2 + c * 2u / BLQ_SECTOR, c * 2u % BLQ_SECTOR, v);
}

/* The template with `libres` free clusters (17 to 16 + libres, the rest
 * bad), or all of them for UINT32_MAX; mounted read/write as /disk. */
static void preparar_disco(uint32_t libres)
{
    uint32_t c;

    if (ram.d == NULL)
        ram.d = ASIGNADO((uint8_t *)malloc((size_t)DISCO * BLQ_SECTOR));
    memcpy(ram.d, plantilla, (size_t)DISCO * BLQ_SECTOR);
    ram.escrituras = ram.falla_n = 0;
    if (libres != UINT32_MAX) {
        for (c = 17u + libres; c <= CLUSTERS + 1u; c++)
            fat_ambas(c, 0xFFF7);
    }
    if (blq_particion_abrir(&part, &disco, &mbr, &diag) != BLQ_MBR_OK) {
        printf("la partición de la plantilla no se abrió\n");
        exit(2);
    }
    CHECK_EQ(files_fat16_montar(&fat, &part.vista, &diag), FAT16_OK);
    files_init(&fs, vigente, reserva, PIDS, RANURAS);
    files_fat16_pfs(&fat, FAT16_MODO_ESCRITURA, &pfs);
    CHECK_EQ(files_montar(&fs, "disk", 4, &pfs, &vol), OS_OK);
}

static os_handle_t hd(uint32_t i)
{
    return os_handle_make(i, 1);
}

static enum os_status abrir(os_procid_t p, uint32_t h, const char *ruta, uint32_t d)
{
    os_objid_t obj;
    uint32_t der, acc;

    return files_abrir(&fs, p, hd(h), ruta, (uint32_t)strlen(ruta), d, GEN_OBJREF_MODE_READ | GEN_OBJREF_MODE_WRITE,
                       0, 0, &obj, &der, &acc);
}

static uint64_t posicion(void)
{
    int64_t p = -1;

    CHECK_EQ(files_mover(&fs, os_procid_index(P1), hd(INDICE), 0, 1, &p), OS_OK);
    return (uint64_t)p;
}

/* ---- the files server behind the fake transport */

static unsigned trozos;                      /* io.write requests answered */
static void (*entre_trozos)(unsigned k);     /* after the k-th chunk (1 is the first), or NULL */

static void responder_files(enum gen_server s, const struct gen_msg *req, struct gen_msg *rep)
{
    const uint8_t *buf;
    uint32_t n;
    uint64_t escritos = 0;
    enum os_status st;

    CHECK_EQ(s, GEN_SERVER_FILES);
    CHECK_EQ(req->label, 0x0901u);
    /* gen_io_demux: the window if w[1] is not 0, else the segment. */
    buf = req->w[1] != 0 ? GEN_WINDOW_TASK_PTR(llamador.tid) : req->seg[0];
    n = req->w[1] != 0 ? (uint32_t)req->w[1] : req->seg_len[0];
    st = files_escribir(&fs, llamador.pid, llamador.tid, os_handle(req->w[0]), buf, n, req->w[2], req->w[3],
                        &escritos);
    rep->nwords = 2;
    rep->w[0] = (gen_word_t)st;
    rep->w[1] = (gen_word_t)escritos;
    trozos++;
    if (entre_trozos)
        entre_trozos(trozos);
}

static void preparar(uint32_t libres, const char *ruta, uint32_t d)
{
    preparar_disco(libres);
    fg_reiniciar();
    ft_reiniciar();
    fo_reiniciar();
    fg_mapear(ARGS, 0x1000, 0);
    fg_mapear(DATOS, 0x10000, 1);
    fg_mapear(SALIDA, 0x1000, 1);
    gen_set_guest_limit(GEN_GUEST_LIMIT_DEFAULT);
    fo_instalar(INDICE, GEN_SERVER_FILES, 1);
    ft_responder = responder_files;
    entre_trozos = NULL;
    trozos = 0;
    n_internos = 0;
    memset(fg_ptr(DATOS), 'w', CB);
    fg_escribir32(SALIDA, LLENO);
    CHECK_EQ(abrir(P1, INDICE, ruta, d), OS_OK);
}

/* DosWrite(INDICE, DATOS, cb, SALIDA), as the guest calls it. */
static uint32_t dos_write(uint32_t cb)
{
    const uint32_t args[4] = {INDICE, DATOS, cb, SALIDA};

    memcpy(fg_ptr(ARGS), args, sizeof args);
    return gen_dispatch(&llamador, (DOSCALLS << 16) | 282u, ARGS);
}

#define NUEVO GEN_OBJREF_OPEN_CREATE
#define ABRE GEN_OBJREF_OPEN_EXISTING

/* ---- the cases */

static void completa(void)
{
    preparar(UINT32_MAX, "/disk/A.TXT", NUEVO);
    CHECK_EQ(dos_write(CB), 0);
    CHECK_EQ(fg_leer32(SALIDA), CB);
    CHECK_EQ(trozos, 3);
    CHECK_EQ(ft_registros[0].msg.w[1], 16384);   /* by the window */
    CHECK_EQ(posicion(), CB);
    CHECK_EQ(n_internos, 0);
}

/* D-255 (1): 19 free clusters (38 912 bytes) for 40 000: OK with 0 bytes. */
static void no_cabe(void)
{
    preparar(19, "/disk/A.TXT", NUEVO);
    CHECK_EQ(dos_write(CB), 0);
    CHECK_EQ(fg_leer32(SALIDA), 0);
    CHECK_EQ(trozos, 1);
    CHECK_EQ(posicion(), 0);
}

/* After the first chunk, another process asks 960 bytes in a new file. They
 * take a whole cluster (2048 bytes), and the call of A reserved the 20 free
 * clusters, so the other writer is refused whole (D-255, 1 and 3, precision
 * of 24 December 2026). Before, its 960 bytes fit a reservation in bytes. */
static void otro_proceso(unsigned k)
{
    uint64_t e = 1;
    static const uint8_t b[960];

    if (k != 1)
        return;
    CHECK_EQ(abrir(P2, 1, "/disk/B.TXT", NUEVO), OS_OK);
    CHECK_EQ(files_escribir(&fs, os_procid_index(P2), 0, hd(1), b, sizeof b, sizeof b, 0, &e), OS_OK);
    CHECK_EQ(e, 0);
}

/* crecer of the PFS with NO_MEMORY past 32 768 bytes: the PFS stays the
 * authority, and a reservation does not guarantee its growth (D-334, 14). */
static enum os_status (*crecer_real)(void *ctx, uint32_t id, uint64_t tam);

static enum os_status crecer_sin_espacio(void *ctx, uint32_t id, uint64_t tam)
{
    return tam > 32768u ? OS_NO_MEMORY : crecer_real(ctx, id, tam);
}

/*
 * D-334 (14), crecer. a. 20 free clusters (40 960 bytes) admit the 40 000 of
 * the call; the other process is refused, and the call is whole. b. The late
 * lack of space, with a NO_MEMORY of the PFS in the third chunk: 112; the
 * first two chunks stay in the file; the monitor does not write pcbActual.
 */
static void sin_espacio_crecer(void)
{
    preparar(20, "/disk/A.TXT", NUEVO);
    entre_trozos = otro_proceso;
    CHECK_EQ(dos_write(CB), 0);
    CHECK_EQ(trozos, 3);
    CHECK_EQ(fg_leer32(SALIDA), CB);
    CHECK_EQ(posicion(), CB);
    CHECK_EQ(pfs.tam(pfs.ctx, fs.ab[0].id), CB);
    CHECK_EQ(fs.vol[vol].reservado, 0);
    preparar(20, "/disk/A.TXT", NUEVO);
    crecer_real = fs.vol[vol].pfs.crecer;
    fs.vol[vol].pfs.crecer = crecer_sin_espacio;
    CHECK_EQ(dos_write(CB), ERROR_DISK_FULL);
    CHECK_EQ(ERROR_DISK_FULL, 112);
    CHECK_EQ(trozos, 3);
    CHECK_EQ(fg_leer32(SALIDA), LLENO);
    CHECK_EQ(posicion(), 32768);
    CHECK_EQ(pfs.tam(pfs.ctx, fs.ab[0].id), 32768);
    CHECK_EQ(fs.vol[vol].reservado, 0);
}

/* After the first chunk, another thread moves the shared position far. */
static void mover_lejos(unsigned k)
{
    int64_t p;

    if (k == 1)
        CHECK_EQ(files_mover(&fs, os_procid_index(P1), hd(INDICE), 200000, 0, &p), OS_OK);
}

/* D-255 (5): the second chunk grows past its reservation and the free
 * space; 112 since the precision of 14 December 2026 (29 before it). */
static void sin_espacio_d255_5(void)
{
    preparar(20, "/disk/A.TXT", NUEVO);
    entre_trozos = mover_lejos;
    CHECK_EQ(dos_write(CB), ERROR_DISK_FULL);
    CHECK_EQ(trozos, 2);
    CHECK_EQ(fg_leer32(SALIDA), LLENO);
    CHECK_EQ(posicion(), 200000);
    CHECK_EQ(pfs.tam(pfs.ctx, fs.ab[0].id), 16384);
    CHECK_EQ(fs.vol[vol].reservado, 0);
}

/* After the second chunk, the next write of the device fails. */
static void fallar_luego(unsigned k)
{
    if (k == 2)
        ram.falla_n = ram.escrituras + 1;
}

/* A failure of the device in the third chunk: 29 (IO_ERROR, D-128). */
static void falla_dispositivo(void)
{
    preparar(UINT32_MAX, "/disk/A.TXT", NUEVO);
    entre_trozos = fallar_luego;
    CHECK_EQ(dos_write(CB), ERROR_WRITE_FAULT);
    CHECK_EQ(ERROR_WRITE_FAULT, 29);
    CHECK_EQ(trozos, 3);
    CHECK_EQ(fg_leer32(SALIDA), LLENO);
    CHECK_EQ(posicion(), 32768);
}

/*
 * Empties the read cache of the PFS (Spec SC, 4.3; D-351, 4): it does not see a
 * disk changed by the test behind the mounted volume while it holds a copy.
 * As a new mount of the volume does.
 */
static void forget_copies(void)
{
    uint32_t i;

    for (i = 0; i < FAT16_CACHE_SECTORS; i++)
        fat.cache[i].lba = fat.cache[i].used = 0;
    fat.last_data.lba = 0;
}

/* A corrupt chain (D-334, 13): VARIOS.TXT ends early at cluster 12. */
static void cortar_cadena(unsigned k)
{
    if (k == 1) {
        fat_ambas(12, 0xFFFF);
        forget_copies();
    }
}

static void corrupta(void)
{
    unsigned antes;

    /* In the first chunk: 26, nothing written, the position unchanged. */
    preparar(UINT32_MAX, "/disk/VARIOS.TXT", ABRE);
    fat_ambas(12, 0xFFFF);
    antes = ram.escrituras;
    CHECK_EQ(dos_write(CB), ERROR_NOT_DOS_DISK);
    CHECK_EQ(ERROR_NOT_DOS_DISK, 26);
    CHECK_EQ(trozos, 1);
    CHECK_EQ(ram.escrituras, antes);
    CHECK_EQ(posicion(), 0);
    /* D-334 (13) says pcbActual = 0; the monitor does not write it, because
     * 26 is not in its on_error list (D-128): it keeps what the guest had. */
    CHECK_EQ(fg_leer32(SALIDA), LLENO);
    /* In a later chunk: 26, the first chunk stays. */
    preparar(UINT32_MAX, "/disk/VARIOS.TXT", ABRE);
    entre_trozos = cortar_cadena;
    CHECK_EQ(dos_write(CB), ERROR_NOT_DOS_DISK);
    CHECK_EQ(trozos, 2);
    CHECK_EQ(posicion(), 16384);
    CHECK_EQ(fg_leer32(SALIDA), LLENO);
}

int main(void)
{
    const void *v = mmap((void *)GEN_WINDOW_TASK_BASE, 0x1000000, PROT_READ | PROT_WRITE,
                         MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0);

    if (v != (void *)GEN_WINDOW_TASK_BASE) {
        perror("mmap de la ventana");
        return 2;
    }
    leer_plantilla();
    PRUEBA(completa);
    PRUEBA(no_cabe);
    PRUEBA(sin_espacio_crecer);
    PRUEBA(sin_espacio_d255_5);
    PRUEBA(falla_dispositivo);
    PRUEBA(corrupta);
    free(plantilla);
    free(ram.d);
    return PRUEBA_FIN();
}
