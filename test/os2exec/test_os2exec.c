/*
 * Host tests of lib/os2exec/ (Spec S6b, «Pruebas», host tests 1 to 4): global
 * registry, invariance of the fixups between two instances, imports and
 * rejections of D-148 and D-150. Fake services of falso.c; fixtures of
 * test/os2exec/Makefile. Tests 5 to 7 are in test_arranque.c.
 */

#include <stdlib.h>
#include <string.h>

#include "falso.h"
#include "flags.h"
#include "gen_errors.h"
#include "os2exec.h"
#include "prueba.h"

int prueba_fallas;
int prueba_checks;

static struct os2exec x;
static struct os2exec_error err;

/* Fixtures of the bootfs: file of FIX_DIR and name in the bootfs. */
static const char *const bootfs[][2] = {
    { "PINV.EXE", "PINV.EXE" }, { "PNOMB.EXE", "pnomb.exe" }, { "PNORES.EXE", "PNORES.EXE" },
    { "PCONST.EXE", "PCONST.EXE" }, { "PNOORD.EXE", "PNOORD.EXE" }, { "PNOMOD.EXE", "PNOMOD.EXE" },
    { "PPRIV.EXE", "PPRIV.EXE" }, { "PPRIVN.EXE", "PPRIVN.EXE" }, { "PCIC.EXE", "PCIC.EXE" }, { "PFWD.EXE", "PFWD.EXE" },
    { "P16.EXE", "P16.EXE" }, { "PINI.EXE", "PINI.EXE" }, { "PNONAME.EXE", "PNONAME.EXE" },
    { "P16V.EXE", "P16V.EXE" }, { "P16O.EXE", "P16O.EXE" }, { "VIOCALLS.DLL", "VIOCALLS.DLL" },
    { "OTRA16.DLL", "OTRA16.DLL" },
    { "HELLO.EXE", "HELLO.EXE" },
    /* Case is ignored when looking modules up (D-149). */
    { "INV.DLL", "inv.dll" }, { "NOMB.DLL", "Nomb.Dll" }, { "CICA.DLL", "CICA.DLL" }, { "CICB.DLL", "CICB.DLL" },
    { "INI.DLL", "INI.DLL" }, { "FWD.DLL", "FWD.DLL" }, { "DOSCALLS.DLL", "DOSCALLS.DLL" },
    { "NLS.DLL", "NLS.DLL" },
};

static void preparar(void)
{
    unsigned i;

    falso_init();
    for (i = 0; i < sizeof bootfs / sizeof bootfs[0]; i++)
        falso_agregar_fixture(bootfs[i][0], bootfs[i][1]);
    os2exec_init(&x, &falso_ops);
    memset(&err, 0, sizeof err);
}

/* A process slot with its LDT region, as os2exec_proc_crear leaves it (Spec H6b, R3). */
static struct os2exec_proc *nuevo(uint64_t pid)
{
    struct os2exec_proc *p = os2exec_proc_nuevo(&x, os_procid(pid));

    if (p != 0)
        CHECK_EQ(os2exec_ldt_crear(&x, p, &err), OS_OK);
    return p;
}

static enum os_status cargar(struct os2exec_proc *p, const char *ruta)
{
    return os2exec_cargar(&x, p, ruta, strlen(ruta), &err);
}

/* Ends p as the termination sequence would (D-133). */
static void terminar(struct os2exec_proc *p)
{
    uint64_t pid = os_procid_v(p->proc);

    os2exec_descargar(&x, p);
    falso_destruir(pid);
}

static int indice(const char *ruta)
{
    uint32_t i;

    for (i = 0; i < x.nmod; i++) {
        if (strcmp(x.mod[i].ruta, ruta) == 0)
            return (int)i;
    }
    return -1;
}

static const struct os2exec_modulo *modulo(const char *ruta)
{
    int i = indice(ruta);

    return i < 0 ? NULL : &x.mod[i];
}

/* Address of an entry of a registered module (32-bit entry). */
static uint32_t entrada(const char *ruta, uint32_t ordinal)
{
    struct lx_entry e;
    int i = indice(ruta);

    if (i < 0 || lx_entry(&x.mod[i].lx, ordinal, &e) != LX_OK || e.type != LX_ENTRY_32)
        return 0;
    return os2exec_base_objeto(&x, (uint32_t)i, e.obj) + e.off;
}

