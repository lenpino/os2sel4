/*
 * Reservations of an address space (Spec S8, R4; D-131). See reservas.h.
 */

#include "reservas.h"

void reservas_init(struct reservas *rs, uint64_t ini, uint64_t fin)
{
    rs->ini = ini;
    rs->fin = fin;
    rs->n = 0;
}

uint64_t reservas_redondear(uint64_t size)
{
    if (size > ~0ull - (RESERVAS_PAGINA - 1))
        return 0;
    return (size + RESERVAS_PAGINA - 1) & ~(RESERVAS_PAGINA - 1);
}

static void insertar(struct reservas *rs, uint64_t base, uint64_t size)
{
    uint32_t i = rs->n;

    while (i > 0 && rs->r[i - 1].base > base) {
        rs->r[i] = rs->r[i - 1];
        i--;
    }
    rs->r[i].base = base;
    rs->r[i].size = size;
    rs->r[i].attr = 0;
    rs->n++;
}

/* True if [base, base + size) overlaps any reservation. */
static int ocupado(const struct reservas *rs, uint64_t base, uint64_t size)
{
    uint32_t i;

    for (i = 0; i < rs->n; i++) {
        if (base < rs->r[i].base + rs->r[i].size && rs->r[i].base < base + size)
            return 1;
    }
    return 0;
}

enum os_status reservas_reservar(struct reservas *rs, uint64_t addr, uint64_t size, uint64_t align, int exacta,
                                 uint64_t *base)
{
    uint64_t res = reservas_redondear(size), ini;
    uint32_t i;

    if (size == 0 || res == 0 || align < RESERVAS_PAGINA || (align & (align - 1)) != 0)
        return OS_INVALID_ARGUMENT;
    /* A lower bound below the range is raised to its start (S8 decision 35). */
    if (!exacta && addr < rs->ini)
        addr = rs->ini;
    if (addr < rs->ini || addr >= rs->fin)
        return OS_INVALID_ADDRESS;
    if (exacta) {
        if (addr % align != 0)
            return OS_INVALID_ARGUMENT;
        if (res > rs->fin - addr)
            return OS_INVALID_ADDRESS;
        if (ocupado(rs, addr, res))
            return OS_ALREADY_EXISTS;
        if (rs->n == RESERVAS_MAX)
            return OS_QUOTA_EXCEEDED;
        insertar(rs, addr, res);
        *base = addr;
        return OS_OK;
    }
    if (rs->n == RESERVAS_MAX)
        return OS_QUOTA_EXCEEDED;
    /* First hole from addr: before every reservation and after the last one. */
    ini = addr;
    for (i = 0; i <= rs->n; i++) {
        uint64_t fin = i < rs->n ? rs->r[i].base : rs->fin, cand;

        if (i < rs->n && rs->r[i].base + rs->r[i].size <= ini)
            continue;   /* ends before the bound */
        if (ini > ~0ull - (align - 1))
            break;
        cand = (ini + align - 1) & ~(align - 1);
        if (cand < fin && fin - cand >= res) {
            insertar(rs, cand, res);
            *base = cand;
            return OS_OK;
        }
        if (i < rs->n && rs->r[i].base + rs->r[i].size > ini)
            ini = rs->r[i].base + rs->r[i].size;
    }
    return OS_NO_MEMORY;
}

int reservas_buscar(const struct reservas *rs, uint64_t base)
{
    uint32_t i;

    for (i = 0; i < rs->n; i++) {
        if (rs->r[i].base == base)
            return (int)i;
    }
    return -1;
}

int reservas_contiene(const struct reservas *rs, uint64_t addr, uint64_t size)
{
    uint32_t i;

    if (size == 0)
        return -1;
    for (i = 0; i < rs->n; i++) {
        const struct reserva *r = &rs->r[i];

        if (addr >= r->base && addr - r->base < r->size && size <= r->size - (addr - r->base))
            return (int)i;
    }
    return -1;
}

void reservas_quitar(struct reservas *rs, int i)
{
    uint32_t k;

    if (i < 0 || (uint32_t)i >= rs->n)
        return;
    for (k = (uint32_t)i; k + 1 < rs->n; k++)
        rs->r[k] = rs->r[k + 1];
    rs->n--;
}
