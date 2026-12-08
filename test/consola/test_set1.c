/*
 * Host tests of the set 1 translator (Spec H8, R4; D-309, D-316, D-317):
 *  - the 21 readings of the ArcaOS run of R1 (section 8 of its report), pressed
 *    in the same order from a new state, give exactly the observed chChar,
 *    chScan, extended mark (fbStatus 0x40 or 0x42) and fsState, Insert's
 *    toggle included; Ctrl+c gives the values of D-316;
 *  - the 95 printable characters give the same character and chScan as the
 *    terminal translator of lib/textses (the ArcaOS table of H6), and the keys
 *    of decision 7 of H6 the same event;
 *  - typematic repeats of Caps Lock and Insert toggle once; fake shifts and
 *    Pause are dropped; releases give nothing; keys outside the list are
 *    dropped and counted; the left and right shift keys give their bits.
 */

#include <stdint.h>
#include <string.h>

#include "prueba.h"
#include "set1.h"
#include "textses.h"

int prueba_fallas;
int prueba_checks;

static struct set1 t;
static struct textses_tecla ev[64];
static uint32_t n_ev;

/* Feeds the bytes; keeps the events. */
static void bytes(const uint8_t *b, uint32_t n)
{
    uint32_t i;

    for (i = 0; i < n; i++)
        if (set1_byte(&t, b[i], 1000 + n_ev, &ev[n_ev]))
            n_ev++;
}

#define B(...) do { static const uint8_t _b[] = { __VA_ARGS__ }; bytes(_b, sizeof _b); } while (0)

static void nuevo(void)
{
    set1_init(&t);
    n_ev = 0;
}

static int es(uint32_t i, uint8_t c, uint8_t scan, uint8_t ext, uint16_t estado)
{
    return i < n_ev && ev[i].caracter == c && ev[i].scan == scan && ev[i].no_caracter == ext &&
           ev[i].estado == estado;
}

/* Section 8 of the R1 report (ArcaOS 20.45, VIOKBD32 TECLASH8), in its order. */
static void arcaos(void)
{
    nuevo();
    B(0x01, 0x81);                                   /* Esc */
    B(0x3F, 0xBF, 0x40, 0xC0, 0x41, 0xC1, 0x42, 0xC2, 0x43, 0xC3, 0x44, 0xC4);   /* F5 to F10 */
    B(0x57, 0xD7, 0x58, 0xD8);                       /* F11, F12 */
    B(0xE0, 0x47, 0xE0, 0xC7, 0xE0, 0x4F, 0xE0, 0xCF, 0xE0, 0x49, 0xE0, 0xC9, 0xE0, 0x51, 0xE0, 0xD1);
    B(0xE0, 0x52, 0xE0, 0xD2, 0xE0, 0x53, 0xE0, 0xD3);   /* Insert, Del */
    B(0x2A, 0x1E, 0x9E, 0xAA);                       /* Shift+a */
    B(0x1D, 0x1E, 0x9E, 0x9D);                       /* Ctrl+a */
    B(0x1D, 0x2C, 0xAC, 0x9D);                       /* Ctrl+z */
    B(0x3A, 0xBA, 0x1E, 0x9E);                       /* Caps Lock, a */
    B(0x2A, 0x1E, 0x9E, 0xAA);                       /* Shift+a with Caps Lock */
    B(0x3A, 0xBA, 0x1E, 0x9E);                       /* Caps Lock again, a */
    B(0x1D, 0x2E, 0xAE, 0x9D);                       /* Ctrl+c (D-316) */
    CHECK_EQ(n_ev, 22);                              /* the 21 readings of R1 and Ctrl+c */
    CHECK(es(0, 0x1B, 0x01, 0, 0x0000));
    CHECK(es(1, 0x00, 0x3F, 1, 0x0000));
    CHECK(es(2, 0x00, 0x40, 1, 0x0000));
    CHECK(es(3, 0x00, 0x41, 1, 0x0000));
    CHECK(es(4, 0x00, 0x42, 1, 0x0000));
    CHECK(es(5, 0x00, 0x43, 1, 0x0000));
    CHECK(es(6, 0x00, 0x44, 1, 0x0000));
    CHECK(es(7, 0x00, 0x85, 1, 0x0000));             /* F11: chScan 0x85, not 0x57 */
    CHECK(es(8, 0x00, 0x86, 1, 0x0000));             /* F12: chScan 0x86, not 0x58 */
    CHECK(es(9, 0xE0, 0x47, 1, 0x0000));
    CHECK(es(10, 0xE0, 0x4F, 1, 0x0000));
    CHECK(es(11, 0xE0, 0x49, 1, 0x0000));
    CHECK(es(12, 0xE0, 0x51, 1, 0x0000));
    CHECK(es(13, 0xE0, 0x52, 1, 0x0080));            /* Insert: the toggle in its own event */
    CHECK(es(14, 0xE0, 0x53, 1, 0x0080));
    CHECK(es(15, 0x41, 0x1E, 0, 0x0082));
    CHECK(es(16, 0x01, 0x1E, 0, 0x0184));
    CHECK(es(17, 0x1A, 0x2C, 0, 0x0184));
    CHECK(es(18, 0x41, 0x1E, 0, 0x00C0));
    CHECK(es(19, 0x61, 0x1E, 0, 0x00C2));
    CHECK(es(20, 0x61, 0x1E, 0, 0x0080));
    CHECK(es(21, 0x03, 0x2E, 0, 0x0184));            /* Ctrl+c (D-316), with Insert on */
    /* Ctrl+c (D-316): 0x03, chScan 0x2E, fbStatus 0x40; fsState computed (Insert on). */
    nuevo();
    B(0x1D, 0x2E, 0xAE, 0x9D);
    CHECK_EQ(n_ev, 1);
    CHECK(es(0, 0x03, 0x2E, 0, 0x0104));
    CHECK_EQ(ev[0].tiempo, 1000);
    CHECK_EQ(t.descartadas, 0);
}

