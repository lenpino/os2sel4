/*
 * Native client of the H9b manifest (Spec H9, «H9b», «Model», 5, and «Probe
 * and manifest»; D-101, D-332, 1). The same cases as H9BOS2.EXE
 * (test/h9b/h9bos2.c), with the same paths, read sizes and identifiers, but
 * through objects.open, io.read and objects.close, without the facade. The
 * path that files receives is the canonical one of lib/os2name, as the
 * facade gives it; the open parameters are those of H9BOS2.EXE translated as
 * the map does (fsOpenFlags 0x01 -> OPEN_EXISTING; fsOpenMode by
 * os2name_modo). A path that lib/os2name refuses (case 6, a letter without a
 * volume) is not sent: its line carries the reason of os2name.
 *
 * One line per case on COM2:
 *   H9BN <id> name="<path>" chunk=<n> open=<status> action=0x<8 hex> read=<status|-> reads=<n>
 *        close=<status|-> size=<n> sha256=<hex>
 * The statuses are the neutral names (os_status_name), or «os2name:<reason>».
 * The first line is «H9BN inicio casos=123456» and the last «H9BN fin
 * lineas=<n>». The host contrasts it with the OS/2 manifest after the map
 * (scripts/h9b_contrastar.py). At the end the client faults at H9BN_DIR_FALLO,
 * which h9bnper waits for.
 */

#include <sel4/sel4.h>

#include "gen_cspace.h"
#include "gen_io_client.h"
#include "gen_objects_client.h"
#include "gen_objref_const.h"
#include "gen_vm_client.h"
#include "h9bn.h"
#include "h9bsha.h"
#include "kal42_boot.h"
#include "objclient.h"
#include "os2name.h"

#define NADA 0xEEEEEEEEu
#define LIMITE_LECTURA 0x100000u /* 1 MB, as H9BOS2.EXE */
#define OPEN_FLAGS_FAIL_ON_ERROR 0x2000u
#define OPEN_SHARE_DENYNONE 0x40u
#define OPEN_ACCESS_READONLY 0x00u
#define OPEN_ACCESS_WRITEONLY 0x01u

static const char digitos[] = "0123456789abcdef";
static const char mayusculas[] = "0123456789ABCDEF";
static uint32_t lineas;

static void poner_hex8(uint32_t v)
{
    char t[11];
    int n;

    t[0] = '0';
    t[1] = 'x';
    for (n = 0; n < 8; n++)
        t[2 + n] = mayusculas[(v >> ((7 - n) * 4)) & 0xFu];
    t[10] = 0;
    kal42_puts(t);
}

