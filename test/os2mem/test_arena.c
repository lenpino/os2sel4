/*
 * Pruebas en el host de lib/os2mem/arena.c y flags.c (Spec S5, R3, trasladadas
 * por la Spec S8, R4; D-80, D-81): primer hueco, alineación de 64 KB,
 * encuentro de las arenas, solapes, liberación y reutilización, y flags.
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

/* La privada crece desde 0x10000 con reservas de 64 KB alineadas. */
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

/* La compartida crece desde 0x20000000 hacia abajo. */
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
    /* Orden por base. */
    CHECK_EQ(a.r[0].base, 0x10000);
    CHECK_EQ(a.r[1].base, 0x1FFC0000);
    CHECK_EQ(a.r[2].base, 0x1FFF0000);
}

/* Un hueco liberado se reutiliza; uno pequeño se salta. */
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
    /* 192 KB no cabe en el hueco de 128 KB: va después de b3. */
    CHECK_EQ(privada(0x30000, &b), 0);
    CHECK_EQ(b, 0x50000);
    /* 64 KB sí cabe: primer hueco. */
    CHECK_EQ(privada(0x10000, &b), 0);
    CHECK_EQ(b, 0x20000);
    CHECK_EQ(privada(0x10000, &b), 0);
    CHECK_EQ(b, 0x30000);
    CHECK_EQ(privada(0x10000, &b), 0);
    CHECK_EQ(b, 0x80000);
    /* Compartida: hueco liberado arriba. */
    CHECK_EQ(compartida(0x10000, &b1), 0);
    CHECK_EQ(compartida(0x10000, &b2), 0);
    CHECK_EQ(b2, 0x1FFE0000);
    arena_quitar(&a, arena_buscar(&a, b1));
    CHECK_EQ(compartida(0x10000, &b), 0);
    CHECK_EQ(b, 0x1FFF0000);
    /* Índices inválidos no cambian nada. */
    b = a.n;
    arena_quitar(&a, -1);
    arena_quitar(&a, (int)a.n);
    CHECK_EQ(a.n, b);
}