/* Target of the «call Externa» of prog.asm (relative fixup, origin 08h) in p. */
static uint32_t destino_de_prog(const struct os2exec_proc *p)
{
    const uint8_t *c = falso_mem(os_procid_v(p->proc), 0x10000, 5);
    uint32_t rel;

    if (c == NULL || c[0] != 0xE8)
        return 0;
    memcpy(&rel, c + 1, 4);
    return 0x10000 + 5 + rel;
}

static int contiene_valor(const uint8_t *m, uint32_t tam, uint32_t valor)
{
    uint32_t i;

    for (i = 0; i + 4 <= tam; i++) {
        if (memcmp(m + i, &valor, 4) == 0)
            return 1;
    }
    return 0;
}

/* Test 1: same base for two loads, next hole downwards, reload without reuse. */
static void registro(void)
{
    struct os2exec_proc *a, *b;
    const struct os2exec_modulo *inv, *nomb, *dos;
    uint32_t base_inv, base_nomb, piso;

    preparar();
    a = nuevo(1);
    CHECK_EQ(cargar(a, "PINV.EXE"), OS_OK);
    inv = modulo("INV.DLL");
    dos = modulo("DOSCALLS.DLL");
    nomb = modulo("NOMB.DLL");
    CHECK(inv != NULL && dos != NULL && nomb != NULL);
    if (inv == NULL || dos == NULL || nomb == NULL)
        return;
    /* First hole from the top of the shared arena, in registration order. */
    CHECK_EQ(inv->base, ARENA_TOPE - inv->tam);
    CHECK_EQ(dos->base, inv->base - dos->tam);
    CHECK_EQ(nomb->base, dos->base - nomb->tam);
    CHECK_EQ(inv->tam % ARENA_GRANO, 0);
    CHECK_EQ(inv->delta, inv->base - 0x1E000000u);
    CHECK_EQ(x.global.piso, nomb->base);
    CHECK_EQ(modulo("PINV.EXE")->base, 0x10000);   /* the EXE keeps its link bases */
    CHECK_EQ(inv->instancias, 1);

    b = nuevo(2);
    CHECK_EQ(cargar(b, "PINV.EXE"), OS_OK);
    CHECK_EQ(modulo("INV.DLL")->base, inv->base);
    CHECK_EQ(inv->instancias, 2);
    CHECK_EQ(x.nmod, 4);

    /* A second module of another program gets the next hole downwards. */
    base_inv = inv->base;
    base_nomb = nomb->base;
    terminar(a);
    a = nuevo(3);
    CHECK_EQ(cargar(a, "PCIC.EXE"), OS_OK);
    CHECK_EQ(modulo("CICA.DLL")->base, base_nomb - modulo("CICA.DLL")->tam);
    terminar(a);
    terminar(b);
    CHECK_EQ(inv->instancias, 0);
    CHECK_EQ(modulo("CICA.DLL")->instancias, 0);

    /* With no instance left, a reload keeps the base and does not consume arena. */
    piso = x.global.piso;
    a = nuevo(4);
    CHECK_EQ(cargar(a, "PINV.EXE"), OS_OK);
    CHECK_EQ(modulo("INV.DLL")->base, base_inv);
    CHECK_EQ(modulo("NOMB.DLL")->base, base_nomb);
    CHECK_EQ(x.global.piso, piso);
    terminar(a);
}

/* Compares, page by page, every object of module ruta in the processes a and b. */
static int paginas_iguales(const char *ruta, uint64_t a, uint64_t b)
{
    int i = indice(ruta);
    struct lx_object o;
    uint32_t k, base;

    if (i < 0)
        return 0;
    for (k = 1; k <= lx_object_count(&x.mod[i].lx); k++) {
        uint32_t tam;
        const uint8_t *ma, *mb;

        lx_object(&x.mod[i].lx, k, &o);
        base = os2exec_base_objeto(&x, (uint32_t)i, k);
        tam = (o.vsize + 0xFFFu) & ~0xFFFu;
        ma = falso_mem(a, base, tam);
        mb = falso_mem(b, base, tam);
        if (ma == NULL || mb == NULL || memcmp(ma, mb, tam) != 0)
            return 0;
    }
    return 1;
}

