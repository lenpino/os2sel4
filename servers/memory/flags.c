/*
 * Flags de mem.alloc y memctl.map (Spec S5; D-81). Ver flags.h.
 *
 * En la EPT toda página es legible y ejecutable (seL4 16.0.0 fija R y X):
 * PAG_READ y PAG_EXECUTE no cambian el mapeo, y PAG_WRITE lo hace escribible.
 */

#include "flags.h"
#include "gen_errors.h"

#define ACCESO (PAG_READ | PAG_WRITE | PAG_EXECUTE)
#define ADMITIDAS (ACCESO | PAG_COMMIT | OBJ_TILE | OBJ_ANY)

uint32_t flags_alloc(uint32_t flags, struct flags_mem *f)
{
    if ((flags & ~ADMITIDAS) != 0 || (flags & ACCESO) == 0)
        return ERROR_INVALID_PARAMETER;
    f->escritura = (flags & PAG_WRITE) != 0;
    f->compromiso = (flags & PAG_COMMIT) != 0;
    return 0;
}

uint32_t flags_map(uint32_t flags, struct flags_mem *f)
{
    uint32_t st = flags_alloc(flags, f);

    if (st == 0)
        f->compromiso = 1;
    return st;
}
