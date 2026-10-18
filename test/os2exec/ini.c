/*
 * DLL with an entry routine, INITINSTANCE and TERMINSTANCE (Spec S6b, R3,
 * test 4): the tests patch its flags to build the rejections of D-148 and
 * D-150.
 */

unsigned __syscall IniEntrada(unsigned hmod, unsigned flag)
{
    (void)hmod;
    return flag + 1;
}

int __syscall IniFun(void)
{
    return 7;
}
