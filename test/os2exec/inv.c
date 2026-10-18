/*
 * Invariance test DLL (Spec S6b, R3, test 2): absolute internal references
 * (tables of pointers to data and functions), an import by ordinal
 * (DOSCALLS.282) and one by name (NOMB.NombFun). Its pages must be byte
 * identical in every process that loads it.
 */

extern int __syscall DosWrite(int h, void *p, int n, int *escrito);
extern int __syscall NombFun(int x);

int dato_a = 1, dato_b = 2;
int *tabla_d[2] = { &dato_a, &dato_b };
int (__syscall *tabla_f[2])(int) = { NombFun, 0 };

int __syscall InvFun(int x)
{
    int n = 0;

    DosWrite(1, tabla_d, x, &n);
    return tabla_f[0](x) + *tabla_d[1] + n;
}
