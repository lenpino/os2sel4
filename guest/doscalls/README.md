DOSCALLS.DLL de 32 bits (Open Watcom): APIs locales o por VMCALL y trampolín (S2 y S6b; D-28, D-42, D-43).

Enlace (S6a, R5; D-70): base 0x1C000000, distinta de la del EXE (0x10000), con
los fixups internos conservados y sin el indicador 10h de LX §2.2
(`option internalrelocs` y `option togglerelocs` de `wlink`; ver
`scripts/stubgen.sh`). La base no es un dato de compatibilidad: la posición
real en la arena compartida la deciden S6b y memoria. NLS.DLL, cuando exista,
se enlazará con una base propia que no se solape con esta.
