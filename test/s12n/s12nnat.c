/*
 * Native processes of the s12n image (Spec S12, R5; D-101, D-254, 2; D-256,
 * 4): two processes, s12na and s12nb, built from this source with S12N_A or
 * S12N_B. They open files of the files server with objects.open (the native
 * client, without the facade: the names are already canonical) and wait for
 * each other through files: a signal is an empty file that one creates and the
 * other polls with an open that gives NOT_FOUND until it exists.
 *
 * Sharing between two processes (D-254, 2), in this order:
 *   A  opens \COMP.TMP denying read and write                     -> OK, created
 *   B  opens it denying nothing, read-only                        -> BUSY
 *   A  closes it
 *   B  opens it again, denying nothing, read-only, and keeps it   -> OK, existed
 *   A  opens it denying read and write (the other direction)      -> BUSY
 *   B  closes it
 *   A  opens it denying read and write                            -> OK
 * Measurement of D-256 (4): A times every objects.open and every objects.close
 * of an existing file, first with B waiting and then with B opening and
 * closing another file without pause (and looking for the stop signal of A
 * after every close); batches of at least 100 ms, median and
 * p95 per call among 51 batches, as SINKMED (test/s11/sinkmed.c), in ns of the
 * mapped clock (lib/clock). With a single processor, a close of A cannot
 * arrive while files serves an open of B (both servers have a higher priority
 * than the natives); the series with B measures what the close of A waits
 * for in that case (test/s12n/README.md). A writes its last line after the
 * termination of B, so that the lines of the two processes and of proc do not
 * mix on COM2 (esperar_fin_b).
 * «S12N nativo <step> OK» or «S12N nativo FALLA <step> <value>» on COM2.
 */

#include "gen_cspace.h"
#include "gen_objects_client.h"
#include "gen_time_client.h"
#include "kal42_boot.h"
#include "s12n.h"
#ifdef S12N_A
#include "clock.h"   /* the measurement of D-256 (4) */
#endif

#define UN_MS 1000000u
#define ESPERA_MS 30000u     /* longest wait for a signal */
#define MUESTRAS 51u
#define P95 48u
#define UMBRAL_NS 100000000u /* minimum length of a batch: 100 ms */
#define LOTE_MAX 0x10000u

static int fallo;

static void falla(const char *paso, uint64_t valor)
{
    kal42_puts("S12N nativo FALLA ");
    kal42_puts(paso);
    kal42_puts(" ");
    kal42_put_hex(valor);
    kal42_puts("\n");
    fallo = 1;
}

static void bien(const char *paso)
{
    kal42_puts("S12N nativo ");
    kal42_puts(paso);
    kal42_puts(" OK\n");
}

/* nombre is «\\NAME»; files receives the path «/ram/NAME» (Spec H7, R1). */
static enum os_status abrir(const char *nombre, uint32_t flags, uint32_t modo, os_handle_t *h, uint32_t *accion)
{
    static const char vol[] = "/ram/";
    char ruta[64];
    uint32_t i, n = sizeof vol - 1;

    for (i = 0; i < n; i++)
        ruta[i] = vol[i];
    for (i = 1; nombre[i] && n < sizeof ruta; i++)
        ruta[n++] = nombre[i];
    *accion = 0;
    return gen_objects_open(GEN_SERVER_FILES, flags, modo, os_size(0), 0, 0, ruta, n, h, accion);
}

/* objects.open with the expected status and, if OK, the expected action. */
static int paso(const char *nombre, const char *archivo, uint32_t flags, uint32_t modo, enum os_status esperado,
                uint32_t accion_esperada, os_handle_t *h)
{
    uint32_t accion;
    enum os_status st = abrir(archivo, flags, modo, h, &accion);

    if (st != esperado) {
        falla(nombre, st);
        return 0;
    }
    if (st == OS_OK && accion != accion_esperada) {
        falla(nombre, (uint64_t)accion << 32 | 0xACu);
        return 0;
    }
    bien(nombre);
    return 1;
}

static int cerrar(const char *nombre, os_handle_t h)
{
    enum os_status st = gen_objects_close(h);

    if (st != OS_OK) {
        falla(nombre, st);
        return 0;
    }
    return 1;
}

