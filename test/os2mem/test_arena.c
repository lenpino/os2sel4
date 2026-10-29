/*
 * Host tests of lib/os2mem/arena.c and flags.c (Spec S5, R3, moved by Spec
 * S8, R4; D-80, D-81): first hole, 64 KB alignment, meeting of the arenas,
 * overlaps, release and reuse, and flags; since Spec S6b (R2, test 7), the
 * global limit of D-157.
 */

#include <string.h>

#include "arena.h"
#include "flags.h"
#include "gen_errors.h"
#include "prueba.h"

int prueba_fallas;
int prueba_checks;

static struct arena a;

#define RW (PAG_READ | PAG_WRITE)

static uint32_t privada(uint32_t size, uint32_t *base)
{
    return arena_reservar(&a, ARENA_PRIVADA, size, 0, RW, ARENA_ORIGEN_ALLOC, base);
}

static uint32_t compartida(uint32_t size, uint32_t *base)
{
    return arena_reservar(&a, ARENA_COMPARTIDA, size, 0, RW, ARENA_ORIGEN_MAP, base);
}

static void redondeos(void)
{
    CHECK_EQ(arena_redondear_grano(1), 0x10000);
    CHECK_EQ(arena_redondear_grano(0x10000), 0x10000);
    CHECK_EQ(arena_redondear_grano(0x11000), 0x20000);
    CHECK_EQ(arena_redondear_grano(0xFFFFFFFFu), 0);
    CHECK_EQ(arena_redondear_pagina(1), 0x1000);
    CHECK_EQ(arena_redondear_pagina(0x11000), 0x11000);
    CHECK_EQ(arena_redondear_pagina(0xFFFFF001u), 0);
}

/* The private one grows from 0x10000 with aligned 64 KB reservations. */
static void primer_hueco_privado(void)
{
    uint32_t b = 0;

    arena_init(&a);
    CHECK_EQ(privada(1, &b), 0);
    CHECK_EQ(b, 0x10000);
    CHECK_EQ(a.r[0].size, 0x10000);
    CHECK_EQ(privada(0x11000, &b), 0);
    CHECK_EQ(b, 0x20000);
    CHECK_EQ(a.r[1].size, 0x20000);
    CHECK_EQ(privada(0x10000, &b), 0);
    CHECK_EQ(b, 0x40000);
    CHECK_EQ(a.n, 3);
    CHECK_EQ(b % ARENA_GRANO, 0);
}

/* The shared one grows from 0x20000000 downwards. */
static void primer_hueco_compartido(void)
{
    uint32_t b = 0;

    arena_init(&a);
    CHECK_EQ(compartida(0x1000, &b), 0);
    CHECK_EQ(b, 0x1FFF0000);
    CHECK_EQ(compartida(0x30000, &b), 0);
    CHECK_EQ(b, 0x1FFC0000);
    CHECK_EQ(privada(0x10000, &b), 0);
    CHECK_EQ(b, 0x10000);
    /* Order by base. */
    CHECK_EQ(a.r[0].base, 0x10000);
    CHECK_EQ(a.r[1].base, 0x1FFC0000);
    CHECK_EQ(a.r[2].base, 0x1FFF0000);
}

/* A freed hole is reused; a small one is skipped. */
static void liberacion_y_reutilizacion(void)
{
    uint32_t b1 = 0, b2 = 0, b3 = 0, b = 0;

    arena_init(&a);
    CHECK_EQ(privada(0x10000, &b1), 0);
    CHECK_EQ(privada(0x20000, &b2), 0);
    CHECK_EQ(privada(0x10000, &b3), 0);
    CHECK_EQ(b2, 0x20000);
    CHECK_EQ(b3, 0x40000);
    arena_quitar(&a, arena_buscar(&a, b2));
    CHECK_EQ(a.n, 2);
    CHECK_EQ(arena_buscar(&a, b2), -1);
    /* 192 KB does not fit in the 128 KB hole: it goes after b3. */
    CHECK_EQ(privada(0x30000, &b), 0);
    CHECK_EQ(b, 0x50000);
    /* 64 KB does fit: first hole. */
    CHECK_EQ(privada(0x10000, &b), 0);
    CHECK_EQ(b, 0x20000);
    CHECK_EQ(privada(0x10000, &b), 0);
    CHECK_EQ(b, 0x30000);
    CHECK_EQ(privada(0x10000, &b), 0);
    CHECK_EQ(b, 0x80000);
    /* Shared: freed hole at the top. */
    CHECK_EQ(compartida(0x10000, &b1), 0);
    CHECK_EQ(compartida(0x10000, &b2), 0);
    CHECK_EQ(b2, 0x1FFE0000);
    arena_quitar(&a, arena_buscar(&a, b1));
    CHECK_EQ(compartida(0x10000, &b), 0);
    CHECK_EQ(b, 0x1FFF0000);
    /* Invalid indices change nothing. */
    b = a.n;
    arena_quitar(&a, -1);
    arena_quitar(&a, (int)a.n);
    CHECK_EQ(a.n, b);
}

