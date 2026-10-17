/*
 * Pruebas en el host de lib/os2mem/os2mem.c (Spec S8, R4; D-80, D-81, D-131):
 * DosAllocMem y DosFreeMem sobre las arenas, con un vmctl falso que registra
 * las reservas, los compromisos y las liberaciones.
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
    uint64_t addr, size;          /* últimos argumentos */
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
    CHECK_EQ(vm_f.size, 0x11000);   /* compromiso redondeado a 4 KB */
    CHECK_EQ(vm_f.prot, OS2MEM_PROT_R | OS2MEM_PROT_W | OS2MEM_PROT_X);
    /* La siguiente sale después de los 128 KB reservados. */
    CHECK_EQ(os2mem_dos_alloc(&a, &vm, 0x1000, PAG_READ, &addr), 0);
    CHECK_EQ(addr, 0x30000);
    CHECK_EQ(vm_f.n_commit, 1);     /* sin PAG_COMMIT no se compromete */
    CHECK_EQ(vm_f.size, 0x10000);   /* reserva de 64 KB */
    CHECK_EQ(vm_f.prot, OS2MEM_PROT_R | OS2MEM_PROT_X);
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

    /* Sin memoria en vmctl: 8 y la arena no conserva la reserva. */
    preparar();
    vm_f.st_reserve = OS_NO_MEMORY;
    CHECK_EQ(os2mem_dos_alloc(&a, &vm, 0x1000, RW, &addr), ERROR_NOT_ENOUGH_MEMORY);
    CHECK_EQ(a.n, 0);
    /* Falla el compromiso: se libera la reserva. */
    preparar();
    vm_f.st_commit = OS_QUOTA_EXCEEDED;
    CHECK_EQ(os2mem_dos_alloc(&a, &vm, 0x1000, RW | PAG_COMMIT, &addr), ERROR_NOT_ENOUGH_MEMORY);
    CHECK_EQ(vm_f.n_release, 1);
    CHECK_EQ(vm_f.addr, 0x10000);
    CHECK_EQ(a.n, 0);
    /* Un estado que la fachada no traduce es interno. */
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
    CHECK_EQ(os2mem_dos_free(&a, &vm, 0x10000), ERROR_INVALID_ADDRESS);   /* objeto de la fachada */
    CHECK_EQ(vm_f.n_release, 0);
    CHECK_EQ(os2mem_dos_free(&a, &vm, addr), 0);
    CHECK_EQ(vm_f.n_release, 1);
    CHECK_EQ(vm_f.addr, addr);
    CHECK_EQ(os2mem_dos_free(&a, &vm, addr), ERROR_INVALID_ADDRESS);
    /* La dirección se reutiliza. */
    CHECK_EQ(os2mem_dos_alloc(&a, &vm, 0x1000, RW, &addr), 0);
    CHECK_EQ(addr, 0x20000);
    /* release que falla: interno y la reserva sigue. */
    vm_f.st_release = OS_INVALID_ADDRESS;
    CHECK_EQ(os2mem_dos_free(&a, &vm, addr), OS2MEM_INTERNO);
    CHECK(arena_buscar(&a, addr) >= 0);
}

static void interno_no_es_un_apiret(void)
{
    /* Decisión 39: distinto de 0, 8, 87 y 487. */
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
    PRUEBA(alloc_flags_invalidas);
    PRUEBA(alloc_sin_memoria);
    PRUEBA(free_solo_bases_de_alloc);
    return PRUEBA_FIN();
}