/*
 * Test 2 (D-148): INV.DLL, with internal fixups, an import by ordinal and one
 * by name, loaded in two fake processes: identical pages, byte by byte.
 */
static void invariancia(void)
{
    struct os2exec_proc *a, *b;
    struct lx_object o;
    const struct os2exec_modulo *inv;
    const uint8_t *datos;
    uint32_t base_datos;

    preparar();
    a = nuevo(1);
    b = nuevo(2);
    CHECK_EQ(cargar(a, "PINV.EXE"), OS_OK);
    /* Process b allocates private memory first: its arena differs from a's. */
    CHECK_EQ(arena_reservar_en(&b->arena, 0x100000, 0x50000, 0, PAG_READ, ARENA_ORIGEN_ALLOC), 0);
    CHECK_EQ(cargar(b, "PINV.EXE"), OS_OK);
    inv = modulo("INV.DLL");
    CHECK(inv != NULL && inv->delta != 0);
    if (inv == NULL)
        return;
    CHECK(paginas_iguales("INV.DLL", 1, 2));
    CHECK(paginas_iguales("NOMB.DLL", 1, 2));
    CHECK(paginas_iguales("DOSCALLS.DLL", 1, 2));

    /* The fixups were applied with the global addresses. */
    lx_object(&inv->lx, 2, &o);
    base_datos = os2exec_base_objeto(&x, (uint32_t)indice("INV.DLL"), 2);
    datos = falso_mem(1, base_datos, o.vsize);
    CHECK(datos != NULL);
    if (datos == NULL)
        return;
    CHECK(contiene_valor(datos, o.vsize, entrada("NOMB.DLL", 1)));   /* tabla_f[0] = NombFun (by name) */
    CHECK(contiene_valor(datos, o.vsize, base_datos));              /* tabla_d[0] = &dato_a */
    CHECK(!contiene_valor(datos, o.vsize, o.base));                 /* nothing left at the link base */
    terminar(a);
    terminar(b);
}

