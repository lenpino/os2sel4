/*
 * Fake core services for the lib/os2exec tests (Spec S6b, R3). See falso.h.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "falso.h"
#include "prueba.h"
#include "fixtures.h"
#include "gen_constants.h"

struct falso_region falso_regiones[FALSO_MAX_REGIONES];
uint8_t falso_reserva[FALSO_RESERVA];
int falso_n_load_map;
int falso_mapeado;
char falso_log[4096];
uint64_t falso_sig_pid;
int falso_task_falla;
int falso_install_falla;
int falso_inherit_falla;
char falso_retenciones[1024];
int falso_holds, falso_hold_falla;
enum os_status falso_hold_st = OS_BUSY;
uint32_t falso_reserva_falla;
int falso_hilo_falla;
uint32_t falso_prio[16];
uint32_t falso_arrancados;
uint32_t falso_descartados;
/* Per process (pid & 0xFF): TCB indexes created and stopped (Spec S10, R9). */
static uint32_t creados[256], detenidos[256];

static struct {
    char nombre[64];
    uint8_t *datos;
    size_t tam;
} archivos[FALSO_MAX_ARCHIVOS];
static int n_archivos;

/* Holds of files.hold (Spec H10, H10a): see files_hold. */
#define FALSO_MAX_HOLDS 256
static struct {
    int usado;
    uint64_t proc;
    int archivo;
} holds[FALSO_MAX_HOLDS];
uint32_t falso_trozo = 440;
int falso_lecturas, falso_lectura_falla;
enum os_status falso_lectura_st = OS_IO_ERROR;
int falso_lectura_corta;
const char *falso_escritores = "";

void falso_init(void)
{
    int i;

    for (i = 0; i < FALSO_MAX_REGIONES; i++) {
        free(falso_regiones[i].mem);
        memset(&falso_regiones[i], 0, sizeof falso_regiones[i]);
    }
    for (i = 0; i < n_archivos; i++)
        free(archivos[i].datos);
    n_archivos = 0;
    falso_n_load_map = 0;
    falso_mapeado = 0;
    falso_log[0] = 0;
    falso_sig_pid = 1;
    falso_task_falla = 0;
    falso_install_falla = 0;
    falso_inherit_falla = 0;
    falso_retenciones[0] = 0;
    falso_holds = 0;
    falso_hold_falla = 0;
    falso_hold_st = OS_BUSY;
    falso_existentes = "";
    falso_directorios = "";
    falso_sin_directorio = "";
    falso_existe_falla = "";
    falso_existe_falla_st = OS_IO_ERROR;
    memset(holds, 0, sizeof holds);
    falso_trozo = 440;
    falso_lecturas = 0;
    falso_lectura_falla = 0;
    falso_lectura_st = OS_IO_ERROR;
    falso_lectura_corta = 0;
    falso_escritores = "";
    falso_reserva_falla = 0;
    falso_hilo_falla = 0;
    memset(falso_prio, 0, sizeof falso_prio);
    falso_arrancados = 0;
    falso_descartados = 0;
    falso_epocas_limpiadas = 0;
    falso_epoca_falla = 0;
    memset(creados, 0, sizeof creados);
    memset(detenidos, 0, sizeof detenidos);
    falso_avisos[0] = 0;
    falso_terminar_st = OS_OK;
    falso_query_st = OS_OK;
    falso_query_estado = OS2EXEC_PROC_EXITED;
    falso_queries = 0;
}

static void anotar(const char *op, uint64_t proc)
{
    size_t n = strlen(falso_log);

    snprintf(falso_log + n, sizeof falso_log - n, "%s %llu ", op, (unsigned long long)proc);
}

void falso_agregar(const char *nombre, const uint8_t *datos, size_t tam)
{
    if (n_archivos == FALSO_MAX_ARCHIVOS) {
        printf("falso: bootfs lleno\n");
        exit(2);
    }
    snprintf(archivos[n_archivos].nombre, sizeof archivos[n_archivos].nombre, "%s", nombre);
    archivos[n_archivos].datos = ASIGNADO(malloc(tam ? tam : 1));
    memcpy(archivos[n_archivos].datos, datos, tam);
    archivos[n_archivos].tam = tam;
    n_archivos++;
}