/* Las arenas se encuentran: sin hueco, ERROR_NOT_ENOUGH_MEMORY. */
static void encuentro_de_las_arenas(void)
{
    uint32_t b = 0, total = ARENA_TOPE - ARENA_BASE;

    arena_init(&a);
    CHECK_EQ(compartida(0x10000000, &b), 0);
    CHECK_EQ(b, 0x10000000);
    CHECK_EQ(privada(0x10000000 - 2 * 0x10000, &b), 0);
    CHECK_EQ(b, ARENA_BASE);
    /* Queda un único hueco de 64 KB entre ambas. */
    CHECK_EQ(privada(0x20000, &b), ERROR_NOT_ENOUGH_MEMORY);
    CHECK_EQ(compartida(0x20000, &b), ERROR_NOT_ENOUGH_MEMORY);
    CHECK_EQ(compartida(0x10000, &b), 0);
    CHECK_EQ(b, 0x0FFF0000);
    CHECK_EQ(privada(1, &b), ERROR_NOT_ENOUGH_MEMORY);
    CHECK_EQ(compartida(1, &b), ERROR_NOT_ENOUGH_MEMORY);
    CHECK_EQ(a.n, 3);
    /* Toda la región tiled de una vez, y algo mayor. */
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

/* Reserva en dirección dada (objetos de la fachada): alineación, límites y solapes. */
static void reserva_en_direccion(void)
{
    uint32_t b = 0;

    arena_init(&a);
    CHECK_EQ(arena_reservar_en(&a, 0x10000, 0x3000, 0x3000, RW, ARENA_ORIGEN_MAP), 0);
    CHECK_EQ(a.r[0].size, 0x10000);
    CHECK_EQ(a.r[0].committed, 0x3000);
    CHECK_EQ(a.r[0].origen, ARENA_ORIGEN_MAP);
    CHECK_EQ(arena_reservar_en(&a, 0x1C000000, 0x20000, 0x11000, RW, ARENA_ORIGEN_MAP), 0);
    /* Alineación de 64 KB. */
    CHECK_EQ(arena_reservar_en(&a, 0x31000, 0x1000, 0, RW, ARENA_ORIGEN_MAP), ERROR_INVALID_PARAMETER);
    /* Fuera de las arenas. */
    CHECK_EQ(arena_reservar_en(&a, 0, 0x1000, 0, RW, ARENA_ORIGEN_MAP), ERROR_INVALID_PARAMETER);
    CHECK_EQ(arena_reservar_en(&a, ARENA_TOPE, 0x1000, 0, RW, ARENA_ORIGEN_MAP), ERROR_INVALID_PARAMETER);
    CHECK_EQ(arena_reservar_en(&a, 0x1FFF0000, 0x10001, 0, RW, ARENA_ORIGEN_MAP), ERROR_INVALID_PARAMETER);
    CHECK_EQ(arena_reservar_en(&a, 0x1FFF0000, 0xFFFFFFFFu, 0, RW, ARENA_ORIGEN_MAP), ERROR_INVALID_PARAMETER);
    CHECK_EQ(arena_reservar_en(&a, 0xF0000000u, 0x2000, 0, RW, ARENA_ORIGEN_MAP), ERROR_INVALID_PARAMETER);
    /* Solapes con la reserva redondeada a 64 KB. */
    CHECK_EQ(arena_reservar_en(&a, 0x10000, 0x1000, 0, RW, ARENA_ORIGEN_MAP), ERROR_INVALID_PARAMETER);
    CHECK_EQ(arena_reservar_en(&a, 0x1C010000, 0x1000, 0, RW, ARENA_ORIGEN_MAP), ERROR_INVALID_PARAMETER);
    CHECK_EQ(arena_reservar_en(&a, 0x1BFF0000, 0x20000, 0, RW, ARENA_ORIGEN_MAP), ERROR_INVALID_PARAMETER);
    CHECK_EQ(arena_reservar_en(&a, 0x1BFF0000, 0x10000, 0, RW, ARENA_ORIGEN_MAP), 0);
    CHECK_EQ(arena_reservar_en(&a, 0x20000, 0x10000, 0, RW, ARENA_ORIGEN_MAP), 0);
    /* Tamaño 0 y compromiso mayor que la reserva. */
    CHECK_EQ(arena_reservar_en(&a, 0x100000, 0, 0, RW, ARENA_ORIGEN_MAP), ERROR_INVALID_PARAMETER);
    CHECK_EQ(arena_reservar_en(&a, 0x100000, 0x1000, 0x11000, RW, ARENA_ORIGEN_MAP), ERROR_INVALID_PARAMETER);
    CHECK_EQ(arena_reservar(&a, ARENA_PRIVADA, 0, 0, RW, ARENA_ORIGEN_ALLOC, &b), ERROR_INVALID_PARAMETER);
    CHECK_EQ(a.n, 4);
    /* La privada salta las reservas hechas con map. */
    CHECK_EQ(privada(0x10000, &b), 0);
    CHECK_EQ(b, 0x30000);
}

/* Rango comprometido (load_map). */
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
    /* Sin compromiso. */
    CHECK_EQ(arena_comprometido(&a, 0x40000, 0x1000), -1);
    /* size 0 y desbordes. */
    CHECK_EQ(arena_comprometido(&a, 0x10000, 0), -1);
    CHECK_EQ(arena_comprometido(&a, 0x10000, 0xFFFFFFFFu), -1);
    CHECK_EQ(arena_comprometido(&a, 0xFFFFF000u, 0x2000), -1);
    CHECK_EQ(arena_comprometido(&a, 0, 0x1000), -1);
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
    /* OBJ_TILE y OBJ_ANY se aceptan y no cambian nada (D-80). */
    CHECK_EQ(flags_alloc(PAG_READ | OBJ_TILE | OBJ_ANY, &f), 0);
    CHECK_EQ(f.escritura, 0);
    /* Sin acceso, PAG_GUARD y bits desconocidos (D-81). */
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
    PRUEBA(flags_de_alloc);
    PRUEBA(flags_de_map);
    return PRUEBA_FIN();
}
