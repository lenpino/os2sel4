/*
 * Host test of the sharing modes of lib/files/ (Spec S12, R3; D-254, 2).
 *
 * The 144 expected cells are copied from the table «Matriz de compartir» of
 * docs/investigacion/s0/2026-11-10/README.md, the ArcaOS 20.45 run of the probe
 * ARCHIVOS (ARCHIVOS-COMPARTIR.TXT; row «Observado» of docs/fuentes.md): an
 * observation on JFS, not documentation. 0 = the second open succeeds, 32 =
 * ERROR_SHARING_VIOLATION (OS_BUSY in files). The same table held from the same
 * process and from a child, and every denied open succeeded after DosClose of
 * the first handle.
 *
 * Three opens at once and the close of one of them were not observed in
 * ArcaOS: those cases derive from the hypothesis of D-254 (2), which the
 * 144 cells match, and say so.
 */

#include "files.h"
#include "os2abrir.h"
#include "prueba.h"
#include "ram.h"

int prueba_fallas;
int prueba_checks;

#define PIDS 8u
#define RANURAS 4u
#define LIMITE 0x4000u

static uint8_t datos[FILES_BLOQUES(LIMITE) * FILES_BLOQUE];
static uint32_t sig[FILES_BLOQUES(LIMITE)];
static uint32_t vigente[PIDS];
static struct files_reserva reserva[PIDS * RANURAS];
static struct files_fs fs;
static struct files_ram ram;

/* The volume ram (Spec H7, R1); the modes go through the facade (os2abrir.h). */
static void preparar(void)
{
    struct files_pfs pfs;
    uint32_t v;

    files_init(&fs, vigente, reserva, PIDS, RANURAS);
    files_ram_init(&ram, LIMITE, datos, sig);
    files_ram_pfs(&ram, &pfs);
    files_montar(&fs, "ram", 3, &pfs, &v);
}

/* PID index 1 and 2, generation 1 (D-132). */
static const os_procid_t P1 = { 0x100000001ull }, P2 = { 0x100000002ull };

/* Rows and columns: drw_r, drw_w, drw_rw, dw_r, dw_w, dw_rw, dr_r, dr_w, dr_rw, dn_r, dn_w, dn_rw. */
static const uint32_t modos[12] = {
    FILES_NIEGA_TODO | FILES_ACCESO_LECTURA,      FILES_NIEGA_TODO | FILES_ACCESO_ESCRITURA,
    FILES_NIEGA_TODO | FILES_ACCESO_LECTURA_ESCRITURA,
    FILES_NIEGA_ESCRITURA | FILES_ACCESO_LECTURA, FILES_NIEGA_ESCRITURA | FILES_ACCESO_ESCRITURA,
    FILES_NIEGA_ESCRITURA | FILES_ACCESO_LECTURA_ESCRITURA,
    FILES_NIEGA_LECTURA | FILES_ACCESO_LECTURA,   FILES_NIEGA_LECTURA | FILES_ACCESO_ESCRITURA,
    FILES_NIEGA_LECTURA | FILES_ACCESO_LECTURA_ESCRITURA,
    FILES_NIEGA_NADA | FILES_ACCESO_LECTURA,      FILES_NIEGA_NADA | FILES_ACCESO_ESCRITURA,
    FILES_NIEGA_NADA | FILES_ACCESO_LECTURA_ESCRITURA,
};

/* docs/investigacion/s0/2026-11-10/README.md, «Matriz de compartir» (row: open handle; column: second open). */
static const uint8_t observado[12][12] = {
    { 32, 32, 32, 32, 32, 32, 32, 32, 32, 32, 32, 32 },   /* drw_r */
    { 32, 32, 32, 32, 32, 32, 32, 32, 32, 32, 32, 32 },   /* drw_w */
    { 32, 32, 32, 32, 32, 32, 32, 32, 32, 32, 32, 32 },   /* drw_rw */
    { 32, 32, 32, 0, 32, 32, 32, 32, 32, 0, 32, 32 },     /* dw_r */
    { 32, 32, 32, 32, 32, 32, 0, 32, 32, 0, 32, 32 },     /* dw_w */
    { 32, 32, 32, 32, 32, 32, 32, 32, 32, 0, 32, 32 },    /* dw_rw */
    { 32, 32, 32, 32, 0, 32, 32, 32, 32, 32, 0, 32 },     /* dr_r */
    { 32, 32, 32, 32, 32, 32, 32, 0, 32, 32, 0, 32 },     /* dr_w */
    { 32, 32, 32, 32, 32, 32, 32, 32, 32, 32, 0, 32 },    /* dr_rw */
    { 32, 32, 32, 0, 0, 0, 32, 32, 32, 0, 0, 0 },         /* dn_r */
    { 32, 32, 32, 32, 32, 32, 0, 0, 0, 0, 0, 0 },         /* dn_w */
    { 32, 32, 32, 32, 32, 32, 32, 32, 32, 0, 0, 0 },      /* dn_rw */
};

