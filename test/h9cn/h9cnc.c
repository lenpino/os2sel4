/*
 * Native client of the H9c manifest (Spec H9, «H9c», R3; D-101, D-333, 4).
 * The cases a to f and v of H9COS2.EXE (test/h9c/h9cos2.c), with the same
 * paths, pieces, content and identifiers, through objects.open, io.write,
 * io.seek, io.flush, io.read and objects.close, without the facade. The
 * path that files receives is the canonical one of lib/os2name, and the open
 * parameters are those of H9COS2.EXE translated as the map of DosOpen does
 * (api/doscalls.toml: fsOpenFlags 0x01 -> OPEN_EXISTING, 0x02 ->
 * OPEN_REPLACE, 0x10 -> OPEN_CREATE, 0x11 -> OPEN_CREATE | OPEN_EXISTING;
 * fsOpenMode by os2name_modo). A path that lib/os2name refuses is not sent:
 * its line carries the reason.
 *
 * Two boots over the same disk: if /disk/H9CA.TXT exists, the client runs
 * case v only (the read-back, which writes nothing); otherwise cases a to f.
 * One line per case on COM2, as the two kinds of H9COS2.EXE, with neutral
 * statuses (os_status_name) instead of APIRETs:
 *   H9CN <id> name="<path>" open=<st> action=0x<8 hex> cbfile=<n> writes=<n> write=<st|-> written=<n>
 *        short=<n> seeks=<n> seek=<st|-> pos=<n|-> reset=<st|-> close=<st|-> expected=<n> sha256=<hex>
 *   H9CN <id> name="<path>" chunk=<n> open=<st> action=0x<8 hex> read=<st|-> reads=<n> close=<st|->
 *        size=<n> zeros=<n> sha256=<hex>
 * The first line is «H9CN inicio casos=<abcdef|v>» and the last «H9CN fin
 * lineas=<n>». scripts/h9c.py contrasts it with the OS/2 manifest after the
 * map. At the end the client faults at H9CN_DIR_FALLO, which h9cnper waits for.
 */

#include <sel4/sel4.h>

#include "gen_cspace.h"
#include "gen_io_client.h"
#include "gen_objects_client.h"
#include "gen_objref_const.h"
#include "gen_vm_client.h"
#include "h9bsha.h"
#include "h9cn.h"
#include "kal42_boot.h"
#include "objclient.h"
#include "os2name.h"

#define NADA 0xEEEEEEEEu
#define TAM_MODELO 16384u
#define LIMITE_LECTURA 0x100000u /* 1 MB, as H9COS2.EXE */

/* The fsOpenFlags and fsOpenMode of H9COS2.EXE (rows «DosOpen, fsOpenFlags» and «DosOpen, fsOpenMode»). */
#define OPEN_FLAGS_FAIL_ON_ERROR 0x2000u
#define OPEN_SHARE_DENYNONE 0x40u
#define OPEN_ACCESS_READONLY 0x00u
#define OPEN_ACCESS_READWRITE 0x02u
#define MODO_RW (OPEN_FLAGS_FAIL_ON_ERROR | OPEN_SHARE_DENYNONE | OPEN_ACCESS_READWRITE)
#define MODO_R (OPEN_FLAGS_FAIL_ON_ERROR | OPEN_SHARE_DENYNONE | OPEN_ACCESS_READONLY)
/* The dispositions after the map: CREATE_IF_NEW | FAIL_IF_EXISTS (0x10),
 * REPLACE_IF_EXISTS | FAIL_IF_NEW (0x02), OPEN_IF_EXISTS | FAIL_IF_NEW (0x01)
 * and CREATE_IF_NEW | OPEN_IF_EXISTS (0x11). */