/* The arenas meet: no hole, ERROR_NOT_ENOUGH_MEMORY. */
static void encuentro_de_las_arenas(void)
{
    uint32_t b = 0, total = ARENA_TOPE - ARENA_BASE;

    arena_init(&a);
    CHECK_EQ(compartida(0x10000000, &b), 0);
    CHECK_EQ(b, 0x10000000);
    CHECK_EQ(privada(0x10000000 - 2 * 0x10000, &b), 0);
    CHECK_EQ(b, ARENA_BASE);
    /* A single 64 KB hole is left between them. */
    CHECK_EQ(privada(0x20000, &b), ERROR_NOT_ENOUGH_MEMORY);
    CHECK_EQ(compartida(0x20000, &b), ERROR_NOT_ENOUGH_MEMORY);
    CHECK_EQ(compartida(0x10000, &b), 0);
    CHECK_EQ(b, 0x0FFF0000);
    CHECK_EQ(privada(1, &b), ERROR_NOT_ENOUGH_MEMORY);
    CHECK_EQ(compartida(1, &b), ERROR_NOT_ENOUGH_MEMORY);
    CHECK_EQ(a.n, 3);
    /* The whole tiled region at once, and something larger. */
    arena_init(&a);
    CHECK_EQ(privada(total, &b), 0);
    CHECK_EQ(b, ARENA_BASE);
    arena_init(&a);
    CHECK_EQ(privada(total + 1, &b), ERROR_NOT_ENOUGH_MEMORY);
    CHECK_EQ(compartida(0xFFFFFFFFu, &b), ERROR_NOT_ENOUGH_MEMORY);
    CHECK_EQ(a.n, 0);
}

static void tabla_llena(void)
{
    uint32_t b = 0, i;

    arena_init(&a);
    for (i = 0; i < ARENA_MAX_RESERVAS; i++)
        CHECK_EQ(privada(1, &b), 0);
    CHECK_EQ(privada(1, &b), ERROR_NOT_ENOUGH_MEMORY);
    CHECK_EQ(arena_reservar_en(&a, 0x1C000000, 1, 0, RW, ARENA_ORIGEN_MAP), ERROR_NOT_ENOUGH_MEMORY);
    arena_quitar(&a, 5);
    CHECK_EQ(privada(1, &b), 0);
    CHECK_EQ(b, 0x10000 + 5 * 0x10000);
}

