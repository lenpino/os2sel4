/*
 * Native process of the VGA text image (Spec H8, R3; D-308, D-312, 2). It
 * calls the text service of console through the generated client; console
 * draws on the VGA text backend. After the operations of each case it writes
 * «H8V caso <n> <name> listo» on COM2 and waits for a key on COM1
 * (H8V_SIGUE): meanwhile scripts/h8v_qemu.py reads the device memory at
 * 0xB8000 and the cursor registers from QEMU and compares them with the
 * screen its own model computes for the same operations. The operations and
 * their data are the ones of CASOS in scripts/h8v_qemu.py; both must change
 * together.
 *
 * Before and after each case it calls text.stats: console writes on COM2 the
 * measurements of the interval («consola med vga …»), and the line after
 * «H8V med caso <n> <name>» is the one of the case. «H8V FALLA <step>
 * <value>» on COM2 if a call fails.
 */

#include <sel4/sel4.h>

#include "gen_cspace.h"
#include "gen_io_client.h"
#include "gen_objects_client.h"
#include "gen_text_client.h"
#include "kal42_boot.h"
#include "objclient.h"
#include "h8v.h"

#define FILAS 25u
#define COLUMNAS 80u
#define CELDAS (FILAS * COLUMNAS)

static struct objclient_ent rutas[GEN_MAX_HANDLES];
static uint8_t pantalla[CELDAS * 2u];
static int fallo;

static void falla(const char *paso, uint64_t valor)
{
    if (fallo)
        return;
    fallo = 1;
    kal42_puts("H8V FALLA ");
    kal42_puts(paso);
    kal42_puts(" ");
    kal42_put_hex(valor);
    kal42_puts("\n");
}

static void exigir(const char *paso, uint64_t obtenido, uint64_t esperado)
{
    if (obtenido != esperado)
        falla(paso, obtenido);
}

static void stats(void)
{
    uint32_t p, c, r, o, d;

    exigir("text.stats", gen_text_stats(&p, &c, &r, &o, &d), OS_OK);
}

/* The end of a case: its measurements, the marker, and the wait for the key
 * of the driver. */
static void caso(unsigned n, const char *nombre)
{
    uint32_t x[7];

    kal42_puts("H8V med caso ");
    kal42_put_dec(n);
    kal42_puts(" ");
    kal42_puts(nombre);
    kal42_puts("\n");
    stats();
    kal42_puts("H8V caso ");
    kal42_put_dec(n);
    kal42_puts(" ");
    kal42_puts(nombre);
    kal42_puts(fallo ? " fallo\n" : " listo\n");
    exigir("text.key_read", gen_text_key_read(1, &x[0], &x[1], &x[2], &x[3], &x[4], &x[5], &x[6]), OS_OK);
    exigir("tecla presente", x[0], 1);
    exigir("tecla", x[1], H8V_SIGUE);
}

/* 1. Every cell: character 0x20 + (7i mod 95), attribute (13i + 5) mod 256,
 * bit 7 included; cursor at (12, 34). */
static void celdas(void)
{
    uint32_t i;

    for (i = 0; i < CELDAS; i++) {
        pantalla[i * 2u] = (uint8_t)(0x20u + (7u * i) % 95u);
        pantalla[i * 2u + 1u] = (uint8_t)((13u * i + 5u) & 0xFFu);
    }
    exigir("write_cells", gen_text_write_cells(0, 0, pantalla, sizeof pantalla), OS_OK);
    exigir("cursor_set", gen_text_cursor_set(12, 34), OS_OK);
    caso(1, "celdas");
}

/* 2. One cell: 'Z' with 0x4E at (24, 79); cursor at (0, 0). */
static void una_celda(void)
{
    static const uint8_t z[2] = { 'Z', 0x4E };

    exigir("write_cells", gen_text_write_cells(24, 79, z, 2), OS_OK);
    exigir("cursor_set", gen_text_cursor_set(0, 0), OS_OK);
    caso(2, "una_celda");
}

/* 3. The same cell and cursor again: nothing changes. */
static void sin_cambio(void)
{
    static const uint8_t z[2] = { 'Z', 0x4E };

    exigir("write_cells", gen_text_write_cells(24, 79, z, 2), OS_OK);
    exigir("cursor_set", gen_text_cursor_set(0, 0), OS_OK);
    caso(3, "sin_cambio");
}

/* 4. Characters «HOLA» at (5, 10): the attributes stay. */
static void caracteres(void)
{
    exigir("write_chars", gen_text_write_chars(5, 10, "HOLA", 4), OS_OK);
    caso(4, "caracteres");
}

/* 5. The whole screen up one line, the new row with ' ' and 0x1F. */
static void desplazamiento(void)
{
    static const uint8_t relleno[2] = { ' ', 0x1F };

    exigir("scroll_up", gen_text_scroll_up(0, 0, FILAS - 1u, COLUMNAS - 1u, 1, relleno, 2), OS_OK);
    caso(5, "desplazamiento");
}

/* 6. Cursor at (20, 0) and tty «abc», CR, LF, «xyz» with the attribute of
 * ANSI (0x07): the cursor ends at (21, 3). */
static void tty(void)
{
    os_size_t w = os_size(0);

    exigir("cursor_set", gen_text_cursor_set(20, 0), OS_OK);
    exigir("tty", gen_text_tty("abc\r\nxyz", 8, &w), OS_OK);
    exigir("tty escritos", os_size_v(w), 8);
    caso(6, "tty");
}

/* 7. io.write «io» on handle 1: at (21, 3) and (21, 4), cursor at (21, 5). */
static void io_write(void)
{
    os_size_t n = os_size(0);

    exigir("io.write", gen_io_write(H8V_HANDLE_CONSOLA, "io", 2, &n), OS_OK);
    exigir("io.write n", os_size_v(n), 2);
    caso(7, "io_write");
}

/* 8. The worst case of D-271 (7): every cell differs from its neighbours,
 * character 'A' + i mod 26 with 0xFF and 0xFE alternated; cursor at (24, 79). */
static void peor_caso(void)
{
    uint32_t i;

    for (i = 0; i < CELDAS; i++) {
        pantalla[i * 2u] = (uint8_t)('A' + i % 26u);
        pantalla[i * 2u + 1u] = (uint8_t)(i % 2u ? 0xFEu : 0xFFu);
    }
    exigir("write_cells", gen_text_write_cells(0, 0, pantalla, sizeof pantalla), OS_OK);
    exigir("cursor_set", gen_text_cursor_set(24, 79), OS_OK);
    caso(8, "peor_caso");
}

int main(void)
{
    objclient_init(rutas, GEN_MAX_HANDLES, gen_objects_query);
    kal42_puts("H8V med inicio\n");
    stats();
    celdas();
    una_celda();
    sin_cambio();
    caracteres();
    desplazamiento();
    tty();
    io_write();
    peor_caso();
    *(volatile uint32_t *)H8V_DIR_FALLO = 0;   /* ends the process: the fault h8vtest waits for */
    return 0;
}
