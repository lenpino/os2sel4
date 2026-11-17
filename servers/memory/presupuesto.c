/*
 * Budgets of the memory server (Spec S10, R4; D-211). See presupuesto.h.
 *
 * Every object takes two slots (objetos.h), so the slots in use of a budget
 * are twice its objects in use. The checks of a new object, in order: for
 * the application, quota of the space, objects of the shared rest and slots
 * of the shared rest; for the infrastructure, objects and slots of the
 * critical reserve, except for a table that comes back from its free list,
 * which is already charged. The physical limits of objetos.c (pool and
 * CNode) are checked last: with budget left they give PRES_CAPACIDAD.
 */

#include "gen_cspace.h"
#include "internas.h"
#include "kal42_boot.h"
#include "mapeo.h"
#include "presupuesto.h"

#define PAGINA 0x1000ull
#define REGION 0x200000ull      /* bytes of a level 1 table */
#define GB 0x40000000ull        /* bytes of a level 2 table */

static struct pres_valores v;
static struct pres_cuenta cuentas[GEN_MAX_TASKS];
static uint64_t critica_usada, resto_usado;

/* Space and class of every object handed out. */
static uint8_t clase_de[OBJ_MAX];
static uint16_t espacio_de[OBJ_MAX];

_Static_assert(GEN_MAX_TASKS <= 0x10000, "espacio_de guarda el PID en 16 bits");

/* --- Minimum (D-211, 1) --------------------------------------------------------------- */

/* Infrastructure ranges of a guest space with one thread: host = 1 if mapped in the host window too. */
static const struct {
    uint64_t base, tam;
    int host;
} rangos[] = {
    { MAPEO_CENTINELA, PAGINA, 0 },   /* D-212: only in the EPT */
#define INTERNA(base, paso, tam, prot, nombre) { (uint64_t)(base) + (paso), (tam), 1 },
    OS2EXEC_INTERNAS(INTERNA)   /* thread 1 */
#undef INTERNA
    { OS2EXEC_LDT_BASE, PAGINA, 1 },   /* page 0 of the LDT of the process (Spec H6b, R3) */
};
#define N_RANGOS (sizeof rangos / sizeof rangos[0])

/* Distinct blocks of size `bloque` touched by the ranges (only the host ones if solo_host). */
static uint64_t bloques(uint64_t bloque, int solo_host)
{
    uint64_t vistos[2 * N_RANGOS], n = 0, b, i, j;

    for (i = 0; i < N_RANGOS; i++) {
        if (solo_host && !rangos[i].host)
            continue;
        for (b = rangos[i].base / bloque; b <= (rangos[i].base + rangos[i].tam - 1) / bloque; b++) {
            for (j = 0; j < n && vistos[j] != b; j++)
                ;
            if (j == n && n < sizeof vistos / sizeof vistos[0])
                vistos[n++] = b;
        }
    }
    return n;
}

uint64_t pres_minimo(void)
{
    uint64_t paginas = MAPEO_MAPA_FRAMES + MAPEO_EPOCA_FRAMES, tablas, i;

    for (i = 0; i < N_RANGOS; i++)
        paginas += (rangos[i].tam + PAGINA - 1) / PAGINA;
    /* EPT root and the two tables of the page map in the task, plus those of every 2 MB and 1 GB touched. */
    tablas = 1 + MAPEO_TABLAS_MAPA_TAREA + bloques(REGION, 0) + bloques(REGION, 1) + bloques(GB, 0) + bloques(GB, 1);
    /* Spec S11 (D-221): the tables of the transfer window of a thread: of the task and, per server, levels 2 and 1. */
    tablas += MAPEO_TABLAS_XFER_TAREA + GEN_WINDOW_N * 2u;
    return OBJ_TABLAS_INICIALES + mapeo_tablas_permanentes() + MAPEO_TABLAS_VENTANA_MIN + paginas + tablas;
}

/* --- Effective values ------------------------------------------------------------------- */