/* Reservation at a given address (facade objects): alignment, limits and overlaps. */
static void reserva_en_direccion(void)
{
    uint32_t b = 0;

    arena_init(&a);
    CHECK_EQ(arena_reservar_en(&a, 0x10000, 0x3000, 0x3000, RW, ARENA_ORIGEN_MAP), 0);
    CHECK_EQ(a.r[0].size, 0x10000);
    CHECK_EQ(a.r[0].committed, 0x3000);
    CHECK_EQ(a.r[0].origen, ARENA_ORIGEN_MAP);
    CHECK_EQ(arena_reservar_en(&a, 0x1C000000, 0x20000, 0x11000, RW, ARENA_ORIGEN_MAP), 0);
    /* 64 KB alignment. */
    CHECK_EQ(arena_reservar_en(&a, 0x31000, 0x1000, 0, RW, ARENA_ORIGEN_MAP), ERROR_INVALID_PARAMETER);
    /* Outside the arenas. */
    CHECK_EQ(arena_reservar_en(&a, 0, 0x1000, 0, RW, ARENA_ORIGEN_MAP), ERROR_INVALID_PARAMETER);
    CHECK_EQ(arena_reservar_en(&a, ARENA_TOPE, 0x1000, 0, RW, ARENA_ORIGEN_MAP), ERROR_INVALID_PARAMETER);
    CHECK_EQ(arena_reservar_en(&a, 0x1FFF0000, 0x10001, 0, RW, ARENA_ORIGEN_MAP), ERROR_INVALID_PARAMETER);
    CHECK_EQ(arena_reservar_en(&a, 0x1FFF0000, 0xFFFFFFFFu, 0, RW, ARENA_ORIGEN_MAP), ERROR_INVALID_PARAMETER);
    CHECK_EQ(arena_reservar_en(&a, 0xF0000000u, 0x2000, 0, RW, ARENA_ORIGEN_MAP), ERROR_INVALID_PARAMETER);
    /* Overlaps with the reservation rounded to 64 KB. */
    CHECK_EQ(arena_reservar_en(&a, 0x10000, 0x1000, 0, RW, ARENA_ORIGEN_MAP), ERROR_INVALID_PARAMETER);
    CHECK_EQ(arena_reservar_en(&a, 0x1C010000, 0x1000, 0, RW, ARENA_ORIGEN_MAP), ERROR_INVALID_PARAMETER);
    CHECK_EQ(arena_reservar_en(&a, 0x1BFF0000, 0x20000, 0, RW, ARENA_ORIGEN_MAP), ERROR_INVALID_PARAMETER);
    CHECK_EQ(arena_reservar_en(&a, 0x1BFF0000, 0x10000, 0, RW, ARENA_ORIGEN_MAP), 0);
    CHECK_EQ(arena_reservar_en(&a, 0x20000, 0x10000, 0, RW, ARENA_ORIGEN_MAP), 0);
    /* Size 0 and commit larger than the reservation. */
    CHECK_EQ(arena_reservar_en(&a, 0x100000, 0, 0, RW, ARENA_ORIGEN_MAP), ERROR_INVALID_PARAMETER);
    CHECK_EQ(arena_reservar_en(&a, 0x100000, 0x1000, 0x11000, RW, ARENA_ORIGEN_MAP), ERROR_INVALID_PARAMETER);
    CHECK_EQ(arena_reservar(&a, ARENA_PRIVADA, 0, 0, RW, ARENA_ORIGEN_ALLOC, &b), ERROR_INVALID_PARAMETER);
    CHECK_EQ(a.n, 4);
    /* The private one skips the reservations made with map. */
    CHECK_EQ(privada(0x10000, &b), 0);
    CHECK_EQ(b, 0x30000);
}

/* Committed range (load_map). */
static void rango_comprometido(void)
{
    uint32_t b = 0;

    arena_init(&a);
    CHECK_EQ(arena_reservar_en(&a, 0x10000, 0x3000, 0x3000, RW, ARENA_ORIGEN_MAP), 0);
    CHECK_EQ(arena_reservar(&a, ARENA_PRIVADA, 0x11000, 0x11000, RW, ARENA_ORIGEN_ALLOC, &b), 0);
    CHECK_EQ(arena_reservar(&a, ARENA_PRIVADA, 0x10000, 0, RW, ARENA_ORIGEN_ALLOC, &b), 0);
    CHECK_EQ(arena_comprometido(&a, 0x10000, 0x3000), 0);
    CHECK_EQ(arena_comprometido(&a, 0x12000, 0x1000), 0);
    CHECK_EQ(arena_comprometido(&a, 0x10000, 0x4000), -1);
    CHECK_EQ(arena_comprometido(&a, 0x13000, 0x1000), -1);
    CHECK_EQ(arena_comprometido(&a, 0x20000, 0x11000), 1);
    CHECK_EQ(arena_comprometido(&a, 0x30000, 0x1000), 1);
    CHECK_EQ(arena_comprometido(&a, 0x31000, 0x1000), -1);
    /* No commit. */
    CHECK_EQ(arena_comprometido(&a, 0x40000, 0x1000), -1);
    /* size 0 and overflows. */
    CHECK_EQ(arena_comprometido(&a, 0x10000, 0), -1);
    CHECK_EQ(arena_comprometido(&a, 0x10000, 0xFFFFFFFFu), -1);
    CHECK_EQ(arena_comprometido(&a, 0xFFFFF000u, 0x2000), -1);
    CHECK_EQ(arena_comprometido(&a, 0, 0x1000), -1);
}

