/* Second DLL of the import cycle (Spec S6b, R3, test 3). */

extern int __syscall CicA(int x);

int __syscall CicB(int x)
{
    return x > 0 ? CicA(x - 1) : 1;
}
