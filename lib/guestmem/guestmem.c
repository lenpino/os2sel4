/*
 * Validated access to guest memory (Spec S4; D-86, D-94). See guestmem.h.
 *
 * The race of Spec S4 ("Riesgos") between the validation and the copy, when
 * another thread frees the memory, is solved by the epochs (Spec S10, R5b;
 * D-213): every gen_guest_* is one span, so memory does not reclaim a frame
 * that the span may still reach.
 */

#include "guestmem.h"
#include "kal42_boot.h"

#define PAGINA 0x1000u

static uint8_t *ventana = (uint8_t *)KAL42_GUEST_WINDOW;
static const volatile uint8_t *mapa = (const volatile uint8_t *)KAL42_PAGE_MAP;
static const struct epoch_global *epoca_g = (const struct epoch_global *)KAL42_EPOCH_GLOBAL;
static struct epoch_slots *epoca_s = (struct epoch_slots *)KAL42_EPOCH_SLOTS;

/* Thread-local page of the calling thread and its frame (Spec S10, R3; D-205). */
static __thread uint32_t tlm_pagina, tlm_frame;
static __thread int tlm_vale;

/* Epoch slot of the calling thread, + 1 (0: none) (Spec S10, R5b; D-213). */
static __thread uint32_t ranura;

void guestmem_bases(uint8_t *v, const volatile uint8_t *m)
{
    ventana = v;
    mapa = m;
}

void guestmem_epocas(const struct epoch_global *g, struct epoch_slots *s)
{
    epoca_g = g;
    epoca_s = s;
}

int guestmem_ranura(uint32_t k)
{
    if (k >= EPOCH_SLOTS)
        return 1;
    ranura = k + 1;
    return 0;
}

uint64_t guestmem_epoca_propia(void)
{
    return ranura == 0 ? UINT64_MAX : kal42_epoch_slot(epoca_s, ranura - 1);
}

/*
 * Opens the span of the calling thread: 0 if it has no slot. In the monitor a
 * thread without slot never gets here: paginar() reports it as an internal
 * error before the first entry, and gen_guest_* is only called from the
 * dispatch of a VMCALL.
 */
static int entrar(void)
{
    return ranura != 0 && epoch_enter(epoca_g, epoca_s, ranura - 1) != 0;
}

static void salir(void)
{
    epoch_exit(epoca_s, ranura - 1);
}

/* The 2 bits of page pag of the map, read with a C11 atomic (D-213). */
static uint32_t bits_de(uint32_t pag)
{
    const _Atomic uint8_t *b = (const _Atomic uint8_t *)&mapa[pag >> 2];

    return (atomic_load(b) >> ((pag & 3u) * 2u)) & 3u;
}

void guestmem_hilo(uint32_t tlm, uint32_t frame)
{
    tlm_pagina = tlm / PAGINA;
    tlm_frame = frame;
    tlm_vale = 1;
}

static int es_tlm(uint32_t pag)
{
    return tlm_vale && pag == tlm_pagina;
}

/* The validation of gen_guest_check, inside a span already open. */
static int validar(uint32_t addr, uint32_t n, int write)
{
    uint32_t requeridos = KAL42_PAGE_COMMITTED | (write ? KAL42_PAGE_WRITABLE : 0);
    uint32_t pag, ultima;

    if (n == 0)
        return 0;
    if (n - 1 > 0xFFFFFFFFu - addr)
        return 1;   /* goes beyond 2^32 */
    ultima = (addr + (n - 1)) / PAGINA;
    for (pag = addr / PAGINA; pag <= ultima; pag++) {
        /* The thread-local page is always readable and writable (D-205). */
        if (!es_tlm(pag) && (bits_de(pag) & requeridos) != requeridos)
            return 1;
    }
    return 0;
}

int gen_guest_check(uint32_t addr, uint32_t n, int write)
{
    int r;

    if (!entrar())
        return 1;
    r = validar(addr, n, write);
    salir();
    return r;
}

/*
 * Host window address of the bytes [addr, addr + *n) that do not cross a
 * page: the thread-local page goes to its frame. Leaves in *n the bytes of
 * the range left in that page.
 */
static uint8_t *traducir(uint32_t addr, uint32_t *n)
{
    uint32_t resto = PAGINA - addr % PAGINA;

    if (*n > resto)
        *n = resto;
    if (es_tlm(addr / PAGINA))
        return ventana + tlm_frame + addr % PAGINA;
    return ventana + addr;
}

int gen_guest_read(uint32_t addr, void *buf, uint32_t n)
{
    uint8_t *d = buf;
    uint32_t hecho = 0, i, k;

    if (!entrar())
        return 1;
    if (validar(addr, n, 0) != 0) {
        salir();
        return 1;
    }
    while (hecho < n) {
        const uint8_t *s;

        k = n - hecho;
        s = traducir(addr + hecho, &k);
        for (i = 0; i < k; i++)
            d[hecho + i] = s[i];
        hecho += k;
    }
    salir();
    return 0;
}

#ifdef OS2_PRUEBA_EPOCA
#define ARMADO 0
#define AVISO 1
#define LIBERADO 2
#define VENTANAS 3
#define ESPERA_MAX 4000000000ull   /* rounds; thread B may have failed */

static uint32_t prueba;

void guestmem_prueba(uint32_t dir)
{
    prueba = dir;
}

/* The forced window, inside the span of a validated write to addr: 1 if it noticed thread B. */
static int ventana_forzada(uint32_t addr)
{
    _Atomic uint32_t *w;
    uint64_t vueltas;

    if (prueba == 0 || addr / PAGINA == prueba / PAGINA || validar(prueba, 16, 1) != 0)
        return 0;
    w = (_Atomic uint32_t *)(ventana + prueba);
    if (atomic_load(&w[ARMADO]) != 1)
        return 0;
    atomic_store(&w[ARMADO], 0);
    atomic_store(&w[AVISO], 1);
    for (vueltas = 0; atomic_load(&w[LIBERADO]) == 0; vueltas++) {
        if (vueltas == ESPERA_MAX)
            return 1;
    }
    atomic_store(&w[LIBERADO], 0);
    atomic_fetch_add(&w[VENTANAS], 1);
    return 1;
}

/* After the copy: thread B may go on (DosAllocMem). */
static void ventana_fin(void)
{
    atomic_store(&((_Atomic uint32_t *)(ventana + prueba))[AVISO], 0);
}
#else
void guestmem_prueba(uint32_t dir)
{
    (void)dir;
}
#endif

int gen_guest_write(uint32_t addr, const void *buf, uint32_t n)
{
    const uint8_t *s = buf;
    uint32_t hecho = 0, i, k;
#ifdef OS2_PRUEBA_EPOCA
    int forzada;
#endif

    if (!entrar())
        return 1;
    if (validar(addr, n, 1) != 0) {
        salir();
        return 1;
    }
#ifdef OS2_PRUEBA_EPOCA
    forzada = ventana_forzada(addr);
#endif
    while (hecho < n) {
        uint8_t *d;

        k = n - hecho;
        d = traducir(addr + hecho, &k);
        for (i = 0; i < k; i++)
            d[i] = s[hecho + i];
        hecho += k;
    }
#ifdef OS2_PRUEBA_EPOCA
    if (forzada)
        ventana_fin();
#endif
    salir();
    return 0;
}