static uint64_t efectivo(const struct pres_regla *r, uint64_t base)
{
    uint64_t x = base / 100 * r->percent + base % 100 * r->percent / 100;

    if (x < r->min)
        x = r->min;
    return x > r->max ? r->max : x;
}

const char *pres_calcular(const struct pres_politica *pol, uint64_t pool, uint64_t objetos, struct pres_valores *x)
{
    uint64_t ranuras = 2 * objetos;

    x->pool = pool;
    x->objetos = objetos;
    x->capacidad = pool < objetos ? pool : objetos;
    x->minimo = pres_minimo();
    x->critica = efectivo(&pol->critica, x->capacidad * PAGINA) / PAGINA;
    if (x->critica < x->minimo)
        x->critica = x->minimo;
    x->critica_ranuras = efectivo(&pol->ranuras, ranuras);
    if (x->critica_ranuras < 2 * x->minimo)
        x->critica_ranuras = 2 * x->minimo;
    x->cuota = efectivo(&pol->cuota, x->capacidad * PAGINA) / PAGINA;
    if (x->critica >= x->capacidad)
        return "la reserva crítica no deja objetos a la aplicación";
    if (x->critica_ranuras >= ranuras)
        return "la reserva crítica no deja ranuras a la aplicación";
    if (x->cuota == 0)
        return "la cuota por espacio es de 0 frames";
    x->resto = x->capacidad - x->critica;
    x->resto_ranuras = ranuras - x->critica_ranuras;
    return 0;
}

/* --- Startup -------------------------------------------------------------------------- */

static void campo(const char *nombre, uint64_t n)
{
    kal42_puts(nombre);
    kal42_put_dec(n);
}

enum os_status pres_init_con(const struct pres_politica *pol)
{
    static const enum obj_tipo tablas[] = { OBJ_GUEST_TABLE_3, OBJ_GUEST_TABLE_2, OBJ_GUEST_TABLE_1,
                                            OBJ_HOST_TABLE_2, OBJ_HOST_TABLE_1 };
    uint64_t pool, objetos;
    const char *error;
    uint32_t i, creados, retenidos;

    obj_capacidad(&pool, &objetos);
    error = pres_calcular(pol, pool, objetos, &v);
    campo("memoria: presupuestos pool=", v.pool);
    campo(" objetos=", v.objetos);
    campo(" capacidad=", v.capacidad);
    campo(" minimo=", v.minimo);
    campo(" critica=", v.critica);
    campo(",", v.critica_ranuras);
    campo(" cuota=", v.cuota);
    campo(" resto=", v.resto);
    campo(",", v.resto_ranuras);
    kal42_puts("\n");
    if (error != 0) {
        kal42_puts("memoria: los presupuestos no caben: ");
        kal42_puts(error);
        kal42_puts("\n");
        return OS_NO_MEMORY;
    }
    /* The tables of obj_init are global infrastructure. */
    for (i = 0; i < sizeof tablas / sizeof tablas[0]; i++) {
        obj_conteo(tablas[i], &creados, &retenidos);
        critica_usada += creados;
        cuentas[0].tablas += creados - retenidos;
    }
    return OS_OK;
}

enum os_status pres_init(void)
{
    static const struct pres_politica pol = {
        { GEN_POLICY_CRITICAL_PERCENT, GEN_POLICY_CRITICAL_MIN, GEN_POLICY_CRITICAL_MAX },
        { GEN_POLICY_QUOTA_PERCENT, GEN_POLICY_QUOTA_MIN, GEN_POLICY_QUOTA_MAX },
        { GEN_POLICY_SLOTS_PERCENT, GEN_POLICY_SLOTS_MIN, GEN_POLICY_SLOTS_MAX },
    };

    return pres_init_con(&pol);
}

/* --- Objects ------------------------------------------------------------------------------- */

