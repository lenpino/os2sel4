/*
 * Native client of H10b (Spec H10, H10b; D-344, 7: «the native client covers
 * subdirectories and enumeration in A and B»; D-101). It works with neutral
 * paths, without the facade, over the disk of scripts/h10b.py (the template
 * with \H10R1 and the directories of the probes of R1), through files.list,
 * objects.open, io.write, io.read and objects.close. One boot; one line per
 * datum on COM2, with neutral statuses (os_status_name):
 *   H10BN e dir="<path>" i=<n> name="<name>" attr=0x<8 hex> size=<n>
 *   H10BN lista dir="<path>" st=<st> n=<entries>
 *   H10BN simultaneas dir="<path>" n1=<n> n2=<n> iguales=<0|1>
 *   H10BN durante dir="<path>" create=<st> antes=<n> despues=<n> visto=<0|1>
 *   H10BN escribe name="<path>" open=<st> write=<st|-> written=<n> close=<st|->
 *   H10BN lee name="<path>" open=<st> read=<st|-> size=<n> distintos=<n> close=<st|->
 *   H10BN abre name="<path>" open=<st>
 * The first line is «H10BN inicio», the last «H10BN fin lineas=<n>».
 * scripts/h10bn.py checks the lines against the image (test/h10bn/README.md).
 * At the end the client faults at H9CN_DIR_FALLO, which the personality
 * waits for (test/h9cn/h9cnper.c, built with the names of h10bn).
 */

#include <sel4/sel4.h>

#include "gen_cspace.h"
#include "gen_files_client.h"
#include "gen_files_const.h"
#include "gen_io_client.h"
#include "gen_objects_client.h"
#include "gen_objref_const.h"
#include "gen_vm_client.h"
#include "h9cn.h"
#include "kal42_boot.h"
#include "objclient.h"
#include "os2name.h"

#define NADA 0xEEEEEEEEu
#define NUEVO_LEN 3000u
#define MAX_ENTRADAS 32u
/* fsOpenMode of DosOpen, OPEN_SHARE_DENYNONE with read-write or read-only
 * access (row «DosOpen, fsOpenMode»), translated by os2name_modo to the
 * neutral mode of objref.open, as test/h9cn/h9cnc.c. */
#define MODO_RW 0x42u
#define MODO_R 0x40u

static const char mayusculas[] = "0123456789ABCDEF";
static uint32_t lineas;
static unsigned char datos[4096];

struct entrada {
    char nombre[256];
    uint32_t largo;
};

static struct entrada primera[MAX_ENTRADAS];
static struct entrada segunda[MAX_ENTRADAS];

/* --- Output ------------------------------------------------------------------------ */

static uint32_t largo_de(const char *s)
{
    uint32_t n = 0;

    while (s[n])
        n++;
    return n;
}

static void poner_cadena(const char *campo, const char *s, uint32_t n)
{
    char t[5];
    uint32_t i;

    kal42_puts(" ");
    kal42_puts(campo);
    kal42_puts("=\"");
    for (i = 0; i < n; i++) {
        unsigned char c = (unsigned char)s[i];

        if (c >= 0x20 && c < 0x7F && c != '"' && c != '\\') {
            t[0] = (char)c;
            t[1] = 0;
        } else {
            t[0] = '\\';
            t[1] = 'x';
            t[2] = mayusculas[c >> 4];
            t[3] = mayusculas[c & 0xFu];
            t[4] = 0;
        }
        kal42_puts(t);
    }
    kal42_puts("\"");
}

static void poner_num(const char *campo, uint32_t v)
{
    kal42_puts(" ");
    kal42_puts(campo);
    kal42_puts("=");
    kal42_put_dec(v);
}

static void poner_hex(const char *campo, uint32_t v)
{
    char t[11];
    int n;

    t[0] = '0';
    t[1] = 'x';
    for (n = 0; n < 8; n++)
        t[2 + n] = mayusculas[(v >> ((7 - n) * 4)) & 0xFu];
    t[10] = 0;
    kal42_puts(" ");
    kal42_puts(campo);
    kal42_puts("=");
    kal42_puts(t);
}

static void poner_estado(const char *campo, int hecha, enum os_status st)
{
    kal42_puts(" ");
    kal42_puts(campo);
    kal42_puts("=");
    kal42_puts(hecha ? os_status_name(st) : "-");
}

static void inicio(const char *clase)
{
    kal42_puts("H10BN ");
    kal42_puts(clase);
}

static void fin_linea(void)
{
    kal42_puts("\n");
    lineas++;
}

/* --- Enumeration ------------------------------------------------------------------- */

