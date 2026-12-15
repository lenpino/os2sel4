/*
 * Host tests of lib/files/ (Spec S12, R2; D-254 to D-256). The expected values
 * of the rows of «Lo observado en R0» of docs/specs/S12.md come from the
 * ArcaOS run of docs/investigacion/s0/2026-11-10/ (ARCHIVOS-BASICOS.TXT,
 * ARCHIVOS-LLENO.TXT, ARCHIVOS-HILOS.TXT; row «Observado» of
 * docs/fuentes.md): observation, not documentation. The cases that ArcaOS did
 * not show (the reservation, the interleaved chunks, the limit case of
 * D-255, 5) are derived from D-255 and say so. Spec H7, R3 (D-287): the
 * references of objref.add share the position and the sharing of their open
 * object (observed in ArcaOS, test/fixtures/s0/HERENCIA.txt: the child reads
 * «3» at position 3 and the parent is at 4 afterwards; the child cannot open
 * the file of C for writing, 32).
 */

#include <string.h>

#include "files.h"
#include "os2abrir.h"
#include "prueba.h"
#include "ram.h"

int prueba_fallas;
int prueba_checks;

#define PIDS 8u
#define RANURAS 16u
#define LIMITE 0x10000u   /* 64 KB */

static uint8_t datos[FILES_BLOQUES(LIMITE) * FILES_BLOQUE];
static uint32_t sig[FILES_BLOQUES(LIMITE)];
static uint32_t vigente[PIDS];
static struct files_reserva reserva[PIDS * RANURAS];
static struct files_fs fs;

/* files_libre, which must answer OK here (BUG-022). */
static uint64_t free_bytes(uint32_t v)
{
    uint64_t bytes = 0;

    CHECK_EQ(files_libre(&fs, v, &bytes), OS_OK);
    return bytes;
}
static struct files_ram ram;

/* PID index 1 and 2, generation 1 (D-132: index in bits 0-23, generation in 32-63). */
static const os_procid_t P1 = { 0x100000001ull }, P2 = { 0x100000002ull };

#define RW (FILES_NIEGA_NADA | FILES_ACCESO_LECTURA_ESCRITURA)
#define CREA (FILES_SI_NUEVO_CREA | FILES_SI_EXISTE_ABRE)

/* The volume ram, mounted first (index 0), as servers/files does (Spec H7, R1). */
static void preparar(uint64_t limite)
{
    struct files_pfs pfs;
    uint32_t v = 99;

    files_init(&fs, vigente, reserva, PIDS, RANURAS);
    files_ram_init(&ram, limite, datos, sig);
    files_ram_pfs(&ram, &pfs);
    CHECK_EQ(files_montar(&fs, "ram", 3, &pfs, &v), OS_OK);
    CHECK_EQ(v, 0);
}

static os_handle_t hd(uint32_t i)
{
    return os_handle_make(i, 1);
}

static uint32_t pid(os_procid_t p)
{
    return os_procid_index(p);
}

static enum os_status abrir(os_procid_t p, uint32_t h, const char *n, uint32_t flags, uint32_t modo, uint64_t cb,
                            uint32_t *accion)
{
    os_objid_t obj;
    uint32_t der, acc;

    return abrir_os2(&fs, p, hd(h), n, flags, modo, cb, &obj, &der, accion ? accion : &acc);
}

/* A whole write, chunk by chunk of at most trozo bytes, like the monitor. */
static uint64_t escribir(os_procid_t p, uint32_t ranura, uint32_t h, const uint8_t *b, uint32_t n, uint32_t trozo,
                         enum os_status *st)
{
    uint64_t hecho = 0, e;
    uint32_t m;

    do {
        m = n - (uint32_t)hecho < trozo ? n - (uint32_t)hecho : trozo;
        *st = files_escribir(&fs, pid(p), ranura, hd(h), b + hecho, m, n, hecho, &e);
        hecho += e;
    } while (*st == OS_OK && e == m && hecho < n);
    return hecho;
}

static uint64_t tam_de(os_procid_t p, uint32_t h)
{
    int64_t pos, fin;

    files_mover(&fs, pid(p), hd(h), 0, 1, &pos);
    files_mover(&fs, pid(p), hd(h), 0, 2, &fin);
    files_mover(&fs, pid(p), hd(h), pos, 0, &pos);
    return (uint64_t)fin;
}

static int64_t pos_de(os_procid_t p, uint32_t h)
{
    int64_t pos = -1;

    files_mover(&fs, pid(p), hd(h), 0, 1, &pos);
    return pos;
}

static uint8_t b1[0x20000], b2[0x20000], leido[0x20000];

static void llenar(uint8_t *b, uint32_t n, uint8_t marca)
{
    uint32_t i;

    for (i = 0; i < n; i++)
        b[i] = (uint8_t)(marca + i * 7u);
}

/* --- Rows of «Lo observado en R0» (ARCHIVOS-BASICOS.TXT) ------------------------------- */

static void accion_crear_abrir_reemplazar(void)
{
    uint32_t a;
    enum os_status st;
    uint64_t n;

    preparar(LIMITE);
    CHECK_EQ(abrir(P1, 3, "C:\\BAS.TMP", FILES_SI_NUEVO_CREA | FILES_SI_EXISTE_FALLA, RW, 0, &a), OS_OK);
    CHECK_EQ(a, FILES_CREADO);   /* crear accion=2 */
    llenar(b1, 10, 'a');
    CHECK_EQ(escribir(P1, 1, 3, b1, 10, 16384, &st), 10);
    /* BUG-013 (maintenance after H9): the close of a handle never opened
     * changes nothing; objref.drop answers OK to objects. */
    files_cerrar(&fs, P1, hd(9));
    CHECK_EQ(tam_de(P1, 3), 10);
    files_cerrar(&fs, P1, hd(3));
    CHECK_EQ(abrir(P1, 3, "C:\\BAS.TMP", FILES_SI_NUEVO_FALLA | FILES_SI_EXISTE_ABRE, RW, 0, &a), OS_OK);
    CHECK_EQ(a, FILES_EXISTIA);  /* abrir accion=1 */
    files_cerrar(&fs, P1, hd(3));
    CHECK_EQ(abrir(P1, 3, "C:\\BAS.TMP", CREA, RW, 0, &a), OS_OK);
    CHECK_EQ(a, FILES_EXISTIA);  /* abrir_ambas accion=1 */
    files_cerrar(&fs, P1, hd(3));
    CHECK_EQ(abrir(P1, 3, "C:\\BAS.TMP", FILES_SI_NUEVO_FALLA | FILES_SI_EXISTE_REEMPLAZA, RW, 0, &a), OS_OK);
    CHECK_EQ(a, FILES_REEMPLAZADO);   /* reemplazar accion=3 tam=0 */
    CHECK_EQ(tam_de(P1, 3), 0);
    CHECK_EQ(files_leer(&fs, pid(P1), hd(3), leido, 100, &n), OS_OK);
    CHECK_EQ(n, 0);
}

