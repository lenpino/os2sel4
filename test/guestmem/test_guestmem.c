/*
 * Host tests of lib/guestmem (Spec S4, R2; D-86): ranges at the page edge,
 * 32-bit overflow, n = 0 and pages without the write bit. The window is a
 * 256 KB buffer (addresses 0 to 0x3FFFF): ASan detects any access outside
 * it, so an invalid range that touched the window would make the test fail.
 * Since Spec S10 (R3; D-205), the translation of the thread-local page, per
 * thread.
 */

#include <pthread.h>
#include <stdlib.h>
#include <string.h>

#include "guestmem.h"
#include "kal42_boot.h"
#include "prueba.h"

int prueba_fallas;
int prueba_checks;

#define VENTANA 0x40000u

static uint8_t *ventana;
static uint8_t mapa[KAL42_PAGE_MAP_SIZE];

#define RO KAL42_PAGE_COMMITTED
#define RW (KAL42_PAGE_COMMITTED | KAL42_PAGE_WRITABLE)

static void marcar(uint32_t pag, uint32_t bits)
{
    mapa[pag / 4] = (uint8_t)((mapa[pag / 4] & ~(3u << (pag % 4 * 2))) | bits << (pag % 4 * 2));
}

/* Epoch pages of the test (Spec S10, R5b): the calling thread uses slot 0. */
static struct epoch_global epoca_g;
static struct epoch_slots epoca_s;

/* Pages 0x10 (RW), 0x11 (RO), 0x12 not committed, 0x13 (RW) and the last one of the space (RO). */
static void preparar(void)
{
    epoch_init(&epoca_g, &epoca_s);
    guestmem_epocas(&epoca_g, &epoca_s);
    guestmem_ranura(0);
    memset(mapa, 0, sizeof mapa);
    memset(ventana, 0xAA, VENTANA);
    marcar(0x10, RW);
    marcar(0x11, RO);
    marcar(0x13, RW);
    marcar(0xFFFFF, RO);
    guestmem_bases(ventana, mapa);
}

static void formato_del_mapa(void)
{
    preparar();
    CHECK_EQ(KAL42_PAGE_BITS(mapa, 0x10), RW);
    CHECK_EQ(KAL42_PAGE_BITS(mapa, 0x11), RO);
    CHECK_EQ(KAL42_PAGE_BITS(mapa, 0x12), 0);
    CHECK_EQ(mapa[4], 0xC7);           /* pages 0x10 to 0x13 from bit 0: 11, 01, 00, 11 */
    CHECK_EQ(mapa[4] >> 6, 3);
    CHECK_EQ(KAL42_PAGE_BITS(mapa, 0xFFFFF), RO);
    CHECK_EQ(mapa[sizeof mapa - 1], 0x40);
}

static void tamano_cero(void)
{
    preparar();
    CHECK_EQ(gen_guest_check(0, 0, 0), 0);
    CHECK_EQ(gen_guest_check(0x12000, 0, 1), 0);
    CHECK_EQ(gen_guest_check(0xFFFFFFFFu, 0, 1), 0);
    CHECK_EQ(gen_guest_read(0xFFFFFFFFu, NULL, 0), 0);
    CHECK_EQ(gen_guest_write(0x12000, NULL, 0), 0);
}

