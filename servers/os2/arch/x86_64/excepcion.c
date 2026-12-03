/*
 * Exceptions of the monitor on x86_64 (Spec H7, R2; Spec H7b, R2; D-143,
 * D-302). See arch.h. Standalone C, tested in the host (test/host,
 * test_arch_xcpt.c).
 *
 * The numbers and the parameters come from bsexcpt.h (docs/fuentes.md,
 * «Procesos, handles, pipes y excepciones») and from what ArcaOS gave in
 * EXCEPCIONES (H7 R0 and H7b R0), with the mark of each row:
 *   violation of the second-level translation (kind 2): XCPT_ACCESS_VIOLATION,
 *     info0 XCPT_WRITE_ACCESS if the qualification says write, else
 *     XCPT_READ_ACCESS, and info1 the address [OBS LEER0, RESERVADO,
 *     SOLOLECTURA]; an instruction fetch gives XCPT_EXECUTE_ACCESS [PROV: in
 *     ArcaOS a fetch from data did not fault, NX]. The address is the guest
 *     physical one, the linear one below the limit of D-16 (identity, D-205).
 *   invalid pointer of an API (acceso, gen_raise_exception): read or write
 *     with the address [OBS PUNTEROS, SEMMTX PNULO]; a 16:16 pointer without
 *     descriptor, XCPT_SPACE_ACCESS and the selector with RPL 0; past its
 *     limit or not writable, XCPT_UNKNOWN_ACCESS and -1 [PROV for VIOCALLS
 *     and KBDCALLS, D-279 (2)].
 *   #DE: XCPT_INTEGER_DIVIDE_BY_ZERO, no parameters [OBS DIVISION].
 *   #UD: XCPT_ILLEGAL_INSTRUCTION, no parameters [OBS ILEGAL; DOC cp2.inf
 *     toc:845].
 *   #GP with a selector: XCPT_SPACE_ACCESS and the selector with RPL 0 [OBS
 *     SEL_LIBRE, SEL_RESERVADO, SEL_GDT]. #GP(0): a privileged instruction,
 *     XCPT_PRIVILEGED_INSTRUCTION without parameters [OBS PRIVILEGIADA (HLT);
 *     DOC toc:846; the other opcodes are INF]; else XCPT_UNKNOWN_ACCESS and -1
 *     [OBS SEL_LIMITE, SEL_SOLOLECTURA]. XCPT_LIMIT_ACCESS is never given [OBS].
 *   #NP and #SS with a selector: as #GP with a selector; #SS(0): as #GP(0)
 *     without privileged instruction [INF].
 *   #PF (above the limit of D-16): read, write or execute with the address
 *     [INF].
 *   #DB: XCPT_SINGLE_STEP [DOC toc:850]; #BP: XCPT_BREAKPOINT, the value of
 *     bsexcpt.h (cp2.inf toc:835 says 0xC0000006, which bsexcpt.h gives to
 *     XCPT_IN_PAGE_ERROR) [OBS INT3]; #OF: XCPT_INTEGER_OVERFLOW [DOC
 *     toc:849]; #BR: XCPT_ARRAY_BOUNDS_EXCEEDED [DOC toc:836]; all without
 *     parameters, and without OBS except #BP.
 *   #MF has documented numbers, XCPT_FLOAT_* (bsexcpt.h, 0xC0000094 to
 *   0xC000009A; cp2.inf from toc:838), still to be translated from the
 *   status word of the FPU (decision 4 of R2): until then it ends the
 *   process without a delivery, like a cause without a number.
 *   Any other cause (#XM, #AC, kinds 3 to 5) has no number yet [PROV]:
 *   the process ends without a delivery.
 */

#include "arch.h"

/* Kinds of os2proc.exception (idl/os2/os2proc.toml). */
#define KIND_EXCEPCION 1u
#define KIND_SEGUNDO_NIVEL 2u
/* Vectors (Intel SDM, vol. 3A, 6.15). */
#define VECTOR_DE 0u
#define VECTOR_DB 1u
#define VECTOR_BP 3u
#define VECTOR_OF 4u
#define VECTOR_BR 5u
#define VECTOR_UD 6u
#define VECTOR_NP 11u
#define VECTOR_SS 12u
#define VECTOR_GP 13u
#define VECTOR_PF 14u
/* Exit qualification of an EPT violation (vol. 3C, 28.2.3.2) and #PF error code (vol. 3A, 4.7). */
#define EPT_ESCRITURA 0x2u
#define EPT_EJECUCION 0x4u
#define PF_ESCRITURA 0x2u
#define PF_EJECUCION 0x10u
/* Error code of a selector: bits 0 (EXT) and 1 (IDT) are not part of it. */
#define ERROR_SELECTOR 0xFFFCu

/* bsexcpt.h. */
#define XCPT_ACCESS_VIOLATION 0xC0000005u
#define XCPT_ILLEGAL_INSTRUCTION 0xC000001Cu
#define XCPT_ARRAY_BOUNDS_EXCEEDED 0xC0000093u
#define XCPT_INTEGER_DIVIDE_BY_ZERO 0xC000009Bu
#define XCPT_INTEGER_OVERFLOW 0xC000009Cu
#define XCPT_PRIVILEGED_INSTRUCTION 0xC000009Du
#define XCPT_BREAKPOINT 0xC000009Fu
#define XCPT_SINGLE_STEP 0xC00000A0u
#define XCPT_UNKNOWN_ACCESS 0x0u
#define XCPT_READ_ACCESS 0x1u
#define XCPT_WRITE_ACCESS 0x2u
#define XCPT_EXECUTE_ACCESS 0x4u
#define XCPT_SPACE_ACCESS 0x8u
#define XCPT_DATA_UNKNOWN 0xFFFFFFFFu

