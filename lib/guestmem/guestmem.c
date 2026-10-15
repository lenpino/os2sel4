/*
 * Acceso validado a la memoria del invitado (Spec S4; D-86, D-94). Ver
 * guestmem.h.
 *
 * Carrera conocida (Spec S4, "Riesgos"): si otro hilo libera memoria entre la
 * validación y la copia, el monitor puede fallar en el host. Con un solo hilo
 * no ocurre; se resuelve antes de DosCreateThread (S6b).
 */

#include "guestmem.h"
#include "os2sel4_boot.h"

#define PAGINA 0x1000u

static uint8_t *ventana = (uint8_t *)OS2SEL4_GUEST_WINDOW;
static const volatile uint8_t *mapa = (const volatile uint8_t *)OS2SEL4_PAGE_MAP;

void guestmem_bases(uint8_t *v, const volatile uint8_t *m)
{
    ventana = v;
    mapa = m;
}

int gen_guest_check(uint32_t addr, uint32_t n, int write)
{
    uint32_t requeridos = OS2SEL4_PAGE_COMMITTED | (write ? OS2SEL4_PAGE_WRITABLE : 0);
    uint32_t pag, ultima;

    if (n == 0)
        return 0;
    if (n - 1 > 0xFFFFFFFFu - addr)
        return 1;   /* pasa de 2^32 */
    ultima = (addr + (n - 1)) / PAGINA;
    for (pag = addr / PAGINA; pag <= ultima; pag++) {
        if ((OS2SEL4_PAGE_BITS(mapa, pag) & requeridos) != requeridos)
            return 1;
    }
    return 0;
}

int gen_guest_read(uint32_t addr, void *buf, uint32_t n)
{
    uint8_t *d = buf;
    uint32_t i;

    if (gen_guest_check(addr, n, 0) != 0)
        return 1;
    for (i = 0; i < n; i++)
        d[i] = ventana[(uint64_t)addr + i];
    return 0;
}

int gen_guest_write(uint32_t addr, const void *buf, uint32_t n)
{
    const uint8_t *s = buf;
    uint32_t i;

    if (gen_guest_check(addr, n, 1) != 0)
        return 1;
    for (i = 0; i < n; i++)
        ventana[(uint64_t)addr + i] = s[i];
    return 0;
}