/* The 95 printable characters: the same character and chScan as the terminal
 * translator of lib/textses; Shift where it puts the state 0x0001. */
static void imprimibles(void)
{
    static struct textses s;
    struct textses_tecla k;
    uint32_t c;

    for (c = 0x20; c <= 0x7E; c++) {
        uint8_t ch = (uint8_t)c;

        textses_init(&s);
        textses_entrada(&s, &ch, 1, 0);
        CHECK(textses_tecla_sacar(&s, &k));
        nuevo();
        if (k.estado & 0x0001u)
            B(0x2A);
        bytes(&k.scan, 1);
        if (k.estado & 0x0001u)
            B(0xAA);
        CHECK_EQ(n_ev, 1);
        CHECK(n_ev == 1 && ev[0].caracter == ch && ev[0].scan == k.scan && ev[0].no_caracter == 0);
        CHECK_EQ(ev[0].estado, (k.estado & 0x0001u) ? 0x0002u : 0);   /* left Shift (KBDSTF_LEFTSHIFT) */
    }
}

/* The keys of decision 7 of H6: the same event as the terminal translator
 * (with fsState 0, the state of the terminal translator). */
static void decision7(void)
{
    static const struct {
        const char *terminal;
        uint8_t ps2[4];
        uint32_t n;
    } filas[] = {
        { "\r", { 0x1C }, 1 },          { "\x7f", { 0x0E }, 1 },        { "\t", { 0x0F }, 1 },
        { "\x1b[A", { 0xE0, 0x48 }, 2 }, { "\x1b[B", { 0xE0, 0x50 }, 2 }, { "\x1b[C", { 0xE0, 0x4D }, 2 },
        { "\x1b[D", { 0xE0, 0x4B }, 2 }, { "\x1bOP", { 0x3B }, 1 },      { "\x1bOQ", { 0x3C }, 1 },
        { "\x1bOR", { 0x3D }, 1 },       { "\x1bOS", { 0x3E }, 1 },
    };
    static struct textses s;
    struct textses_tecla k;
    uint32_t i;

    for (i = 0; i < sizeof filas / sizeof filas[0]; i++) {
        textses_init(&s);
        textses_entrada(&s, (const uint8_t *)filas[i].terminal, (uint32_t)strlen(filas[i].terminal), 0);
        CHECK(textses_tecla_sacar(&s, &k));
        nuevo();
        bytes(filas[i].ps2, filas[i].n);
        CHECK_EQ(n_ev, 1);
        CHECK(es(0, k.caracter, k.scan, k.no_caracter, k.estado));
    }
}

