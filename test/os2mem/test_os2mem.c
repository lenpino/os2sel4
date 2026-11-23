/*
 * Host tests of lib/os2mem/os2mem.c (Spec S8, R4; D-80, D-81, D-131):
 * DosAllocMem and DosFreeMem over the arenas, with a fake vmctl that records
 * the reservations, commits and releases; since Spec S6b (R4), the facade
 * objects in the first hole.
 */

#include <string.h>

#include "gen_errors.h"
#include "os2mem.h"
#include "flags.h"
#include "prueba.h"

int prueba_fallas;
int prueba_checks;

#define RW (PAG_READ | PAG_WRITE)

static struct {
    int n_reserve, n_commit, n_release;
    uint64_t addr, size;          /* last arguments */
    uint32_t prot;
    enum os_status st_reserve, st_commit, st_release;
} vm_f;

static enum os_status f_reserve(void *ctx, uint64_t addr, uint64_t size, uint32_t prot)
{
    (void)ctx;
    vm_f.n_reserve++;
    vm_f.addr = addr;
    vm_f.size = size;
    vm_f.prot = prot;
    return vm_f.st_reserve;
}

static enum os_status f_commit(void *ctx, uint64_t addr, uint64_t size, uint32_t prot)
{
    (void)ctx;
    vm_f.n_commit++;
    vm_f.addr = addr;
    vm_f.size = size;
    vm_f.prot = prot;
    return vm_f.st_commit;
}

static enum os_status f_release(void *ctx, uint64_t addr)
{
    (void)ctx;
    vm_f.n_release++;
    vm_f.addr = addr;
    return vm_f.st_release;
}

static const struct os2mem_vm vm = { NULL, f_reserve, f_commit, f_release };
static struct arena a;

static void preparar(void)
{
    memset(&vm_f, 0, sizeof vm_f);
    arena_init(&a);
}

static void alloc_comprometido(void)
{
    uint32_t addr = 0;

    preparar();
    CHECK_EQ(os2mem_dos_alloc(&a, &vm, 0x11000, RW | PAG_COMMIT, &addr), 0);
    CHECK_EQ(addr, 0x10000);
    CHECK_EQ(vm_f.n_reserve, 1);
    CHECK_EQ(vm_f.n_commit, 1);
    CHECK_EQ(vm_f.addr, 0x10000);
    CHECK_EQ(vm_f.size, 0x11000);   /* commit rounded to 4 KB */
    CHECK_EQ(vm_f.prot, OS2MEM_PROT_R | OS2MEM_PROT_W | OS2MEM_PROT_X);
    /* The next one comes after the 128 KB reserved. */
    CHECK_EQ(os2mem_dos_alloc(&a, &vm, 0x1000, PAG_READ, &addr), 0);
    CHECK_EQ(addr, 0x30000);
    CHECK_EQ(vm_f.n_commit, 1);     /* without PAG_COMMIT nothing is committed */
    CHECK_EQ(vm_f.size, 0x10000);   /* 64 KB reservation */
    CHECK_EQ(vm_f.prot, OS2MEM_PROT_R | OS2MEM_PROT_X);
}

/* Spec H6b, R3 and R8: the committed bytes of a reservation (the size of
 * os2mem.free, the bytes that had LDT descriptors), also the first one of
 * the arena; 0 for an address that is not the base of a reservation. */
static void comprometido(void)
{
    uint32_t addr = 0, otra = 0;

    preparar();
    CHECK_EQ(os2mem_dos_alloc(&a, &vm, 0x1800, RW | PAG_COMMIT, &addr), 0);
    CHECK_EQ(os2mem_dos_alloc(&a, &vm, 0x1000, RW, &otra), 0);
    CHECK_EQ(os2mem_comprometido(&a, addr), 0x2000);
    CHECK_EQ(os2mem_comprometido(&a, otra), 0);
    CHECK_EQ(os2mem_comprometido(&a, addr + 0x1000), 0);
    CHECK_EQ(os2mem_comprometido(&a, 0x7000000), 0);
}

static void alloc_flags_invalidas(void)
{
    uint32_t addr = 0;

    preparar();
    CHECK_EQ(os2mem_dos_alloc(&a, &vm, 0, RW, &addr), ERROR_INVALID_PARAMETER);
    CHECK_EQ(os2mem_dos_alloc(&a, &vm, 0x1000, 0, &addr), ERROR_INVALID_PARAMETER);
    CHECK_EQ(os2mem_dos_alloc(&a, &vm, 0x1000, PAG_READ | PAG_GUARD, &addr), ERROR_INVALID_PARAMETER);
    CHECK_EQ(vm_f.n_reserve, 0);
    CHECK_EQ(a.n, 0);
}

static void alloc_sin_memoria(void)
{
    uint32_t addr = 0;

    /* No memory in vmctl: 8 and the arena does not keep the reservation. */
    preparar();
    vm_f.st_reserve = OS_NO_MEMORY;
    CHECK_EQ(os2mem_dos_alloc(&a, &vm, 0x1000, RW, &addr), ERROR_NOT_ENOUGH_MEMORY);
    CHECK_EQ(a.n, 0);
    /* The commit fails: the reservation is released. */
    preparar();
    vm_f.st_commit = OS_QUOTA_EXCEEDED;
    CHECK_EQ(os2mem_dos_alloc(&a, &vm, 0x1000, RW | PAG_COMMIT, &addr), ERROR_NOT_ENOUGH_MEMORY);
    CHECK_EQ(vm_f.n_release, 1);
    CHECK_EQ(vm_f.addr, 0x10000);
    CHECK_EQ(a.n, 0);
    /* A status the facade does not translate is internal. */
    preparar();
    vm_f.st_reserve = OS_ALREADY_EXISTS;
    CHECK_EQ(os2mem_dos_alloc(&a, &vm, 0x1000, RW, &addr), OS2MEM_INTERNO);
    CHECK_EQ(a.n, 0);
}