static void accion_falla(void)
{
    preparar(LIMITE);
    CHECK_EQ(abrir(P1, 3, "C:\\X", CREA, RW, 0, 0), OS_OK);
    /* existe_falla apiret=110 and inexistente apiret=110: ALREADY_EXISTS and NOT_FOUND (both 110 in the map) */
    CHECK_EQ(abrir(P1, 4, "C:\\X", FILES_SI_NUEVO_CREA | FILES_SI_EXISTE_FALLA, RW, 0, 0), OS_ALREADY_EXISTS);
    CHECK_EQ(abrir(P1, 4, "C:\\NOEXISTE", FILES_SI_NUEVO_FALLA | FILES_SI_EXISTE_ABRE, RW, 0, 0), OS_NOT_FOUND);
    /* No object and no reference are left: h 4 is not valid. */
    CHECK_EQ(files_vaciar(&fs, pid(P1), hd(4)), OS_INVALID_HANDLE);
}

static void modos_invalidos(void)
{
    preparar(LIMITE);
    CHECK_EQ(abrir(P1, 3, "C:\\X", CREA, RW, 0, 0), OS_OK);
    /* compartir_0, compartir_50 and acceso_3 apiret=12: INVALID_ARGUMENT */
    CHECK_EQ(abrir(P1, 4, "C:\\X", FILES_SI_EXISTE_ABRE, FILES_ACCESO_LECTURA_ESCRITURA, 0, 0), OS_INVALID_ARGUMENT);
    CHECK_EQ(abrir(P1, 4, "C:\\X", FILES_SI_EXISTE_ABRE, 0x50u | FILES_ACCESO_LECTURA_ESCRITURA, 0, 0),
             OS_INVALID_ARGUMENT);
    CHECK_EQ(abrir(P1, 4, "C:\\X", FILES_SI_EXISTE_ABRE, FILES_NIEGA_NADA | 3u, 0, 0), OS_INVALID_ARGUMENT);
    /* The modes are checked before the name (first run, the path missing). */
    CHECK_EQ(abrir(P1, 4, "C:\\NOEXISTE", FILES_SI_EXISTE_ABRE, FILES_NIEGA_NADA | 3u, 0, 0), OS_INVALID_ARGUMENT);
    /* Bits 7 (no inheritance) and 13 (errors to the caller) are accepted. */
    CHECK_EQ(abrir(P1, 4, "C:\\X", FILES_SI_EXISTE_ABRE, RW | 0x80u | 0x2000u, 0, 0), OS_OK);
    /* FACHADA (docs/investigacion/s0/2026-11-11/): bits 3, 8, 9, 12, 14, 16 and
     * 18 alone over 0x40 are accepted; 15 (DASD) gives 3: NOT_SUPPORTED, after
     * the modes; 10, 11, 17 and 19 to 31 give 87 in the map, here
     * INVALID_ARGUMENT. Each accepted open is closed so the next sees no change. */
    {
        static const uint32_t sin_efecto[] = { 3, 8, 9, 12, 14, 16, 18 };
        static const uint32_t rechazados[] = { 10, 11, 17, 19, 28, 30, 31 };
        unsigned i;

        for (i = 0; i < sizeof sin_efecto / sizeof sin_efecto[0]; i++) {
            CHECK_EQ(abrir(P1, 6, "C:\\X", FILES_SI_EXISTE_ABRE, RW | (1u << sin_efecto[i]), 0, 0), OS_OK);
            files_cerrar(&fs, P1, hd(6));
        }
        for (i = 0; i < sizeof rechazados / sizeof rechazados[0]; i++)
            CHECK_EQ(abrir(P1, 6, "C:\\X", FILES_SI_EXISTE_ABRE, RW | (1u << rechazados[i]), 0, 0),
                     OS_INVALID_ARGUMENT);
        CHECK_EQ(abrir(P1, 6, "C:\\X", FILES_SI_EXISTE_ABRE, RW | FILES_MODO_DASD, 0, 0), OS_NOT_SUPPORTED);
        CHECK_EQ(abrir(P1, 6, "C:\\NOEXISTE", FILES_SI_EXISTE_ABRE, RW | FILES_MODO_DASD, 0, 0), OS_NOT_SUPPORTED);
        CHECK_EQ(abrir(P1, 6, "C:\\X", FILES_SI_EXISTE_ABRE, FILES_NIEGA_NADA | 3u | FILES_MODO_DASD, 0, 0),
                 OS_INVALID_ARGUMENT);
    }
    /* Invalid actions. */
    CHECK_EQ(abrir(P1, 5, "C:\\X", 0x03u, RW, 0, 0), OS_INVALID_ARGUMENT);
    CHECK_EQ(abrir(P1, 5, "C:\\X", 0x21u, RW, 0, 0), OS_INVALID_ARGUMENT);
    CHECK_EQ(abrir(P1, 5, "C:\\X", 0x101u, RW, 0, 0), OS_INVALID_ARGUMENT);
}

static void comparte_denegado(void)
{
    preparar(LIMITE);
    CHECK_EQ(abrir(P1, 3, "C:\\X", CREA, FILES_NIEGA_TODO | FILES_ACCESO_LECTURA, 0, 0), OS_OK);
    CHECK_EQ(abrir(P2, 3, "C:\\X", CREA, RW, 0, 0), OS_BUSY);   /* 32 in the map */
    CHECK_EQ(abrir(P1, 4, "C:\\X", CREA, RW, 0, 0), OS_BUSY);   /* the same process too */
    files_cerrar(&fs, P1, hd(3));
    CHECK_EQ(abrir(P2, 3, "C:\\X", CREA, RW, 0, 0), OS_OK);     /* gone after the close */
}

