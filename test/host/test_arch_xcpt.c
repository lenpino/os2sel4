/*
 * Host test of the translation by cause of the OS/2 server (Spec H7b, R2;
 * D-302): servers/os2/arch/x86_64/excepcion.c. The raw data are those that
 * the monitor reported in os2sel4 for each variant of EXCEPCIONES (diagnostic
 * run of R2, test/h7b); the expectations, the rows of the spec, with the
 * constants of bsexcpt.h.
 */

#include "arch.h"
#include "prueba.h"

int prueba_fallas;
int prueba_checks;

/* bsexcpt.h. */
#define XCPT_ACCESS_VIOLATION 0xC0000005u
#define XCPT_ILLEGAL_INSTRUCTION 0xC000001Cu
#define XCPT_INTEGER_DIVIDE_BY_ZERO 0xC000009Bu
#define XCPT_PRIVILEGED_INSTRUCTION 0xC000009Du
#define XCPT_BREAKPOINT 0xC000009Fu
#define XCPT_SINGLE_STEP 0xC00000A0u
#define XCPT_INTEGER_OVERFLOW 0xC000009Cu
#define XCPT_ARRAY_BOUNDS_EXCEEDED 0xC0000093u
#define XCPT_UNKNOWN_ACCESS 0x0u
#define XCPT_READ_ACCESS 0x1u
#define XCPT_WRITE_ACCESS 0x2u
#define XCPT_EXECUTE_ACCESS 0x4u
#define XCPT_SPACE_ACCESS 0x8u
#define XCPT_DATA_UNKNOWN 0xFFFFFFFFu
/* Kinds of os2proc.exception and vectors. */
#define KIND_EXCEPCION 1u
#define KIND_SEGUNDO_NIVEL 2u

static void tiene(uint32_t kind, uint32_t vector, uint32_t error, uint32_t addr, uint32_t insn, uint32_t acc,
                  uint32_t numero, uint32_t nparam, uint32_t i0, uint32_t i1)
{
    struct arch_falla f = { kind, vector, error, addr, insn, acc };
    struct arch_xcpt x = { 0, 0, { 0, 0 } };

    CHECK_EQ(arch_traducir(&f, &x), 1);
    CHECK_EQ(x.numero, numero);
    CHECK_EQ(x.nparam, nparam);
    CHECK_EQ(x.info[0], i0);
    CHECK_EQ(x.info[1], i1);
    CHECK_EQ(arch_numero_excepcion(kind, vector) == 0, 0);
}

static void filas_observadas(void)
{
    /* LEER0 and RESERVADO: EPT, qualification 0x181 (read). SOLOLECTURA: 0x1AA (write). */
    tiene(KIND_SEGUNDO_NIVEL, 0, 0x181, 0x10, 0, 0, XCPT_ACCESS_VIOLATION, 2, XCPT_READ_ACCESS, 0x10);
    tiene(KIND_SEGUNDO_NIVEL, 0, 0x181, 0x60100, 0, 0, XCPT_ACCESS_VIOLATION, 2, XCPT_READ_ACCESS, 0x60100);
    tiene(KIND_SEGUNDO_NIVEL, 0, 0x1AA, 0x60010, 0, 0, XCPT_ACCESS_VIOLATION, 2, XCPT_WRITE_ACCESS, 0x60010);
    /* SEL_LIBRE, SEL_RESERVADO (0x34 for 0x37) and SEL_GDT. */
    tiene(KIND_EXCEPCION, 13, 0x34, 0, 0, 0, XCPT_ACCESS_VIOLATION, 2, XCPT_SPACE_ACCESS, 0x34);
    tiene(KIND_EXCEPCION, 13, 0xFFF8, 0, 0, 0, XCPT_ACCESS_VIOLATION, 2, XCPT_SPACE_ACCESS, 0xFFF8);
    /* SEL_LIMITE (26 0F B6 02: movzx eax, byte ptr es:[edx]) and SEL_SOLOLECTURA (26 C6 02 01). */
    tiene(KIND_EXCEPCION, 13, 0, 0, 0x02B60F26u, 0, XCPT_ACCESS_VIOLATION, 2, XCPT_UNKNOWN_ACCESS, XCPT_DATA_UNKNOWN);
    tiene(KIND_EXCEPCION, 13, 0, 0, 0x0102C626u, 0, XCPT_ACCESS_VIOLATION, 2, XCPT_UNKNOWN_ACCESS, XCPT_DATA_UNKNOWN);
    /* DIVISION, ILEGAL (0F 0B) and PRIVILEGIADA (F4 C3). */
    tiene(KIND_EXCEPCION, 0, 0, 0, 0, 0, XCPT_INTEGER_DIVIDE_BY_ZERO, 0, 0, 0);
    tiene(KIND_EXCEPCION, 6, 0, 0, 0xC30B0Fu, 0, XCPT_ILLEGAL_INSTRUCTION, 0, 0, 0);
    tiene(KIND_EXCEPCION, 13, 0, 0, 0xC3F4u, 0, XCPT_PRIVILEGED_INSTRUCTION, 0, 0, 0);
}

