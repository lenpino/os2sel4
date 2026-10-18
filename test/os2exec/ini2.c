/*
 * Second DLL with an entry routine (Spec S6b, R4, test 5): it imports INI,
 * so the load order is INI2, INI and the initialization order INI, INI2.
 */

extern int __syscall IniFun(void);

unsigned __syscall Ini2Entrada(unsigned hmod, unsigned flag)
{
    (void)hmod;
    return flag + 1;
}

int __syscall Ini2Fun(void)
{
    return IniFun() + 1;
}