#define CREAR GEN_OBJREF_OPEN_CREATE
#define REEMPLAZAR GEN_OBJREF_OPEN_REPLACE
#define ABRIR GEN_OBJREF_OPEN_EXISTING
#define CREAR_O_ABRIR (GEN_OBJREF_OPEN_CREATE | GEN_OBJREF_OPEN_EXISTING)
/* DosSetFilePtr: FILE_BEGIN, FILE_CURRENT, FILE_END -> whence 0, 1, 2. */
#define DESDE_INICIO 0u
#define DESDE_FIN 2u

static const char digitos[] = "0123456789abcdef";
static const char mayusculas[] = "0123456789ABCDEF";
static unsigned char modelo[TAM_MODELO];
static unsigned char fuente[TAM_MODELO];
static uint32_t lineas;

/* --- Output ------------------------------------------------------------------------ */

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

static void poner_num(const char *campo, uint32_t v)
{
    kal42_puts(" ");
    kal42_puts(campo);
    kal42_puts("=");
    kal42_put_dec(v);
}

static void poner_estado(const char *campo, int hecha, enum os_status st)
{
    kal42_puts(" ");
    kal42_puts(campo);
    kal42_puts("=");
    kal42_puts(hecha ? os_status_name(st) : "-");
}

static void poner_sha(const unsigned char resumen[32])
{
    char hexa[65];
    int i;

    for (i = 0; i < 32; i++) {
        hexa[2 * i] = digitos[resumen[i] >> 4];
        hexa[2 * i + 1] = digitos[resumen[i] & 0xFu];
    }
    hexa[64] = 0;
    kal42_puts(" sha256=");
    kal42_puts(hexa);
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

/* « open=<st>» or « open=os2name:<reason>». */
static void poner_open(enum os2name_motivo m, enum os_status st)
{
    if (m != OS2NAME_OK) {
        kal42_puts(" open=os2name:");
        kal42_puts(motivo(m));
    } else {
        poner_estado("open", 1, st);
    }
}

/* --- Open ------------------------------------------------------------------------------ */

/* objects.open of ruta, as DosOpen with fsOpenMode modo, the disposition disp and cbFile cb. */
static enum os_status abrir(const char *ruta, uint32_t disp, uint32_t modo, uint32_t cb, enum os2name_motivo *m,
                            os_handle_t *h, uint32_t *accion)
{
    char canon[OS2NAME_CANON_MAX];
    uint32_t largo = 0, n = 0;

    while (ruta[n])
        n++;
    *h = os_handle(0);
    *m = os2name_canonico(ruta, n, canon, &largo);
    if (*m != OS2NAME_OK)
        return OS_OK;
    return gen_objects_open(GEN_SERVER_FILES, disp, os2name_modo(modo), os_size(cb), 0, 0, canon, largo, h, accion);
}

/* --- Reading a file whole (the second kind of line) ---------------------------------- */

static void leer(const char *id, const char *ruta, uint32_t trozo)
{
    uint8_t *buf = (uint8_t *)H9CN_BUF;
    uint32_t accion = NADA, lecturas = 0, total = 0, ceros = 0, i;
    enum os2name_motivo m;
    enum os_status st_open, st_read = OS_OK, st_close = OS_OK;
    int leida = 0, cerrada = 0;
    os_handle_t h;
    h9b_sha256 sha;
    unsigned char resumen[32];

    h9b_sha256_ini(&sha);
    st_open = abrir(ruta, ABRIR, MODO_R, 0, &m, &h, &accion);
    if (m == OS2NAME_OK && st_open == OS_OK) {
        for (;;) {
            os_size_t n = os_size(0);

            leida = 1;
            st_read = gen_io_read(os_handle_index(h), buf, trozo, &n);
            lecturas++;
            if (st_read != OS_OK || os_size_v(n) == 0)
                break;
            for (i = 0; i < (uint32_t)os_size_v(n); i++)
                if (buf[i] == 0)
                    ceros++;
            h9b_sha256_agregar(&sha, buf, (uint32_t)os_size_v(n));
            total += (uint32_t)os_size_v(n);
            if (total >= LIMITE_LECTURA)
                break;
        }
        cerrada = 1;
        st_close = gen_objects_close(h);
    }
    h9b_sha256_fin(&sha, resumen);

    kal42_puts("H9CN ");
    kal42_puts(id);
    kal42_puts(" name=");
    poner_ruta(ruta);
    poner_num("chunk", trozo);
    poner_open(m, st_open);
    kal42_puts(" action=");
    poner_hex8(accion);
    poner_estado("read", leida, st_read);
    poner_num("reads", lecturas);
    poner_estado("close", cerrada, st_close);
    poner_num("size", total);
    if (total >= LIMITE_LECTURA)
        kal42_puts(" limit=1");
    poner_num("zeros", ceros);
    poner_sha(resumen);
    kal42_puts("\n");
    lineas++;
}

/* --- Writing: one open, a sequence of operations, one line (as h9cos2.c) -------------- */

static struct {
    os_handle_t h;
    enum os2name_motivo m;
    uint32_t accion, cb;
    enum os_status st_open, st_write, st_seek, st_reset, st_close;
    int hecho_write, hecho_seek, hecho_reset, hecho_close;
    uint32_t escrituras, escrito, cortas, busquedas, pos;
    uint32_t modelo_largo, modelo_pos;
} w;

static int w_abrir(const char *ruta, uint32_t disp, uint32_t cb)
{
    uint32_t i;

    w.accion = NADA;
    w.cb = cb;
    w.hecho_write = w.hecho_seek = w.hecho_reset = w.hecho_close = 0;
    w.st_write = w.st_seek = w.st_reset = w.st_close = OS_OK;
    w.escrituras = w.escrito = w.cortas = w.busquedas = 0;
    w.pos = 0;
    w.modelo_largo = cb <= TAM_MODELO ? cb : TAM_MODELO;
    w.modelo_pos = 0;
    for (i = 0; i < w.modelo_largo; i++)
        modelo[i] = 0;
    w.st_open = abrir(ruta, disp, MODO_RW, cb, &w.m, &w.h, &w.accion);
    return w.m == OS2NAME_OK && w.st_open == OS_OK;
}

static void w_escribir(uint32_t desde, uint32_t n)
{
    os_size_t hecho = os_size(0);
    uint32_t i;

    w.st_write = gen_io_write(os_handle_index(w.h), fuente + desde, n, &hecho);
    w.hecho_write = 1;
    w.escrituras++;
    w.escrito += (uint32_t)os_size_v(hecho);
    if (os_size_v(hecho) < n)
        w.cortas++;
    for (i = 0; i < n && w.modelo_pos < TAM_MODELO; i++)
        modelo[w.modelo_pos++] = fuente[desde + i];
    if (w.modelo_pos > w.modelo_largo)
        w.modelo_largo = w.modelo_pos;
}

static void w_buscar(int32_t ib, uint32_t whence)
{
    os_offset_t nueva = os_offset(0);

    w.st_seek = gen_io_seek(os_handle_index(w.h), os_offset(ib), whence, &nueva);
    w.hecho_seek = 1;
    w.busquedas++;
    w.pos = (uint32_t)os_offset_v(nueva);
    if (whence == DESDE_INICIO)
        w.modelo_pos = (uint32_t)ib;
    else
        w.modelo_pos = w.modelo_largo + (uint32_t)ib;
}

static void w_cerrar(void)
{
    w.st_close = gen_objects_close(w.h);
    w.hecho_close = 1;
}

static void w_linea(const char *id, const char *ruta)
{
    h9b_sha256 sha;
    unsigned char resumen[32];

    h9b_sha256_ini(&sha);
    h9b_sha256_agregar(&sha, modelo, w.modelo_largo);
    h9b_sha256_fin(&sha, resumen);

    kal42_puts("H9CN ");
    kal42_puts(id);
    kal42_puts(" name=");
    poner_ruta(ruta);
    poner_open(w.m, w.st_open);
    kal42_puts(" action=");
    poner_hex8(w.accion);
    poner_num("cbfile", w.cb);
    poner_num("writes", w.escrituras);
    poner_estado("write", w.hecho_write, w.st_write);
    poner_num("written", w.escrito);
    poner_num("short", w.cortas);
    poner_num("seeks", w.busquedas);
    poner_estado("seek", w.hecho_seek, w.st_seek);
    if (w.busquedas)
        poner_num("pos", w.pos);
    else
        kal42_puts(" pos=-");
    poner_estado("reset", w.hecho_reset, w.st_reset);
    poner_estado("close", w.hecho_close, w.st_close);
    poner_num("expected", w.modelo_largo);
    poner_sha(resumen);
    kal42_puts("\n");
    lineas++;
}

static void crear_simple(const char *id, const char *ruta, uint32_t disp, uint32_t n)
{
    if (w_abrir(ruta, disp, 0)) {
        if (n)
            w_escribir(0, n);
        w_cerrar();
    }
    w_linea(id, ruta);
}

static void llenar(unsigned char base)
{
    uint32_t i;

    for (i = 0; i < TAM_MODELO; i++)
        fuente[i] = (unsigned char)(i % 64 == 63 ? '\n' : base + i % 26);
}

/* --- Cases, as h9cos2.c ------------------------------------------------------------------ */

static void caso_a(void)
{
    static const uint32_t trozos[] = { 1, 511, 512, 2047, 2048, 2049, 4097 };
    static const char ruta[] = "E:\\H9CA.TXT";
    uint32_t t, desde = 0;

    llenar('A');
    if (w_abrir(ruta, CREAR, 0)) {
        for (t = 0; t < sizeof trozos / sizeof trozos[0]; t++) {
            w_escribir(desde, trozos[t]);
            desde += trozos[t];
        }
        w_buscar(3000, DESDE_INICIO);
        llenar('a');
        w_escribir(3000, 1500);
        w_buscar(0, DESDE_FIN);
        w.st_reset = gen_io_flush(os_handle_index(w.h));
        w.hecho_reset = 1;
        w_cerrar();
    }
    w_linea("a.escritura", ruta);
    leer("a.lectura", ruta, 512);
}

static void caso_b(void)
{
    llenar('b');
    crear_simple("b.minusculas", "E:\\h9cb.txt", CREAR, 10);
    leer("b.lectura_minusculas", "E:\\h9cb.txt", 512);
    leer("b.lectura_mayusculas", "E:\\H9CB.TXT", 512);
}

static void caso_c(void)
{
    static const char ruta[] = "E:\\NOMBRE-LARGO-H9C.TXT";

    llenar('C');
    crear_simple("c.nombre_largo", ruta, CREAR, 20);
    if (w.m == OS2NAME_OK && w.st_open == OS_OK)
        leer("c.lectura", ruta, 512);
}

static void caso_d(void)
{
    static const char ruta[] = "E:\\H9CD.TXT";

    if (w_abrir(ruta, CREAR, 5000))
        w_cerrar();
    w_linea("d.cbfile", ruta);
    leer("d.lectura", ruta, 512);
}

static void caso_e(void)
{
    llenar('e');
    crear_simple("e.reemplazo_varios", "E:\\VARIOS.TXT", REEMPLAZAR, 100);
    leer("e.lectura_varios", "E:\\VARIOS.TXT", 512);
    llenar('n');
    crear_simple("e.reemplazo_nombre_l", "E:\\NOMBRE-L.TXT", REEMPLAZAR, 30);
    leer("e.lectura_nombre_l", "E:\\NOMBRE-L.TXT", 512);
}

static void caso_f(void)
{
    static const char *const rutas[] = { "E:\\A.B.TXT", "E:\\VACIA.", "E:\\.TXT", "E:\\ABCDEFG+H.TX",
                                         "E:\\NOMBRE+LARGO.TXT" };
    static const char *const buscar[] = { "f.dos_puntos.buscar", "f.ext_vacia.buscar", "f.base_vacia.buscar",
                                          "f.ilegal_12.buscar", "f.ilegal_16.buscar" };
    static const char *const crear[] = { "f.dos_puntos.crear", "f.ext_vacia.crear", "f.base_vacia.crear",
                                         "f.ilegal_12.crear", "f.ilegal_16.crear" };
    uint32_t k;

    for (k = 0; k < sizeof rutas / sizeof rutas[0]; k++) {
        leer(buscar[k], rutas[k], 512);
        crear_simple(crear[k], rutas[k], CREAR, 0);
    }
    leer("f.subdir.abrir", "E:\\H9CDIR", 512);
    crear_simple("f.subdir.crear", "E:\\H9CDIR", CREAR_O_ABRIR, 0);
}

static void caso_v(void)
{
    static const char *const rutas[] = {
        "E:\\H9CA.TXT", "E:\\h9cb.txt", "E:\\H9CB.TXT", "E:\\NOMBRE-LARGO-H9C.TXT", "E:\\H9CD.TXT",
        "E:\\VARIOS.TXT", "E:\\NOMBRE-L.TXT", "E:\\A.B.TXT", "E:\\VACIA.", "E:\\VACIA", "E:\\.TXT",
        "E:\\ABCDEFG+H.TX", "E:\\NOMBRE+LARGO.TXT", "E:\\H9CDIR", "E:\\H9A.TXT",
    };
    static const char *const ids[] = {
        "v.h9ca", "v.h9cb_minusculas", "v.h9cb_mayusculas", "v.nombre_largo", "v.h9cd",
        "v.varios", "v.nombre_l", "v.dos_puntos", "v.ext_vacia", "v.sin_punto", "v.base_vacia",
        "v.ilegal_12", "v.ilegal_16", "v.subdir", "v.h9a",
    };
    uint32_t k;

    for (k = 0; k < sizeof rutas / sizeof rutas[0]; k++)
        leer(ids[k], rutas[k], 512);
}

/* 1 if E:\H9CA.TXT exists: the second boot. */
static int segundo_arranque(void)
{
    enum os2name_motivo m;
    uint32_t accion = 0;
    os_handle_t h;
    enum os_status st = abrir("E:\\H9CA.TXT", ABRIR, MODO_R, 0, &m, &h, &accion);

    if (m != OS2NAME_OK || st != OS_OK)
        return 0;
    gen_objects_close(h);
    return 1;
}

static struct objclient_ent rutas[GEN_MAX_HANDLES];

int main(void)
{
    os_vaddr_t base = os_vaddr(0);
    enum os_status st;

    objclient_init(rutas, GEN_MAX_HANDLES, gen_objects_query);
    st = gen_vm_reserve(os_vaddr(H9CN_BUF), os_size(H9CN_BUF_TAM), os_size(0x1000), H9CN_PROT_RW,
                        H9CN_EXACT | H9CN_COMMIT, &base);
    if (st != OS_OK) {
        kal42_puts("H9CN FALLA vm.reserve ");
        kal42_put_hex(st);
        kal42_puts("\n");
    } else if (segundo_arranque()) {
        kal42_puts("H9CN inicio casos=v\n");
        lineas = 1;
        caso_v();
        kal42_puts("H9CN fin lineas=");
        kal42_put_dec(lineas + 1);
        kal42_puts("\n");
    } else {
        kal42_puts("H9CN inicio casos=abcdef\n");
        lineas = 1;
        caso_a();
        caso_b();
        caso_c();
        caso_d();
        caso_e();
        caso_f();
        kal42_puts("H9CN fin lineas=");
        kal42_put_dec(lineas + 1);
        kal42_puts("\n");
    }
    *(volatile uint32_t *)H9CN_DIR_FALLO = 0;   /* ends the client: the fault h9cnper waits for */
    return 0;
}