static void borde_de_pagina(void)
{
    preparar();
    /* Inside a page and right up to its end. */
    CHECK_EQ(gen_guest_check(0x10000, 0x1000, 1), 0);
    CHECK_EQ(gen_guest_check(0x10FFC, 4, 1), 0);
    /* Crosses into a read-only page: read yes, write no. */
    CHECK_EQ(gen_guest_check(0x10FFC, 8, 0), 0);
    CHECK_EQ(gen_guest_check(0x10FFC, 8, 1), 1);
    CHECK_EQ(gen_guest_check(0x11000, 1, 1), 1);
    /* Last byte of 0x11 and first of 0x12, not committed. */
    CHECK_EQ(gen_guest_check(0x11FFF, 1, 0), 0);
    CHECK_EQ(gen_guest_check(0x11FFF, 2, 0), 1);
    CHECK_EQ(gen_guest_check(0x12000, 1, 0), 1);
    /* A hole in the middle invalidates the whole range. */
    CHECK_EQ(gen_guest_check(0x10000, 0x4000, 0), 1);
    CHECK_EQ(gen_guest_check(0x13000, 0x1000, 1), 0);
    CHECK_EQ(gen_guest_check(0x13000, 0x1001, 1), 1);
    /* Page 0 and below 0x10000: not committed. */
    CHECK_EQ(gen_guest_check(0, 4, 0), 1);
}

static void desborde_de_32_bits(void)
{
    preparar();
    CHECK_EQ(gen_guest_check(0xFFFFF000u, 0x1000, 0), 0);
    CHECK_EQ(gen_guest_check(0xFFFFFFFFu, 1, 0), 0);
    CHECK_EQ(gen_guest_check(0xFFFFFFFFu, 2, 0), 1);
    CHECK_EQ(gen_guest_check(0xFFFFF000u, 0x1001, 0), 1);
    CHECK_EQ(gen_guest_check(0x10000, 0xFFFFFFFFu, 0), 1);
    CHECK_EQ(gen_guest_check(1, 0xFFFFFFFFu, 0), 1);
    CHECK_EQ(gen_guest_check(0xFFFFF000u, 0x1000, 1), 1);   /* read-only */
}

static void lectura_y_escritura(void)
{
    uint8_t buf[8] = { 1, 2, 3, 4, 5, 6, 7, 8 }, otro[8];
    unsigned i;

    preparar();
    CHECK_EQ(gen_guest_write(0x10FFC, buf, 4), 0);
    CHECK_EQ(memcmp(ventana + 0x10FFC, buf, 4), 0);
    CHECK_EQ(ventana[0x11000], 0xAA);
    memset(otro, 0, sizeof otro);
    CHECK_EQ(gen_guest_read(0x10FFC, otro, 8), 0);
    CHECK_EQ(memcmp(otro, buf, 4), 0);
    CHECK_EQ(otro[4], 0xAA);
    /* An invalid write touches nothing, not even the valid part of the range. */
    CHECK_EQ(gen_guest_write(0x10FFC, buf, 8), 1);
    CHECK_EQ(ventana[0x11000], 0xAA);
    CHECK_EQ(gen_guest_write(0x11FFC, buf, 8), 1);
    for (i = 0; i < 4; i++)
        CHECK_EQ(ventana[0x11FFC + i], 0xAA);
    /* An invalid read does not write the destination buffer. */
    memset(otro, 0x55, sizeof otro);
    CHECK_EQ(gen_guest_read(0x11FFC, otro, 8), 1);
    CHECK_EQ(otro[0], 0x55);
}

/*
 * Thread-local page (Spec S10, R3; D-205): page 0x20 (not committed in the
 * map) goes to the frame at 0x30000; a range that crosses its edges is split
 * and the neighbours keep the map rules.
 */
#define TLM 0x20000u
#define FRAME 0x30000u
#define FRAME_2 0x38000u

static void *otro_hilo(void *arg)
{
    uint8_t b = 0;

    /* Another thread without guestmem_hilo: the page is not translated nor valid. */
    *(int *)arg = gen_guest_read(TLM, &b, 1);
    return NULL;
}

/* Another thread with its own frame: its accesses to the page go to FRAME_2. */
static void *hilo_con_frame(void *arg)
{
    uint8_t b = 0x5A, leido = 0;
    int *r = arg;

    guestmem_ranura(1);
    guestmem_hilo(TLM, FRAME_2);
    r[0] = gen_guest_write(TLM + 0x40, &b, 1);
    r[1] = gen_guest_read(TLM + 0x10, &leido, 1);
    r[2] = leido;
    return NULL;
}