/* One entry of dir from *cursor: OS_OK with *end 1 when there are no more. */
static enum os_status siguiente(const char *dir, uint32_t *cursor, struct entrada *e, uint32_t *attr,
                                uint64_t *size, uint32_t *end)
{
    uint32_t next = 0, valid = 0;
    uint64_t asignado = 0, written = 0;
    enum os_status st;

    e->largo = 0;
    st = gen_files_list(GEN_SERVER_FILES, os_procid(0), 0, *cursor, dir, largo_de(dir), &next, end, attr, size, &asignado, &valid,
                        &written, e->nombre, sizeof e->nombre - 1, &e->largo);
    if (st == OS_OK)
        *cursor = next;
    /* The line keeps the values of the FAT entry, which the check compares with the image (Spec SG, R2). */
    *attr = (*attr & ~GEN_FILES_ATTR_ARCHIVE) | (*attr & GEN_FILES_ATTR_ARCHIVE ? 0x20u : 0);
    return st;
}

/* Lists dir whole, one line per entry and one for the result; the names in t, their number. */
static uint32_t listar(const char *dir, struct entrada *t)
{
    uint32_t cursor = 0, n = 0, end = 0, attr = 0;
    uint64_t size = 0;
    struct entrada e;
    enum os_status st;

    while ((st = siguiente(dir, &cursor, &e, &attr, &size, &end)) == OS_OK && !end) {
        inicio("e");
        poner_cadena("dir", dir, largo_de(dir));
        poner_num("i", n);
        poner_cadena("name", e.nombre, e.largo);
        poner_hex("attr", attr);
        poner_num("size", (uint32_t)size);
        fin_linea();
        if (t && n < MAX_ENTRADAS)
            t[n] = e;
        n++;
    }
    inicio("lista");
    poner_cadena("dir", dir, largo_de(dir));
    poner_estado("st", 1, st);
    poner_num("n", n);
    fin_linea();
    return n;
}

static int mismo_nombre(const struct entrada *a, const struct entrada *b)
{
    uint32_t i;

    if (a->largo != b->largo)
        return 0;
    for (i = 0; i < a->largo; i++)
        if (a->nombre[i] != b->nombre[i])
            return 0;
    return 1;
}

/* Two cursors over dir, interleaved: both see the whole directory, in the same order. */
static void simultaneas(const char *dir)
{
    uint32_t c1 = 0, c2 = 0, n1 = 0, n2 = 0, e1 = 0, e2 = 0, attr, iguales = 1;
    uint64_t size;
    struct entrada e;

    while (!e1 || !e2) {
        if (!e1) {
            if (siguiente(dir, &c1, &e, &attr, &size, &e1) != OS_OK)
                e1 = 1, iguales = 0;
            else if (!e1 && n1 < MAX_ENTRADAS)
                primera[n1++] = e;
        }
        if (!e2) {
            if (siguiente(dir, &c2, &e, &attr, &size, &e2) != OS_OK)
                e2 = 1, iguales = 0;
            else if (!e2 && n2 < MAX_ENTRADAS)
                segunda[n2++] = e;
        }
    }
    if (n1 != n2)
        iguales = 0;
    for (uint32_t i = 0; iguales && i < n1; i++)
        iguales = mismo_nombre(&primera[i], &segunda[i]);
    inicio("simultaneas");
    poner_cadena("dir", dir, largo_de(dir));
    poner_num("n1", n1);
    poner_num("n2", n2);
    poner_num("iguales", iguales);
    fin_linea();
}

/* --- Files --------------------------------------------------------------------------- */

static unsigned char patron(uint32_t i)
{
    return (unsigned char)('A' + (i * 7u) % 26u);
}

static enum os_status abrir(const char *ruta, uint32_t disp, uint32_t modo, os_handle_t *h)
{
    uint32_t accion = NADA;

    *h = os_handle(0);
    return gen_objects_open(GEN_SERVER_FILES, disp, os2name_modo(modo), os_size(0), 0, 0, ruta, largo_de(ruta), h,
                            &accion);
}

static void abre(const char *ruta, uint32_t disp, uint32_t modo)
{
    os_handle_t h;
    enum os_status st = abrir(ruta, disp, modo, &h);

    if (st == OS_OK)
        gen_objects_close(h);
    inicio("abre");
    poner_cadena("name", ruta, largo_de(ruta));
    poner_estado("open", 1, st);
    fin_linea();
}

static enum os_status crear(const char *ruta, uint32_t n)
{
    os_handle_t h;
    os_size_t hecho = os_size(0);
    enum os_status st = abrir(ruta, GEN_OBJREF_OPEN_CREATE, MODO_RW, &h), st_w = OS_OK, st_c = OS_OK;
    uint32_t i;

    for (i = 0; i < n && i < sizeof datos; i++)
        datos[i] = patron(i);
    if (st == OS_OK) {
        st_w = gen_io_write(os_handle_index(h), datos, n, &hecho);
        st_c = gen_objects_close(h);
    }
    inicio("escribe");
    poner_cadena("name", ruta, largo_de(ruta));
    poner_estado("open", 1, st);
    poner_estado("write", st == OS_OK, st_w);
    poner_num("written", (uint32_t)os_size_v(hecho));
    poner_estado("close", st == OS_OK, st_c);
    fin_linea();
    return st;
}