static void solo_lectura(void)
{
    enum os_status st;
    uint64_t e;

    preparar(LIMITE);
    CHECK_EQ(abrir(P1, 3, "C:\\X", CREA, RW, 0, 0), OS_OK);
    files_cerrar(&fs, P1, hd(3));
    CHECK_EQ(abrir(P1, 3, "C:\\X", FILES_SI_EXISTE_ABRE, FILES_NIEGA_NADA | FILES_ACCESO_LECTURA, 0, 0), OS_OK);
    /* escribir_solo_lectura apiret=5 pcb=0, the position unchanged */
    st = files_escribir(&fs, pid(P1), 1, hd(3), b1, 10, 10, 0, &e);
    CHECK_EQ(st, OS_ACCESS_DENIED);
    CHECK_EQ(e, 0);
    CHECK_EQ(pos_de(P1, 3), 0);
    /* reemplazar_cb_solo_lectura apiret=5, also with the file missing */
    CHECK_EQ(abrir(P1, 4, "C:\\X", FILES_SI_EXISTE_REEMPLAZA, FILES_NIEGA_NADA | FILES_ACCESO_LECTURA, 100, 0),
             OS_ACCESS_DENIED);
    CHECK_EQ(abrir(P1, 4, "C:\\NOEXISTE", FILES_SI_EXISTE_REEMPLAZA, FILES_NIEGA_NADA | FILES_ACCESO_LECTURA, 100, 0),
             OS_ACCESS_DENIED);
    (void)st;
}

static void ceros_y_lectura_corta(void)
{
    enum os_status st;
    uint64_t e, n;

    preparar(LIMITE);
    CHECK_EQ(abrir(P1, 3, "C:\\X", CREA, RW, 0, 0), OS_OK);
    CHECK_EQ(escribir(P1, 1, 3, b1, 10, 16384, &st), 10);
    /* escribir_0: 0, pcb 0, the position unchanged */
    CHECK_EQ(files_escribir(&fs, pid(P1), 1, hd(3), b1, 0, 0, 0, &e), OS_OK);
    CHECK_EQ(e, 0);
    CHECK_EQ(pos_de(P1, 3), 10);
    /* cbWrite = 0 past the end does not extend the file (cp1.inf, toc:2002). */
    CHECK_EQ(files_mover(&fs, pid(P1), hd(3), 100, 0, &(int64_t){ 0 }), OS_OK);
    CHECK_EQ(files_escribir(&fs, pid(P1), 1, hd(3), b1, 0, 0, 0, &e), OS_OK);
    CHECK_EQ(tam_de(P1, 3), 10);
    CHECK_EQ(files_mover(&fs, pid(P1), hd(3), 0, 0, &(int64_t){ 0 }), OS_OK);
    /* leer_0: 0, pcb 0; leer_100: 0 with 10 bytes; leer_fin: 0 with 0 */
    CHECK_EQ(files_leer(&fs, pid(P1), hd(3), leido, 0, &n), OS_OK);
    CHECK_EQ(n, 0);
    CHECK_EQ(pos_de(P1, 3), 0);
    CHECK_EQ(files_leer(&fs, pid(P1), hd(3), leido, 100, &n), OS_OK);
    CHECK_EQ(n, 10);
    CHECK(memcmp(leido, b1, 10) == 0);
    CHECK_EQ(files_leer(&fs, pid(P1), hd(3), leido, 100, &n), OS_OK);
    CHECK_EQ(n, 0);
}

/* --- Space (ARCHIVOS-LLENO.TXT; D-255, 1) --------------------------------------------- */

static void no_cabe(void)
{
    enum os_status st;
    uint64_t tam;

    preparar(LIMITE);
    CHECK_EQ(abrir(P1, 3, "C:\\X", CREA, RW, 0, 0), OS_OK);
    llenar(b1, LIMITE, 1);
    CHECK_EQ(escribir(P1, 1, 3, b1, LIMITE - 100, 16384, &st), LIMITE - 100);
    tam = tam_de(P1, 3);
    /* The write that does not fit: OK with 0 bytes, size and position unchanged. */
    CHECK_EQ(escribir(P1, 1, 3, b1, 101, 16384, &st), 0);
    CHECK_EQ(st, OS_OK);
    CHECK_EQ(tam_de(P1, 3), tam);
    CHECK_EQ(pos_de(P1, 3), (int64_t)tam);
    CHECK_EQ(free_bytes(0), 100);
    /* A multi-chunk write that does not fit changes nothing either. */
    CHECK_EQ(files_mover(&fs, pid(P1), hd(3), 0, 0, &(int64_t){ 0 }), OS_OK);
    CHECK_EQ(escribir(P1, 1, 3, b1, LIMITE + 1, 16384, &st), 0);
    CHECK_EQ(tam_de(P1, 3), tam);
    /* What fits exactly is written. */
    CHECK_EQ(files_mover(&fs, pid(P1), hd(3), 0, 2, &(int64_t){ 0 }), OS_OK);
    CHECK_EQ(escribir(P1, 1, 3, b1, 100, 16384, &st), 100);
    CHECK_EQ(free_bytes(0), 0);
}

static void sobrescritura_con_limite_lleno(void)
{
    enum os_status st;

    preparar(LIMITE);
    CHECK_EQ(abrir(P1, 3, "C:\\X", CREA, RW, 0, 0), OS_OK);
    llenar(b1, LIMITE, 1);
    CHECK_EQ(escribir(P1, 1, 3, b1, LIMITE, 16384, &st), LIMITE);
    CHECK_EQ(free_bytes(0), 0);
    /* No growth: the whole file is written again (D-255, 3: not the total, the growth). */
    llenar(b2, LIMITE, 9);
    CHECK_EQ(files_mover(&fs, pid(P1), hd(3), 0, 0, &(int64_t){ 0 }), OS_OK);
    CHECK_EQ(escribir(P1, 1, 3, b2, LIMITE, 16384, &st), LIMITE);
    CHECK_EQ(files_mover(&fs, pid(P1), hd(3), 0, 0, &(int64_t){ 0 }), OS_OK);
    CHECK_EQ(files_leer(&fs, pid(P1), hd(3), leido, LIMITE, &(uint64_t){ 0 }), OS_OK);
    CHECK(memcmp(leido, b2, LIMITE) == 0);
    /* One byte more does not fit. */
    CHECK_EQ(escribir(P1, 1, 3, b2, 1, 16384, &st), 0);
}

static void cbfile_y_espacio(void)
{
    preparar(LIMITE);
    CHECK_EQ(abrir(P1, 3, "C:\\X", CREA, RW, 1000, 0), OS_OK);
    CHECK_EQ(tam_de(P1, 3), 1000);
    CHECK_EQ(free_bytes(0), LIMITE - 1000);
    /* cbFile is ignored for an existing file (cp1.inf, toc:766). */
    CHECK_EQ(abrir(P1, 4, "C:\\X", CREA, RW, 5, 0), OS_OK);
    CHECK_EQ(tam_de(P1, 4), 1000);
    /* A replace sets it; more than the limit: NO_MEMORY, nothing changes. */
    CHECK_EQ(abrir(P1, 5, "C:\\Y", CREA, RW, LIMITE, 0), OS_NO_MEMORY);
    CHECK_EQ(files_vaciar(&fs, pid(P1), hd(5)), OS_INVALID_HANDLE);
    CHECK_EQ(free_bytes(0), LIMITE - 1000);
}

