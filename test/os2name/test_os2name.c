/*
 * Host tests of lib/os2name (Spec S12, R4; Spec H7, R1; D-254, 4; D-281,
 * D-282, D-288): the path of DosOpen («/ram/<name>» for C: and for a name
 * without drive, «/bootfs/<name>» for D:, the name as written), the reasons of
 * a name that files cannot take, the reading from the guest page by page with
 * a simulated guest memory, and the translation of fsOpenMode to the neutral
 * mode. The limits derive from OS2NAME_CCHMAXPATH and OS2NAME_CCHMAXPATHCOMP
 * (D-253, 3).
 */

#include <string.h>

#include "gen_files_const.h"
#include "gen_objref_const.h"
#include "os2name.h"
#include "prueba.h"

int prueba_fallas;
int prueba_checks;

static char canon[OS2NAME_CANON_MAX];
static uint32_t largo;

static enum os2name_motivo c(const char *s)
{
    largo = 0xFFFFFFFFu;
    return os2name_canonico(s, (uint32_t)strlen(s), canon, &largo);
}

/* The canonical name of s is esperado. */
static int igual(const char *s, const char *esperado)
{
    return c(s) == OS2NAME_OK && largo == strlen(esperado) && memcmp(canon, esperado, largo) == 0;
}

static void formas(void)
{
    /* The four forms of the same file of C: (D-254, 4), the name as written (D-282). */
    CHECK(igual("abc.tmp", "/ram/abc.tmp"));
    CHECK(igual("\\abc.tmp", "/ram/abc.tmp"));
    CHECK(igual("C:abc.tmp", "/ram/abc.tmp"));
    CHECK(igual("c:\\Abc.Tmp", "/ram/Abc.Tmp"));
    /* D: is the volume bootfs (D-288). */
    CHECK(igual("D:\\WTOUCH.EXE", "/bootfs/WTOUCH.EXE"));
    CHECK(igual("d:hello.exe", "/bootfs/hello.exe"));
    /* E: is the volume disk (Spec H9, H9b R3; D-332, 7), as written. */
    CHECK(igual("E:\\H9A.TXT", "/disk/H9A.TXT"));
    CHECK(igual("e:h9a.txt", "/disk/h9a.txt"));
    CHECK(igual("E:\\EA DATA. SF", "/disk/EA DATA. SF"));
    CHECK(igual("E:\\NOMBRE-LARGO-H9A.TXT", "/disk/NOMBRE-LARGO-H9A.TXT"));
    /* Other bytes are copied (provisional). */
    CHECK(igual("\xe1x\x80", "/ram/\xe1x\x80"));
    CHECK(igual("a b.", "/ram/a b."));
}

static void motivos(void)
{
    CHECK_EQ(c(""), OS2NAME_VACIO);
    CHECK_EQ(c("C:"), OS2NAME_VACIO);
    CHECK_EQ(c("\\"), OS2NAME_VACIO);
    CHECK_EQ(c("c:\\"), OS2NAME_VACIO);
    CHECK_EQ(c("Q:\\X"), OS2NAME_UNIDAD);
    CHECK_EQ(c("f:x"), OS2NAME_UNIDAD);   /* e:x was UNIDAD before H9b R3 */
    CHECK_EQ(c("F:\\H9A.TXT"), OS2NAME_UNIDAD);   /* H9b R1, case 6 */
    CHECK_EQ(c("E:"), OS2NAME_VACIO);
    CHECK_EQ(c("E:\\DIR\\X"), OS2NAME_RUTA);
    CHECK_EQ(c("D:"), OS2NAME_VACIO);
    CHECK_EQ(c("d:\\DIR\\X"), OS2NAME_RUTA);
    CHECK_EQ(c("1:x"), OS2NAME_CARACTER);
    CHECK_EQ(c("C:\\DIR\\X.TMP"), OS2NAME_RUTA);
    CHECK_EQ(c("DIR/X"), OS2NAME_RUTA);
    CHECK_EQ(c("\\\\X"), OS2NAME_RUTA);
    CHECK_EQ(c("."), OS2NAME_DIRECTORIO);
    CHECK_EQ(c("C:\\.."), OS2NAME_DIRECTORIO);
    CHECK(igual("...", "/ram/..."));
    CHECK_EQ(c("A*.TMP"), OS2NAME_COMODIN);
    CHECK_EQ(c("A?.TMP"), OS2NAME_COMODIN);
    CHECK_EQ(c("A\x01"), OS2NAME_CARACTER);
    CHECK_EQ(c("A:B"), OS2NAME_UNIDAD);
    CHECK_EQ(c("AB:C"), OS2NAME_CARACTER);
    CHECK_EQ(c("A|B"), OS2NAME_CARACTER);
    CHECK_EQ(c("A\"B"), OS2NAME_CARACTER);
}