static void lee(const char *ruta)
{
    uint8_t *buf = (uint8_t *)H9CN_BUF;
    os_handle_t h;
    uint32_t total = 0, distintos = 0, i;
    enum os_status st = abrir(ruta, GEN_OBJREF_OPEN_EXISTING, MODO_R, &h), st_r = OS_OK, st_c = OS_OK;

    if (st == OS_OK) {
        for (;;) {
            os_size_t n = os_size(0);

            st_r = gen_io_read(os_handle_index(h), buf, 1024, &n);
            if (st_r != OS_OK || os_size_v(n) == 0)
                break;
            for (i = 0; i < (uint32_t)os_size_v(n); i++)
                distintos += buf[i] != patron(total + i);
            total += (uint32_t)os_size_v(n);
            if (total >= H9CN_BUF_TAM)
                break;
        }
        st_c = gen_objects_close(h);
    }
    inicio("lee");
    poner_cadena("name", ruta, largo_de(ruta));
    poner_estado("open", 1, st);
    poner_estado("read", st == OS_OK, st_r);
    poner_num("size", total);
    poner_num("distintos", distintos);
    poner_estado("close", st == OS_OK, st_c);
    fin_linea();
}

/* A directory changed during a search: two entries read, a file created, the rest read. Documented, not decided. */
static void durante(const char *dir, const char *ruta, const char *nombre)
{
    uint32_t cursor = 0, antes = 0, despues = 0, end = 0, attr, visto = 0;
    uint64_t size;
    struct entrada e, buscado;
    enum os_status st;

    buscado.largo = largo_de(nombre);
    for (uint32_t i = 0; i <= buscado.largo; i++)
        buscado.nombre[i] = nombre[i];
    while (antes < 2 && siguiente(dir, &cursor, &e, &attr, &size, &end) == OS_OK && !end)
        antes++;
    st = crear(ruta, 10);
    while (!end && siguiente(dir, &cursor, &e, &attr, &size, &end) == OS_OK && !end) {
        despues++;
        visto |= mismo_nombre(&e, &buscado);
    }
    inicio("durante");
    poner_cadena("dir", dir, largo_de(dir));
    poner_estado("create", 1, st);
    poner_num("antes", antes);
    poner_num("despues", despues);
    poner_num("visto", visto);
    fin_linea();
}

static struct objclient_ent rutas[GEN_MAX_HANDLES];

int main(void)
{
    static const char *const dirs[] = { "/disk", "/disk/H10R1", "/disk/H10R1/A", "/disk/H10R1/A/SUB",
                                        "/disk/H10C", "/disk/H10C/SUB" };
    static const char *const no_dirs[] = { "/disk/H10R1/H10KID.EXE", "/disk/NOHAY", "/disk/H10R1/NOHAY/SUB" };
    os_vaddr_t base = os_vaddr(0);
    enum os_status st;
    uint32_t k;

    objclient_init(rutas, GEN_MAX_HANDLES, gen_objects_query);
    st = gen_vm_reserve(os_vaddr(H9CN_BUF), os_size(H9CN_BUF_TAM), os_size(0x1000), H9CN_PROT_RW,
                        H9CN_EXACT | H9CN_COMMIT, &base);
    if (st != OS_OK) {
        kal42_puts("H10BN FALLA vm.reserve ");
        kal42_put_hex(st);
        kal42_puts("\n");
    } else {
        kal42_puts("H10BN inicio\n");
        lineas = 1;
        for (k = 0; k < sizeof dirs / sizeof dirs[0]; k++)
            listar(dirs[k], 0);
        for (k = 0; k < sizeof no_dirs / sizeof no_dirs[0]; k++)
            listar(no_dirs[k], 0);
        simultaneas("/disk/H10R1");
        crear("/disk/H10C/SUB/NATIVO.TXT", NUEVO_LEN);
        lee("/disk/H10C/SUB/NATIVO.TXT");
        crear("/disk/H10C/NOHAY/X.TXT", 10);
        abre("/disk/H10C/SUB", GEN_OBJREF_OPEN_EXISTING, MODO_R);
        abre("/disk/H10R1/H10KID.EXE/X", GEN_OBJREF_OPEN_EXISTING, MODO_R);
        listar("/disk/H10C/SUB", 0);
        durante("/disk/H10R1", "/disk/H10R1/DURANTE.TXT", "DURANTE.TXT");
        listar("/disk/H10R1", 0);
        kal42_puts("H10BN fin lineas=");
        kal42_put_dec(lineas + 1);
        kal42_puts("\n");
    }
    *(volatile uint32_t *)H9CN_DIR_FALLO = 0;   /* ends the client: the fault the personality waits for */
    return 0;
}
