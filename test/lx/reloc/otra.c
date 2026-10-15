/*
 * Segundo objeto de código de la DLL de prueba (Spec S6a, R5): se compila
 * con la clase OTRO_CODE, que wlink pone en un objeto ejecutable propio, de
 * modo que la llamada desde reloc.c es un fixup relativo entre objetos.
 */

extern int dato_b;

int otra(int x)
{
    return x * dato_b;
}