/* Global floor (D-157): it only goes down, by first hole from the top. */
static void global_asignacion(void)
{
    struct arena_global g;
    uint32_t b = 0;

    arena_global_init(&g);
    CHECK_EQ(g.piso, ARENA_TOPE);
    g.tlm = 0;   /* the floor alone; the thread-local memory block is global_tlm */
    CHECK_EQ(arena_global_asignar(&g, 0x11000, ARENA_BASE, &b), 0);
    CHECK_EQ(b, ARENA_TOPE - 0x20000);
    CHECK_EQ(g.piso, b);
    CHECK_EQ(arena_global_asignar(&g, 0x10000, ARENA_BASE, &b), 0);
    CHECK_EQ(b, ARENA_TOPE - 0x30000);
    CHECK_EQ(arena_global_asignar(&g, 0, ARENA_BASE, &b), ERROR_INVALID_PARAMETER);
    CHECK_EQ(arena_global_asignar(&g, 0xFFFFFFFFu, ARENA_BASE, &b), ERROR_NOT_ENOUGH_MEMORY);
    CHECK_EQ(g.piso, ARENA_TOPE - 0x30000);

    /* It reaches the ceiling of a live process: fails and the floor stays. */
    CHECK_EQ(arena_global_asignar(&g, 0x20000, ARENA_TOPE - 0x40000, &b), ERROR_NOT_ENOUGH_MEMORY);
    CHECK_EQ(g.piso, ARENA_TOPE - 0x30000);
    CHECK_EQ(arena_global_asignar(&g, 0x10000, ARENA_TOPE - 0x40000, &b), 0);
    CHECK_EQ(b, ARENA_TOPE - 0x40000);

    /* The arena runs out: exactly down to ARENA_BASE and no further. */
    CHECK_EQ(arena_global_asignar(&g, g.piso - ARENA_BASE, ARENA_BASE, &b), 0);
    CHECK_EQ(b, ARENA_BASE);
    CHECK_EQ(arena_global_asignar(&g, 0x10000, ARENA_BASE, &b), ERROR_NOT_ENOUGH_MEMORY);
    CHECK_EQ(g.piso, ARENA_BASE);
}

/* Test 7 of S6b: no private reservation goes above the global floor. */
static void global_limite_privado(void)
{
    struct arena_global g;
    uint32_t b = 0;

    arena_global_init(&g);
    g.tlm = 0;   /* the floor alone; the thread-local memory block is global_tlm */
    arena_init_global(&a, &g);
    CHECK_EQ(arena_limite(&a), ARENA_TOPE);
    CHECK_EQ(arena_techo(&a), ARENA_BASE);
    g.piso = 0x00100000u;
    CHECK_EQ(arena_limite(&a), 0x00100000u);

    /* First hole: up to the floor, not to ARENA_TOPE. */
    CHECK_EQ(privada(0xE0000, &b), 0);
    CHECK_EQ(b, 0x10000);
    CHECK_EQ(arena_techo(&a), 0xF0000);
    CHECK_EQ(privada(0x20000, &b), ERROR_NOT_ENOUGH_MEMORY);
    CHECK_EQ(privada(0x10000, &b), 0);
    CHECK_EQ(b, 0xF0000);
    CHECK_EQ(arena_techo(&a), 0x00100000u);
    CHECK_EQ(privada(0x10000, &b), ERROR_NOT_ENOUGH_MEMORY);
    CHECK_EQ(a.n, 2);

    /* The shared side of the table also starts below the floor. */
    arena_init_global(&a, &g);
    CHECK_EQ(compartida(0x10000, &b), 0);
    CHECK_EQ(b, 0xF0000);

    /* At a given address: crossing the floor is lack of memory. */
    arena_init_global(&a, &g);
    CHECK_EQ(arena_reservar_en(&a, 0xF0000, 0x20000, 0, RW, ARENA_ORIGEN_MAP), ERROR_NOT_ENOUGH_MEMORY);
    CHECK_EQ(arena_reservar_en(&a, 0x00100000u, 0x10000, 0, RW, ARENA_ORIGEN_MAP), ERROR_NOT_ENOUGH_MEMORY);
    CHECK_EQ(arena_reservar_en(&a, 0xF0000, 0x10000, 0, RW, ARENA_ORIGEN_MAP), 0);
    CHECK_EQ(a.n, 1);
    /* Outside the tiled region it is still an invalid parameter. */
    CHECK_EQ(arena_reservar_en(&a, ARENA_TOPE, 0x10000, 0, RW, ARENA_ORIGEN_MAP), ERROR_INVALID_PARAMETER);

    /* Largest hole below the floor (DosQuerySysInfo index 20). */
    arena_init_global(&a, &g);
    CHECK_EQ(arena_mayor_hueco(&a), 0x00100000u - ARENA_BASE);
    CHECK_EQ(arena_reservar_en(&a, 0x40000, 0x10000, 0, RW, ARENA_ORIGEN_MAP), 0);
    CHECK_EQ(arena_mayor_hueco(&a), 0x00100000u - 0x50000);
    CHECK_EQ(arena_reservar_en(&a, 0xA0000, 0x60000, 0, RW, ARENA_ORIGEN_MAP), 0);
    CHECK_EQ(arena_mayor_hueco(&a), 0x50000);

    /* Without global, the limit is ARENA_TOPE (S5 and S4 behavior). */
    arena_init(&a);
    CHECK_EQ(arena_limite(&a), ARENA_TOPE);
    CHECK_EQ(arena_reservar_en(&a, 0x00100000u, 0x10000, 0, RW, ARENA_ORIGEN_MAP), 0);
}