/* --- Reservation (D-255, 3; derived, not observed) ---------------------------------- */

static void reserva_se_libera(void)
{
    uint64_t e;
    uint64_t libre;

    preparar(LIMITE);
    CHECK_EQ(abrir(P1, 3, "C:\\X", CREA, RW, 0, 0), OS_OK);
    llenar(b1, 0x8000, 1);
    libre = free_bytes(0);
    /* 1. The last chunk frees what is left (here nothing: every chunk grew). */
    CHECK_EQ(files_escribir(&fs, pid(P1), 2, hd(3), b1, 0x4000, 0x8000, 0, &e), OS_OK);
    CHECK_EQ(free_bytes(0), libre - 0x8000);   /* the whole growth is reserved or used */
    CHECK_EQ(files_escribir(&fs, pid(P1), 2, hd(3), b1 + 0x4000, 0x4000, 0x8000, 0x4000, &e), OS_OK);
    CHECK_EQ(free_bytes(0), libre - 0x8000);
    CHECK_EQ(fs.vol[0].reservado, 0);
    /* 2. An abandoned call: a new offset 0 of the same slot frees its reservation. */
    CHECK_EQ(files_escribir(&fs, pid(P1), 2, hd(3), b1, 0x1000, 0x4000, 0, &e), OS_OK);
    CHECK_EQ(fs.vol[0].reservado, 0x3000);
    CHECK_EQ(files_escribir(&fs, pid(P1), 2, hd(3), b1, 0x10, 0x10, 0, &e), OS_OK);
    CHECK_EQ(fs.vol[0].reservado, 0);
    /* 3. xfer.drain of the slot. */
    CHECK_EQ(files_escribir(&fs, pid(P1), 2, hd(3), b1, 0x1000, 0x4000, 0, &e), OS_OK);
    CHECK_EQ(fs.vol[0].reservado, 0x3000);
    files_drenar(&fs, pid(P1), 3);   /* another slot: nothing */
    CHECK_EQ(fs.vol[0].reservado, 0x3000);
    files_drenar(&fs, pid(P1), 2);
    CHECK_EQ(fs.vol[0].reservado, 0);
    /* 4. proclife.exit of the process. */
    /* The file is 0xA010 bytes here; slot 2 reserves 0x4000 and uses 0x1000,
     * slot 5 reserves 0x1000 and uses 0x800 (free before: 0x1FF0). */
    CHECK_EQ(files_escribir(&fs, pid(P1), 2, hd(3), b1, 0x1000, 0x4000, 0, &e), OS_OK);
    CHECK_EQ(files_escribir(&fs, pid(P1), 5, hd(3), b1, 0x800, 0x1000, 0, &e), OS_OK);
    CHECK_EQ(e, 0x800);
    CHECK_EQ(fs.vol[0].reservado, 0x3800);
    files_cerrar_proceso(&fs, P1);
    CHECK_EQ(fs.vol[0].reservado, 0);
    CHECK_EQ(files_vaciar(&fs, pid(P1), hd(3)), OS_INVALID_HANDLE);
}

/* --- Two writers (ARCHIVOS-HILOS.TXT, sequential; interleaved chunks, D-255, 4) ------- */

static void mismo_handle_secuencial(void)
{
    enum os_status st;

    preparar(LIMITE);
    CHECK_EQ(abrir(P1, 3, "C:\\X", CREA, RW, 0, 0), OS_OK);
    llenar(b1, 0x4000, 1);
    llenar(b2, 0x4000, 2);
    CHECK_EQ(escribir(P1, 1, 3, b1, 0x4000, 16384, &st), 0x4000);
    CHECK_EQ(escribir(P1, 2, 3, b2, 0x4000, 16384, &st), 0x4000);
    /* The second writes after the first; the shared position is the total. */
    CHECK_EQ(pos_de(P1, 3), 0x8000);
    CHECK_EQ(files_mover(&fs, pid(P1), hd(3), 0, 0, &(int64_t){ 0 }), OS_OK);
    CHECK_EQ(files_leer(&fs, pid(P1), hd(3), leido, 0x8000, &(uint64_t){ 0 }), OS_OK);
    CHECK(memcmp(leido, b1, 0x4000) == 0);
    CHECK(memcmp(leido + 0x4000, b2, 0x4000) == 0);
}

static void handles_propios_secuencial(void)
{
    enum os_status st;

    preparar(LIMITE);
    CHECK_EQ(abrir(P1, 3, "C:\\X", CREA, RW, 0, 0), OS_OK);
    CHECK_EQ(abrir(P2, 3, "C:\\X", CREA, RW, 0, 0), OS_OK);
    llenar(b1, 0x4000, 1);
    llenar(b2, 0x4000, 2);
    CHECK_EQ(escribir(P1, 1, 3, b1, 0x4000, 16384, &st), 0x4000);
    CHECK_EQ(escribir(P2, 1, 3, b2, 0x4000, 16384, &st), 0x4000);
    /* The second overwrites from 0; every handle stays at what it wrote. */
    CHECK_EQ(pos_de(P1, 3), 0x4000);
    CHECK_EQ(pos_de(P2, 3), 0x4000);
    CHECK_EQ(tam_de(P1, 3), 0x4000);
    CHECK_EQ(files_mover(&fs, pid(P1), hd(3), 0, 0, &(int64_t){ 0 }), OS_OK);
    CHECK_EQ(files_leer(&fs, pid(P1), hd(3), leido, 0x4000, &(uint64_t){ 0 }), OS_OK);
    CHECK(memcmp(leido, b2, 0x4000) == 0);
}