static void memoria_local(void)
{
    uint8_t buf[8] = { 1, 2, 3, 4, 5, 6, 7, 8 }, otro[8];
    pthread_t t;
    int r = -1, rr[3] = { -1, -1, -1 };
    unsigned i;

    preparar();
    CHECK_EQ(gen_guest_check(TLM, 4, 0), 1);   /* before guestmem_hilo */
    guestmem_hilo(TLM + 0x123, FRAME);           /* any address of the page */
    CHECK_EQ(gen_guest_check(TLM, 0x1000, 1), 0);
    CHECK_EQ(gen_guest_write(TLM + 0x10, buf, 8), 0);
    CHECK_EQ(memcmp(ventana + FRAME + 0x10, buf, 8), 0);
    CHECK_EQ(ventana[TLM + 0x10], 0xAA);       /* the identity page is not touched */
    memset(otro, 0, sizeof otro);
    CHECK_EQ(gen_guest_read(TLM + 0x10, otro, 8), 0);
    CHECK_EQ(memcmp(otro, buf, 8), 0);
    /* Upper edge: the next page (0x21) is not committed. */
    CHECK_EQ(gen_guest_write(TLM + 0xFFC, buf, 8), 1);
    CHECK_EQ(ventana[FRAME + 0xFFC], 0xAA);
    /* Upper edge with a committed neighbour: the map is consulted for page 0x21 and the range is split. */
    marcar(0x21, RW);
    CHECK_EQ(gen_guest_write(TLM + 0xFFC, buf, 8), 0);
    CHECK_EQ(memcmp(ventana + FRAME + 0xFFC, buf, 4), 0);
    CHECK_EQ(memcmp(ventana + TLM + 0x1000, buf + 4, 4), 0);
    for (i = 0; i < 4; i++)
        CHECK_EQ(ventana[TLM + 0xFFC + i], 0xAA);
    memset(otro, 0, sizeof otro);
    CHECK_EQ(gen_guest_read(TLM + 0xFFC, otro, 8), 0);
    CHECK_EQ(memcmp(otro, buf, 8), 0);
    /* Read-only neighbour above: the write fails and the frame keeps its bytes. */
    marcar(0x21, RO);
    memset(otro, 0x77, sizeof otro);
    CHECK_EQ(gen_guest_write(TLM + 0xFFC, otro, 8), 1);
    CHECK_EQ(memcmp(ventana + FRAME + 0xFFC, buf, 4), 0);
    /* Lower edge with a committed neighbour: page 0x1F becomes RW and the range is split. */
    marcar(0x1F, RW);
    CHECK_EQ(gen_guest_write(TLM - 4, buf, 8), 0);
    CHECK_EQ(memcmp(ventana + TLM - 4, buf, 4), 0);
    CHECK_EQ(memcmp(ventana + FRAME, buf + 4, 4), 0);
    for (i = 0; i < 4; i++)
        CHECK_EQ(ventana[TLM + i], 0xAA);
    memset(otro, 0, sizeof otro);
    CHECK_EQ(gen_guest_read(TLM - 4, otro, 8), 0);
    CHECK_EQ(memcmp(otro, buf, 8), 0);
    /* Read-only neighbour: a write that crosses it fails and touches nothing. */
    marcar(0x1F, RO);
    CHECK_EQ(gen_guest_write(TLM - 4, otro, 8), 1);
    CHECK_EQ(gen_guest_read(TLM - 4, otro, 8), 0);
    /* Per thread. */
    CHECK_EQ(pthread_create(&t, NULL, otro_hilo, &r), 0);
    pthread_join(t, NULL);
    CHECK_EQ(r, 1);
    /* The translation uses the frame of the calling thread, not the one of the first thread. */
    ventana[FRAME_2 + 0x10] = 0x3C;
    CHECK_EQ(pthread_create(&t, NULL, hilo_con_frame, rr), 0);
    pthread_join(t, NULL);
    CHECK_EQ(rr[0], 0);
    CHECK_EQ(rr[1], 0);
    CHECK_EQ(rr[2], 0x3C);
    CHECK_EQ(ventana[FRAME_2 + 0x40], 0x5A);
    CHECK_EQ(ventana[FRAME + 0x40], 0xAA);
    CHECK_EQ(ventana[TLM + 0x40], 0xAA);
    /* The first thread still translates to its own frame. */
    memset(otro, 0, sizeof otro);
    CHECK_EQ(gen_guest_read(TLM + 0x10, otro, 8), 0);
    CHECK_EQ(memcmp(otro, buf, 8), 0);
}

