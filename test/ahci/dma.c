/* Address check of the AHCI probe (Spec SB, 4.4). See ahci.h. */

#include "ahci.h"

/* [addr, addr + len) inside [base, base + size), without overflow. */
static int inside(uint64_t base, uint64_t size, uint64_t addr, uint64_t len)
{
    return len != 0 && addr >= base && addr - base < size && len <= size - (addr - base);
}

static int too_wide(const struct dma_pool *p, uint64_t addr, uint64_t len)
{
    return !p->wide && addr + len - 1 > 0xFFFFFFFFull;
}

enum dma_result dma_check(const struct dma_pool *p, uint64_t list, uint64_t fis_area,
                          const struct ahci_header *h, const struct ahci_prd *prds, uint32_t prds_room)
{
    uint64_t table = (uint64_t)h->table_hi << 32 | h->table;
    uint32_t n = HEADER_PRDTL(h->dw0), i;
    uint64_t table_len = TABLE_PRDT + (uint64_t)n * sizeof(struct ahci_prd);

    if (list % LIST_ALIGN != 0 || !inside(p->control, p->control_size, list, LIST_SIZE))
        return DMA_LIST;
    if (fis_area % FIS_AREA_ALIGN != 0 || !inside(p->control, p->control_size, fis_area, FIS_AREA_SIZE))
        return DMA_FIS_AREA;
    if (n > prds_room || table % TABLE_ALIGN != 0 || !inside(p->control, p->control_size, table, table_len))
        return DMA_TABLE;
    if (HEADER_CFL(h->dw0) != FIS_H2D_DWORDS)
        return DMA_HEADER;
    if (too_wide(p, list, LIST_SIZE) || too_wide(p, fis_area, FIS_AREA_SIZE) || too_wide(p, table, table_len))
        return DMA_WIDE;
    for (i = 0; i < n; i++) {
        uint64_t addr = (uint64_t)prds[i].addr_hi << 32 | prds[i].addr;
        uint64_t len = (uint64_t)(prds[i].count & (PRD_MAX_BYTES - 1u)) + 1u;

        if (addr % 2 != 0 || len % 2 != 0 || !inside(p->data, p->data_size, addr, len))
            return DMA_DESCRIPTOR;
        if (too_wide(p, addr, len))
            return DMA_WIDE;
    }
    return DMA_OK;
}
