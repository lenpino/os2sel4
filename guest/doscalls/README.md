DOSCALLS.DLL de 32 bits (Open Watcom): APIs por VMCALL, stubs privados y trampolín (S2 y S6b; D-28, D-42, D-43, D-150).

Contenido (lo compila `scripts/guest.sh` en `out/guest/DOSCALLS.DLL`):

- Stubs generados por `stubgen` (`out/gen/guest/doscalls_stubs.asm`): las 10
  APIs remotas de D-47 y los dos privados (`DOS_START_FAIL` → `0xFFF0`,
  `DOS_START_DONE` → `0xFFF1`), con la convención de D-22. Los privados no se
  exportan.
- `trampolin.asm` (escrito a mano): `DOS_TRAMPOLINE`, que inicializa las DLL
  (con EFLAGS = `0x202` antes de cada rutina, D-171) y entra al EXE según D-37
  y D-150, y `DOS_EXIT_STUB`, que llama a
  `DosExit(EXIT_PROCESS, EAX)` si la entrada del EXE retorna. Guarda su estado
  en el objeto de datos de DOSCALLS, privado de cada proceso; nunca confía en
  el bloque de arranque.
- `arranque.inc` (escrito a mano): desplazamientos del bloque de arranque de
  `lib/os2exec/arranque.h`; una prueba del host compara los dos archivos.
- `privadas.lnk` (escrito a mano): exporta `DOS_TRAMPOLINE` en el ordinal
  privado `0xFFF2`, para que el servidor encuentre su dirección en la tabla de
  entradas. El cargador rechaza toda importación del rango `0xFF00`–`0xFFFF`.

Enlace (S6a, R5; D-70; S6b, D-148): base 0x1C000000, distinta de la del EXE
(0x10000), con los fixups internos conservados y sin el indicador 10h de LX
§2.2 (`option internalrelocs` y `option togglerelocs` de `wlink`). Sin rutina
de entrada, así que sin `INITINSTANCE` ni `TERMINSTANCE`, y sin objetos
compartidos (lo comprueba `tools/lxdump/d148.py`). La base no es un dato de
compatibilidad: la posición real en la arena compartida la decide el registro
global de `lib/os2exec` (D-148). Si un EXE no importa DOSCALLS, `os2exec` la
carga implícitamente (decisión 7 de S6b).

`out/test-dll/DOSCALLS.DLL` (S2) sigue siendo la DLL de prueba de `stubgen`:
solo los stubs exportados.