uint8_t *falso_leer(const char *fixture, size_t *tam)
{
    char ruta[512];
    FILE *f;
    uint8_t *d;
    long n;

    snprintf(ruta, sizeof ruta, "%s/%s", FIX_DIR, fixture);
    f = fopen(ruta, "rb");
    if (f == NULL) {
        printf("falso: no se pudo abrir %s\n", ruta);
        exit(2);
    }
    fseek(f, 0, SEEK_END);
    n = ftell(f);
    fseek(f, 0, SEEK_SET);
    d = ASIGNADO(malloc((size_t)n));
    if (fread(d, 1, (size_t)n, f) != (size_t)n)
        exit(2);
    fclose(f);
    *tam = (size_t)n;
    return d;
}

void falso_agregar_fixture(const char *fixture, const char *nombre)
{
    size_t tam;
    uint8_t *d = falso_leer(fixture, &tam);

    falso_agregar(nombre, d, tam);
    free(d);
}

uint8_t *falso_archivo(const char *nombre, size_t *tam)
{
    int i;

    for (i = 0; i < n_archivos; i++) {
        if (strcmp(archivos[i].nombre, nombre) == 0) {
            *tam = archivos[i].tam;
            return archivos[i].datos;
        }
    }
    return NULL;
}

/* --- vmctl -------------------------------------------------------------------------- */

static struct falso_region *contiene(uint64_t proc, uint64_t addr, uint64_t size)
{
    int i;

    for (i = 0; i < FALSO_MAX_REGIONES; i++) {
        struct falso_region *r = &falso_regiones[i];

        if (r->usada && r->proc == proc && addr >= r->addr && size <= r->size && addr - r->addr <= r->size - size)
            return r;
    }
    return NULL;
}

static enum os_status reserve(void *ctx, os_procid_t proc, uint64_t addr, uint64_t size, uint64_t align,
                              uint32_t prot, uint32_t flags)
{
    int i, libre = -1;

    (void)ctx;
    if ((flags & ~(OS2EXEC_COMMIT | OS2EXEC_INTERNAL)) != OS2EXEC_EXACT)
        return OS_INVALID_ARGUMENT;
    if (align < 0x1000 || (align & (align - 1)) != 0 || addr % align != 0 || size == 0 || size % 0x1000 != 0)
        return OS_INVALID_ARGUMENT;
    if (prot == 0 || (prot & ~7u) != 0)
        return OS_INVALID_ARGUMENT;
    if (addr < 0x1000 || addr >= 0x100000000ull || size > 0x100000000ull - addr)
        return OS_INVALID_ADDRESS;
    if (size > FALSO_MAX_TAM || (falso_reserva_falla != 0 && addr == falso_reserva_falla))
        return OS_NO_MEMORY;
    for (i = 0; i < FALSO_MAX_REGIONES; i++) {
        struct falso_region *r = &falso_regiones[i];

        if (!r->usada) {
            if (libre < 0)
                libre = i;
            continue;
        }
        if (r->proc == os_procid_v(proc) && addr < r->addr + r->size && r->addr < addr + size)
            return OS_ALREADY_EXISTS;
    }
    if (libre < 0)
        return OS_QUOTA_EXCEEDED;
    falso_regiones[libre] = (struct falso_region){ 1, os_procid_v(proc), addr, size, prot,
                                                   (flags & OS2EXEC_COMMIT) != 0,
                                                   (flags & OS2EXEC_INTERNAL) != 0, ASIGNADO(calloc(1, size)) };
    return OS_OK;
}

static enum os_status commit(void *ctx, os_procid_t proc, uint64_t addr, uint64_t size, uint32_t prot,
                             uint32_t flags)
{
    struct falso_region *r = contiene(os_procid_v(proc), addr, size);

    (void)ctx;
    (void)prot;
    if (r == NULL)
        return OS_INVALID_ADDRESS;
    if (r->interna != ((flags & OS2EXEC_INTERNAL) != 0) || (flags & ~OS2EXEC_INTERNAL) != 0)
        return OS_INVALID_ARGUMENT;
    r->comprometida = 1;
    return OS_OK;
}

static enum os_status release(void *ctx, os_procid_t proc, uint64_t addr, uint32_t flags)
{
    int i;

    (void)ctx;
    for (i = 0; i < FALSO_MAX_REGIONES; i++) {
        struct falso_region *r = &falso_regiones[i];

        if (r->usada && r->proc == os_procid_v(proc) && r->addr == addr) {
            if (r->interna != ((flags & OS2EXEC_INTERNAL) != 0) || (flags & ~OS2EXEC_INTERNAL) != 0)
                return OS_INVALID_ARGUMENT;
            free(r->mem);
            memset(r, 0, sizeof *r);
            return OS_OK;
        }
    }
    return OS_INVALID_ADDRESS;
}