/* The path as H9BOS2.EXE prints it: printable ASCII as is, '"', '\' and the rest as \xHH. */
static void poner_ruta(const char *s)
{
    char t[5];

    kal42_puts("\"");
    for (; *s; s++) {
        unsigned char c = (unsigned char)*s;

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

static void poner_estado(const char *campo, int hecha, enum os_status st)
{
    kal42_puts(" ");
    kal42_puts(campo);
    kal42_puts("=");
    kal42_puts(hecha ? os_status_name(st) : "-");
}

static const char *motivo(enum os2name_motivo m)
{
    switch (m) {
    case OS2NAME_VACIO: return "VACIO";
    case OS2NAME_UNIDAD: return "UNIDAD";
    case OS2NAME_RUTA: return "RUTA";
    case OS2NAME_COMODIN: return "COMODIN";
    case OS2NAME_CARACTER: return "CARACTER";
    case OS2NAME_LARGO: return "LARGO";
    case OS2NAME_DIRECTORIO: return "DIRECTORIO";
    default: return "?";
    }
}

/*
 * One case: open ruta with the access of H9BOS2.EXE, read it whole in pieces
 * of trozo bytes (none if trozo is 0), close it, and write the line.
 */
static void caso(const char *id, const char *ruta, uint32_t acceso, uint32_t trozo)
{
    uint8_t *buf = (uint8_t *)H9BN_BUF;
    char canon[OS2NAME_CANON_MAX];
    uint32_t largo = 0, accion = NADA, lecturas = 0, total = 0, n_ruta = 0, i;
    enum os2name_motivo m;
    enum os_status st_open = OS_OK, st_read = OS_OK, st_close = OS_OK;
    int leida = 0, cerrada = 0;
    os_handle_t h = os_handle(0);
    h9b_sha256 sha;
    unsigned char resumen[32];
    char hexa[65];

    h9b_sha256_ini(&sha);
    while (ruta[n_ruta])
        n_ruta++;
    m = os2name_canonico(ruta, n_ruta, canon, &largo);
    if (m == OS2NAME_OK) {
        st_open = gen_objects_open(GEN_SERVER_FILES, GEN_OBJREF_OPEN_EXISTING,
                                   os2name_modo(OPEN_FLAGS_FAIL_ON_ERROR | OPEN_SHARE_DENYNONE | acceso),
                                   os_size(0), 0, 0, canon, largo, &h, &accion);
        if (st_open == OS_OK) {
            while (trozo != 0) {
                os_size_t n = os_size(0);

                leida = 1;
                st_read = gen_io_read(os_handle_index(h), buf, trozo, &n);
                lecturas++;
                if (st_read != OS_OK || os_size_v(n) == 0)
                    break;
                h9b_sha256_agregar(&sha, buf, (uint32_t)os_size_v(n));
                total += (uint32_t)os_size_v(n);
                if (total >= LIMITE_LECTURA)
                    break;
            }
            cerrada = 1;
            st_close = gen_objects_close(h);
        }
    }
    h9b_sha256_fin(&sha, resumen);
    for (i = 0; i < 32; i++) {
        hexa[2 * i] = digitos[resumen[i] >> 4];
        hexa[2 * i + 1] = digitos[resumen[i] & 0xFu];
    }
    hexa[64] = 0;

    kal42_puts("H9BN ");
    kal42_puts(id);
    kal42_puts(" name=");
    poner_ruta(ruta);
    kal42_puts(" chunk=");
    kal42_put_dec(trozo);
    if (m != OS2NAME_OK) {
        kal42_puts(" open=os2name:");
        kal42_puts(motivo(m));
    } else {
        poner_estado("open", 1, st_open);
    }
    kal42_puts(" action=");
    poner_hex8(accion);
    poner_estado("read", leida, st_read);
    kal42_puts(" reads=");
    kal42_put_dec(lecturas);
    poner_estado("close", cerrada, st_close);
    kal42_puts(" size=");
    kal42_put_dec(total);
    if (total >= LIMITE_LECTURA)
        kal42_puts(" limit=1");
    kal42_puts(" sha256=");
    kal42_puts(hexa);
    kal42_puts("\n");
    lineas++;
}

static void caso1(void)
{
    static const char *const archivos[] = { "E:\\H9A.TXT", "E:\\VARIOS.TXT", "E:\\NOMBRE-L.TXT" };
    static const char *const ids[] = { "1.h9a", "1.varios", "1.nombre_l" };
    static const uint32_t trozos[] = { 512, 2047, 2048, 2049, 4097, 65536 };
    char id[24];
    uint32_t a, t;

    for (a = 0; a < 3; a++) {
        for (t = 0; t < sizeof trozos / sizeof trozos[0]; t++) {
            const char *s = ids[a];
            char *d = id, n[8];
            int k = 0;
            uint32_t v = trozos[t];

            while (*s)
                *d++ = *s++;
            *d++ = '.';
            do {
                n[k++] = (char)('0' + v % 10);
                v /= 10;
            } while (v);
            while (k)
                *d++ = n[--k];
            *d = 0;
            caso(id, archivos[a], OPEN_ACCESS_READONLY, trozos[t]);
        }
    }
}

static struct objclient_ent rutas[GEN_MAX_HANDLES];

int main(void)
{
    os_vaddr_t base = os_vaddr(0);
    enum os_status st;

    objclient_init(rutas, GEN_MAX_HANDLES, gen_objects_query);
    st = gen_vm_reserve(os_vaddr(H9BN_BUF), os_size(H9BN_BUF_TAM), os_size(0x1000), H9BN_PROT_RW,
                        H9BN_EXACT | H9BN_COMMIT, &base);
    if (st != OS_OK) {
        kal42_puts("H9BN FALLA vm.reserve ");
        kal42_put_hex(st);
        kal42_puts("\n");
    } else {
        kal42_puts("H9BN inicio casos=123456\n");
        lineas = 1;
        caso1();
        caso("2.minusculas", "E:\\h9a.txt", OPEN_ACCESS_READONLY, 512);
        caso("3.nombre_largo", "E:\\NOMBRE-LARGO-H9A.TXT", OPEN_ACCESS_READONLY, 512);
        caso("3.falta", "E:\\FALTA.TXT", OPEN_ACCESS_READONLY, 512);
        caso("4.ea_data_sf", "E:\\EA DATA. SF", OPEN_ACCESS_READONLY, 512);
        caso("5.escritura", "E:\\H9A.TXT", OPEN_ACCESS_WRITEONLY, 0);
        caso("6.sin_volumen", "F:\\H9A.TXT", OPEN_ACCESS_READONLY, 512);
        kal42_puts("H9BN fin lineas=");
        kal42_put_dec(lineas + 1);
        kal42_puts("\n");
    }
    *(volatile uint32_t *)H9BN_DIR_FALLO = 0;   /* ends the client: the fault h9bnper waits for */
    return 0;
}
