/*
 * Tarea OS/2 de prueba de la imagen S5 (Spec S5, "Pruebas"; solo en B). No
 * ejecuta seL4_VMEnter: su hilo 1 comprueba la memoria del invitado por la
 * ventana host (D-18), DosAllocMem y DosFreeMem por os2mem con su badge de
 * hilo OS/2 (desde la enmienda S8 los atiende la fachada, s5test, con
 * lib/os2mem/) y, desde la enmienda S4, el mapa de páginas (D-86). Imprime «S5 probe OK» o «S5 probe
 * FALLA <paso>» en COM2 y lee la dirección 0 de la ventana host (sin mapear),
 * lo que provoca el fallo que espera s5test.
 */

#include "flags.h"
#include "gen_errors.h"
#include "gen_os2mem_client.h"
#include "gen_vmctl_client.h"
#include "os2sel4_boot.h"
#include "s5.h"

#define RW (PAG_READ | PAG_WRITE)

static volatile uint32_t *invitado(uint32_t dir)
{
    return (volatile uint32_t *)(os2sel4_boot()->guest_window + dir);
}

/* Verdadero si [dir, dir + n) del invitado está en cero. */
static int en_cero(uint32_t dir, uint32_t n)
{
    volatile uint32_t *p = invitado(dir);
    uint32_t i;

    for (i = 0; i < n / 4; i++) {
        if (p[i] != 0)
            return 0;
    }
    return 1;
}

/* Bits de la página de dir en el mapa de páginas de la tarea (D-86). */
static uint32_t mapa(uint32_t dir)
{
    return OS2SEL4_PAGE_BITS((const volatile uint8_t *)OS2SEL4_PAGE_MAP, dir / 0x1000u);
}

static void llenar(uint32_t dir, uint32_t n)
{
    volatile uint32_t *p = invitado(dir);
    uint32_t i;

    for (i = 0; i < n / 4; i++)
        p[i] = ~S5_PATRON(i);
}

/* Devuelve 0 si todo coincide, o el número del primer paso que falla. */
static int probar(void)
{
    volatile uint32_t *obj = invitado(S5_OBJ_DIR);
    uint32_t i, addr = 0, addr2 = 0, addr3 = 0, a = 0, espacios;
    uint64_t libres, usados;

    /* 1. El patrón que escribió s5test por la ventana de carga. */
    for (i = 0; i < S5_OBJ_SIZE / 4; i++) {
        if (obj[i] != S5_PATRON(i))
            return 1;
    }
    /* 2. La GDT del hilo, reservada por la fachada y en cero (S4 la escribirá; D-76, D-131). */
    if (!en_cero(0xF0000000u + os2sel4_tid() * 0x2000u, 0x2000))
        return 2;
    /* 3. Reserva comprometida: 64 KB alineada, sobre el objeto de map, en cero. */
    if (gen_os2mem_alloc(0x11000, RW | PAG_COMMIT, &addr) != 0 || addr % 0x10000 != 0 || addr < 0x20000 ||
        !en_cero(addr, 0x11000))
        return 3;
    llenar(addr, 0x11000);
    /* 4. Sin compromiso: la siguiente reserva de 64 KB (la anterior ocupa 128 KB). */
    if (gen_os2mem_alloc(0x10000, RW, &addr2) != 0 || addr2 != addr + 0x20000)
        return 4;
    /* 5. Tamaño 0, sin acceso y PAG_GUARD (D-81). */
    if (gen_os2mem_alloc(0, RW, &a) != ERROR_INVALID_PARAMETER || gen_os2mem_alloc(0x1000, 0, &a) != ERROR_INVALID_PARAMETER ||
        gen_os2mem_alloc(0x1000, PAG_READ | PAG_GUARD, &a) != ERROR_INVALID_PARAMETER)
        return 5;
    /* 6. free solo de la base de una reserva de alloc. */
    if (gen_os2mem_free(addr + 0x1000) != ERROR_INVALID_ADDRESS || gen_os2mem_free(addr) != 0 ||
        gen_os2mem_free(addr) != ERROR_INVALID_ADDRESS || gen_os2mem_free(S5_OBJ_DIR) != ERROR_INVALID_ADDRESS)
        return 6;
    /* 7. Reutilización: la misma dirección, con un frame en cero. */
    if (gen_os2mem_alloc(0x1000, RW | PAG_COMMIT, &addr3) != 0 || addr3 != addr || !en_cero(addr3, 0x1000))
        return 7;
    /* 8. vmctl solo para la personalidad (D-131). */
    if (gen_vmctl_stats(&libres, &usados, &espacios) != OS_ACCESS_DENIED)
        return 8;
    /* 10. Mapa de páginas (D-86, enmienda S4): comprometida y escribible según el objeto y alloc. */
    for (i = 0; i < S5_OBJ_SIZE; i += 0x1000) {
        if (mapa(S5_OBJ_DIR + i) != (OS2SEL4_PAGE_COMMITTED | OS2SEL4_PAGE_WRITABLE))
            return 10;
    }
    if (mapa(S5_OBJ_DIR + S5_OBJ_SIZE) != 0 || mapa(0) != 0 ||
        mapa(0xF0000000u + os2sel4_tid() * 0x2000u) != OS2SEL4_PAGE_COMMITTED ||
        mapa(0xF0000000u + os2sel4_tid() * 0x2000u + 0x1000u) != OS2SEL4_PAGE_COMMITTED ||
        mapa(addr3) != (OS2SEL4_PAGE_COMMITTED | OS2SEL4_PAGE_WRITABLE) || mapa(addr + 0x1000) != 0 ||
        mapa(addr + 0x10000) != 0 || mapa(addr2) != 0)
        return 10;
    return 0;
}

int main(void)
{
    int paso = probar();

    if (paso == 0) {
        os2sel4_puts("S5 probe OK\n");
    } else {
        os2sel4_puts("S5 probe FALLA ");
        os2sel4_put_dec((uint64_t)paso);
        os2sel4_puts("\n");
    }
    /* 9. Dirección 0 del invitado: sin mapear (D-16). */
    (void)*invitado(0);
    return 0;
}