static void punteros_de_api(void)
{
    /* PUNTEROS W1000 (read of 0x1000) and SEMMTX PNULO (write at 0). */
    tiene(KIND_EXCEPCION, 14, 0x1011Au, 0x1000, 0, ARCH_ACCESO_LECTURA, XCPT_ACCESS_VIOLATION, 2, XCPT_READ_ACCESS, 0x1000);
    tiene(KIND_EXCEPCION, 14, 0x1014Eu, 0, 0, ARCH_ACCESO_ESCRITURA, XCPT_ACCESS_VIOLATION, 2, XCPT_WRITE_ACCESS, 0);
    /* A 16:16 pointer: without descriptor, the selector with RPL 0; past its limit, -1 [PROV]. */
    tiene(KIND_EXCEPCION, 14, 0x20015u, 0x00FF, 0, ARCH_ACCESO_ESPACIO, XCPT_ACCESS_VIOLATION, 2, XCPT_SPACE_ACCESS, 0xFC);
    tiene(KIND_EXCEPCION, 14, 0x20015u, 0, 0, ARCH_ACCESO_LIMITE, XCPT_ACCESS_VIOLATION, 2, XCPT_UNKNOWN_ACCESS,
          XCPT_DATA_UNKNOWN);
}

static void filas_documentadas(void)
{
    tiene(KIND_EXCEPCION, 1, 0, 0, 0, 0, XCPT_SINGLE_STEP, 0, 0, 0);
    tiene(KIND_EXCEPCION, 3, 0, 0, 0, 0, XCPT_BREAKPOINT, 0, 0, 0);
    tiene(KIND_EXCEPCION, 4, 0, 0, 0, 0, XCPT_INTEGER_OVERFLOW, 0, 0, 0);
    tiene(KIND_EXCEPCION, 5, 0, 0, 0, 0, XCPT_ARRAY_BOUNDS_EXCEEDED, 0, 0, 0);
    /* #PF above the limit: write, fetch and read; #SS(0) and #NP with a selector. */
    tiene(KIND_EXCEPCION, 14, 0x6, 0xF0001000u, 0, 0, XCPT_ACCESS_VIOLATION, 2, XCPT_WRITE_ACCESS, 0xF0001000u);
    tiene(KIND_EXCEPCION, 14, 0x14, 0xF0001000u, 0, 0, XCPT_ACCESS_VIOLATION, 2, XCPT_EXECUTE_ACCESS, 0xF0001000u);
    tiene(KIND_EXCEPCION, 14, 0x4, 0xF0001000u, 0, 0, XCPT_ACCESS_VIOLATION, 2, XCPT_READ_ACCESS, 0xF0001000u);
    tiene(KIND_EXCEPCION, 12, 0, 0, 0xF4u, 0, XCPT_ACCESS_VIOLATION, 2, XCPT_UNKNOWN_ACCESS, XCPT_DATA_UNKNOWN);
    tiene(KIND_EXCEPCION, 11, 0x2Fu, 0, 0, 0, XCPT_ACCESS_VIOLATION, 2, XCPT_SPACE_ACCESS, 0x2C);
    tiene(KIND_SEGUNDO_NIVEL, 0, 0x184, 0x60000, 0, 0, XCPT_ACCESS_VIOLATION, 2, XCPT_EXECUTE_ACCESS, 0x60000);
}

static void sin_numero(void)
{
    static const uint32_t casos[][2] = { { 1, 16 }, { 1, 17 }, { 1, 19 }, { 3, 0 }, { 4, 0 }, { 5, 0 }, { 7, 0 } };
    struct arch_xcpt x;
    uint32_t i;

    for (i = 0; i < sizeof casos / sizeof casos[0]; i++) {
        struct arch_falla f = { casos[i][0], casos[i][1], 0, 0, 0, 0 };

        CHECK_EQ(arch_traducir(&f, &x), 0);
        CHECK_EQ(arch_numero_excepcion(casos[i][0], casos[i][1]), 0);
    }
}

static void privilegiadas(void)
{
    static const uint32_t si[] = { 0xF4u, 0xFAu, 0xFBu, 0xECu, 0xEEu, 0x21E4u, 0x6Cu, 0xF4F3u, 0xF42E66u, 0x060Fu,
                                   0x080Fu, 0xC0200Fu, 0x320Fu, 0x10010Fu, 0x38010Fu, 0x10000Fu, 0x18000Fu };
    static const uint32_t no[] = { 0x90u, 0x0B0Fu, 0xB60F26u, 0x02C626u, 0xA20Fu, 0x00000Fu, 0xF8010Fu, 0x0u };
    uint32_t i;

    for (i = 0; i < sizeof si / sizeof si[0]; i++)
        CHECK_EQ(arch_privilegiada(si[i]), 1);
    for (i = 0; i < sizeof no / sizeof no[0]; i++)
        CHECK_EQ(arch_privilegiada(no[i]), 0);
}

int main(void)
{
    PRUEBA(filas_observadas);
    PRUEBA(punteros_de_api);
    PRUEBA(filas_documentadas);
    PRUEBA(sin_numero);
    PRUEBA(privilegiadas);
    return PRUEBA_FIN();
}
