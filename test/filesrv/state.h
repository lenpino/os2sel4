/* sut_state and what it needs, on the tables of the LFS. For sut.c, which has fs, ram and fat. */

#pragma once

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

static void put(char *t, unsigned size, const char *f, ...)
{
    size_t n = strlen(t);
    va_list v;

    va_start(v, f);
    vsnprintf(t + n, size - n, f, v);
    va_end(v);
}

static uint32_t fat_uses(uint32_t d)
{
    uint32_t i, n = 0;

    for (i = 0; i < FAT16_IDS_MAX; i++)
        n += fat[d].ent[i].uses;
    return n;
}

/* The references in the order of process and handle; the numbers of the objects are not there. */
void sut_state(char *t, unsigned size)
{
    uint32_t i, k, p, h;

    t[0] = 0;
    for (p = 0; p < 4; p++) {
        for (h = 0; h < 64; h++) {
            for (i = 0; i < FILES_MAX_ABIERTOS; i++) {
                const struct objref_ent *e = &fs.ent[i];
                const struct files_abierto *a;

                if (!e->usada || os_procid_index(e->proc) != p || os_handle_index(e->h) != h)
                    continue;
                a = &fs.ab[os_objid_v(e->obj)];
                put(t, size, "p%llx h%llx r%x v%u a%x n%x pos%llu refs%u%s\n", (unsigned long long)os_procid_v(e->proc),
                    (unsigned long long)os_handle_v(e->h), e->rights, a->vol, a->acceso, a->niega,
                    (unsigned long long)a->pos, a->refs, a->usado ? "" : " unfinished");
            }
        }
    }
    for (i = k = 0; i < FILES_HOLDS; i++) {
        const struct files_retencion *r = &fs.ret[i];

        k += r->usado ? os_procid_index(r->proc) * 1000u + r->vol * 10u + r->acceso + (r->ended ? 5u : 0u) : 0u;
    }
    put(t, size, "holds %u\n", k);
    for (i = 0; i < GEN_MAX_TASKS * GEN_MAX_THREADS; i++) {
        if (reserva[i].bytes != 0)
            put(t, size, "reservation %u: %llu in %u\n", i, (unsigned long long)reserva[i].bytes, reserva[i].vol);
    }
    for (i = 0; i < fs.nvol; i++)
        put(t, size, "vol %u reserved %llu\n", i, (unsigned long long)fs.vol[i].reservado);
    for (i = 0; i < DISKS; i++)
        put(t, size, "disk %u uses %u changes %08x log %08x writes %u flushes %u\n", i, fat_uses(i), disk_changes(i),
            disks[i].log, disks[i].writes, disks[i].flushes);
    for (i = h = 0; i < FILES_MAX_ARCHIVOS; i++) {
        const struct files_archivo *a = files_ram_archivo(&ram, i);

        for (k = 0; a != 0 && k < a->largo; k++)
            h += (uint8_t)a->nombre[k] * (k + 1u) * (uint32_t)(a->tam + 7u);
    }
    put(t, size, "ram %u\n", h);
}

/* What is taken of the tables: nothing, once every process has ended. */
static unsigned tables_taken(void)
{
    unsigned i, n = 0;

    for (i = 0; i < FILES_MAX_ABIERTOS; i++)
        n += (unsigned)fs.ab[i].usado + (unsigned)fs.ent[i].usada;
    for (i = 0; i < FILES_HOLDS; i++)
        n += (unsigned)fs.ret[i].usado;
    for (i = 0; i < GEN_MAX_TASKS * GEN_MAX_THREADS; i++)
        n += reserva[i].bytes != 0;
    for (i = 0; i < fs.nvol; i++)
        n += fs.vol[i].reservado != 0;
    return n + fat_uses(0) + fat_uses(1) + kal42_defer_in_use();
}