/* Test 3: imports by ordinal, by name, absolute constant and failures. */
static void importaciones(void)
{
    struct os2exec_proc *p;

    /* By ordinal (INV.1) through the DLL chain. */
    preparar();
    p = nuevo(1);
    CHECK_EQ(cargar(p, "PINV.EXE"), OS_OK);
    CHECK_EQ(destino_de_prog(p), entrada("INV.DLL", 1));
    terminar(p);

    /* By name: resident and non-resident (LX §2.7); the bootfs name is lower case. */
    preparar();
    p = nuevo(1);
    CHECK_EQ(cargar(p, "PNOMB.EXE"), OS_OK);
    CHECK_EQ(destino_de_prog(p), entrada("NOMB.DLL", 1));
    terminar(p);
    p = nuevo(2);
    CHECK_EQ(cargar(p, "PNORES.EXE"), OS_OK);
    CHECK_EQ(destino_de_prog(p), entrada("NOMB.DLL", 2));
    terminar(p);

    /* Absolute constant of the map (D-42), not an address. */
    preparar();
    p = nuevo(1);
    CHECK_EQ(cargar(p, "PCONST.EXE"), OS_OK);
    CHECK_EQ(destino_de_prog(p), FALSO_CONST_VALOR);
    terminar(p);

    /* Ordinal that does not exist. */
    preparar();
    p = nuevo(1);
    CHECK_EQ(cargar(p, "PNOORD.EXE"), OS_NOT_FOUND);
    CHECK(err.detalle != NULL && strcmp(err.detalle, "ordinal") == 0);
    CHECK_EQ(err.valor, 9999);
    CHECK(strcmp(err.modulo, "DOSCALLS.DLL") == 0);
    terminar(p);

    /* Name that does not exist. */
    preparar();
    p = nuevo(1);
    CHECK_EQ(cargar(p, "PNONAME.EXE"), OS_NOT_FOUND);
    CHECK(err.detalle != NULL && strcmp(err.detalle, "nombre") == 0);
    terminar(p);

    /* Module that does not exist, and EXE that does not exist. */
    preparar();
    p = nuevo(1);
    CHECK_EQ(cargar(p, "PNOMOD.EXE"), OS_NOT_FOUND);
    CHECK(err.detalle != NULL && strcmp(err.detalle, "módulo") == 0);
    CHECK(strcmp(err.modulo, "AUSENTE.DLL") == 0);
    CHECK_EQ(modulo("PNOMOD.EXE")->instancias, 1);
    terminar(p);
    CHECK_EQ(modulo("PNOMOD.EXE")->instancias, 0);   /* the entry stays (D-157) */
    p = nuevo(2);
    CHECK_EQ(cargar(p, "NADA.EXE"), OS_NOT_FOUND);
    terminar(p);

    /* Private ordinal of DOSCALLS imported: rejected (R1). */
    preparar();
    p = nuevo(1);
    CHECK_EQ(cargar(p, "PPRIV.EXE"), OS_INVALID_ARGUMENT);
    CHECK(err.detalle != NULL && strcmp(err.detalle, "ordinal privado") == 0);
    CHECK_EQ(err.valor, 0xFFF0);
    terminar(p);
    /* Also by name: the real DOSCALLS exports DOS_TRAMPOLINE (0xFFF2) by name. */
    p = nuevo(2);
    CHECK_EQ(cargar(p, "PPRIVN.EXE"), OS_INVALID_ARGUMENT);
    CHECK(err.detalle != NULL && strcmp(err.detalle, "ordinal privado") == 0);
    CHECK_EQ(err.valor, 0xFFF2);
    terminar(p);

    /* Cycle of two DLLs: allowed; load order PCIC, CICA, CICB and DOSCALLS (implicit). */
    preparar();
    p = nuevo(1);
    CHECK_EQ(cargar(p, "PCIC.EXE"), OS_OK);
    CHECK_EQ(p->n, 4);
    CHECK_EQ(p->inst[3].mod, indice("DOSCALLS.DLL"));
    CHECK_EQ(p->inst[0].mod, indice("PCIC.EXE"));
    CHECK_EQ(p->inst[1].mod, indice("CICA.DLL"));
    CHECK_EQ(p->inst[2].mod, indice("CICB.DLL"));
    CHECK_EQ(destino_de_prog(p), entrada("CICA.DLL", 1));
    CHECK_EQ(modulo("CICA.DLL")->deps[0], indice("CICB.DLL"));
    CHECK_EQ(modulo("CICB.DLL")->deps[0], indice("CICA.DLL"));
    terminar(p);

    /* hello.exe with DOSCALLS and NLS: load order EXE, DOSCALLS, NLS. */
    preparar();
    p = nuevo(1);
    CHECK_EQ(cargar(p, "HELLO.EXE"), OS_OK);
    CHECK_EQ(p->n, 3);
    CHECK_EQ(p->inst[1].mod, indice("DOSCALLS.DLL"));
    CHECK_EQ(p->inst[2].mod, indice("NLS.DLL"));
    CHECK_EQ(falso_regiones_de(1), 6);   /* 2 EXE objects (os2mem), 2 of DOSCALLS, 1 of NLS and the LDT */
    terminar(p);
}

/* Patches INI.DLL in the bootfs. */
/* The bootfs copy of a fixture, opened, to patch it before a load. */
static uint8_t *fixture(const char *nombre, struct lx_module *m)
{
    size_t tam;
    uint8_t *d = falso_archivo(nombre, &tam);

    CHECK(d != NULL && lx_open(m, d, tam) == LX_OK);
    return d;
}

static uint8_t *ini(struct lx_module *m)
{
    return fixture("INI.DLL", m);
}

static void rechazo(const char *ruta, const char *detalle, const char *mod)
{
    struct os2exec_proc *p = nuevo(1);

    CHECK_EQ(cargar(p, ruta), OS_INVALID_ARGUMENT);
    CHECK(err.detalle != NULL && strcmp(err.detalle, detalle) == 0);
    if (err.detalle != NULL && strcmp(err.detalle, detalle) != 0)
        printf("  detalle: %s\n", err.detalle);
    CHECK(strcmp(err.modulo, mod) == 0);
    terminar(p);
}

