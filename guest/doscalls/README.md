DOSCALLS.DLL de 32 bits (Open Watcom): APIs por VMCALL, stubs privados y trampolín (S2 y S6b; D-28, D-42, D-43, D-150).

Contenido (lo compila `scripts/guest.sh` en `out/guest/DOSCALLS.DLL`):

- Stubs generados por `stubgen` (`out/gen/guest/doscalls_stubs.asm`): las 10
  APIs remotas de D-47 y los dos privados (`DOS_START_FAIL` → `0xFFF0`,
  `DOS_START_DONE` → `0xFFF1`), con la convención de D-22. Los privados no se
  exportan. Desde H7b (R1), también `DOS_XCPT_END` (`0xFFF7`) y
  `DOS_XCPT_CONTEXT` (`0xFFF8`). El stub de `DosExit` se sigue generando
  igual, pero la exportación 234 apunta a `dos_exit_envoltorio`.
- `trampolin.asm` (escrito a mano): `DOS_TRAMPOLINE`, que inicializa las DLL
  (con EFLAGS = `0x202` antes de cada rutina, D-171) y entra al EXE según D-37
  y D-150, y `DOS_EXIT_STUB`, que llama a
  `DosExit(EXIT_PROCESS, EAX)` si la entrada del EXE retorna. Desde S10
  (R7; D-208), también `DOS_THREAD_ENTRY`, la entrada de los hilos de
  `DosCreateThread`: ejecuta `FNINIT` (palabra de control `0x037F`, observada
  en `HILOS`), deja `[ESP]` = `DOS_THREAD_EXIT` y `[ESP+4]` = `param`, pone en
  0 de EAX a EDI y EBP, EFLAGS = `0x202`, y entra a `pfn` con un `ret`.
  `DOS_THREAD_EXIT` llama a `DosExit(EXIT_THREAD, EAX)` con el EAX de `pfn`.
  Desde S13 (R2; D-250 y D-251), también `DOS_TERM_ENTRY`, la entrada del
  hilo 1 reiniciado para las rutinas de terminación: pide cada rutina con
  `DOS_TERM_NEXT` (`0xFFF4`, `os2proc.term_next`), informando la que acaba de
  ejecutar, y termina con `DOS_TERM_DONE` (`0xFFF5`). Llama cada rutina
  `TERMINSTANCE` con `[ESP+4]` = hmod y `[ESP+8]` = 1: la primera con ESP =
  `exe_esp` − 20 (el de la entrada del EXE) y cada siguiente 8 bytes más
  abajo, porque no saca sus dos argumentos; EAX = lo que devolvió la anterior
  (0 en la primera), los demás registros en 0 y EFLAGS = `0x206`, como en
  `DLLTERM`. Ejecuta `FNINIT` al entrar. Guarda su estado en el objeto de
  datos de DOSCALLS, privado de cada proceso; nunca confía en el bloque de
  arranque.
- `tlm.c` (escrito a mano, Open Watcom C sin runtime; S10, R6; D-43,
  D-193): `DosAllocThreadLocalMemory` (454) y `DosFreeThreadLocalMemory`
  (455), locales, sin VMCALL. Dos mapas de bits de 31 bits en el objeto de
  datos (DWORDs ocupados e inicios de bloque), actualizados juntos con
  `lock cmpxchg8b`; primer hueco desde `0x1BC0_0030`; cada asignación pone
  el bloque en cero en la vista del hilo que llama; códigos 87, 8 y 87 de
  `TLM`. Las exporta `doscalls_exports.lnk` (generado) con el nombre de su
  `impl` en `api/doscalls.toml`.
- `flatsel.asm` (escrito a mano; H6b, R4; D-276): `DosFlatToSel` (425) y
  `DosSelToFlat` (426), locales, sin VMCALL ni marshalling. Convención por
  registros: argumento y resultado en EAX, sin tocar la pila ni los demás
  registros, y CF apagado. `DosFlatToSel` devuelve 0 desde 512 MB, y
  `DosSelToFlat` no valida el selector. Las exporta `doscalls_exports.lnk`
  con el nombre de su `impl`.