/* Invalid ranges outside the buffer: if the window were touched, ASan detects it. */
/*
 * Epoch spans (Spec S10, R5b; D-213): every access opens and closes the span
 * of the calling thread, so the slot is QUIESCENT after it and G does not
 * change; a thread without slot gets no access; k >= EPOCH_SLOTS is refused.
 */
static void *sin_ranura(void *arg)
{
    uint8_t b = 0;

    *(int *)arg = gen_guest_read(0x10000, &b, 1) | gen_guest_check(0x10000, 0, 0) << 1;
    return NULL;
}

static void tramos(void)
{
    uint8_t buf[8] = { 0 };
    pthread_t t;
    int r = 0;

    preparar();
    CHECK_EQ(gen_guest_read(0x10000, buf, 8), 0);
    CHECK_EQ(gen_guest_write(0x10000, buf, 8), 0);
    CHECK_EQ(gen_guest_check(0x10000, 8, 1), 0);
    CHECK_EQ(gen_guest_write(0x12000, buf, 8), 1);   /* invalid: the span is closed too */
    CHECK_EQ(atomic_load(&epoca_s.s[0]), 0);
    CHECK_EQ(atomic_load(&epoca_g.g), EPOCH_INITIAL);
    /* Spec S10, R9: outside a span the own slot reads 0; set from outside, it reads that value. */
    CHECK_EQ(guestmem_epoca_propia(), 0);
    atomic_store(&epoca_s.s[0], 5);
    CHECK_EQ(guestmem_epoca_propia(), 5);
    atomic_store(&epoca_s.s[0], 0);
    CHECK_EQ(guestmem_ranura(EPOCH_SLOTS - 1), 0);
    CHECK_EQ(guestmem_ranura(EPOCH_SLOTS), 1);
    CHECK_EQ(gen_guest_read(0x10000, buf, 8), 0);   /* still slot 511 */
    CHECK_EQ(atomic_load(&epoca_s.s[EPOCH_SLOTS - 1]), 0);
    CHECK_EQ(pthread_create(&t, NULL, sin_ranura, &r), 0);
    pthread_join(t, NULL);
    CHECK_EQ(r, 3);
}

static void sin_tocar_fuera_de_rango(void)
{
    uint8_t buf[16] = { 0 };

    preparar();
    CHECK_EQ(gen_guest_read(0x80000000u, buf, sizeof buf), 1);
    CHECK_EQ(gen_guest_write(0x80000000u, buf, sizeof buf), 1);
    CHECK_EQ(gen_guest_read(0xFFFFFFF8u, buf, sizeof buf), 1);
    CHECK_EQ(gen_guest_write(0xFFFFF000u, buf, sizeof buf), 1);
}

int main(void)
{
    ventana = malloc(VENTANA);
    if (ventana == NULL)
        return 2;
    PRUEBA(formato_del_mapa);
    PRUEBA(tamano_cero);
    PRUEBA(borde_de_pagina);
    PRUEBA(desborde_de_32_bits);
    PRUEBA(lectura_y_escritura);
    PRUEBA(sin_tocar_fuera_de_rango);
    PRUEBA(memoria_local);
    PRUEBA(tramos);
    free(ventana);
    return PRUEBA_FIN();
}