static enum os_status load_map(void *ctx, os_procid_t proc, uint64_t addr, uint64_t size, uint8_t **win)
{
    struct falso_region *r = contiene(os_procid_v(proc), addr, size);

    (void)ctx;
    falso_n_load_map++;
    if (falso_mapeado)
        return OS_QUOTA_EXCEEDED;   /* the window is in use */
    if (r == NULL || !r->comprometida)
        return OS_INVALID_ADDRESS;
    *win = r->mem + (addr - r->addr);
    falso_mapeado = 1;
    return OS_OK;
}

static enum os_status load_unmap(void *ctx, os_procid_t proc)
{
    (void)ctx;
    (void)proc;
    falso_mapeado = 0;
    return OS_OK;
}

/* --- task, vmctl.space_* and objects ------------------------------------------------ */

static enum os_status proc_create(void *ctx, uint32_t kind, const char *image, size_t len, os_procid_t *proc)
{
    (void)ctx;
    if (falso_task_falla || kind != 1 || len != 7 || memcmp(image, "monitor", 7) != 0)
        return OS_INVALID_ARGUMENT;
    *proc = os_procid(falso_sig_pid++);
    anotar("create", os_procid_v(*proc));
    return OS_OK;
}

/* proc.terminate (Spec S9): «terminate <pid> <reason>,<code>»; proclife.exit of memory frees the space. */
static enum os_status proc_terminate(void *ctx, os_procid_t proc, uint32_t reason, uint32_t code)
{
    char *t = falso_log + strlen(falso_log);

    (void)ctx;
    snprintf(t, sizeof falso_log - (size_t)(t - falso_log), "terminate %llu %u,%u ",
             (unsigned long long)os_procid_v(proc), reason, code);
    if (falso_terminar_st != OS_OK)
        return falso_terminar_st;
    falso_destruir(os_procid_v(proc));
    creados[os_procid_v(proc) & 0xFF] = detenidos[os_procid_v(proc) & 0xFF] = 0;
    return OS_OK;
}

/* proc.query (BUG-001): «query <pid>» and the configured answer. */
static enum os_status proc_query(void *ctx, os_procid_t proc, uint32_t *state)
{
    (void)ctx;
    anotar("query", os_procid_v(proc));
    falso_queries++;
    *state = falso_query_st == OS_OK ? falso_query_estado : 0;
    if ((falso_query_st == OS_OK && falso_query_estado == OS2EXEC_PROC_EXITED) || falso_query_st == OS_NOT_FOUND)
        falso_destruir(os_procid_v(proc));
    return falso_query_st;
}

static enum os_status task_create_thread(void *ctx, os_procid_t proc, uint32_t tid, uint32_t prio)
{
    (void)ctx;
    anotar("create_thread", os_procid_v(proc));
    if (tid == 0 || tid >= 16 || prio != 100)
        return OS_INVALID_ARGUMENT;
    if (falso_hilo_falla)
        return OS_NO_MEMORY;
    /* A live TCB index gives ALREADY_EXISTS; a stopped one is reused (Spec S10, R9). */
    if ((creados[os_procid_v(proc) & 0xFF] & 1u << tid) && !(detenidos[os_procid_v(proc) & 0xFF] & 1u << tid))
        return OS_ALREADY_EXISTS;
    creados[os_procid_v(proc) & 0xFF] |= 1u << tid;
    detenidos[os_procid_v(proc) & 0xFF] &= ~(1u << tid);
    falso_prio[tid] = prio;
    return OS_OK;
}

static enum os_status task_start_thread(void *ctx, os_procid_t proc, uint32_t tid)
{
    (void)ctx;
    anotar("start_thread", os_procid_v(proc));
    if (tid == 0 || tid >= 16 || falso_prio[tid] == 0)
        return OS_INVALID_ARGUMENT;
    falso_arrancados |= 1u << tid;
    return OS_OK;
}

/*
 * Spec S10, R9: task.stop_thread marks the TCB index stopped; time.drop finds
 * no wait. Since Spec S13 (R1; D-251, 1) TCB index 1 too.
 */
