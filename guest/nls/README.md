NLS.DLL de 32 bits (Open Watcom): `DosQueryDBCSEnv` local, sin VMCALL (S6b; D-46, D-47, D-166).

- `nls.c`: `nls_query_dbcs_env`, exportada como `NLS.6` por
  `out/gen/guest/nls_exports.lnk` (generado desde `api/nls.toml`). Con página
  de códigos 0 (la actual, 437), 437 u 850 y país 0 o 1 llena de ceros todo el
  búfer (`cb` bytes) y devuelve 0; con otra página o con otro país devuelve 398
  (`ERROR_NLS_NO_CTRY_CODE`) y escribe `0,0` si caben dos bytes (D-166;
  `docs/fuentes.md`, fila de `DosQueryDBCSEnv` y fila observada de
  `CODEPAGE`).
- Sin rutina de entrada ni objetos compartidos (D-148).

Enlace: base 0x1D000000, que no se solapa con DOSCALLS (0x1C000000), con
`option internalrelocs` y `option togglerelocs` (D-70); la dirección real la
decide el registro de `lib/os2exec`. La compila `scripts/guest.sh` en
`out/guest/NLS.DLL`.
