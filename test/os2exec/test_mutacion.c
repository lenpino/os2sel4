/*
 * Host test 8 of Spec S6b: LX mutations of hello.exe, of the test programs
 * and of the guest DLLs, loaded with lib/os2exec over the fake services.
 * Under ASan and UBSan no variant may crash or read outside its buffers;
 * every load ends in OK or in a status. With a fixed seed.
 */

#include <stdlib.h>
#include <string.h>

#include "falso.h"
#include "os2exec.h"
#include "prueba.h"

int prueba_fallas;
int prueba_checks;

static const char *const archivos[] = {
    "HELLO.EXE", "PINV.EXE", "PCIC.EXE", "INV.DLL", "NOMB.DLL", "CICA.DLL", "CICB.DLL", "DOSCALLS.DLL", "NLS.DLL",
};
#define NARCH (sizeof archivos / sizeof archivos[0])

static struct {
    uint8_t *d;
    size_t tam;
} orig[NARCH];

static struct os2exec x;
static uint32_t semilla = 0x5EED6B;
static unsigned variantes, cargas_ok;

static uint32_t azar(void)
{
    semilla = semilla * 1103515245u + 12345u;
    return semilla >> 8;
}

/* Loads programa with file k replaced by d (tam bytes). */
static void probar(unsigned k, const uint8_t *d, size_t tam, const char *programa)
{
    struct os2exec_error e;
    struct os2exec_proc *p;
    unsigned i;

    falso_init();
    for (i = 0; i < NARCH; i++) {
        if (i == k)
            falso_agregar(archivos[i], d, tam);
        else
            falso_agregar(archivos[i], orig[i].d, orig[i].tam);
    }
    os2exec_init(&x, &falso_ops);
    p = os2exec_proc_nuevo(&x, os_procid(1));
    if (os2exec_cargar(&x, p, programa, strlen(programa), &e) == OS_OK)
        cargas_ok++;
    CHECK(!falso_mapeado);   /* the load window is always released */
    os2exec_descargar(&x, p);
    falso_destruir(1);
    variantes++;
}

static const char *programa_de(unsigned k)
{
    return k == 0 || k >= 7 ? "HELLO.EXE" : k == 2 || k == 5 || k == 6 ? "PCIC.EXE" : "PINV.EXE";
}

static void mutaciones(void)
{
    unsigned k, n, j;
    uint8_t *m;

    for (k = 0; k < NARCH; k++) {
        size_t tam = orig[k].tam;

        m = malloc(tam);
        /* Flipped bytes. */
        for (n = 0; n < 700; n++) {
            memcpy(m, orig[k].d, tam);
            for (j = 0; j < 1 + azar() % 4; j++)
                m[azar() % tam] ^= (uint8_t)(1 + azar() % 255);
            probar(k, m, tam, programa_de(k));
        }
        /* Offset and count fields of the LX header and tables at random. */
        for (n = 0; n < 300; n++) {
            uint32_t v = azar() % 3 == 0 ? 0xFFFFFFFFu : azar() % 3 == 0 ? azar() % 64 : azar() << 8 ^ azar();
            size_t off = (azar() % (tam < 0x400 ? tam : 0x400)) & ~(size_t)3;

            memcpy(m, orig[k].d, tam);
            if (off + 4 <= tam)
                memcpy(m + off, &v, 4);
            probar(k, m, tam, programa_de(k));
        }
        /* Truncations every 64 bytes. */
        for (n = 0; n < tam; n += 64)
            probar(k, orig[k].d, n, programa_de(k));
        free(m);
    }
    printf("  %u variantes, %u cargas completas\n", variantes, cargas_ok);
    CHECK(variantes > 9000);
}

int main(void)
{
    unsigned k;

    for (k = 0; k < NARCH; k++)
        orig[k].d = falso_leer(archivos[k], &orig[k].tam);
    /* The unmodified files load. */
    probar(NARCH, 0, 0, "HELLO.EXE");
    CHECK_EQ(cargas_ok, 1);
    PRUEBA(mutaciones);
    falso_init();
    for (k = 0; k < NARCH; k++)
        free(orig[k].d);
    return PRUEBA_FIN();
}