/* Two calls of two slots, chunks alternating (derived from D-255, 4). */
static void intercalados_mismo_handle(void)
{
    uint64_t e1, e2;
    uint32_t k;

    preparar(LIMITE);
    CHECK_EQ(abrir(P1, 3, "C:\\X", CREA, RW, 0, 0), OS_OK);
    llenar(b1, 0x6000, 1);
    llenar(b2, 0x6000, 2);
    for (k = 0; k < 3; k++) {
        CHECK_EQ(files_escribir(&fs, pid(P1), 1, hd(3), b1 + k * 0x2000, 0x2000, 0x6000, k * 0x2000, &e1), OS_OK);
        CHECK_EQ(e1, 0x2000);
        CHECK_EQ(files_escribir(&fs, pid(P1), 2, hd(3), b2 + k * 0x2000, 0x2000, 0x6000, k * 0x2000, &e2), OS_OK);
        CHECK_EQ(e2, 0x2000);
        /* Per chunk: the shared position advances by the chunk. */
        CHECK_EQ(pos_de(P1, 3), (int64_t)(k + 1) * 0x4000);
    }
    /* Every chunk whole and in its place: 1, 2, 1, 2, 1, 2. */
    CHECK_EQ(files_mover(&fs, pid(P1), hd(3), 0, 0, &(int64_t){ 0 }), OS_OK);
    CHECK_EQ(files_leer(&fs, pid(P1), hd(3), leido, 0xC000, &(uint64_t){ 0 }), OS_OK);
    for (k = 0; k < 3; k++) {
        CHECK(memcmp(leido + k * 0x4000, b1 + k * 0x2000, 0x2000) == 0);
        CHECK(memcmp(leido + k * 0x4000 + 0x2000, b2 + k * 0x2000, 0x2000) == 0);
    }
    CHECK_EQ(ram.usado, 0xC000);
    CHECK_EQ(fs.vol[0].reservado, 0);
}

static void intercalados_handles_propios(void)
{
    uint64_t e;
    uint32_t k;

    preparar(LIMITE);
    CHECK_EQ(abrir(P1, 3, "C:\\X", CREA, RW, 0, 0), OS_OK);
    CHECK_EQ(abrir(P1, 4, "C:\\X", CREA, RW, 0, 0), OS_OK);
    llenar(b1, 0x6000, 1);
    llenar(b2, 0x6000, 2);
    for (k = 0; k < 3; k++) {
        CHECK_EQ(files_escribir(&fs, pid(P1), 1, hd(3), b1 + k * 0x2000, 0x2000, 0x6000, k * 0x2000, &e), OS_OK);
        CHECK_EQ(files_escribir(&fs, pid(P1), 2, hd(4), b2 + k * 0x2000, 0x2000, 0x6000, k * 0x2000, &e), OS_OK);
        CHECK_EQ(pos_de(P1, 3), (int64_t)(k + 1) * 0x2000);
        CHECK_EQ(pos_de(P1, 4), (int64_t)(k + 1) * 0x2000);
    }
    /* Every chunk of the second overwrote the same chunk of the first. */
    CHECK_EQ(files_mover(&fs, pid(P1), hd(3), 0, 0, &(int64_t){ 0 }), OS_OK);
    CHECK_EQ(files_leer(&fs, pid(P1), hd(3), leido, 0x6000, &(uint64_t){ 0 }), OS_OK);
    CHECK(memcmp(leido, b2, 0x6000) == 0);
    /* Only the growth of one counts: the reservation of the second was 0 after the first. */
    CHECK_EQ(ram.usado, 0x6000);
    CHECK_EQ(fs.vol[0].reservado, 0);
}

/* D-255 (5), derived: the other writer moves the shared position past the
 * reservation near the limit; the chunk uses the free space, and without it
 * the call ends with NO_MEMORY (D-334, 14, precision of 14 December 2026;
 * IO_ERROR before it). */
static void limite_documentado(void)
{
    uint64_t e;

    preparar(0x8000);
    CHECK_EQ(abrir(P1, 3, "C:\\X", CREA, RW, 0, 0), OS_OK);
    llenar(b1, 0x8000, 1);
    /* Slot 1 reserves 0x4000 for two chunks; slot 2 then writes 0x2000 in between. */
    CHECK_EQ(files_escribir(&fs, pid(P1), 1, hd(3), b1, 0x2000, 0x4000, 0, &e), OS_OK);
    CHECK_EQ(files_escribir(&fs, pid(P1), 2, hd(3), b1, 0x2000, 0x2000, 0, &e), OS_OK);
    /* Free: 0x8000 - 0x4000 used - 0x2000 reserved = 0x2000; the second chunk of
     * slot 1 grows 0x2000 from its reservation. */
    CHECK_EQ(files_escribir(&fs, pid(P1), 1, hd(3), b1, 0x2000, 0x4000, 0x2000, &e), OS_OK);
    CHECK_EQ(e, 0x2000);
    /* Now: used 0x6000, reserved 0. A call of 0x2000 reserves the rest; another
     * writer takes it first; the second chunk finds no space. */
    CHECK_EQ(files_escribir(&fs, pid(P1), 1, hd(3), b1, 0x1000, 0x2000, 0, &e), OS_OK);
    CHECK_EQ(files_escribir(&fs, pid(P1), 2, hd(3), b1, 0x1000, 0x1000, 0, &e), OS_OK);
    CHECK_EQ(files_escribir(&fs, pid(P1), 1, hd(3), b1, 0x1000, 0x2000, 0x1000, &e), OS_OK);
    CHECK_EQ(free_bytes(0), 0);
    CHECK_EQ(files_escribir(&fs, pid(P1), 1, hd(3), b1, 0x1000, 0x2000, 0, &e), OS_OK);
    CHECK_EQ(e, 0);   /* nothing fits: D-255 (1) */
    /* The limit case proper: a reservation that the other writer outgrows. */
    preparar(0x3000);
    CHECK_EQ(abrir(P1, 3, "C:\\X", CREA, RW, 0, 0), OS_OK);
    CHECK_EQ(files_escribir(&fs, pid(P1), 1, hd(3), b1, 0x1000, 0x2000, 0, &e), OS_OK);   /* reserves 0x2000 */
    CHECK_EQ(files_escribir(&fs, pid(P1), 2, hd(3), b1, 0x1000, 0x1000, 0, &e), OS_OK);   /* the last 0x1000 */
    CHECK_EQ(free_bytes(0), 0);
    CHECK_EQ(fs.vol[0].reservado, 0x1000);
    /* The position is 0x2000; the chunk grows 0x1000 into a file of 0x2000:
     * covered by the reservation of slot 1. */
    CHECK_EQ(files_escribir(&fs, pid(P1), 1, hd(3), b1, 0x1000, 0x2000, 0x1000, &e), OS_OK);
    CHECK_EQ(ram.usado, 0x3000);
    preparar(0x2000);   /* the reservation takes the whole limit: no free space */
    CHECK_EQ(abrir(P1, 3, "C:\\X", CREA, RW, 0, 0), OS_OK);
    CHECK_EQ(files_escribir(&fs, pid(P1), 1, hd(3), b1, 0x1000, 0x2000, 0, &e), OS_OK);   /* reserves 0x2000 */
    CHECK_EQ(files_mover(&fs, pid(P1), hd(3), 0x1800, 0, &(int64_t){ 0 }), OS_OK);           /* another thread seeks */
    /* The chunk now ends at 0x2800 and grows 0x1800 from a reservation of 0x1000 and no free space (free: 0). */
    CHECK_EQ(files_escribir(&fs, pid(P1), 1, hd(3), b1, 0x1000, 0x2000, 0x1000, &e), OS_NO_MEMORY);
    CHECK_EQ(e, 0);
    CHECK_EQ(fs.vol[0].reservado, 0);   /* the call ends and its reservation goes back */
    CHECK_EQ(ram.usado, 0x1000);
}