/* The signal: an empty file, created and closed. */
static int senal(const char *archivo)
{
    os_handle_t h = os_handle(0);
    uint32_t accion;
    enum os_status st = abrir(archivo, S12N_CREA_O_ABRE, S12N_NIEGA_NADA | S12N_LECTURA, &h, &accion);

    if (st != OS_OK) {
        falla(archivo, st);
        return 0;
    }
    return cerrar(archivo, h);
}

/* 1 if the file exists (the open is closed again), 0 if not yet. */
static int existe(const char *archivo)
{
    os_handle_t h = os_handle(0);
    uint32_t accion;
    enum os_status st = abrir(archivo, S12N_SI_EXISTE_ABRE, S12N_NIEGA_NADA | S12N_LECTURA, &h, &accion);

    if (st == OS_NOT_FOUND)
        return 0;
    if (st != OS_OK) {
        falla(archivo, st);
        return -1;
    }
    return cerrar(archivo, h) ? 1 : -1;
}

static int esperar(const char *archivo)
{
    uint32_t i;
    int r;

    for (i = 0; i < ESPERA_MS; i++) {
        r = existe(archivo);
        if (r != 0)
            return r == 1;
        gen_time_wait_for(os_duration(UN_MS));
    }
    falla(archivo, ESPERA_MS);
    return 0;
}

#ifdef S12N_A

/* Waits until B has been terminated: B keeps \VIVO.TMP open until its end, so
 * an open that denies everything is BUSY until proclife of B closes it. proc
 * terminates B at a higher priority than the natives and, with a single
 * processor, has written its COM2 line before A runs again: A's last line
 * does not mix with it. */
static int esperar_fin_b(void)
{
    os_handle_t h = os_handle(0);
    uint32_t i, accion;
    enum os_status st;

    for (i = 0; i < ESPERA_MS; i++) {
        st = abrir("\\VIVO.TMP", S12N_SI_EXISTE_ABRE, S12N_NIEGA_TODO | S12N_LECTURA, &h, &accion);
        if (st == OS_OK)
            return cerrar("vivo", h);
        if (st != OS_BUSY) {
            falla("vivo", st);
            return 0;
        }
        gen_time_wait_for(os_duration(UN_MS));
    }
    falla("vivo", ESPERA_MS);
    return 0;
}

static uint64_t ahora(void)
{
    os_instant_t t = os_instant(0);

    if (clock_now(&t) != OS_OK)
        fallo = 1;
    return os_instant_v(t);
}

static uint64_t abrir_ns[MUESTRAS], cerrar_ns[MUESTRAS];

/* lote rounds of objects.open of \MEDA.TMP and objects.close; ns of each kind
 * of call summed in *a and *c; returns the ns of the whole batch. */
static uint64_t lote(uint32_t n, uint64_t *a, uint64_t *c)
{
    uint64_t ini = ahora(), t0, t1, t2;
    os_handle_t h = os_handle(0);
    uint32_t i, accion;

    *a = *c = 0;
    for (i = 0; i < n; i++) {
        t0 = ahora();
        if (abrir("\\MEDA.TMP", S12N_SI_EXISTE_ABRE, S12N_NIEGA_NADA | S12N_LECTURA, &h, &accion) != OS_OK) {
            fallo = 1;
            continue;
        }
        t1 = ahora();
        if (gen_objects_close(h) != OS_OK)
            fallo = 1;
        t2 = ahora();
        *a += t1 - t0;
        *c += t2 - t1;
    }
    return ahora() - ini;
}

static void ordenar(uint64_t *v, uint32_t n)
{
    uint32_t i, j;
    uint64_t x;

    for (i = 1; i < n; i++) {
        x = v[i];
        for (j = i; j > 0 && v[j - 1] > x; j--)
            v[j] = v[j - 1];
        v[j] = x;
    }
}

static void campo(const char *nombre, uint64_t v)
{
    kal42_puts(" ");
    kal42_puts(nombre);
    kal42_puts("=");
    kal42_put_dec(v);
}