/* A name of n characters 'A', with the prefix p. */
static enum os2name_motivo de_largo(const char *p, uint32_t n)
{
    static char s[2 * OS2NAME_CCHMAXPATH];
    uint32_t k = (uint32_t)strlen(p);

    memcpy(s, p, k);
    memset(s + k, 'a', n);
    largo = 0;
    return os2name_canonico(s, k + n, canon, &largo);
}

static void largos(void)
{
    const uint32_t comp = OS2NAME_CCHMAXPATHCOMP - 1u;

    CHECK_EQ(de_largo("", comp), OS2NAME_OK);
    CHECK_EQ(largo, 5u + comp);
    CHECK_EQ(canon[4u + comp], 'a');
    CHECK_EQ(de_largo("C:\\", comp), OS2NAME_OK);
    /* The longest path: D: and a component of 255 (OS2NAME_CANON_MAX). */
    CHECK_EQ(de_largo("D:\\", comp), OS2NAME_OK);
    CHECK_EQ(largo, OS2NAME_CANON_MAX);
    CHECK_EQ(de_largo("D:\\", comp + 1u), OS2NAME_LARGO);
    CHECK_EQ(de_largo("", comp + 1u), OS2NAME_LARGO);
    CHECK_EQ(de_largo("C:\\", comp + 1u), OS2NAME_LARGO);
    /* The whole string, NUL included, within CCHMAXPATH. */
    CHECK_EQ(de_largo("", OS2NAME_CCHMAXPATH - 1u), OS2NAME_LARGO);
    CHECK_EQ(de_largo("", OS2NAME_CCHMAXPATH), OS2NAME_LARGO);
}

/* --- Reading from the guest -------------------------------------------------- */

#define BASE 0x10000u
#define PAGINAS 3u

static uint8_t mem[PAGINAS * OS2NAME_PAGINA];
static uint32_t mapeada;   /* pages from BASE that can be read */
static uint32_t lecturas;

static int leer(uint32_t addr, void *buf, uint32_t n)
{
    lecturas++;
    /* A read never crosses a page. */
    CHECK((addr & (OS2NAME_PAGINA - 1u)) + n <= OS2NAME_PAGINA);
    if (addr < BASE || (uint64_t)addr + n > BASE + mapeada * OS2NAME_PAGINA)
        return -1;
    memcpy(buf, mem + (addr - BASE), n);
    return 0;
}

/* Every address readable, without a NUL: only the wrap of the address stops it. */
static int leer_todo(uint32_t addr, void *buf, uint32_t n)
{
    (void)addr;
    memset(buf, 'a', n);
    return 0;
}

static enum os2name_motivo leer_en(uint32_t addr, const char *s)
{
    memset(mem, 'z', sizeof mem);
    memcpy(mem + (addr - BASE), s, strlen(s) + 1);
    lecturas = 0;
    largo = 0;
    return os2name_leer(leer, addr, canon, &largo);
}

static void lectura(void)
{
    const uint32_t fin = BASE + OS2NAME_PAGINA;

    mapeada = 1;
    /* A short string at the end of the last readable page. */
    CHECK_EQ(leer_en(fin - 4u, "a.b"), OS2NAME_OK);
    CHECK_EQ(largo, 8);
    CHECK(memcmp(canon, "/ram/a.b", 8) == 0);
    CHECK_EQ(lecturas, 1);
    /* The string goes on into a page that cannot be read. */
    CHECK_EQ(leer_en(fin - 3u, "a.b"), OS2NAME_FALLA);
    mapeada = 2;
    CHECK_EQ(leer_en(fin - 3u, "a.b"), OS2NAME_OK);
    CHECK_EQ(lecturas, 2);
    /* An unreadable start, and the address space wrapping. */
    CHECK_EQ(os2name_leer(leer, BASE - 1u, canon, &largo), OS2NAME_FALLA);
    CHECK_EQ(os2name_leer(leer, 0xFFFFFFFEu, canon, &largo), OS2NAME_FALLA);
    CHECK_EQ(os2name_leer(leer_todo, 0xFFFFFFF0u, canon, &largo), OS2NAME_FALLA);
    /* No NUL within CCHMAXPATH bytes: the rest is not read. */
    memset(mem, 'a', sizeof mem);
    lecturas = 0;
    CHECK_EQ(os2name_leer(leer, BASE + 8u, canon, &largo), OS2NAME_LARGO);
    CHECK_EQ(lecturas, 1);
    /* The reason of the name, not of the reading. */
    CHECK_EQ(leer_en(BASE, "Q:\\X"), OS2NAME_UNIDAD);
}

/* --- fsOpenMode to the neutral mode (D-281) ---------------------------------------- */

