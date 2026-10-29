# TLM (grupo F)

Observa la memoria local de hilo (Spec S10, R0, enmienda de S0; D-193,
D-206): `DosAllocThreadLocalMemory` con 9 DWORDs y con `cb` = 0; un bloque
de 1 DWORD (dirección, offset en su página y contenido inicial); el
agotamiento de los 32 DWORDs (bloques de 8 y luego de 1, con el APIRET del
primer fallo de cada tamaño y el offset de cada bloque); la liberación doble;
el contenido tras liberar y volver a pedir; el contenido del primer bloque en
un hilo creado después y su propio bloque; `DosQueryMem` sobre el bloque de
64 KB que contiene la página, tramo por tramo, desde el hilo 1 y desde el
hilo 2; si alguna reserva de `DosAllocMem` (16 MB, 1 MB y 64 KB, hasta que
cada tamaño falle; todas se liberan) cae en ese bloque; y `DosFreeMem` sobre
la página, al final. Solo el hilo 1 escribe. Después de la corrida del 29 de
octubre de 2026 se agregaron, sin cambiar los casos anteriores, tres
recorridos con `DosQueryMem` desde +0x30, +0xA8 y +0x1000 del bloque de
64 KB hasta su fin (`qm30`, `qma8` y `qm1000`; D-193, provisional hasta la
corrida siguiente). Para esa misma corrida se agregó `otro_hilo`: un hilo 3
vivo escribe una marca en su vista de un bloque nuevo, el hilo 1 libera ese
bloque y lo vuelve a pedir, y el hilo 3 relee su vista; registra si la
asignación nueva la puso en cero o si conserva la marca (D-193).

`TLMP.EXE` (variante `PADRE`, solo ArcaOS, D-160): pide 1 DWORD, recorre su
bloque de 64 KB con `DosQueryMem`, hace el mismo barrido con
`DosAllocSharedMem` (sin nombre, `OBJ_GETTABLE`) y ejecuta `TLM.EXE` con
`EXEC_SYNC` mientras conserva su bloque: la salida tiene la dirección en dos
procesos (el hijo escribe sus líneas, con su cabecera, en medio) y los
`RESULTCODES` del hijo. El barrido de `DosAllocSharedMem` ocupa por un
momento la arena compartida de todo el sistema; se libera antes de seguir.

- **Dual:** `TLM.EXE` sí; `TLMP.EXE` no (importa `DosExecPgm` y
  `DosAllocSharedMem`, fuera del mapa). En os2sel4, la dirección en dos
  procesos se compara con dos instancias en paralelo (R6).
- **Importaciones:** `DosWrite` (282), `DosQuerySysInfo` (348), `DosExit`
  (234), `DosSleep` (229), `DosAllocThreadLocalMemory` (454),
  `DosFreeThreadLocalMemory` (455), `DosCreateThread` (311),
  `DosWaitThread` (349), `DosQueryMem` (306), `DosAllocMem` (299) y
  `DosFreeMem` (304); `TLMP.EXE`, además, `DosAllocSharedMem` (300) y
  `DosExecPgm` (283). Filas en `docs/fuentes.md`.
- **Reglas de comparación (revisadas con la corrida de ArcaOS del 29 de
  octubre de 2026):** se excluyen los límites del barrido, que dependen de
  las arenas. Desde la modificación de D-193, la dirección y el offset del
  bloque (+0x30) y el contenido tras volver a pedir (cero) se comparan
  exactamente.
- **Variante `LOCAL` (`TLML.EXE`, solo os2sel4; S10, R6 y R6b):** los casos
  sin `DosCreateThread` ni `DosWaitThread` (fuera quedan `hilo2`, `qm2` y
  `otro_hilo`). Corre en la imagen
  `s10` y se compara con `test/fixtures/s0/TLM-LOCAL.txt`, la salida de
  ArcaOS de `TLM.EXE` normalizada con las reglas `[LOCAL]`. No corre en
  ArcaOS ni está en `S0.CMD`.
- **Referencia:** `test/fixtures/s0/TLM.txt`. `TLMP.EXE` no tiene
  referencia: no es dual y su salida tiene dos corridas.