static void aviso_critica(uint32_t espacio, const char *para, enum pres_causa causa)
{
    kal42_puts("memoria: reserva crítica agotada pid=");
    kal42_put_dec(espacio);
    kal42_puts(" para=");
    kal42_puts(para);
    kal42_puts(causa == PRES_CRITICA ? " objetos=" : " ranuras=");
    kal42_put_dec(causa == PRES_CRITICA ? critica_usada : 2 * critica_usada);
    kal42_puts("/");
    kal42_put_dec(causa == PRES_CRITICA ? v.critica : v.critica_ranuras);
    kal42_puts("\n");
}

/* Cause that forbids one more object of type t and class c to space e, or PRES_NINGUNA. */
static enum pres_causa negar(enum obj_tipo t, const struct pres_cuenta *e, enum pres_clase c)
{
    uint32_t creados, retenidos;

    if (c == PRES_USUARIO) {
        if (e->usuario >= v.cuota)
            return PRES_CUOTA;
        if (resto_usado >= v.resto)
            return PRES_RESTO;
        return 2 * (resto_usado + 1) > v.resto_ranuras ? PRES_RANURAS : PRES_NINGUNA;
    }
    if (c == PRES_TABLA) {
        obj_conteo(t, &creados, &retenidos);
        if (retenidos > 0)
            return PRES_NINGUNA;   /* it comes back from its list, already charged */
    }
    if (critica_usada >= v.critica)
        return PRES_CRITICA;
    return 2 * (critica_usada + 1) > v.critica_ranuras ? PRES_CRITICA_RANURAS : PRES_NINGUNA;
}

enum os_status pres_nuevo(enum obj_tipo t, uint32_t espacio, enum pres_clase c, const char *para, uint32_t *k)
{
    struct pres_cuenta *e = &cuentas[espacio < GEN_MAX_TASKS ? espacio : 0];
    enum pres_causa causa = negar(t, e, c);
    uint32_t creados = 0, retenidos = 0;
    enum os_status st;

    if (causa != PRES_NINGUNA) {
        e->causa = causa;
        if (causa == PRES_CRITICA || causa == PRES_CRITICA_RANURAS)
            aviso_critica(espacio, para, causa);
        return OS_NO_MEMORY;
    }
    if (c == PRES_TABLA)
        obj_conteo(t, &creados, &retenidos);
    if ((st = obj_nuevo(t, k)) != OS_OK) {
        if (st == OS_NO_MEMORY)
            e->causa = PRES_CAPACIDAD;
        return st;
    }
    clase_de[*k] = (uint8_t)c;
    espacio_de[*k] = (uint16_t)espacio;
    if (c == PRES_USUARIO) {
        e->usuario++;
        resto_usado++;
    } else if (c == PRES_INTERNO) {
        e->interno++;
        critica_usada++;
    } else {
        e->tablas++;
        critica_usada += retenidos == 0;   /* created from the pool */
    }
    return OS_OK;
}

void pres_soltar(uint32_t k)
{
    struct pres_cuenta *e;

    if (k == 0 || k >= OBJ_MAX)
        return;
    e = &cuentas[espacio_de[k]];
    if (clase_de[k] == PRES_USUARIO) {
        e->usuario--;
        resto_usado--;
    } else if (clase_de[k] == PRES_INTERNO) {
        e->interno--;
        critica_usada--;
    } else {
        e->tablas--;   /* retained: still in the critical reserve */
    }
    obj_soltar(k);
}

const struct pres_cuenta *pres_cuenta(uint32_t espacio)
{
    return &cuentas[espacio < GEN_MAX_TASKS ? espacio : 0];
}

void pres_espacio_nuevo(uint32_t espacio)
{
    if (espacio < GEN_MAX_TASKS)
        cuentas[espacio].causa = PRES_NINGUNA;
}

const struct pres_valores *pres_valores(void)
{
    return &v;
}

uint64_t pres_critica_usada(void)
{
    return critica_usada;
}

uint64_t pres_resto_usado(void)
{
    return resto_usado;
}