static void modos(void)
{
    const uint32_t R = GEN_OBJREF_MODE_READ, W = GEN_OBJREF_MODE_WRITE, DR = GEN_OBJREF_MODE_DENY_READ,
                   DW = GEN_OBJREF_MODE_DENY_WRITE, DEV = GEN_OBJREF_MODE_DEVICE,
                   DD = GEN_OBJREF_MODE_DENY_REMOVE;   /* always, with a valid mode (Spec SG, 4.3) */
    uint32_t s;

    /* Access in bits 2-0 and sharing in bits 6-4 (docs/fuentes.md, «DosOpen, fsOpenMode»). */
    CHECK_EQ(os2name_modo(0x10u), R | DR | DW | DD);
    CHECK_EQ(os2name_modo(0x21u), W | DW | DD);
    CHECK_EQ(os2name_modo(0x32u), R | W | DR | DD);
    CHECK_EQ(os2name_modo(0x40u), R | DD);
    CHECK_EQ(os2name_modo(0x42u), R | W | DD);
    /* Invalid access or sharing: a mode without access, rejected by files (12). */
    CHECK_EQ(os2name_modo(0x43u), 0);
    CHECK_EQ(os2name_modo(0x47u), 0);
    for (s = 0; s < 8; s++) {
        if (s == 0 || s > 4)
            CHECK_EQ(os2name_modo((s << 4) | 0x2u), 0);
    }
    /* DASD gives the device, also with an invalid mode; the other bits are dropped. */
    CHECK_EQ(os2name_modo(0x8040u), R | DEV | DD);
    CHECK_EQ(os2name_modo(0x8003u), DEV);
    CHECK_EQ(os2name_modo(0x40u | 0x80u | 0x2000u | 0x4000u | 0x1000u | 0x300u | 0x8u | 0x10000u | 0x40000u), R | DD);
}

/* ulAttribute of DosOpen: what refuses the replacement (Spec SG, 4.8; D-352, 12). */
static void replace_refusals(void)
{
    const uint32_t H = GEN_FILES_ATTR_HIDDEN, S = GEN_FILES_ATTR_SYSTEM;

    CHECK_EQ(os2name_replace_refusal(0), H | S);
    CHECK_EQ(os2name_replace_refusal(0x02u), S);
    CHECK_EQ(os2name_replace_refusal(0x04u), H);
    CHECK_EQ(os2name_replace_refusal(0x06u), 0);
    CHECK_EQ(os2name_replace_refusal(~0x06u), H | S);   /* the other bits have no effect */
    CHECK_EQ(os2name_replace_refusal(~0u), 0);
}

/* --- Target of DosDupHandle (Spec H7, R3) ------------------------------------------ */

static void destinos(void)
{
    CHECK_EQ(os2name_destino_dup(0xFFFFFFFFu), OS2NAME_DUP_NUEVO);
    CHECK_EQ(os2name_destino_dup(0xFFFFu), OS2NAME_DUP_NUEVO);
    CHECK_EQ(os2name_destino_dup(0u), 0u);
    CHECK_EQ(os2name_destino_dup(255u), 255u);
    CHECK_EQ(os2name_destino_dup(0xFFFEu), 0xFFFEu);
    /* No cut to 16 bits: 0x10000 is not handle 0 and 0x1FFFF is not a new one. */
    CHECK_EQ(os2name_destino_dup(0x10000u), 0x10000u);
    CHECK_EQ(os2name_destino_dup(0x1FFFFu), 0x1FFFFu);
    CHECK_EQ(os2name_destino_dup(0x7FFFFFFFu), 0x7FFFFFFFu);
}

/* --- Capacity of DosCreatePipe (Spec H7, R4; D-295, 5) ----------------------------- */

static void capacidades(void)
{
    CHECK_EQ(os2name_tam_pipe(0u), 512u);
    CHECK_EQ(os2name_tam_pipe(1u), 1u);
    CHECK_EQ(os2name_tam_pipe(4096u), 4096u);
    CHECK_EQ(os2name_tam_pipe(65512u), 65512u);
    CHECK_EQ(os2name_tam_pipe(65513u), 65512u);   /* the limit (decision of 30 November 2026) */
    CHECK_EQ(os2name_tam_pipe(65535u), 65512u);
    CHECK_EQ(os2name_tam_pipe(65536u), 512u);
    CHECK_EQ(os2name_tam_pipe(65537u), 1u);
    CHECK_EQ(os2name_tam_pipe(0xFFFFFFFFu), 65512u);
}

int main(void)
{
    formas();
    motivos();
    largos();
    lectura();
    modos();
    replace_refusals();
    destinos();
    capacidades();
    printf("%d comprobaciones, %d fallas\n", prueba_checks, prueba_fallas);
    return prueba_fallas != 0;
}