static enum os_status task_stop_thread(void *ctx, os_procid_t proc, uint32_t tid)
{
    (void)ctx;
    anotar("stop_thread", os_procid_v(proc));
    if (tid == 0 || tid >= 16 || !(creados[os_procid_v(proc) & 0xFF] & 1u << tid) ||
        (detenidos[os_procid_v(proc) & 0xFF] & 1u << tid))
        return OS_INVALID_ARGUMENT;
    detenidos[os_procid_v(proc) & 0xFF] |= 1u << tid;
    falso_arrancados &= ~(1u << tid);
    return OS_OK;
}

uint32_t falso_detenidos(uint64_t proc)
{
    return detenidos[proc & 0xFF];
}

static enum os_status time_drop(void *ctx, os_procid_t proc, uint32_t tid)
{
    (void)ctx;
    (void)proc;
    falso_descartados |= 1u << tid;
    return OS_NOT_FOUND;
}

/* Spec S11 (D-221, D-223): windows and drains, logged; each one can be made to fail. */
int falso_ventana_falla, falso_drenaje_falla;
uint32_t falso_ventanas, falso_drenados;

static enum os_status window_create(void *ctx, os_procid_t proc, uint32_t k, uint32_t *creada)
{
    (void)ctx;
    anotar("window_create", os_procid_v(proc));
    if (falso_ventana_falla)
        return OS_NO_MEMORY;
    *creada = (falso_ventanas & 1u << k) == 0;
    falso_ventanas |= 1u << k;
    return OS_OK;
}

static enum os_status window_destroy(void *ctx, os_procid_t proc, uint32_t k)
{
    (void)ctx;
    anotar("window_destroy", os_procid_v(proc));
    falso_ventanas &= ~(1u << k);
    return OS_OK;
}

static enum os_status xfer_drain(void *ctx, os_procid_t proc, uint32_t k)
{
    (void)ctx;
    anotar("xfer_drain", os_procid_v(proc));
    if (falso_drenaje_falla)
        return OS_INTERNAL;
    falso_drenados |= 1u << k;
    return OS_OK;
}

/* Spec S13, R1 (D-251, 3): vmctl.epoch_clear, logged; it fails if falso_epoca_falla. */
uint32_t falso_epocas_limpiadas;
int falso_epoca_falla;

static enum os_status epoch_clear(void *ctx, os_procid_t proc, uint32_t k)
{
    (void)ctx;
    anotar("epoch_clear", os_procid_v(proc));
    if (falso_epoca_falla)
        return OS_INTERNAL;
    if (k >= 16)
        return OS_INVALID_ARGUMENT;
    falso_epocas_limpiadas |= 1u << k;
    return OS_OK;
}

static enum os_status space_create(void *ctx, os_procid_t proc, uint32_t kind)
{
    (void)ctx;
    anotar("space_create", os_procid_v(proc));
    return kind == 1 ? OS_OK : OS_INVALID_ARGUMENT;
}

static enum os_status objects_install(void *ctx, os_procid_t proc, uint32_t index)
{
    (void)ctx;
    anotar("install", os_procid_v(proc));
    return falso_install_falla == (int)index + 1 ? OS_QUOTA_EXCEEDED : OS_OK;
}

/* Spec H7, R3: the inheritance of a child, noted like install. */
static enum os_status objects_inherit(void *ctx, os_procid_t parent, os_procid_t child)
{
    (void)ctx;
    (void)parent;
    anotar("inherit", os_procid_v(child));
    return falso_inherit_falla ? OS_QUOTA_EXCEEDED : OS_OK;
}

/*
 * files.hold and files.read (Spec H10, H10a) over the files of the fake
 * volumes: a file added without «/» is in the bootfs («/bootfs/<name>»), and
 * one added with «/» has that path. Names compare ignoring ASCII case. The
 * identity of a file is its index; the identifier of a hold, its entry plus
 * 1. falso_destruir (the end of the process, proclife.exit) frees the holds
 * of the process.
 */

static int igual_sin_mayusculas(const char *a, const char *b, uint32_t n);

/* Index of the file of the path ruta (len bytes), or -1. */
static int archivo_de(const char *ruta, uint32_t len)
{
    static const char boot[] = "/bootfs/";
    int i;

    for (i = 0; i < n_archivos; i++) {
        const char *nm = archivos[i].nombre;
        uint32_t nl = (uint32_t)strlen(nm);

        if (nm[0] == '/') {
            if (nl == len && igual_sin_mayusculas(nm, ruta, len))
                return i;
        } else if (len == sizeof boot - 1 + nl && memcmp(ruta, boot, sizeof boot - 1) == 0 &&
                   igual_sin_mayusculas(nm, ruta + sizeof boot - 1, nl)) {
            return i;
        }
    }
    return -1;
}