/*
 * Spec S10, R6 (D-193, D-206): the 64 KB thread-local memory block of the
 * global arena, in every process table, skipped by both sides and by the DLL
 * regions, which it does not move while they fit above it.
 */
static void global_tlm(void)
{
    struct arena_global g;
    uint32_t b = 0;

    arena_global_init(&g);
    CHECK_EQ(g.tlm, ARENA_TLM);
    arena_init_global(&a, &g);
    CHECK_EQ(a.n, 1);
    CHECK_EQ(a.r[0].base, ARENA_TLM);
    CHECK_EQ(a.r[0].size, ARENA_GRANO);
    CHECK_EQ(a.r[0].committed, 0);
    CHECK_EQ(a.r[0].origen, ARENA_ORIGEN_TLM);
    CHECK_EQ(arena_buscar(&a, ARENA_TLM), 0);
    CHECK_EQ(arena_techo(&a), ARENA_BASE);   /* not counted */
    CHECK_EQ(arena_reservar_en(&a, ARENA_TLM, 0x10000, 0, RW, ARENA_ORIGEN_MAP), ERROR_INVALID_PARAMETER);
    /* The private side fills up to the block and goes on above it. */
    CHECK_EQ(privada(ARENA_TLM - ARENA_BASE, &b), 0);
    CHECK_EQ(b, ARENA_BASE);
    CHECK_EQ(privada(0x10000, &b), 0);
    CHECK_EQ(b, ARENA_TLM + ARENA_GRANO);
    /* The shared side, from the top, stops right above it. */
    arena_init_global(&a, &g);
    CHECK_EQ(compartida(ARENA_TOPE - ARENA_TLM - ARENA_GRANO, &b), 0);
    CHECK_EQ(b, ARENA_TLM + ARENA_GRANO);
    CHECK_EQ(compartida(0x10000, &b), 0);
    CHECK_EQ(b, ARENA_TLM - 0x10000);

    /* DLL regions: right above the block, then right below it. */
    arena_global_init(&g);
    g.piso = ARENA_TLM + 0x20000;
    CHECK_EQ(arena_global_asignar(&g, 0x10000, ARENA_BASE, &b), 0);
    CHECK_EQ(b, ARENA_TLM + ARENA_GRANO);
    CHECK_EQ(arena_global_asignar(&g, 0x20000, ARENA_BASE, &b), 0);
    CHECK_EQ(b, ARENA_TLM - 0x20000);
    CHECK_EQ(g.piso, ARENA_TLM - 0x20000);
    /* A process tied before the floor went below the block keeps it, above its limit. */
    arena_global_init(&g);
    arena_init_global(&a, &g);
    g.piso = ARENA_TLM - 0x20000;
    CHECK_EQ(arena_mayor_hueco(&a), ARENA_TLM - 0x20000 - ARENA_BASE);
    CHECK_EQ(privada(ARENA_TLM - 0x20000 - ARENA_BASE, &b), 0);
    CHECK_EQ(privada(0x10000, &b), ERROR_NOT_ENOUGH_MEMORY);
    /* A process tied afterwards does not get it. */
    arena_init_global(&a, &g);
    CHECK_EQ(a.n, 0);
    /* The ceiling of a live process ignores the block: a DLL can go right above it. */
    arena_global_init(&g);
    arena_init_global(&a, &g);
    CHECK_EQ(privada(0x10000, &b), 0);
    g.piso = ARENA_TLM + 0x20000;
    CHECK_EQ(arena_global_asignar(&g, 0x10000, arena_techo(&a), &b), 0);
    CHECK_EQ(b, ARENA_TLM + ARENA_GRANO);
}

