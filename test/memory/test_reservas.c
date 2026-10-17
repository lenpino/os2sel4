/*
 * Pruebas en el host de servers/memory/reservas.c (Spec S8, R4; D-131):
 * dirección exacta, primer hueco con alineación, rangos por backend,
 * solapes, tabla llena, liberación y contención.
 */

#include "prueba.h"
#include "reservas.h"

int prueba_fallas;
int prueba_checks;

#define INV_INI 0x1000ull
#define INV_FIN 0x100000000ull
#define NAT_INI 0x5000000000ull
#define NAT_FIN 0x5100000000ull

static struct reservas rs;

static void exacta(void)
{
    uint64_t b = 0;

    reservas_init(&rs, NAT_INI, NAT_FIN);
    CHECK_EQ(reservas_reservar(&rs, NAT_INI, 0x3000, 0x1000, 1, &b), OS_OK);
    CHECK_EQ(b, NAT_INI);
    /* Ocupado, aunque solo se solape una página. */
    CHECK_EQ(reservas_reservar(&rs, NAT_INI + 0x2000, 0x1000, 0x1000, 1, &b), OS_ALREADY_EXISTS);
    /* Contigua: libre. */
    CHECK_EQ(reservas_reservar(&rs, NAT_INI + 0x3000, 0x1, 0x1000, 1, &b), OS_OK);
    CHECK_EQ(rs.r[1].size, 0x1000);   /* redondeo a página */
    /* No alineada a align. */
    CHECK_EQ(reservas_reservar(&rs, NAT_INI + 0x4000, 0x1000, 0x10000, 1, &b), OS_INVALID_ARGUMENT);
}

static void rangos(void)
{
    uint64_t b = 0;

    reservas_init(&rs, NAT_INI, NAT_FIN);
    CHECK_EQ(reservas_reservar(&rs, 0x10000, 0x1000, 0x1000, 1, &b), OS_INVALID_ADDRESS);
    CHECK_EQ(reservas_reservar(&rs, NAT_FIN, 0x1000, 0x1000, 1, &b), OS_INVALID_ADDRESS);
    CHECK_EQ(reservas_reservar(&rs, NAT_FIN - 0x1000, 0x2000, 0x1000, 1, &b), OS_INVALID_ADDRESS);
    CHECK_EQ(reservas_reservar(&rs, NAT_FIN - 0x1000, 0x1000, 0x1000, 1, &b), OS_OK);
    /* Sin EXACT, una cota menor que el inicio se eleva a él (decisión 35). */
    reservas_init(&rs, NAT_INI, NAT_FIN);
    CHECK_EQ(reservas_reservar(&rs, 0, 0x1000, 0x10000, 0, &b), OS_OK);
    CHECK_EQ(b, NAT_INI);
    CHECK_EQ(reservas_reservar(&rs, 0x10000, 0x1000, 0x10000, 0, &b), OS_OK);
    CHECK_EQ(b, NAT_INI + 0x10000);
    /* Solo una cota desde el final da INVALID_ADDRESS. */
    CHECK_EQ(reservas_reservar(&rs, NAT_FIN, 0x1000, 0x1000, 0, &b), OS_INVALID_ADDRESS);
    CHECK_EQ(reservas_reservar(&rs, ~0ull, 0x1000, 0x1000, 0, &b), OS_INVALID_ADDRESS);
    reservas_init(&rs, INV_INI, INV_FIN);
    CHECK_EQ(reservas_reservar(&rs, 0, 0x1000, 0x1000, 1, &b), OS_INVALID_ADDRESS);   /* exacta: no se eleva */
    CHECK_EQ(reservas_reservar(&rs, 0, 0x1000, 0x1000, 0, &b), OS_OK);
    CHECK_EQ(b, INV_INI);
    CHECK_EQ(reservas_reservar(&rs, 0xF0002000ull, 0x2000, 0x1000, 1, &b), OS_OK);   /* GDT del hilo 1 */
    CHECK_EQ(reservas_reservar(&rs, 0xFFFFF000ull, 0x1000, 0x1000, 1, &b), OS_OK);
}