- `xcpt.c` y `xcptasm.asm` (escritos a mano; Spec H7b, R1; D-298, D-299,
  D-303, D-305): `DosSetExceptionHandler` (354), `DosUnsetExceptionHandler`
  (355), `DosRaiseException` (356) y `DosUnwindException` (357), locales; el
  despachador, no exportado, con su registro propio en `fs:[0]` mientras
  corre cada manejador, `EH_NESTED_CALL`, las validaciones de D-305 y la
  regla de orden; la terminación sin resolver (aviso
  `XCPT_PROCESS_TERMINATE`, desenrollado de salida y `DOS_XCPT_END`) con su
  estado por hilo; y `dos_exit_envoltorio`, el envoltorio de `DosExit` (234;
  decisión de implementación 1 de R1). Con la cadena vacía salta al stub remoto
  sin tocar registros, pila ni banderas. Desde R3 (D-303, 2), con una cadena da
  antes el aviso y el desenrollado, también en el retorno de la entrada del EXE
  y de la función de un hilo, que lo llaman desde `trampolin.asm`.
  `xcpt_inicio_hilo` limpia el estado y la cadena al empezar cada hilo y al
  reiniciar el hilo 1 para las rutinas de S13. El contexto se
  carga siempre con `DOS_XCPT_CONTEXT` (`monitor.context`, decisión 2); la
  terminación, con `DOS_XCPT_END` (`os2proc.xcpt_end`). Cada comportamiento
  lleva su marca en el comentario de `xcpt.c`. Desde R2, `DOS_XCPT_ENTRY`
  (`xcptasm.asm`, exportada en `0xFFF9` por `privadas.lnk`): la entrada donde
  el monitor entrega una falla del hardware con el marco que escribió (el
  registro y el contexto de la falla); `xcpt_hw_c` la despacha con el mismo
  despachador que 356.
- `senales.c` (escrito a mano; Spec H7b, R4; D-301 y D-304):
  `DosSetSignalExceptionFocus` (378), local sobre el stub privado
  `DOS_SIGNAL_FOCUS` (`0xFFFA`, `os2proc.signal_focus`): escribe `*pulTimes`
  solo con resultado 0, porque ArcaOS valida el estado antes que el puntero.
  `DosAcknowledgeSignalException` (418) es remota. Since H10d (closed on 24
  December 2026), Ctrl+C is delivered as `XCPT_SIGNAL`: type 1 to the
  focus holder or, with no holder, type 3 to the OS/2 processes of the
  session (D-348, 2). With `os2`
  subscribed, Ctrl+C is a signal; without a subscriber, console delivers the
  key 0x03. D-310 ended in the OS/2 sessions. Other signals are not produced
  (D-106).
- `arranque.inc` (escrito a mano): desplazamientos del bloque de arranque de
  `lib/os2exec/arranque.h`; una prueba del host compara los dos archivos.
- `privadas.lnk` (escrito a mano): exporta `DOS_TRAMPOLINE` en el ordinal
  privado `0xFFF2`, desde S10 (R7) `DOS_THREAD_ENTRY` en `0xFFF3` y desde S13
  (R2) `DOS_TERM_ENTRY` en `0xFFF6`, para que el servidor encuentre sus
  direcciones en la tabla de entradas. El cargador rechaza toda importación del rango `0xFF00`–`0xFFFF`.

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

- `fileman.c` (Spec SG, R2; D-352): `DosDelete` (259), `DosForceDelete` (110),
  which removes in the same way because there is no list of deleted files,
  `DosQueryPathInfo` (223) and `DosQueryFileInfo` (279), local, over the private
  stubs `DOS_DELETE_FILE` (`0xFFEB`), `DOS_STAT_PATH` (`0xFFEC`) and
  `DOS_STAT_FILE` (`0xFFED`). The last two bring the neutral metadata; the
  conversion to `FILESTATUS3` is `lib/os2name/os2stat.c`, linked into the DLL.
  Only level 1 is supported; the others give 124. A buffer of 22 or 23 bytes
  receives only its own bytes. Since R3 it also has `DosMove` (271),
  `DosSetPathInfo` (219) and `DosSetFileInfo` (218), over the private stubs
  `DOS_MOVE_FILE` (`0xFFE8`), `DOS_SET_PATH` (`0xFFE9`) and `DOS_SET_FILE`
  (`0xFFEA`). The two sets check the level, the size, the options and the values
  of the program before the name or the handle, and pass on the attributes and
  the date of the last write; the other two dates have no effect, as in ArcaOS.
  `DosSetFileInfo` adds ARCHIVE. A handle that cannot change its metadata is
  asked again with `DOS_STAT_FILE`, to give 6 for a device and 1 for a file of a
  volume without metadata. Since R4 it also has `DosCreateDir` (270) and
  `DosDeleteDir` (226), over `DOS_CREATE_DIR` (`0xFFE6`) and `DOS_DELETE_DIR`
  (`0xFFE7`). Extended attributes in `DosCreateDir` give 87, provisional, as in `DosOpen`.
