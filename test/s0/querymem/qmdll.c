/*
 * QMDLL.DLL (Spec S0, group D, as amended by Spec S10, R6b; D-237): the own
 * DLL of QUERYMEM. No entry routine and no shared object (D-148): a code
 * object (QmdllCodigo) and a data object (dato), whose addresses QUERYMEM
 * queries with DosQueryMem.
 */

typedef unsigned long ULONG;

static ULONG dato = 0x51DA7A00u;   /* initialized: in the data object */

/* Address of the data object of the DLL. */
ULONG __syscall QmdllDatos(void)
{
    return (ULONG)&dato;
}

/* A function of the code object; returns its own address. */
ULONG __syscall QmdllCodigo(void)
{
    return (ULONG)QmdllCodigo;
}
