NLS.DLL de 32 bits (Open Watcom): `DosQueryDBCSEnv` local, sin VMCALL (S6b; D-46, D-47).

- `nls.c`: `nls_query_dbcs_env`, exportada como `NLS.6` por
  `out/gen/guest/nls_exports.lnk` (generado desde `api/nls.toml`). Con página
  de códigos 0 (la actual, 437), 437 u 850 escribe `0,0` si caben dos bytes y
  devuelve 0; con otra devuelve 476 (`ERROR_CODE_PAGE_NOT_FOUND`, provisional
  hasta S0; `docs/fuentes.md`, fila de `DosQueryDBCSEnv`).
- Sin rutina de entrada ni objetos compartidos (D-148).

Enlace: base 0x1D000000, que no se solapa con DOSCALLS (0x1C000000), con
`option internalrelocs` y `option togglerelocs` (D-70); la dirección real la
decide el registro de `lib/os2exec`. La compila `scripts/guest.sh` en
`out/guest/NLS.DLL`.
