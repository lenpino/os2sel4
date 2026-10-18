/* First DLL of the import cycle (Spec S6b, R3, test 3). */

extern int __syscall CicB(int x);

int __syscall CicA(int x)
{
    return x > 0 ? CicB(x - 1) : 0;
}