/* --- Contract of objref.open in the owner (D-256) ------------------------------------- */

static void apertura_rechazada_no_deja_nada(void)
{
    uint32_t i, ocupados = 0;

    preparar(LIMITE);
    CHECK_EQ(abrir(P1, 3, "C:\\X", CREA, FILES_NIEGA_TODO | FILES_ACCESO_LECTURA, 0, 0), OS_OK);
    CHECK_EQ(abrir(P2, 4, "C:\\X", CREA, RW, 0, 0), OS_BUSY);
    CHECK_EQ(abrir(P2, 4, "C:\\N", FILES_SI_EXISTE_ABRE, RW, 0, 0), OS_NOT_FOUND);
    CHECK_EQ(abrir(P2, 4, "C:\\N", CREA, 0x50u, 0, 0), OS_INVALID_ARGUMENT);
    for (i = 0; i < FILES_MAX_ABIERTOS; i++)
        ocupados += fs.ab[i].usado != 0;
    CHECK_EQ(ocupados, 1);
    CHECK_EQ(fs.refs.n, 1);
    CHECK_EQ(files_vaciar(&fs, pid(P2), hd(4)), OS_INVALID_HANDLE);
}

static void fin_de_proceso_libera(void)
{
    preparar(LIMITE);
    CHECK_EQ(abrir(P1, 3, "C:\\X", CREA, FILES_NIEGA_TODO | FILES_ACCESO_LECTURA_ESCRITURA, 0, 0), OS_OK);
    CHECK_EQ(abrir(P1, 4, "C:\\Y", CREA, RW, 0, 0), OS_OK);
    CHECK_EQ(abrir(P2, 3, "C:\\X", CREA, RW, 0, 0), OS_BUSY);
    files_cerrar_proceso(&fs, P1);
    CHECK_EQ(fs.refs.n, 0);
    CHECK_EQ(abrir(P2, 3, "C:\\X", CREA, RW, 0, 0), OS_OK);
}

static void tablas_llenas(void)
{
    char n[8];
    uint32_t i;

    preparar(LIMITE);
    for (i = 0; i < FILES_MAX_ARCHIVOS; i++) {
        n[0] = 'F';
        n[1] = (char)('A' + i / 26);
        n[2] = (char)('A' + i % 26);
        n[3] = 0;
        CHECK_EQ(abrir(P1, i, n, CREA, RW, 0, 0), OS_OK);
    }
    CHECK_EQ(abrir(P1, 200, "OTRO", CREA, RW, 0, 0), OS_NO_MEMORY);   /* no free file entry */
    CHECK_EQ(fs.refs.n, FILES_MAX_ARCHIVOS);
}

/* --- io order and seek ------------------------------------------------------------- */

static void validacion_e_io(void)
{
    uint32_t clase, flags;
    int64_t pos;
    uint64_t n;

    preparar(LIMITE);
    CHECK_EQ(abrir(P1, 3, "C:\\X", CREA, FILES_NIEGA_NADA | FILES_ACCESO_ESCRITURA, 0, 0), OS_OK);
    CHECK_EQ(files_leer(&fs, pid(P1), hd(3), leido, 10, &n), OS_ACCESS_DENIED);   /* no READ */
    CHECK_EQ(files_leer(&fs, pid(P1), os_handle_make(3, 2), leido, 10, &n), OS_INVALID_HANDLE);
    CHECK_EQ(files_leer(&fs, pid(P2), hd(3), leido, 10, &n), OS_INVALID_HANDLE);
    CHECK_EQ(files_consultar(&fs, pid(P1), hd(3), &clase, &flags), OS_OK);
    CHECK_EQ(clase, FILES_CLASE_ARCHIVO);
    CHECK_EQ(files_vaciar(&fs, pid(P1), hd(3)), OS_OK);
    CHECK_EQ(files_mover(&fs, pid(P1), hd(3), -1, 0, &pos), OS_INVALID_ARGUMENT);
    CHECK_EQ(files_mover(&fs, pid(P1), hd(3), 0, 3, &pos), OS_INVALID_REQUEST);
    CHECK_EQ(files_mover(&fs, pid(P1), hd(3), 0x7FFFFFFF, 0, &pos), OS_OK);
    CHECK_EQ(pos, 0x7FFFFFFF);
    CHECK_EQ(files_mover(&fs, pid(P1), hd(3), INT64_MAX, 1, &pos), OS_INVALID_ARGUMENT);
}

/* A write past the end fills the gap with zeros and counts it as growth. */
static void hueco(void)
{
    enum os_status st;
    uint64_t n;

    preparar(LIMITE);
    CHECK_EQ(abrir(P1, 3, "C:\\X", CREA, RW, 0, 0), OS_OK);
    CHECK_EQ(files_mover(&fs, pid(P1), hd(3), 5000, 0, &(int64_t){ 0 }), OS_OK);
    llenar(b1, 10, 'x');
    CHECK_EQ(escribir(P1, 1, 3, b1, 10, 16384, &st), 10);
    CHECK_EQ(tam_de(P1, 3), 5010);
    CHECK_EQ(ram.usado, 5010);
    CHECK_EQ(files_mover(&fs, pid(P1), hd(3), 4990, 0, &(int64_t){ 0 }), OS_OK);
    CHECK_EQ(files_leer(&fs, pid(P1), hd(3), leido, 20, &n), OS_OK);
    CHECK_EQ(n, 20);
    CHECK_EQ(leido[0], 0);
    CHECK_EQ(leido[9], 0);
    CHECK(memcmp(leido + 10, b1, 10) == 0);
}

/* --- Edges found by mutation (S12, R6) ------------------------------------------------- */

