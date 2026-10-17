/*
 * Second code object of the test DLL (Spec S6a, R5): compiled with class
 * OTRO_CODE, which wlink puts in its own executable object, so that the call
 * from reloc.c is an inter-object relative fixup.
 */

extern int dato_b;

int otra(int x)
{
    return x * dato_b;
}
