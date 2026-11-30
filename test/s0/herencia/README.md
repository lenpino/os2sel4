# HERENCIA (grupo L)

Herencia de handles, `DosSetFHState` y `DosDupHandle` (Spec H7, R0; D-124,
D-254, D-287). Los casos están en el comentario de `herencia.c`. Los números
de handle se escriben relativos al primer archivo que abre el padre (A).
Los archivos de trabajo van a `%TMP%` (o `C:\`) y se borran al final.

- **Importaciones:** `DosWrite`, `DosQuerySysInfo`, `DosExit`, `DosOpen`,
  `DosRead`, `DosClose`, `DosDelete`, `DosSetFilePtr`, `DosExecPgm` (283),
  `DosQueryFHState` (276), `DosSetFHState` (221) y `DosDupHandle` (260);
  desde R3, también `DosQueryHType` (224) y `DosSetRelMaxFH` (382), que ya
  están en el mapa de os2sel4.
- **Dual:** sí. Todos los hijos son `EXEC_SYNC`; escriben en la salida del
  padre con `s0_nombre`, sin cabecera.

## Ampliación de R3 (29 de noviembre de 2026)

- **Mapa de handles.** `lib/s0mapa.h` guarda, antes y después de cada
  `DosOpen`, el estado de los handles 0 a 63 con `DosQueryFHState` y
  `DosQueryHType`. Después escribe los handles de A a A + 16 de cada
  instantánea en las líneas `mapa_<etapa>`. El hijo toma tres instantáneas:
  al empezar, tras su apertura fallida de C y tras abrir A.
- **Límites de `DosDupHandle`.** El caso `dup_limite` copia B a destinos no
  abiertos y lee el tamaño de la tabla con `DosSetRelMaxFH` y delta 0. Los
  destinos son M − 1, M y M + 1, con M el tamaño al empezar, y fijos de 0xFF
  a 0xFFFFFFFE. Después busca por bisección el máximo admitido y el primer
  rechazado. Un destino ya abierto no se usa, porque `DosDupHandle` lo
  cerraría.
- `DosSetRelMaxFH` se declara en `herencia.c` y no en `s0.h`: un prototipo
  nuevo en `s0.h` cambiaba los binarios de otras sondas de S0 (comprobado
  con sus SHA-256), aunque ninguna lo usa.

## Variante CONSOLA (R3, 29 de noviembre de 2026)

`HERENCIA.EXE CONSOLA` consulta `DosQueryFHState` y `DosQueryHType` sobre
los handles 0 a 2 y escribe el resultado en `OUT\HERENCIA-CONSOLA.TXT`, no
en esos handles. Se corre a mano desde el indicador de `CMD.EXE`, en la
carpeta `S0`, sin redirección: así los handles estándar son la consola de
la sesión. Escribe su propia línea `fin`. `S0.CMD` no la corre. La corrida
de `docs/investigacion/s0/2026-11-29f/` dio el modo 0x00080042 en los tres
handles, que os2sel4 usa desde entonces (`GEN_DOSCALLS_CONSOLE_ATTRS`, antes
0x42 provisional). La variante es solo de ArcaOS: no tiene referencia en
`test/fixtures/s0/`.

## Comparación dual (R3)

`reglas.txt` compara solo relaciones entre los handles que abre la sonda
(decisión 1 de R3): el mismo índice en el hijo, la posición compartida,
`NOINHERIT` excluido y los modos. Excluye los deltas absolutos, el mapa de
handles, el modo de consola provisional, los destinos de `DosDupHandle` de
0x10000 en adelante (desviación provisional, decisión 2) y los valores del
tamaño de la tabla (decisión 3). Cada exclusión cita su razón.