static int con_numero(struct arch_xcpt *x, uint32_t numero)
{
    x->numero = numero;
    x->nparam = 0;
    x->info[0] = x->info[1] = 0;
    return 1;
}

static int acceso(struct arch_xcpt *x, uint32_t info0, uint32_t info1)
{
    con_numero(x, XCPT_ACCESS_VIOLATION);
    x->nparam = 2;
    x->info[0] = info0;
    x->info[1] = info1;
    return 1;
}

/* The ModR/M reg field of the instruction byte b. */
static uint32_t reg_de(uint32_t b)
{
    return (b >> 3) & 7u;
}

/*
 * 1 if the instruction at insn (four bytes, little-endian) is privileged in
 * ring 3 with IOPL 0 (Intel SDM, vol. 3A, 5.9): HLT, CLI, STI, IN, OUT, INS,
 * OUTS, CLTS, INVD, WBINVD, MOV to or from CR and DR, RDMSR, WRMSR, LGDT,
 * LIDT, LMSW, INVLPG, LLDT and LTR, after up to three prefixes [INF; only HLT
 * observed].
 */
int arch_privilegiada(uint32_t insn)
{
    uint32_t b[4], i = 0, op;

    for (op = 0; op < 4; op++)
        b[op] = (insn >> (8 * op)) & 0xFFu;
    while (i < 3 && (b[i] == 0x26 || b[i] == 0x2E || b[i] == 0x36 || b[i] == 0x3E || b[i] == 0x64 || b[i] == 0x65 ||
                     b[i] == 0x66 || b[i] == 0x67 || b[i] == 0xF2 || b[i] == 0xF3))
        i++;
    op = b[i];
    if (op == 0xF4 || op == 0xFA || op == 0xFB || (op >= 0xE4 && op <= 0xE7) || (op >= 0xEC && op <= 0xEF) ||
        (op >= 0x6C && op <= 0x6F))
        return 1;
    if (op != 0x0F || i + 1 > 3)
        return 0;
    op = b[i + 1];
    if (op == 0x06 || op == 0x08 || op == 0x09 || (op >= 0x20 && op <= 0x23) || op == 0x30 || op == 0x32)
        return 1;
    if (i + 2 > 3)
        return 0;
    if (op == 0x00)
        return reg_de(b[i + 2]) == 2 || reg_de(b[i + 2]) == 3;   /* LLDT, LTR */
    if (op == 0x01) {
        uint32_t r = reg_de(b[i + 2]);

        return r == 2 || r == 3 || r == 6 || (r == 7 && (b[i + 2] >> 6) != 3);   /* LGDT, LIDT, LMSW, INVLPG */
    }
    return 0;
}

int arch_traducir(const struct arch_falla *f, struct arch_xcpt *x)
{
    if (f->kind == KIND_SEGUNDO_NIVEL)
        return acceso(x, (f->error & EPT_ESCRITURA) ? XCPT_WRITE_ACCESS
                         : (f->error & EPT_EJECUCION) ? XCPT_EXECUTE_ACCESS : XCPT_READ_ACCESS, f->addr);
    if (f->kind != KIND_EXCEPCION)
        return 0;
    switch (f->acceso) {
    case ARCH_ACCESO_LECTURA:
        return acceso(x, XCPT_READ_ACCESS, f->addr);
    case ARCH_ACCESO_ESCRITURA:
        return acceso(x, XCPT_WRITE_ACCESS, f->addr);
    case ARCH_ACCESO_ESPACIO:
        return acceso(x, XCPT_SPACE_ACCESS, f->addr & ERROR_SELECTOR);
    case ARCH_ACCESO_LIMITE:
        return acceso(x, XCPT_UNKNOWN_ACCESS, XCPT_DATA_UNKNOWN);
    default:
        break;
    }
    switch (f->vector) {
    case VECTOR_DE:
        return con_numero(x, XCPT_INTEGER_DIVIDE_BY_ZERO);
    case VECTOR_DB:
        return con_numero(x, XCPT_SINGLE_STEP);
    case VECTOR_BP:
        return con_numero(x, XCPT_BREAKPOINT);
    case VECTOR_OF:
        return con_numero(x, XCPT_INTEGER_OVERFLOW);
    case VECTOR_BR:
        return con_numero(x, XCPT_ARRAY_BOUNDS_EXCEEDED);
    case VECTOR_UD:
        return con_numero(x, XCPT_ILLEGAL_INSTRUCTION);
    case VECTOR_NP:
    case VECTOR_SS:
    case VECTOR_GP:
        if ((f->error & ERROR_SELECTOR) != 0)
            return acceso(x, XCPT_SPACE_ACCESS, f->error & ERROR_SELECTOR);
        if (f->vector == VECTOR_GP && arch_privilegiada(f->insn))
            return con_numero(x, XCPT_PRIVILEGED_INSTRUCTION);
        return acceso(x, XCPT_UNKNOWN_ACCESS, XCPT_DATA_UNKNOWN);
    case VECTOR_PF:
        return acceso(x, (f->error & PF_ESCRITURA) ? XCPT_WRITE_ACCESS
                         : (f->error & PF_EJECUCION) ? XCPT_EXECUTE_ACCESS : XCPT_READ_ACCESS, f->addr);
    default:
        return 0;
    }
}

uint32_t arch_numero_excepcion(uint32_t kind, uint32_t vector)
{
    struct arch_falla f = { kind, vector, 0, 0, 0, 0 };
    struct arch_xcpt x;

    return arch_traducir(&f, &x) ? x.numero : 0;
}