/* Toggles, repeats, releases, fake shifts and Pause. */
static void estados(void)
{
    nuevo();
    B(0x3A, 0x3A, 0x3A, 0xBA);          /* Caps Lock held: one toggle */
    CHECK_EQ(set1_estado(&t), 0x0040);
    B(0x3A, 0xBA);
    CHECK_EQ(set1_estado(&t), 0x0000);
    B(0xE0, 0x52, 0xE0, 0x52, 0xE0, 0xD2);   /* Insert held: one toggle, two events */
    CHECK_EQ(n_ev, 2);
    CHECK(es(0, 0xE0, 0x52, 1, 0x0080) && es(1, 0xE0, 0x52, 1, 0x0080));
    B(0xE0, 0x52, 0xE0, 0xD2);
    CHECK(es(2, 0xE0, 0x52, 1, 0x0000));
    /* Releases give nothing. */
    nuevo();
    B(0x9E, 0x81, 0xE0, 0xD2, 0xD7);
    CHECK_EQ(n_ev, 0);
    CHECK_EQ(t.descartadas, 0);
    /* Fake shifts around an edit key with Num Lock (set 1, figure 8): dropped. */
    B(0xE0, 0x2A, 0xE0, 0x47, 0xE0, 0xC7, 0xE0, 0xAA);
    CHECK_EQ(n_ev, 1);
    CHECK(es(0, 0xE0, 0x47, 1, 0x0000));
    /* Right Shift and right Ctrl. */
    nuevo();
    B(0x36, 0x1E, 0xB6, 0xE0, 0x1D, 0x1E, 0xE0, 0x9D);
    CHECK(es(0, 'A', 0x1E, 0, 0x0001));
    CHECK(es(1, 0x01, 0x1E, 0, 0x0404));
    CHECK_EQ(set1_estado(&t), 0);
    /* Pause (E1 1D 45 E1 9D C5): no event, one key dropped, the next one arrives. */
    nuevo();
    B(0xE1, 0x1D, 0x45, 0xE1, 0x9D, 0xC5, 0x1E);
    CHECK_EQ(n_ev, 1);
    CHECK(es(0, 'a', 0x1E, 0, 0));
    CHECK_EQ(t.descartadas, 1);
}

/* Keys outside the closed list: dropped and counted; the state is kept. */
static void fuera_de_lista(void)
{
    nuevo();
    B(0x47, 0xC7);                      /* keypad 7 (Home without E0) */
    B(0x45, 0xC5, 0x46, 0xC6);          /* Num Lock, Scroll Lock */
    B(0x37, 0xB7, 0x4E, 0xCE);          /* keypad * and + */
    B(0xE0, 0x1C, 0xE0, 0x9C);          /* keypad Enter */
    B(0xE0, 0x35, 0xE0, 0xB5);          /* keypad / */
    B(0x38, 0x1E, 0x9E, 0xB8);          /* Alt+a */
    B(0xE0, 0x38, 0x10, 0x90, 0xE0, 0xB8);   /* AltGr+q */
    B(0x1D, 0x02, 0x82, 0x9D);          /* Ctrl+1 */
    B(0x2A, 0x3F, 0xBF, 0xAA);          /* Shift+F5 */
    B(0x2A, 0xE0, 0x52, 0xE0, 0xD2, 0xAA);   /* Shift+Insert: Insert does not toggle */
    B(0x1D, 0x01, 0x81, 0x9D);          /* Ctrl+Esc */
    B(0x7E, 0x5D);                      /* unknown codes */
    CHECK_EQ(n_ev, 0);
    CHECK_EQ(t.descartadas, 15);
    CHECK_EQ(set1_estado(&t), 0);
    B(0x1E);
    CHECK(es(0, 'a', 0x1E, 0, 0));
}

/* The auxiliary device (status bit 5): its bytes are dropped and counted, and
 * they do not break a key of the keyboard that is in progress. */
static void auxiliar(void)
{
    struct textses_tecla k;

    nuevo();
    CHECK(!set1_leido(&t, 0x01, 0xE0, 0, &k));          /* prefix of the keyboard */
    CHECK(!set1_leido(&t, 0x21, 0x08, 0, &k));          /* a mouse packet: three bytes */
    CHECK(!set1_leido(&t, 0x21, 0x1E, 0, &k));
    CHECK(!set1_leido(&t, 0x21, 0x52, 0, &k));
    CHECK(set1_leido(&t, 0x01, 0x52, 7, &k));            /* E0 52: Insert, not 'a' */
    CHECK(k.caracter == 0xE0 && k.scan == 0x52 && k.no_caracter == 1 && k.estado == 0x0080 && k.tiempo == 7);
    CHECK_EQ(t.aux, 3);
    CHECK_EQ(t.bytes, 2);
    CHECK_EQ(t.descartadas, 0);
    CHECK(!set1_leido(&t, 0x25, 0x1E, 0, &k));          /* bit 5 with other status bits */
    CHECK_EQ(t.aux, 4);
}

int main(void)
{
    PRUEBA(arcaos);
    PRUEBA(imprimibles);
    PRUEBA(decision7);
    PRUEBA(estados);
    PRUEBA(fuera_de_lista);
    PRUEBA(auxiliar);
    return PRUEBA_FIN();
}