static os_handle_t hd(uint32_t i)
{
    return os_handle_make(i, 1);
}

static enum os_status abrir(os_procid_t p, uint32_t h, uint32_t modo)
{
    os_objid_t obj;
    uint32_t der, acc;

    return abrir_os2(&fs, p, hd(h), "C:\\COMP.TMP", FILES_SI_NUEVO_CREA | FILES_SI_EXISTE_ABRE, modo, 0, &obj, &der,
                     &acc);
}

static uint32_t como_apiret(enum os_status st)
{
    return st == OS_OK ? 0 : st == OS_BUSY ? 32 : 0xFFFFu;
}

/* The second open from the process otro, with the first handle of P1 open; then again after its close. */
static void matriz(os_procid_t otro)
{
    uint32_t a, b;
    enum os_status st;

    for (a = 0; a < 12; a++) {
        for (b = 0; b < 12; b++) {
            preparar();
            CHECK_EQ(abrir(P1, 3, modos[a]), OS_OK);
            st = abrir(otro, 4, modos[b]);
            if (como_apiret(st) != observado[a][b])
                printf("celda %u,%u: %u, observado %u\n", a, b, como_apiret(st), observado[a][b]);
            CHECK_EQ(como_apiret(st), observado[a][b]);
            if (st == OS_OK)
                files_cerrar(&fs, otro, hd(4));
            /* The restriction goes away with DosClose of the first handle. */
            files_cerrar(&fs, P1, hd(3));
            CHECK_EQ(abrir(otro, 4, modos[b]), OS_OK);
        }
    }
}

static void mismo_proceso(void)
{
    matriz(P1);
}

static void otro_proceso(void)
{
    matriz(P2);
}

/* Derived from D-254 (2), not observed: a new open is checked against every open object of the file. */
static void tres_aperturas(void)
{
    const uint32_t lee_niega_escritura = FILES_NIEGA_ESCRITURA | FILES_ACCESO_LECTURA;
    const uint32_t lee_niega_nada = FILES_NIEGA_NADA | FILES_ACCESO_LECTURA;
    const uint32_t escribe_niega_nada = FILES_NIEGA_NADA | FILES_ACCESO_ESCRITURA;

    preparar();
    /* Two readers that admit each other (cells dw_r × dn_r and dn_r × dw_r: 0). */
    CHECK_EQ(abrir(P1, 3, lee_niega_escritura), OS_OK);
    CHECK_EQ(abrir(P2, 3, lee_niega_nada), OS_OK);
    /* A writer: the second admits it, the first denies it. */
    CHECK_EQ(abrir(P2, 4, escribe_niega_nada), OS_BUSY);
    /* A third reader that admits both, and denies nothing. */
    CHECK_EQ(abrir(P1, 4, lee_niega_nada), OS_OK);
    /* Closing the one that denies write: the writer is still checked against the other two, which admit it. */
    files_cerrar(&fs, P1, hd(3));
    CHECK_EQ(abrir(P2, 5, escribe_niega_nada), OS_OK);
    /* With the writer open, a new handle that denies write is refused in the other direction. */
    CHECK_EQ(abrir(P1, 5, lee_niega_escritura), OS_BUSY);
    /* The open objects of the file count across processes: three, of two processes. */
    CHECK_EQ(fs.refs.n, 3);
}

int main(void)
{
    mismo_proceso();
    otro_proceso();
    tres_aperturas();
    printf("%d comprobaciones, %d fallas\n", prueba_checks, prueba_fallas);
    return prueba_fallas != 0;
}
