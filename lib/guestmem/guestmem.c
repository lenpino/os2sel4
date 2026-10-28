/*
 * Validated access to guest memory (Spec S4; D-86, D-94). See guestmem.h.
 *
 * Known race (Spec S4, "Riesgos"): if another thread frees memory between
 * the validation and the copy, the monitor may fault in the host. With a
 * single thread it does not happen; it is solved before DosCreateThread
 * (S6b).
 */

#include "guestmem.h"
#include "kal42_boot.h"

#define PAGINA 0x1000u

static uint8_t *ventana = (uint8_t *)KAL42_GUEST_WINDOW;
static const volatile uint8_t *mapa = (const volatile uint8_t *)KAL42_PAGE_MAP;

/* Thread-local page of the calling thread and its frame (Spec S10, R3; D-205). */
static __thread uint32_t tlm_pagina, tlm_frame;
static __thread int tlm_vale;

void guestmem_bases(uint8_t *v, const volatile uint8_t *m)
{
    ventana = v;
    mapa = m;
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

int gen_guest_check(uint32_t addr, uint32_t n, int write)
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
        if (!es_tlm(pag) && (KAL42_PAGE_BITS(mapa, pag) & requeridos) != requeridos)
            return 1;
    }
    return 0;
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

    if (gen_guest_check(addr, n, 0) != 0)
        return 1;
    while (hecho < n) {
        const uint8_t *s;

        k = n - hecho;
        s = traducir(addr + hecho, &k);
        for (i = 0; i < k; i++)
            d[hecho + i] = s[i];
        hecho += k;
    }
    return 0;
}

int gen_guest_write(uint32_t addr, const void *buf, uint32_t n)
{
    const uint8_t *s = buf;
    uint32_t hecho = 0, i, k;

    if (gen_guest_check(addr, n, 1) != 0)
        return 1;
    while (hecho < n) {
        uint8_t *d;

        k = n - hecho;
        d = traducir(addr + hecho, &k);
        for (i = 0; i < k; i++)
            d[i] = s[hecho + i];
        hecho += k;
    }
    return 0;
}