static void bordes_de_apertura(void)
{
    static const os_procid_t P8 = { 0x100000008ull };   /* PID index 8: outside the PIDS of the table */
    static char largo[5 + FILES_NOMBRE_MAX + 1];         /* «/ram/» and a name, no terminator */
    os_objid_t obj;
    uint32_t der, acc, i;

    preparar(LIMITE);
    /* The path: 0 bytes no; a name of 1 and of 255 bytes yes, 256 no (the rules of ram, D-282):
     * NAME_RANGE since H9b R2 (D-332, precision of 12 December 2026; was INVALID_ARGUMENT). */
    CHECK_EQ(files_abrir(&fs, P1, hd(3), "/ram/X", 0, GEN_OBJREF_OPEN_EXISTING | GEN_OBJREF_OPEN_CREATE,
                         GEN_OBJREF_MODE_READ | GEN_OBJREF_MODE_WRITE, 0, &obj, &der, &acc), OS_INVALID_ARGUMENT);
    CHECK_EQ(abrir(P1, 3, "Y", CREA, RW, 0, 0), OS_OK);
    memcpy(largo, "/ram/", 5);
    memset(largo + 5, 'L', sizeof largo - 5);
    CHECK_EQ(files_abrir(&fs, P1, hd(4), largo, 5 + FILES_NOMBRE_MAX, GEN_OBJREF_OPEN_EXISTING | GEN_OBJREF_OPEN_CREATE,
                         GEN_OBJREF_MODE_READ | GEN_OBJREF_MODE_WRITE, 0, &obj, &der, &acc), OS_OK);
    CHECK_EQ(files_abrir(&fs, P1, hd(5), largo, 5 + FILES_NOMBRE_MAX + 1,
                         GEN_OBJREF_OPEN_EXISTING | GEN_OBJREF_OPEN_CREATE, GEN_OBJREF_MODE_READ | GEN_OBJREF_MODE_WRITE,
                         0, &obj, &der, &acc), OS_NAME_RANGE);
    /* Replace with read-only access: only cbFile = 0 is admitted; 1 already gives ACCESS_DENIED. */
    CHECK_EQ(abrir(P1, 5, "Y", FILES_SI_EXISTE_REEMPLAZA, FILES_NIEGA_NADA | FILES_ACCESO_LECTURA, 1, 0),
             OS_ACCESS_DENIED);
    CHECK_EQ(abrir(P1, 5, "Y", FILES_SI_EXISTE_REEMPLAZA, FILES_NIEGA_NADA | FILES_ACCESO_LECTURA, 0, &acc), OS_OK);
    CHECK_EQ(acc, FILES_REEMPLAZADO);
    /* Create with read-only access and cbFile: ACCESS_DENIED (cp1.inf, toc:759), nothing created. */
    CHECK_EQ(abrir(P1, 6, "NUEVO", CREA, FILES_NIEGA_NADA | FILES_ACCESO_LECTURA, 100, 0), OS_ACCESS_DENIED);
    CHECK_EQ(abrir(P1, 6, "NUEVO", FILES_SI_EXISTE_ABRE, RW, 0, 0), OS_NOT_FOUND);
    /* cbFile exactly the free space fits. */
    preparar(LIMITE);
    CHECK_EQ(abrir(P1, 3, "Z", CREA, RW, LIMITE, 0), OS_OK);
    CHECK_EQ(free_bytes(0), 0);
    /* A process outside the reference table: INVALID_ARGUMENT from objref, not QUOTA_EXCEEDED. */
    preparar(LIMITE);
    CHECK_EQ(abrir(P8, 3, "Z", CREA, RW, 0, 0), OS_INVALID_ARGUMENT);
    /* Every open object in use: QUOTA_EXCEEDED. */
    for (i = 0; i < FILES_MAX_ABIERTOS; i++)
        CHECK_EQ(abrir(P1, i, "Z", CREA, RW, 0, 0), OS_OK);
    CHECK_EQ(abrir(P2, 0, "Z", CREA, RW, 0, 0), OS_QUOTA_EXCEEDED);
}

static void bordes_de_io(void)
{
    enum os_status st;
    uint64_t e, n;
    int64_t pos;
    uint32_t i;

    /* One byte is written and read (the copy loops with n = 1). */
    preparar(LIMITE);
    CHECK_EQ(abrir(P1, 3, "X", CREA, RW, 0, 0), OS_OK);
    b1[0] = 0xA5;
    CHECK_EQ(escribir(P1, 1, 3, b1, 1, 16384, &st), 1);
    CHECK_EQ(files_mover(&fs, pid(P1), hd(3), 0, 0, &pos), OS_OK);
    leido[0] = 0;
    CHECK_EQ(files_leer(&fs, pid(P1), hd(3), leido, 1, &n), OS_OK);
    CHECK_EQ(n, 1);
    CHECK_EQ(leido[0], 0xA5);
    /* A slot outside the table: INVALID_ARGUMENT, nothing written. */
    CHECK_EQ(files_escribir(&fs, pid(P1), RANURAS, hd(3), b1, 1, 1, 0, &e), OS_INVALID_ARGUMENT);
    CHECK_EQ(e, 0);
    /* Draining a slot outside the table frees nothing (and reads no other slot). */
    CHECK_EQ(files_escribir(&fs, pid(P1), 0, hd(3), b1, 16, 32, 0, &e), OS_OK);   /* first chunk: reserves 16 */
    CHECK_EQ(fs.vol[0].reservado, 16);
    files_drenar(&fs, pid(P1) - 1, RANURAS);   /* the slot after the last one of PID 0 is slot 0 of PID 1 */
    files_drenar(&fs, PIDS, 0);
    CHECK_EQ(fs.vol[0].reservado, 16);
    files_drenar(&fs, pid(P1), 0);
    CHECK_EQ(fs.vol[0].reservado, 0);
    /* Replacing a full file gives its blocks back: written whole again, three times. */
    preparar(LIMITE);
    llenar(b1, LIMITE, 3);
    for (i = 0; i < 3; i++) {
        CHECK_EQ(abrir(P1, 3, "X", FILES_SI_NUEVO_CREA | FILES_SI_EXISTE_REEMPLAZA, RW, 0, 0), OS_OK);
        CHECK_EQ(escribir(P1, 1, 3, b1, LIMITE, 16384, &st), LIMITE);
        CHECK_EQ(st, OS_OK);
        files_cerrar(&fs, P1, hd(3));
    }
    /* Seek edges: back to exactly 0, up to exactly INT64_MAX, and one past it. */
    CHECK_EQ(abrir(P1, 3, "X", FILES_SI_EXISTE_ABRE, RW, 0, 0), OS_OK);
    CHECK_EQ(files_mover(&fs, pid(P1), hd(3), 5, 0, &pos), OS_OK);
    CHECK_EQ(files_mover(&fs, pid(P1), hd(3), -5, 1, &pos), OS_OK);
    CHECK_EQ(pos, 0);
    CHECK_EQ(files_mover(&fs, pid(P1), hd(3), -1, 1, &pos), OS_INVALID_ARGUMENT);
    CHECK_EQ(files_mover(&fs, pid(P1), hd(3), 1, 0, &pos), OS_OK);
    CHECK_EQ(files_mover(&fs, pid(P1), hd(3), INT64_MAX - 1, 1, &pos), OS_OK);
    CHECK_EQ(pos, INT64_MAX);
    CHECK_EQ(files_mover(&fs, pid(P1), hd(3), 1, 1, &pos), OS_INVALID_ARGUMENT);
    CHECK_EQ(pos_de(P1, 3), INT64_MAX);
}