static void flags_de_alloc(void)
{
    struct flags_mem f;

    memset(&f, 0x55, sizeof f);
    CHECK_EQ(flags_alloc(PAG_READ | PAG_WRITE | PAG_COMMIT, &f), 0);
    CHECK_EQ(f.escritura, 1);
    CHECK_EQ(f.compromiso, 1);
    CHECK_EQ(flags_alloc(PAG_READ, &f), 0);
    CHECK_EQ(f.escritura, 0);
    CHECK_EQ(f.compromiso, 0);
    CHECK_EQ(flags_alloc(PAG_EXECUTE, &f), 0);
    CHECK_EQ(flags_alloc(PAG_WRITE, &f), 0);
    CHECK_EQ(f.escritura, 1);
    /* OBJ_TILE and OBJ_ANY are accepted and change nothing (D-80). */
    CHECK_EQ(flags_alloc(PAG_READ | OBJ_TILE | OBJ_ANY, &f), 0);
    CHECK_EQ(f.escritura, 0);
    /* No access, PAG_GUARD and unknown bits (D-81). */
    CHECK_EQ(flags_alloc(0, &f), ERROR_INVALID_PARAMETER);
    CHECK_EQ(flags_alloc(PAG_COMMIT, &f), ERROR_INVALID_PARAMETER);
    CHECK_EQ(flags_alloc(PAG_READ | PAG_GUARD, &f), ERROR_INVALID_PARAMETER);
    CHECK_EQ(flags_alloc(PAG_READ | 0x20u, &f), ERROR_INVALID_PARAMETER);
    CHECK_EQ(flags_alloc(PAG_READ | 0x80u, &f), ERROR_INVALID_PARAMETER);
    CHECK_EQ(flags_alloc(PAG_READ | 0x800u, &f), ERROR_INVALID_PARAMETER);
    CHECK_EQ(flags_alloc(PAG_READ | 0x80000000u, &f), ERROR_INVALID_PARAMETER);
}

static void flags_de_map(void)
{
    struct flags_mem f;

    CHECK_EQ(flags_map(PAG_READ | PAG_WRITE, &f), 0);
    CHECK_EQ(f.escritura, 1);
    CHECK_EQ(f.compromiso, 1);
    CHECK_EQ(flags_map(PAG_READ | PAG_EXECUTE | PAG_COMMIT, &f), 0);
    CHECK_EQ(f.escritura, 0);
    CHECK_EQ(f.compromiso, 1);
    CHECK_EQ(flags_map(0, &f), ERROR_INVALID_PARAMETER);
    CHECK_EQ(flags_map(PAG_READ | PAG_GUARD, &f), ERROR_INVALID_PARAMETER);
    CHECK_EQ(flags_map(PAG_READ | 0x100u, &f), ERROR_INVALID_PARAMETER);
}

int main(void)
{
    PRUEBA(redondeos);
    PRUEBA(primer_hueco_privado);
    PRUEBA(primer_hueco_compartido);
    PRUEBA(liberacion_y_reutilizacion);
    PRUEBA(encuentro_de_las_arenas);
    PRUEBA(tabla_llena);
    PRUEBA(reserva_en_direccion);
    PRUEBA(rango_comprometido);
    PRUEBA(global_asignacion);
    PRUEBA(global_limite_privado);
    PRUEBA(global_tlm);
    PRUEBA(flags_de_alloc);
    PRUEBA(flags_de_map);
    return PRUEBA_FIN();
}