/* «S12N med <serie> lote= muestras= abrir_mediana_ns= abrir_p95_ns= cerrar_mediana_ns= cerrar_p95_ns=». */
static void serie(const char *nombre)
{
    uint32_t n = 1, i;
    uint64_t a, c;

    while (n < LOTE_MAX && lote(n, &a, &c) < UMBRAL_NS)
        n *= 2;
    for (i = 0; i < MUESTRAS; i++) {
        lote(n, &a, &c);
        abrir_ns[i] = a / n;
        cerrar_ns[i] = c / n;
    }
    ordenar(abrir_ns, MUESTRAS);
    ordenar(cerrar_ns, MUESTRAS);
    kal42_puts("S12N med ");
    kal42_puts(nombre);
    campo("lote", n);
    campo("muestras", MUESTRAS);
    campo("abrir_mediana_ns", abrir_ns[MUESTRAS / 2]);
    campo("abrir_p95_ns", abrir_ns[P95]);
    campo("cerrar_mediana_ns", cerrar_ns[MUESTRAS / 2]);
    campo("cerrar_p95_ns", cerrar_ns[P95]);
    kal42_puts("\n");
}

static void papel(void)
{
    os_handle_t h = os_handle(0);

    if (!paso("a_niega_todo", "\\COMP.TMP", S12N_CREA_O_ABRE, S12N_NIEGA_TODO | S12N_LECTURA_ESCRITURA, OS_OK,
              S12N_CREADO, &h) ||
        !senal("\\A1") || !esperar("\\B1") || !cerrar("a_cerrar", h) || !senal("\\A2") || !esperar("\\B2"))
        return;
    /* The other direction: the new open denies what B already does. */
    if (!paso("a_niega_todo_con_b", "\\COMP.TMP", S12N_SI_EXISTE_ABRE, S12N_NIEGA_TODO | S12N_LECTURA_ESCRITURA,
              OS_BUSY, 0, &h) ||
        !senal("\\A3") || !esperar("\\B3") ||
        !paso("a_niega_todo_tras_cierre", "\\COMP.TMP", S12N_SI_EXISTE_ABRE,
              S12N_NIEGA_TODO | S12N_LECTURA_ESCRITURA, OS_OK, S12N_EXISTIA, &h) ||
        !cerrar("a_cerrar_final", h))
        return;
    /* D-256 (4). */
    if (!senal("\\MEDA.TMP"))
        return;
    serie("solo");
    if (!senal("\\A4") || !esperar("\\B4"))
        return;
    serie("con_b");
    if (senal("\\A5"))
        esperar_fin_b();
}

#else

static void papel(void)
{
    os_handle_t h = os_handle(0), vivo = os_handle(0);
    uint64_t vueltas = 0;
    uint32_t accion;
    int r;

    /* Kept open until the end of B (esperar_fin_b of A). */
    if (abrir("\\VIVO.TMP", S12N_CREA_O_ABRE, S12N_NIEGA_NADA | S12N_LECTURA, &vivo, &accion) != OS_OK) {
        falla("vivo", 0);
        return;
    }
    if (!esperar("\\A1") ||
        !paso("b_niega_nada", "\\COMP.TMP", S12N_SI_EXISTE_ABRE, S12N_NIEGA_NADA | S12N_LECTURA, OS_BUSY, 0, &h) ||
        !senal("\\B1") || !esperar("\\A2") ||
        !paso("b_tras_cierre", "\\COMP.TMP", S12N_SI_EXISTE_ABRE, S12N_NIEGA_NADA | S12N_LECTURA, OS_OK,
              S12N_EXISTIA, &h) ||
        !senal("\\B2") || !esperar("\\A3") || !cerrar("b_cerrar", h) || !senal("\\B3"))
        return;
    /* D-256 (4): opens and closes \MEDB.TMP without pause until A signals. */
    if (!esperar("\\A4") || !senal("\\MEDB.TMP") || !senal("\\B4"))
        return;
    for (;;) {
        if (abrir("\\MEDB.TMP", S12N_SI_EXISTE_ABRE, S12N_NIEGA_NADA | S12N_LECTURA, &h, &accion) != OS_OK ||
            gen_objects_close(h) != OS_OK) {
            falla("b_carga", vueltas);
            return;
        }
        vueltas++;
        r = existe("\\A5");
        if (r < 0)
            return;
        if (r == 1)
            break;
    }
    kal42_puts("S12N med carga vueltas=");
    kal42_put_dec(vueltas);
    kal42_puts("\n");
}

#endif

int main(void)
{
    papel();
    kal42_puts(fallo ? "S12N nativo FALLA fin 0\n" : "S12N nativo fin OK\n");
    *(volatile uint32_t *)S12N_DIR_FALLO = 0;   /* ends the process: the fault s12ntest waits for */
    return 0;
}
