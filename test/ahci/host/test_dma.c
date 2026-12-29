/*
 * Host tests of the address check of the AHCI probe (Spec SB, 4.4 and 5):
 * the valid command, each limit of the pool, alignments, counts, overflow of
 * 64 bits and addresses above 4 GB.
 */

#include "ahci.h"
#include "prueba.h"

int prueba_fallas;
int prueba_checks;

#define CONTROL 0x100000ull
#define DATA (CONTROL + 0x2000ull)
#define DATA_SIZE 0x1000ull
#define ROOM 8u

static struct dma_pool pool;
static struct ahci_header h;
static struct ahci_prd prds[ROOM];
static uint64_t list, area;

static void prd(unsigned i, uint64_t addr, uint32_t len)
{
    prds[i].addr = (uint32_t)addr;
    prds[i].addr_hi = (uint32_t)(addr >> 32);
    prds[i].reserved = 0;
    prds[i].count = len - 1u;
}

static void base(void)
{
    pool = (struct dma_pool){CONTROL, 0x2000, DATA, DATA_SIZE, 0};
    list = CONTROL;
    area = CONTROL + 0x400;
    h = (struct ahci_header){.dw0 = 1u << 16 | FIS_H2D_DWORDS, .table = (uint32_t)(CONTROL + 0x1000)};
    prd(0, DATA, 512);
}

static enum dma_result check(void)
{
    return dma_check(&pool, list, area, &h, prds, ROOM);
}

static void valid(void)
{
    unsigned i;

    base();
    CHECK_EQ(check(), DMA_OK);
    prd(0, DATA, DATA_SIZE);
    CHECK_EQ(check(), DMA_OK);
    prd(0, DATA + DATA_SIZE - 2, 2);
    CHECK_EQ(check(), DMA_OK);
    prds[0].count |= 1u << 31; /* the interrupt bit is not part of the length */
    CHECK_EQ(check(), DMA_OK);
    base();
    h.dw0 = ROOM << 16 | FIS_H2D_DWORDS;
    for (i = 0; i < ROOM; i++)
        prd(i, DATA, 512); /* the same buffer again and again (4.5) */
    CHECK_EQ(check(), DMA_OK);
    h.dw0 = FIS_H2D_DWORDS; /* no data */
    CHECK_EQ(check(), DMA_OK);
}

static void data_limits(void)
{
    base();
    prd(0, DATA - 2, 2);
    CHECK_EQ(check(), DMA_DESCRIPTOR);
    prd(0, DATA - 2, 4);
    CHECK_EQ(check(), DMA_DESCRIPTOR);
    prd(0, DATA + DATA_SIZE, 2);
    CHECK_EQ(check(), DMA_DESCRIPTOR);
    prd(0, DATA + DATA_SIZE - 2, 4);
    CHECK_EQ(check(), DMA_DESCRIPTOR);
    prd(0, DATA, DATA_SIZE + 2);
    CHECK_EQ(check(), DMA_DESCRIPTOR);
    prd(0, CONTROL, 512); /* the structures of the controller are not data */
    CHECK_EQ(check(), DMA_DESCRIPTOR);
    prd(0, 0, 512);
    CHECK_EQ(check(), DMA_DESCRIPTOR);
    prd(0, DATA + 1, 512);
    CHECK_EQ(check(), DMA_DESCRIPTOR);
    prd(0, DATA, 511);
    CHECK_EQ(check(), DMA_DESCRIPTOR);
    prd(0, DATA, PRD_MAX_BYTES);
    CHECK_EQ(check(), DMA_DESCRIPTOR);
}

static void last_descriptor(void)
{
    unsigned i;

    base();
    h.dw0 = ROOM << 16 | FIS_H2D_DWORDS;
    for (i = 0; i < ROOM; i++)
        prd(i, DATA, 512);
    prd(ROOM - 1, DATA + DATA_SIZE, 512);
    CHECK_EQ(check(), DMA_DESCRIPTOR);
}

static void structures(void)
{
    base();
    list = CONTROL + 0x200;
    CHECK_EQ(check(), DMA_LIST);
    list = CONTROL - 0x400;
    CHECK_EQ(check(), DMA_LIST);
    list = CONTROL + 0x2000;
    CHECK_EQ(check(), DMA_LIST);
    list = CONTROL + 0x1C00;
    CHECK_EQ(check(), DMA_OK);
    base();
    area = CONTROL + 0x480;
    CHECK_EQ(check(), DMA_FIS_AREA);
    area = CONTROL + 0x2000;
    CHECK_EQ(check(), DMA_FIS_AREA);
    base();
    h.table += 0x40;
    CHECK_EQ(check(), DMA_TABLE);
    h.table = (uint32_t)(CONTROL + 0x2000);
    CHECK_EQ(check(), DMA_TABLE);
    h.table = (uint32_t)(CONTROL + 0x1F80); /* room for the FIS, not for a descriptor */
    CHECK_EQ(check(), DMA_TABLE);
    base();
    h.table_hi = 1;
    CHECK_EQ(check(), DMA_TABLE);
    base();
    h.dw0 = (ROOM + 1u) << 16 | FIS_H2D_DWORDS;
    CHECK_EQ(check(), DMA_TABLE);
    base();
    h.dw0 = 1u << 16 | 4u;
    CHECK_EQ(check(), DMA_HEADER);
}

static void overflow(void)
{
    /* A pool at the end of the 64-bit space: addr + len wraps to 0. */
    base();
    pool.data = 0xFFFFFFFFFFFFF000ull;
    pool.wide = 1;
    prd(0, 0xFFFFFFFFFFFFFE00ull, 512);
    CHECK_EQ(check(), DMA_OK);
    prd(0, 0xFFFFFFFFFFFFFE00ull, 514);
    CHECK_EQ(check(), DMA_DESCRIPTOR);
    prd(0, 0xFFFFFFFFFFFFFFFEull, 4096);
    CHECK_EQ(check(), DMA_DESCRIPTOR);
}

static void above_4gb(void)
{
    base();
    pool.data = 0xFFFFF000ull;
    pool.data_size = 0x2000;
    prd(0, 0xFFFFFE00ull, 512);
    CHECK_EQ(check(), DMA_OK);
    prd(0, 0xFFFFFE00ull, 514);
    CHECK_EQ(check(), DMA_WIDE);
    prd(0, 0x100000000ull, 512);
    CHECK_EQ(check(), DMA_WIDE);
    pool.wide = 1;
    CHECK_EQ(check(), DMA_OK);
    base();
    pool.control = 0x100000000ull;
    list = pool.control;
    area = list + 0x400;
    h.table = 0x1000;
    h.table_hi = 1;
    CHECK_EQ(check(), DMA_WIDE);
    pool.wide = 1;
    CHECK_EQ(check(), DMA_OK);
}

int main(void)
{
    PRUEBA(valid);
    PRUEBA(data_limits);
    PRUEBA(last_descriptor);
    PRUEBA(structures);
    PRUEBA(overflow);
    PRUEBA(above_4gb);
    return PRUEBA_FIN();
}