/* Test 4: rejections of D-148 and D-150. */
static void rechazos(void)
{
    struct lx_module m;
    struct lx_ref eip, esp;
    uint8_t *d;
    uint32_t v;

    /* Unpatched INI.DLL loads. */
    preparar();
    {
        struct os2exec_proc *p = nuevo(1);

        CHECK_EQ(cargar(p, "PINI.EXE"), OS_OK);
        terminar(p);
    }

    /* Object 0020h (shared). */
    preparar();
    d = ini(&m);
    memcpy(&v, d + m.obj_tbl + 8, 4);
    v |= OS2EXEC_LX_OBJ_SHARED;
    memcpy(d + m.obj_tbl + 8, &v, 4);
    rechazo("PINI.EXE", "objeto compartido", "INI.DLL");
    CHECK(modulo("INI.DLL") == NULL);   /* a rejected module is not registered */

    /* Global initialization: entry routine without 00000004h. */
    preparar();
    d = ini(&m);
    memcpy(&v, d + m.hdr + 0x10, 4);
    v &= ~OS2EXEC_LX_INITINSTANCE;
    memcpy(d + m.hdr + 0x10, &v, 4);
    rechazo("PINI.EXE", "inicialización global", "INI.DLL");

    /* Global termination: without 40000000h. */
    preparar();
    d = ini(&m);
    memcpy(&v, d + m.hdr + 0x10, 4);
    v &= ~OS2EXEC_LX_TERMINSTANCE;
    memcpy(d + m.hdr + 0x10, &v, 4);
    rechazo("PINI.EXE", "terminación global", "INI.DLL");

    /* Entry routine in a 16-bit object (without 2000h). */
    preparar();
    d = ini(&m);
    CHECK(lx_start(&m, &eip, &esp) == LX_OK && eip.obj != 0);
    memcpy(&v, d + m.obj_tbl + (eip.obj - 1) * 24 + 8, 4);
    v &= ~OS2EXEC_LX_OBJ_BIG;
    memcpy(d + m.obj_tbl + (eip.obj - 1) * 24 + 8, &v, 4);
    rechazo("PINI.EXE", "entrada de 16 bits", "INI.DLL");

    /* Forwarder in a used entry, and a 16-bit entry used. */
    preparar();
    rechazo("PFWD.EXE", "forwarder", "FWD.DLL");
    preparar();
    rechazo("P16.EXE", "entrada", "FWD.DLL");

    /* Module type: a DLL as the program, and an EXE as a DLL. */
    preparar();
    rechazo("INV.DLL", "tipo de módulo", "INV.DLL");
    preparar();
    {
        size_t tam;
        uint8_t *exe = falso_leer("PINV.EXE", &tam);

        falso_agregar("AUSENTE.DLL", exe, tam);
        free(exe);
    }
    rechazo("PNOMOD.EXE", "tipo de módulo", "AUSENTE.DLL");
}

/*
 * Spec H6b, R2 (D-273): the 16-bit fixups of p16.asm. Object 1 of P16V.EXE is
 * the USE16 one, at its link base 0x10000: a 13h to VIOCALLS.21, a 13h to its
 * own routine at offset 0x0E and a 06h to the 32-bit code at 0x20000.
 */
static uint32_t le32(const uint8_t *p)
{
    uint32_t v;

    memcpy(&v, p, 4);
    return v;
}

