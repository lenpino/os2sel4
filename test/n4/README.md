# Imagen n4 (solo B)

Inventario de utilidad del hito 5, N4 (Spec H5, R3 de H5b; D-236 y D-258).
Corren tres programas de terceros de consola, LX de 32 bits, sin cambiar sus
binarios: `WDUMP.EXE`, `EXE2BIN.EXE` y `WTOUCH.EXE` de Open Watcom
`2026-10-01-Build`.

- Los binarios no se versionan. `CMakeLists.txt` los copia de
  `$WATCOM/binp/` del contenedor, con el nombre en mayúsculas de la lista
  `startup`, porque `os2sel4_cpio` conserva el nombre del archivo.
  `scripts/n4-paquete.sh` arma el paquete de ArcaOS desde el mismo lugar.
- Desde H6 (R2): `VIOCALLS.DLL` y `KBDCALLS.DLL` (decisión 4 de H6) y las
  entradas provisionales de DOSCALLS y NLS (decisión 5), para que los tres
  programas carguen. Desde H6b (R6), las `VIOCALLS.DLL` y `KBDCALLS.DLL`
  reales, con los shims de 16 bits. Informe de H6b:
  `docs/revisiones/hito6b-utilidad.md`.
- Servidores y límites: los de la imagen `h5`. La personalidad se compila
  con `OS2_ESTADISTICAS` y `OS2_SEM_ESTADISTICAS`.
- Los programas corren sin argumentos: `os2_exec` no los recibe (D-147).
  `N4.CMD` los corre igual en ArcaOS.

`scripts/ci.sh` compila la imagen en el paso `build-B`, pero
`scripts/test-n4.sh` no entra en `ci.sh --run` (decisión 9 de H5b en
`docs/specs/H5.md`). La corrida es manual.

`scripts/test-n4.sh B` arranca la imagen y termina cuando aparece
`os2: arranque terminado`. No comprueba el resultado de los programas: N4 es
un inventario informativo y su criterio es que el informe esté completo
(D-258, 4). El informe es `docs/revisiones/hito5-utilidad.md`. El volcado y
la corrida de ArcaOS están en `docs/investigacion/h5/2026-11-13/n4/`.