static void free_solo_bases_de_alloc(void)
{
    uint32_t addr = 0;

    preparar();
    CHECK_EQ(os2mem_objeto(&a, &vm, 0x10000, 0x3000, RW), 0);
    CHECK_EQ(vm_f.n_commit, 1);
    CHECK_EQ(vm_f.size, 0x3000);
    CHECK_EQ(os2mem_dos_alloc(&a, &vm, 0x1000, RW, &addr), 0);
    CHECK_EQ(addr, 0x20000);
    CHECK_EQ(os2mem_dos_free(&a, &vm, addr + 0x1000), ERROR_INVALID_ADDRESS);
    CHECK_EQ(os2mem_dos_free(&a, &vm, 0x10000), ERROR_INVALID_ADDRESS);   /* facade object */
    CHECK_EQ(vm_f.n_release, 0);
    CHECK_EQ(os2mem_dos_free(&a, &vm, addr), 0);
    CHECK_EQ(vm_f.n_release, 1);
    CHECK_EQ(vm_f.addr, addr);
    CHECK_EQ(os2mem_dos_free(&a, &vm, addr), ERROR_INVALID_ADDRESS);
    /* The address is reused. */
    CHECK_EQ(os2mem_dos_alloc(&a, &vm, 0x1000, RW, &addr), 0);
    CHECK_EQ(addr, 0x20000);
    /* release fails: internal and the reservation stays. */
    vm_f.st_release = OS_INVALID_ADDRESS;
    CHECK_EQ(os2mem_dos_free(&a, &vm, addr), OS2MEM_INTERNO);
    CHECK(arena_buscar(&a, addr) >= 0);
}

/* Spec S10, R6 (D-193): DosFreeMem on the thread-local memory block gives 5 and frees nothing. */
static void free_memoria_local(void)
{
    struct arena_global g;

    preparar();
    arena_global_init(&g);
    arena_init_global(&a, &g);
    CHECK_EQ(os2mem_dos_free(&a, &vm, ARENA_TLM), ERROR_ACCESS_DENIED);
    CHECK_EQ(os2mem_dos_free(&a, &vm, ARENA_TLM + 0x30), ERROR_INVALID_ADDRESS);
    CHECK_EQ(vm_f.n_release, 0);
    CHECK(arena_buscar(&a, ARENA_TLM) >= 0);
}

/* Facade objects in the first hole (Spec S6b, R4): not freed by DosFreeMem. */
static void objeto_hueco(void)
{
    uint32_t addr = 0, otro = 0;

    preparar();
    CHECK_EQ(os2mem_objeto(&a, &vm, 0x10000, 0x1000, RW), 0);
    CHECK_EQ(os2mem_objeto_hueco(&a, &vm, 0x40, RW, &addr), 0);
    CHECK_EQ(addr, 0x20000);
    CHECK_EQ(vm_f.n_commit, 2);
    CHECK_EQ(vm_f.size, 0x1000);   /* committed rounded to 4 KB */
    CHECK_EQ(os2mem_objeto_hueco(&a, &vm, 0x10000, RW, &otro), 0);
    CHECK_EQ(otro, 0x30000);
    CHECK_EQ(os2mem_objeto_hueco(&a, &vm, 0x40, PAG_GUARD | PAG_READ, &otro), ERROR_INVALID_PARAMETER);
    CHECK_EQ(os2mem_dos_free(&a, &vm, addr), ERROR_INVALID_ADDRESS);
    CHECK_EQ(os2mem_objeto_liberar(&a, &vm, addr + 0x1000), ERROR_INVALID_ADDRESS);
    CHECK_EQ(os2mem_objeto_liberar(&a, &vm, addr), 0);
    CHECK_EQ(vm_f.n_release, 1);
    CHECK_EQ(arena_buscar(&a, addr), -1);
    /* A DosAllocMem reservation is not a facade object. */
    CHECK_EQ(os2mem_dos_alloc(&a, &vm, 0x1000, RW, &addr), 0);
    CHECK_EQ(os2mem_objeto_liberar(&a, &vm, addr), ERROR_INVALID_ADDRESS);
    /* release fails: internal and the object stays. */
    vm_f.st_release = OS_INVALID_ADDRESS;
    CHECK_EQ(os2mem_objeto_liberar(&a, &vm, otro), OS2MEM_INTERNO);
    CHECK(arena_buscar(&a, otro) >= 0);
}

static void interno_no_es_un_apiret(void)
{
    /* Decision 39: different from 0, 8, 87 and 487. */
    CHECK(OS2MEM_INTERNO != 0);
    CHECK(OS2MEM_INTERNO != 8);
    CHECK(OS2MEM_INTERNO != 87);
    CHECK(OS2MEM_INTERNO != 487);
    CHECK_EQ(ERROR_NOT_ENOUGH_MEMORY, 8);
    CHECK_EQ(ERROR_INVALID_PARAMETER, 87);
    CHECK_EQ(ERROR_INVALID_ADDRESS, 487);
}

int main(void)
{
    PRUEBA(interno_no_es_un_apiret);
    PRUEBA(alloc_comprometido);
    PRUEBA(comprometido);
    PRUEBA(alloc_flags_invalidas);
    PRUEBA(alloc_sin_memoria);
    PRUEBA(free_solo_bases_de_alloc);
    PRUEBA(free_memoria_local);
    PRUEBA(objeto_hueco);
    return PRUEBA_FIN();
}
