/* A failed cleanup must keep the local process available for retry. */
#include <assert.h>
#include <stdio.h>
#include "falso.h"

static struct os2exec x;
static enum os_status busy(void *ctx, os_procid_t proc, uint32_t reason, uint32_t code)
{
    (void)ctx; (void)proc; (void)reason; (void)code;
    return OS_BUSY;
}

int main(void)
{
    struct os2exec_ops ops = falso_ops;
    struct os2exec_config cfg = { "monitor", 7, 100, NULL, NULL, 0, NULL, 0, { 0 } };
    struct os2exec_error err;
    struct os2exec_proc *p;
    falso_init();
    falso_agregar_fixture("HELLO.EXE", "HELLO.EXE");
    falso_agregar_fixture("DOSCALLS.DLL", "DOSCALLS.DLL");
    falso_agregar_fixture("NLS.DLL", "NLS.DLL");
    os2exec_init(&x, &ops);
    assert(os2exec_crear(&x, &cfg, "HELLO.EXE", 9, &p, &err) == OS_OK);
    unsigned pid = os_procid_index(p->proc);
    int before = falso_regiones_de(os_procid_v(p->proc));
    ops.proc_terminate = busy;
    assert(os2exec_terminar(&x, p, OS2EXEC_EXIT, 0) == OS_BUSY);
    printf("regions_before=%d regions_after=%d alive=%u modules=%u lookup=%s\n",
           before, falso_regiones_de(os_procid_v(p->proc)), p->vivo, p->n,
           os2exec_proc_de(&x, pid) ? "present" : "missing");
    fflush(stdout);
    assert(os2exec_proc_de(&x, pid) == p);
    falso_init();
    return 0;
}