int falso_retenidas(uint64_t proc)
{
    int i, n = 0;

    for (i = 0; i < FALSO_MAX_HOLDS; i++)
        n += holds[i].usado && (proc == 0 || holds[i].proc == proc);
    return n;
}

static enum os_status files_hold(void *ctx, os_procid_t proc, uint32_t mode, const char *ruta, uint32_t len,
                                 uint32_t *hold, uint64_t *archivo, uint64_t *tam)
{
    size_t n = strlen(falso_retenciones);
    char clave[80];
    int a, i;

    (void)ctx;
    falso_holds++;
    snprintf(falso_retenciones + n, sizeof falso_retenciones - n, "%llu %u %.*s;", (unsigned long long)os_procid_v(proc),
             mode, (int)len, ruta);
    if (falso_hold_falla == falso_holds)
        return falso_hold_st;
    snprintf(clave, sizeof clave, ";%.*s;", (int)len, ruta);
    if (strstr(falso_directorios, clave) != NULL)
        return OS_ACCESS_DENIED;   /* a directory is not held (D-334, 5) */
    if ((a = archivo_de(ruta, len)) < 0)
        return OS_NOT_FOUND;
    /* A writer on the file (falso_escritores, «;<path>;» each): sharing (D-343, 5). */
    if (strstr(falso_escritores, clave) != NULL)
        return OS_BUSY;
    for (i = 0; i < FALSO_MAX_HOLDS && holds[i].usado; i++)
        ;
    if (i == FALSO_MAX_HOLDS)
        return OS_QUOTA_EXCEEDED;
    holds[i].usado = 1;
    holds[i].proc = os_procid_v(proc);
    holds[i].archivo = a;
    *hold = (uint32_t)i + 1;
    *archivo = (uint64_t)a;
    *tam = archivos[a].tam;
    return OS_OK;
}

/*
 * At most falso_trozo bytes per call; the call number falso_lectura_falla
 * (from 1) fails with falso_lectura_st, and with falso_lectura_corta every
 * call answers one byte less than it could, ending early at the last byte.
 */
static enum os_status files_read(void *ctx, os_procid_t proc, uint32_t hold, uint64_t desde, uint8_t *buf,
                                 uint32_t cap, uint32_t *n)
{
    uint32_t i = hold - 1, m;
    size_t tam;

    (void)ctx;
    *n = 0;
    falso_lecturas++;
    if (hold == 0 || i >= FALSO_MAX_HOLDS || !holds[i].usado || holds[i].proc != os_procid_v(proc))
        return OS_NOT_FOUND;
    if (falso_lectura_falla == falso_lecturas)
        return falso_lectura_st;
    tam = archivos[holds[i].archivo].tam;
    if (desde >= tam)
        return OS_OK;
    m = (uint32_t)(tam - desde < cap ? tam - desde : cap);
    if (m > falso_trozo)
        m = falso_trozo;
    if (falso_lectura_corta && desde + m == tam)
        m = 0;   /* the file «ends» before its size */
    memcpy(buf, archivos[holds[i].archivo].datos + desde, m);
    *n = m;
    return OS_OK;
}

/*
 * files.exists (Spec H7, R2): the paths that exist are those of
 * falso_existentes, «;<path>;» each, compared ignoring ASCII case as both
 * volumes do (D-282); every query goes to falso_consultas as «<path>;».
 */
const char *falso_existentes = "";
char falso_consultas[1024];
const char *falso_directorios = "", *falso_sin_directorio = "", *falso_existe_falla = "";
enum os_status falso_existe_falla_st = OS_IO_ERROR;

/* 1 if lista («;<path>;» each) names ruta, ignoring ASCII case. */
static int en_lista(const char *lista, const char *ruta, uint32_t len);

static int igual_sin_mayusculas(const char *a, const char *b, uint32_t n)
{
    uint32_t i;

    for (i = 0; i < n; i++) {
        char x = a[i] >= 'a' && a[i] <= 'z' ? (char)(a[i] - 32) : a[i];
        char y = b[i] >= 'a' && b[i] <= 'z' ? (char)(b[i] - 32) : b[i];

        if (x != y)
            return 0;
    }
    return 1;
}