static void argumentos(void)
{
    uint64_t b = 0;

    reservas_init(&rs, NAT_INI, NAT_FIN);
    CHECK_EQ(reservas_reservar(&rs, NAT_INI, 0, 0x1000, 1, &b), OS_INVALID_ARGUMENT);
    CHECK_EQ(reservas_reservar(&rs, NAT_INI, 0x1000, 0x800, 0, &b), OS_INVALID_ARGUMENT);
    CHECK_EQ(reservas_reservar(&rs, NAT_INI, 0x1000, 0x3000, 0, &b), OS_INVALID_ARGUMENT);
    CHECK_EQ(reservas_reservar(&rs, NAT_INI, ~0ull, 0x1000, 0, &b), OS_INVALID_ARGUMENT);
    CHECK_EQ(rs.n, 0);
}

static void primer_hueco(void)
{
    uint64_t b = 0;

    reservas_init(&rs, INV_INI, INV_FIN);
    CHECK_EQ(reservas_reservar(&rs, 0x10000, 0x11000, 0x10000, 0, &b), OS_OK);
    CHECK_EQ(b, 0x10000);
    /* Desde la misma cota: después de la anterior, alineada a 64 KB. */
    CHECK_EQ(reservas_reservar(&rs, 0x10000, 0x1000, 0x10000, 0, &b), OS_OK);
    CHECK_EQ(b, 0x30000);
    /* Un hueco anterior que alcanza se usa. */
    CHECK_EQ(reservas_reservar(&rs, 0x1000, 0x1000, 0x1000, 0, &b), OS_OK);
    CHECK_EQ(b, 0x1000);
    /* La cota manda: nada por debajo de 0x40000. */
    CHECK_EQ(reservas_reservar(&rs, 0x40001, 0x1000, 0x1000, 0, &b), OS_OK);
    CHECK_EQ(b, 0x41000);
    /* Sin hueco. */
    CHECK_EQ(reservas_reservar(&rs, 0xFFFFF000ull, 0x2000, 0x1000, 0, &b), OS_NO_MEMORY);
}

static void tabla_llena(void)
{
    uint64_t b = 0;
    uint32_t i;

    reservas_init(&rs, NAT_INI, NAT_FIN);
    for (i = 0; i < RESERVAS_MAX; i++)
        CHECK_EQ(reservas_reservar(&rs, NAT_INI + i * 0x2000ull, 0x1000, 0x1000, 1, &b), OS_OK);
    CHECK_EQ(reservas_reservar(&rs, NAT_INI + 0x100000, 0x1000, 0x1000, 1, &b), OS_QUOTA_EXCEEDED);
    CHECK_EQ(reservas_reservar(&rs, NAT_INI, 0x1000, 0x1000, 0, &b), OS_QUOTA_EXCEEDED);
}

static void buscar_contener_quitar(void)
{
    uint64_t b = 0;
    int i;

    reservas_init(&rs, NAT_INI, NAT_FIN);
    CHECK_EQ(reservas_reservar(&rs, NAT_INI + 0x10000, 0x3000, 0x1000, 1, &b), OS_OK);
    CHECK_EQ(reservas_reservar(&rs, NAT_INI, 0x1000, 0x1000, 1, &b), OS_OK);
    CHECK_EQ(rs.r[0].base, NAT_INI);   /* orden por base */
    i = reservas_buscar(&rs, NAT_INI + 0x10000);
    CHECK_EQ(i, 1);
    CHECK_EQ(reservas_buscar(&rs, NAT_INI + 0x11000), -1);
    CHECK_EQ(reservas_contiene(&rs, NAT_INI + 0x11000, 0x2000), 1);
    CHECK_EQ(reservas_contiene(&rs, NAT_INI + 0x11000, 0x3000), -1);
    CHECK_EQ(reservas_contiene(&rs, NAT_INI + 0x11000, 0), -1);
    reservas_quitar(&rs, i);
    CHECK_EQ(rs.n, 1);
    CHECK_EQ(reservas_buscar(&rs, NAT_INI + 0x10000), -1);
    CHECK_EQ(reservas_reservar(&rs, NAT_INI + 0x10000, 0x3000, 0x1000, 1, &b), OS_OK);
}

int main(void)
{
    PRUEBA(exacta);
    PRUEBA(rangos);
    PRUEBA(argumentos);
    PRUEBA(primer_hueco);
    PRUEBA(tabla_llena);
    PRUEBA(buscar_contener_quitar);
    return PRUEBA_FIN();
}
