# H7 R5: N4 y comparación dual con programas reales (1 de diciembre de 2026)

Resumen. N4 sigue dando en os2sel4 la salida de ArcaOS byte a byte. La sonda
dual `LANZA` corre los tres programas de N4 como hijos con el handle 1 en un
pipe y da 95 líneas iguales a ArcaOS. `wcl386` queda como candidato
posterior.

Decisiones que aplica: la decisión de R5 del 30 de noviembre de 2026
(opción d) y su precisión del 1 de diciembre de 2026 sobre los ordinales
pendientes.

## 1. Regresión de N4: demostrada

Imagen `n4` en B, con la VM de ArcaOS en pausa comprobada (`n4/`, árbol de
`a14e6bf`). Se usó el método de `docs/revisiones/hito6b-utilidad.md`: COM1
sin la línea `S7 consola` frente a la concatenación de los handles 1 y 2 de
la corrida de ArcaOS (`docs/investigacion/h5/2026-11-13/n4/arcaos/`).

- **Verificado:** los dos archivos son idénticos, 3619 bytes con el SHA-256
  `37c0a35b…6081` (`n4/comparacion.txt`). Los códigos son 1 para `wdump`, 255
  para `exe2bin` y 1 para `wtouch`, los de ArcaOS.
- **Verificado:** desde R3, DOSCALLS 382 (`DosSetRelMaxFH`) ya no aparece
  como desconocido. Siguen DOSCALLS 319 y 230 y NLS 5 (sección 3).

## 2. Validación de H7: comparación dual de `LANZA`

Binario `LANZA.EXE`, SHA-256 `c3fdcb95…7ca2` (`15a0e90`), el mismo en los dos
sistemas. ArcaOS: `docs/investigacion/s0/2026-12-01/`. os2sel4: la imagen
`h7`, dentro de `scripts/ci.sh --run` (sección 5).

Por cada programa, `LANZA` crea un pipe y marca el extremo de lectura
`NOINHERIT`. Duplica el extremo de escritura sobre el handle 1 y lanza el
hijo por nombre, sin ruta, con `DosExecPgm`. Restaura su handle 1 y cierra su
copia del extremo de escritura. Lee hasta el fin de datos y espera con
`DosWaitChild`. Los hijos se encuentran solo por el `PATH`: en ArcaOS están
en `S0\SUB`, y en os2sel4 en `D:\`.

- **Verificado:** las 95 líneas de `LANZA` son iguales en los dos sistemas,
  y `test/s0/lanza/reglas.txt` no excluye ninguna. Eso incluye:
  - el cierre del extremo de escritura del padre (`cerrar_w` = 0, y
    `DosQueryHType` sobre él da 6);
  - la redirección del handle 1 (`redirigir` = 0) y el lanzamiento
    (`exec` = 0);
  - la cantidad de bytes recibidos: 1798, 673 y 1148;
  - el contenido completo, en líneas de 64 bytes;
  - `RESULTCODES`: terminación 0 con resultados 1, 255 y 1;
  - la espera con `DosWaitChild` (`espera` = 0).
- **Verificado:** `wdump` escribe 1798 bytes en un pipe de 512. Antes de
  leer, `DosWaitChild(NOWAIT)` da 129, así que el hijo sigue vivo y esperando
  al padre. El fin de datos llega después de los 1798 bytes, cuando el hijo
  termina y se cierra su copia.
- **Verificado:** en ArcaOS, lo recibido por el pipe es idéntico a lo que N4
  escribió en archivos (los handles 1 de
  `docs/investigacion/h5/2026-11-13/n4/arcaos/`).

## 3. Ordinales pendientes de implementación

Los hijos llaman a DOSCALLS.319 (`DosQueryModuleHandle`, los tres), y `wtouch`
además a NLS.5 (sin nombre verificado) y DOSCALLS.230 (`DosGetDateTime`).
Siguen el camino de D-23: os2sel4 los registra en COM2 como «monitor: VMCALL
desconocido» y devuelve `ERROR_INVALID_FUNCTION`. Son las entradas
provisionales de la decisión 5 de H6 (`docs/revisiones/hito6b-utilidad.md`)
y siguen **pendientes de implementación**: no son desviaciones aceptadas
(precisión del 1 de diciembre de 2026). No cambian la salida ni el código de
ningún hijo. No apareció ningún otro ordinal desconocido.

## 4. Candidato posterior: `wcl386`

Volcado de los fixups con `tools/lxdump` sobre `$WATCOM/binp/` del
contenedor, sin leer DLL de ArcaOS (`candidatos/importaciones.txt`). Los
nombres salen de la tabla IMPDEF de `os2386.lib`
(`docs/investigacion/h6/2026-11-13/lib/os2386.impdef.tsv`).

| Binario | Importaciones | Fuera del mapa | Provisionales en el mapa |
| --- | --- | --- | --- |
| `wcl386.exe` | 35 | 7 | 9 |
| `wcc386.exe` | 20 | 8 | 1 |
| `wccd386.dll` | 46 | 11 | 11 |
| `wlink.exe` | 22 (y `WLINKD.DLL`) | 6 | 0 |
| `wlinkd.dll` | 55 | 18 | 12 |
| `wmake.exe` | 50 | 18 | 13 |

- `wcl386` importa `DosExecPgm`, pero no `DosWaitChild` ni `DosCreatePipe`.
- `wcc386.exe` importa `DosLoadModule` (318) y `DosQueryProcAddr` (321): el
  compilador está en `wccd386.dll`, que se carga en tiempo de ejecución.
- El compilador y el enlazador importan `DosSetExceptionHandler` (354),
  `DosUnsetExceptionHandler` (355), `DosSetSignalExceptionFocus` (378) y
  `DosAcknowledgeSignalException` (418), que son de H7b.

`wcl386` queda como candidato para cuando estén las excepciones (H7b) y la
carga dinámica de DLL.

## 5. Cierre (D-293)

`scripts/ci.sh --run` completo y en verde sobre `7bf435b`
(`os2sel4/ci-resumen.txt`). La VM de ArcaOS estaba en pausa antes y después,
comprobado con `VBoxManage`, y `test-s9` dio «S9 OK B». Dentro de `run-B`,
`test-h7` dio `ABREEXE` 42 líneas iguales, `HIJOS` 98, `HERENCIA` 138,
`PIPES` 112 y `LANZA` 95, en 38 s. Al terminar el último proceso,
`os2: estadisticas` da `objetos=0,0` y la memoria libre vuelve al valor
anterior (`vmctl=90021`). `os2sel4/` tiene COM1, COM2, la comparación, el
commit y los SHA-256.

## 6. Otros cambios

- `scripts/common.sh` (`1e6488b`, fuera de H7): comprueba que `ROOT` es la
  raíz del repositorio antes de cualquier script. Motivo: al cargarlo desde
  zsh durante el punto de detención de R5, `ROOT` resultó ser la carpeta de
  inicio, y el contenedor montó esa carpeta.