static void fixups16(void)
{
    const struct os2exec_modulo *vio;
    const uint8_t *c;
    struct lx_module m;
    uint8_t *d;
    uint32_t entrada, v;

    preparar();
    {
        struct os2exec_proc *p = nuevo(1);

        CHECK_EQ(cargar(p, "P16V.EXE"), OS_OK);
        c = falso_mem(os_procid_v(p->proc), 0x10000, 14);
        vio = modulo("VIOCALLS.DLL");
        CHECK(c != NULL && vio != NULL);
        if (c != NULL && vio != NULL) {
            entrada = vio->base;   /* the entry is at offset 0 of its only object */
            CHECK_EQ(le32(c), ((entrada >> 13) | 7u) << 16 | (entrada & 0xFFFFu));
            CHECK_EQ(le32(c + 4), ((0x1000Eu >> 13) | 7u) << 16 | 0x000Eu);
            CHECK_EQ(le32(c + 8), 0x20000u);
            CHECK_EQ(c[12] | c[13] << 8, 0x5Bu);
        }
        terminar(p);
    }

    /* A 13h may import only from VIOCALLS and KBDCALLS (D-273). */
    preparar();
    rechazo("P16O.EXE", "importación de 16 bits", "OTRA16.DLL");

    /* An alias object of more than 64 KB (the one of VIOCALLS), and an
     * executable target without 0004h (the internal routine). */
    preparar();
    d = fixture("VIOCALLS.DLL", &m);
    v = 0x10001u;
    memcpy(d + m.obj_tbl, &v, 4);
    rechazo("P16V.EXE", "objeto 16:16 de más de 64 KB", "VIOCALLS.DLL");
    CHECK_EQ(err.valor, 1);

    /* D-277 (4): an alias object off a 64 KB boundary is rejected, with the
     * module, the object and the base found, before anything is written. */
    preparar();
    d = fixture("P16V.EXE", &m);
    v = 0x10100u;
    memcpy(d + m.obj_tbl + 4, &v, 4);
    rechazo("P16V.EXE", "objeto 16:16 desalineado", "P16V.EXE");
    CHECK_EQ(err.valor, 1);
    CHECK_EQ(err.direccion, 0x10100u);
    CHECK_EQ(falso_n_load_map, 0);
    preparar();
    d = fixture("P16V.EXE", &m);
    memcpy(&v, d + m.obj_tbl + 8, 4);
    v &= ~(uint32_t)OS2EXEC_LX_OBJ_EXEC;
    memcpy(d + m.obj_tbl + 8, &v, 4);
    rechazo("P16V.EXE", "destino de 16 bits", "P16V.EXE");
    /* D-273 (1): the rejection comes before any object of the module is
     * reserved or written. */
    CHECK_EQ(falso_n_load_map, 0);

    /* Without the alias flag on object 1, its 06h is a format rejection, also
     * before anything is written. */
    preparar();
    d = fixture("P16V.EXE", &m);
    memcpy(&v, d + m.obj_tbl + 8, 4);
    v &= ~(uint32_t)LX_OBJ_ALIAS16;
    memcpy(d + m.obj_tbl + 8, &v, 4);
    rechazo("P16V.EXE", "LX", "P16V.EXE");
    CHECK_EQ(falso_n_load_map, 0);
}

/* DosSetSignalExceptionFocus and DosAcknowledgeSignalException (Spec H7b, R4; D-304: the table of SENALES). */
static void senales(void)
{
    static const uint32_t validas[] = { 1, 3, 4 }, invalidas[] = { 0, 2, 5, 0xFFFFFFFFu };
    struct os2exec_proc p = { 0 };
    uint32_t v, i;

    v = 7;
    CHECK_EQ(os2exec_foco_senales(&p, 0, &v), ERROR_ALREADY_RESET);
    CHECK_EQ(v, 0);
    CHECK_EQ(os2exec_foco_senales(&p, 1, &v), 0);
    CHECK_EQ(os2exec_foco_senales(&p, 1, &v), 0);
    CHECK_EQ(v, 2);
    /* An invalid flag changes nothing. */
    CHECK_EQ(os2exec_foco_senales(&p, 2, &v), ERROR_INVALID_FUNCTION);
    CHECK_EQ(os2exec_foco_senales(&p, 0xFFFFFFFFu, &v), ERROR_INVALID_FUNCTION);
    CHECK_EQ(p.foco_senales, 2);
    CHECK_EQ(os2exec_foco_senales(&p, 0, &v), 0);
    CHECK_EQ(v, 1);
    for (i = 2; i <= OS2EXEC_FOCO_MAX; i++)
        CHECK_EQ(os2exec_foco_senales(&p, 1, &v), 0);
    CHECK_EQ(v, 0xFFFF);
    CHECK_EQ(os2exec_foco_senales(&p, 1, &v), ERROR_NESTING_TOO_DEEP);
    CHECK_EQ(p.foco_senales, 0xFFFF);
    CHECK_EQ(os2exec_foco_senales(&p, 0, &v), 0);
    CHECK_EQ(v, 0xFFFE);
    for (i = 0; i < sizeof validas / sizeof validas[0]; i++)
        CHECK_EQ(os2exec_confirmar_senal(validas[i]), 0);
    for (i = 0; i < sizeof invalidas / sizeof invalidas[0]; i++)
        CHECK_EQ(os2exec_confirmar_senal(invalidas[i]), ERROR_INVALID_SIGNAL_NUMBER);
}

void pruebas_arranque(void);

int main(void)
{
    PRUEBA(registro);
    PRUEBA(invariancia);
    PRUEBA(importaciones);
    PRUEBA(rechazos);
    PRUEBA(fixups16);
    PRUEBA(senales);
    pruebas_arranque();
    falso_init();
    return PRUEBA_FIN();
}