/* --- Spec H7, R3: objref.add (D-287) --------------------------------------------- */

static void referencias_comparten(void)
{
    os_objid_t obj;
    uint32_t der, acc, i, ocupados = 0;
    uint8_t c = 0;
    uint64_t n = 0;
    enum os_status st;

    preparar(LIMITE);
    CHECK_EQ(abrir_os2(&fs, P1, hd(3), "C:\\A", CREA, FILES_NIEGA_ESCRITURA | FILES_ACCESO_LECTURA_ESCRITURA, 0,
                       &obj, &der, &acc), OS_OK);
    llenar(b1, 10, '0');
    CHECK_EQ(escribir(P1, 0, 3, (const uint8_t *)"0123456789", 10, 10, &st), 10);
    CHECK_EQ(files_mover(&fs, pid(P1), hd(3), 3, 0, &(int64_t){ 0 }), OS_OK);
    /* The child's reference, with the same index: the same position. */
    CHECK_EQ(files_agregar(&fs, P2, hd(3), obj, der), OS_OK);
    CHECK_EQ(fs.ab[os_objid_v(obj)].refs, 2);
    CHECK_EQ(pos_de(P2, 3), 3);
    CHECK_EQ(files_leer(&fs, pid(P2), hd(3), &c, 1, &n), OS_OK);
    CHECK_EQ(c, '3');
    CHECK_EQ(pos_de(P1, 3), 4);
    /* The sharing of the object holds for a new open of the child (32 in ArcaOS). */
    CHECK_EQ(abrir(P2, 5, "C:\\A", FILES_SI_EXISTE_ABRE, RW, 0, 0), OS_BUSY);
    /* A copy in the same process (DosDupHandle) is one more reference. */
    CHECK_EQ(files_agregar(&fs, P1, hd(6), obj, der), OS_OK);
    CHECK_EQ(fs.ab[os_objid_v(obj)].refs, 3);
    /* The object closes with its last reference, not before. */
    files_cerrar(&fs, P1, hd(3));
    CHECK_EQ(fs.ab[os_objid_v(obj)].usado, 1);
    CHECK_EQ(pos_de(P2, 3), 4);
    files_cerrar_proceso(&fs, P2);
    CHECK_EQ(fs.ab[os_objid_v(obj)].usado, 1);
    CHECK_EQ(abrir(P2, 5, "C:\\A", FILES_SI_EXISTE_ABRE, RW, 0, 0), OS_BUSY);
    files_cerrar(&fs, P1, hd(6));
    CHECK_EQ(fs.ab[os_objid_v(obj)].usado, 0);
    CHECK_EQ(fs.ab[os_objid_v(obj)].refs, 0);
    CHECK_EQ(fs.refs.n, 0);
    CHECK_EQ(abrir(P2, 5, "C:\\A", FILES_SI_EXISTE_ABRE, RW, 0, 0), OS_OK);
    for (i = 0; i < FILES_MAX_ABIERTOS; i++)
        ocupados += fs.ab[i].usado != 0;
    CHECK_EQ(ocupados, 1);
}

static void agregar_rechazos(void)
{
    os_objid_t obj;
    uint32_t der, acc;

    preparar(LIMITE);
    CHECK_EQ(abrir_os2(&fs, P1, hd(3), "C:\\A", CREA, FILES_NIEGA_NADA | FILES_ACCESO_LECTURA, 0, &obj, &der, &acc),
             OS_OK);
    /* Not an open object. */
    CHECK_EQ(files_agregar(&fs, P2, hd(3), os_objid(os_objid_v(obj) + 1), der), OS_NOT_FOUND);
    CHECK_EQ(files_agregar(&fs, P2, hd(3), os_objid(FILES_MAX_ABIERTOS), der), OS_NOT_FOUND);
    /* Rights the access of the object does not admit: write on a read-only open. */
    CHECK_EQ(files_agregar(&fs, P2, hd(3), obj, der | OBJREF_WRITE), OS_ACCESS_DENIED);
    CHECK_EQ(files_agregar(&fs, P2, hd(3), obj, 0x10u), OS_ACCESS_DENIED);
    /* A PID index out of range. */
    CHECK_EQ(files_agregar(&fs, os_procid_make(PIDS, 1), hd(3), obj, der), OS_NOT_FOUND);
    CHECK_EQ(fs.ab[os_objid_v(obj)].refs, 1);
    CHECK_EQ(fs.refs.n, 1);
    /* The same (PID index, handle index) again replaces the reference, without counting it twice. */
    CHECK_EQ(files_agregar(&fs, P2, hd(3), obj, der), OS_OK);
    CHECK_EQ(files_agregar(&fs, P2, hd(3), obj, der), OS_OK);
    CHECK_EQ(fs.ab[os_objid_v(obj)].refs, 2);
    CHECK_EQ(fs.refs.n, 2);
    /* Closed: no more references. */
    files_cerrar(&fs, P1, hd(3));
    files_cerrar(&fs, P2, hd(3));
    CHECK_EQ(files_agregar(&fs, P2, hd(4), obj, der), OS_NOT_FOUND);
}

int main(void)
{
    accion_crear_abrir_reemplazar();
    accion_falla();
    modos_invalidos();
    comparte_denegado();
    solo_lectura();
    ceros_y_lectura_corta();
    no_cabe();
    sobrescritura_con_limite_lleno();
    cbfile_y_espacio();
    reserva_se_libera();
    mismo_handle_secuencial();
    handles_propios_secuencial();
    intercalados_mismo_handle();
    intercalados_handles_propios();
    limite_documentado();
    apertura_rechazada_no_deja_nada();
    fin_de_proceso_libera();
    tablas_llenas();
    validacion_e_io();
    hueco();
    bordes_de_apertura();
    bordes_de_io();
    referencias_comparten();
    agregar_rechazos();
    printf("%d comprobaciones, %d fallas\n", prueba_checks, prueba_fallas);
    return prueba_fallas != 0;
}
