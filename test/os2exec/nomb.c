/* DLL exporting by name (Spec S6b, R3, test 3): NombFun is resident and
 * NombNoRes non-resident. */

int __syscall NombFun(int x)
{
    return x + 1;
}

int __syscall NombNoRes(int x)
{
    return x + 2;
}