static int en_lista(const char *lista, const char *ruta, uint32_t len)
{
    const char *e = lista;

    while ((e = strchr(e, ';')) != 0 && e[1] != 0) {
        const char *fin = strchr(e + 1, ';');

        if (fin == 0)
            break;
        if ((uint32_t)(fin - e - 1) == len && igual_sin_mayusculas(e + 1, ruta, len))
            return 1;
        e = fin;
    }
    return 0;
}

static enum os_status files_existe(void *ctx, const char *ruta, uint32_t len, uint32_t *dir)
{
    size_t n = strlen(falso_consultas);

    (void)ctx;
    *dir = 0;
    snprintf(falso_consultas + n, sizeof falso_consultas - n, "%.*s;", (int)len, ruta);
    if (en_lista(falso_existe_falla, ruta, len))
        return falso_existe_falla_st;
    if (en_lista(falso_sin_directorio, ruta, len))
        return OS_PATH_NOT_FOUND;
    if (en_lista(falso_directorios, ruta, len)) {
        *dir = 1;
        return OS_OK;
    }
    return en_lista(falso_existentes, ruta, len) ? OS_OK : OS_NOT_FOUND;
}

/* Spec S10, R8: the warnings, as text («<texto><valor>\n»). */
char falso_avisos[512];
enum os_status falso_terminar_st = OS_OK, falso_query_st = OS_OK;
uint32_t falso_query_estado = OS2EXEC_PROC_EXITED;
int falso_queries;

static void aviso(void *ctx, const char *texto, uint32_t valor)
{
    size_t n = strlen(falso_avisos);

    (void)ctx;
    snprintf(falso_avisos + n, sizeof falso_avisos - n, "%s%u\n", texto, valor);
}

const struct os2exec_ops falso_ops = {
    .ctx = 0,
    .proc_create = proc_create,
    .proc_terminate = proc_terminate,
    .proc_query = proc_query,
    .task_create_thread = task_create_thread,
    .task_start_thread = task_start_thread,
    .task_stop_thread = task_stop_thread,
    .time_drop = time_drop,
    .epoch_clear = epoch_clear,
    .window_create = window_create,
    .window_destroy = window_destroy,
    .xfer_drain = xfer_drain,
    .space_create = space_create,
    .reserve = reserve,
    .commit = commit,
    .release = release,
    .load_map = load_map,
    .load_unmap = load_unmap,
    .files_hold = files_hold,
    .files_read = files_read,
    .files_existe = files_existe,
    .objects_install = objects_install,
    .objects_inherit = objects_inherit,
    .aviso = aviso,
    .reserva = falso_reserva,
    .reserva_tam = FALSO_RESERVA,
    .libpath = 0,
};

void falso_destruir(uint64_t proc)
{
    int i;

    for (i = 0; i < FALSO_MAX_HOLDS; i++) {
        if (holds[i].usado && holds[i].proc == proc)
            holds[i].usado = 0;
    }
    for (i = 0; i < FALSO_MAX_REGIONES; i++) {
        if (falso_regiones[i].usada && falso_regiones[i].proc == proc) {
            free(falso_regiones[i].mem);
            memset(&falso_regiones[i], 0, sizeof falso_regiones[i]);
        }
    }
}

int falso_regiones_de(uint64_t proc)
{
    int i, n = 0;

    for (i = 0; i < FALSO_MAX_REGIONES; i++)
        n += falso_regiones[i].usada && falso_regiones[i].proc == proc;
    return n;
}

uint8_t *falso_mem(uint64_t proc, uint32_t addr, uint32_t size)
{
    struct falso_region *r = contiene(proc, addr, size);

    return r != NULL && r->comprometida ? r->mem + (addr - r->addr) : NULL;
}

/* --- Generated constant table (D-42), with a test constant -------------------------- */

int gen_constant_lookup(uint32_t id_dll, uint32_t ordinal, uint32_t *value)
{
    if (id_dll == 1 && ordinal == FALSO_CONST_ORDINAL) {
        *value = FALSO_CONST_VALOR;
        return 1;
    }
    return 0;
}

uint32_t gen_dll_id(const char *name, uint32_t len)
{
    if (len == 8 && memcmp(name, "DOSCALLS", 8) == 0)
        return 1;
    if (len == 3 && memcmp(name, "NLS", 3) == 0)
        return 2;
    return 0;
}
