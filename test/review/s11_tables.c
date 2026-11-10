/* Model the kernel's occupied page-table check, absent from the existing simulator. */
#include <assert.h>
#include <stdio.h>
#include "gen_vmctl_demux.h"
#include "mapeo.h"
#include "presupuesto.h"
#include "sim.h"

seL4_Error sim_original_arch_table_map(enum obj_tipo t, seL4_CPtr cap, seL4_CPtr root, seL4_Word addr);
seL4_Error arch_table_map(enum obj_tipo t, seL4_CPtr cap, seL4_CPtr root, seL4_Word addr)
{
    /* decodeX86PageTableInvocation rejects an already present PDE with DeleteFirst. */
    if (t == OBJ_HOST_TABLE_1 && sim_tablas_en(t, root, addr) != 0)
        return seL4_DeleteFirst;
    return sim_original_arch_table_map(t, cap, root, addr);
}

int main(void)
{
    setvbuf(stdout, NULL, _IONBF, 0);
    const struct pres_politica policy = { { 12, 0, UINT64_MAX }, { 80, 0, UINT64_MAX }, { 12, 0, UINT64_MAX } };
    assert(obj_init() == OS_OK);
    assert(pres_init_con(&policy) == OS_OK);
    assert(mapeo_init() == OS_OK);
    os_procid_t a = os_procid_make(2, 1), b = os_procid_make(3, 1);
    uint32_t created;
    assert(kal42_ipc_vmctl_space_create(&PERSONALIDAD, a, MAPEO_NATIVO) == OS_OK);
    assert(kal42_ipc_vmctl_space_create(&PERSONALIDAD, b, MAPEO_NATIVO) == OS_OK);
    enum os_status first = kal42_ipc_vmctl_window_create(&PERSONALIDAD, a, 1, &created);
    sim_errores_esperados = 1;
    enum os_status second = kal42_ipc_vmctl_window_create(&PERSONALIDAD, b, 1, &created);
    printf("max_threads=%u pid2=%s pid3=%s server_regions=%llx,%llx\n", GEN_MAX_THREADS,
           os_status_name(first), os_status_name(second),
           (unsigned long long)(GEN_WINDOW_SERVER(2, 1) & ~0x1FFFFFull),
           (unsigned long long)(GEN_WINDOW_SERVER(3, 1) & ~0x1FFFFFull));
    return first == OS_OK && second == OS_OK ? 0 : 1;
}
