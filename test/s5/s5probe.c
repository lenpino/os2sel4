/*
 * OS/2 test task of the S5 image (Spec S5, "Pruebas"; B only). It does not
 * run seL4_VMEnter: its thread 1 checks the guest memory through the host
 * window (D-18), DosAllocMem and DosFreeMem through os2mem with its OS/2
 * thread badge (since amendment S8 the facade, s5test, serves them with
 * lib/os2mem/) and, since amendment S4, the page map (D-86). Prints «S5 probe OK» or «S5 probe
 * FALLA <paso>» on COM2 and reads address 0 of the host window (unmapped),
 * which causes the fault s5test waits for.
 */

#include "flags.h"
#include "gen_errors.h"
#include "gen_os2mem_client.h"
#include "gen_vmctl_client.h"
#include "kal42_boot.h"
#include "s5.h"

#define RW (PAG_READ | PAG_WRITE)

static volatile uint32_t *invitado(uint32_t dir)
{
    return (volatile uint32_t *)(kal42_boot()->guest_window + dir);
}

/* True if [dir, dir + n) of the guest is zeroed. */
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

/* Bits of the page of dir in the page map of the task (D-86). */
static uint32_t mapa(uint32_t dir)
{
    return KAL42_PAGE_BITS((const volatile uint8_t *)KAL42_PAGE_MAP, dir / 0x1000u);
}

static void llenar(uint32_t dir, uint32_t n)
{
    volatile uint32_t *p = invitado(dir);
    uint32_t i;

    for (i = 0; i < n / 4; i++)
        p[i] = ~S5_PATRON(i);
}

/* Returns 0 if everything matches, or the number of the first failing step. */
static int probar(void)
{
    volatile uint32_t *obj = invitado(S5_OBJ_DIR);
    uint32_t i, addr = 0, addr2 = 0, addr3 = 0, a = 0, sz = 0, espacios, n_mem;
    uint64_t libres, usados;
    uint8_t mem[60];

    /* 1. The pattern s5test wrote through the load window. */
    for (i = 0; i < S5_OBJ_SIZE / 4; i++) {
        if (obj[i] != S5_PATRON(i))
            return 1;
    }
    /* 2. The GDT of the thread, reserved by the facade and zeroed (S4 will write it; D-76, D-131). */
    if (!en_cero(0xF0000000u + kal42_tid() * 0x2000u, 0x2000))
        return 2;
    /* 3. Committed reservation: 64 KB aligned, above the map object, zeroed. */
    if (gen_os2mem_alloc(0x11000, RW | PAG_COMMIT, &addr) != 0 || addr % 0x10000 != 0 || addr < 0x20000 ||
        !en_cero(addr, 0x11000))
        return 3;
    llenar(addr, 0x11000);
    /* 4. No commit: the next 64 KB reservation (the previous one takes 128 KB). */
    if (gen_os2mem_alloc(0x10000, RW, &addr2) != 0 || addr2 != addr + 0x20000)
        return 4;
    /* 5. Size 0, no access and PAG_GUARD (D-81). */
    if (gen_os2mem_alloc(0, RW, &a) != ERROR_INVALID_PARAMETER || gen_os2mem_alloc(0x1000, 0, &a) != ERROR_INVALID_PARAMETER ||
        gen_os2mem_alloc(0x1000, PAG_READ | PAG_GUARD, &a) != ERROR_INVALID_PARAMETER)
        return 5;
    /* 6. free only of the base of an alloc reservation. */
    /* Spec H6b, R3: size is 0 on an error (the committed bytes on success). */
    if (gen_os2mem_free(addr + 0x1000, &sz) != ERROR_INVALID_ADDRESS || sz != 0 || gen_os2mem_free(addr, &sz) != 0 ||
        gen_os2mem_free(addr, &sz) != ERROR_INVALID_ADDRESS || sz != 0 ||
        gen_os2mem_free(S5_OBJ_DIR, &sz) != ERROR_INVALID_ADDRESS || sz != 0)
        return 6;
    /* 7. Reuse: the same address, with a zeroed frame. */
    if (gen_os2mem_alloc(0x1000, RW | PAG_COMMIT, &addr3) != 0 || addr3 != addr || !en_cero(addr3, 0x1000))
        return 7;
    /* 8. vmctl only for the personality (D-131). */
    if (gen_vmctl_stats(&libres, &usados, &espacios, mem, sizeof mem, &n_mem) != OS_ACCESS_DENIED)
        return 8;
    /* 10. Page map (D-86, amendment S4): committed and writable per the object and alloc. */
    for (i = 0; i < S5_OBJ_SIZE; i += 0x1000) {
        if (mapa(S5_OBJ_DIR + i) != (KAL42_PAGE_COMMITTED | KAL42_PAGE_WRITABLE))
            return 10;
    }
    if (mapa(S5_OBJ_DIR + S5_OBJ_SIZE) != 0 || mapa(0) != 0 ||
        mapa(0xF0000000u + kal42_tid() * 0x2000u) != KAL42_PAGE_COMMITTED ||
        mapa(0xF0000000u + kal42_tid() * 0x2000u + 0x1000u) != KAL42_PAGE_COMMITTED ||
        mapa(addr3) != (KAL42_PAGE_COMMITTED | KAL42_PAGE_WRITABLE) || mapa(addr + 0x1000) != 0 ||
        mapa(addr + 0x10000) != 0 || mapa(addr2) != 0)
        return 10;
    return 0;
}

int main(void)
{
    int paso = probar();

    if (paso == 0) {
        kal42_puts("S5 probe OK\n");
    } else {
        kal42_puts("S5 probe FALLA ");
        kal42_put_dec((uint64_t)paso);
        kal42_puts("\n");
    }
    /* 9. Guest address 0: unmapped (D-16). */
    (void)*invitado(0);
    return 0;
}
