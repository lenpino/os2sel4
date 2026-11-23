# Hito 6b: utilidad con programas de terceros (N4)

Spec H6b, R8. Fecha: 23 de noviembre de 2026.

**Resumen.** Criterio 6 de H6b: aceptado con desviación documentada.

- **Carga y terminación:** verificadas. Con los fixups 16:16, la LDT y los
  shims de H6b, `exe2bin` y `wtouch` cargan, y los tres programas terminan
  con el código de ArcaOS: 1, 255 y 1.
- **Salidas de `wdump` y `exe2bin`:** coinciden byte a byte con ArcaOS.
- **Salida de `wtouch`:** diferencia conocida y explicada. Abre su propio
  ejecutable con `DosOpen`, y `files` no ve el bootfs.
- **Ejecución de las API de 16 bits:** según los registros, ninguno de los
  tres programas hizo una petición de `text`, así que `exe2bin` y `wtouch`
  no ejercitaron la ruta de 16 bits hasta el servidor (abajo). Esa ruta
  queda verificada por la prueba del ABI (`h6ba`, R6) y por `VIOKBD` dual
  (`h6bk`, R7).

## Programas y método

- Los mismos programas y el mismo método del hito 5
  (`docs/revisiones/hito5-utilidad.md`): `wdump.exe`, `exe2bin.exe` y
  `wtouch.exe` de Open Watcom `2026-10-01-Build`, sin argumentos, contra
  la corrida de ArcaOS de `docs/investigacion/h5/2026-11-13/n4/arcaos/`.
- os2sel4: la imagen `n4` en B, con `scripts/test-n4.sh B`, con la VM de
  ArcaOS en pausa. Desde H6b, R6, la imagen lleva las `VIOCALLS.DLL` y
  `KBDCALLS.DLL` reales, con los catorce shims de 16 bits. Registro de la
  corrida: `out/test-n4-h6b.log` (`out/` no se versiona; las líneas
  pertinentes se citan abajo).
- La salida es COM1 sin la línea `S7 consola` que escribe el servidor
  `console` al arrancar. Se comparó byte a byte con la concatenación de los
  handles 1 y 2 de ArcaOS; los handles 2 están vacíos.

## Resultados por programa

| Programa | Código en ArcaOS | Código en os2sel4 | Salida |
| --- | --- | --- | --- |
| `wdump` | 1 | 1 | Idéntica (1798 bytes) |
| `exe2bin` | 255 | 255 | Idéntica (673 bytes) |
| `wtouch` | 1 | 1 | Distinta |

- **Los tres:** `os2: exec` y `os2: fin … motivo=exit` con su código. Cada
  uno llamó a las dos entradas provisionales de H6, DOSCALLS 382 y 319, que
  siguieron el camino de D-23 (`monitor: VMCALL desconocido … DOSCALLS.382`
  y `… DOSCALLS.319`), como `wdump` en el hito 6.
- **`exe2bin` y `wtouch` cargan.** En el hito 6 la carga fallaba con
  `LX_E_UNSUPPORTED`, por los fixups 16:16 de su objeto `16:16_ALIAS`
  (D-69). D-273 los admite desde H6b, R2.
- **`wtouch`.** ArcaOS imprime la cabecera y el texto de uso, de 1148
  bytes. os2sel4 imprime la cabecera y «Error: could not open message
  resource file.», y termina con 1, el mismo código.

## Causa de la diferencia de `wtouch` (verificada)

Un experimento sin commit agregó al servidor `files` una línea por cada
apertura, con el nombre y el estado, y corrió la imagen `n4` en B
(`out/test-n4-experimento.log`). `wtouch` hizo una sola apertura:
`\WTOUCH.EXE`, con el estado 5 (`NOT_FOUND`, `idl/core/status.toml`).
`wdump` y `exe2bin` no abrieron ningún archivo. El experimento se deshizo
y no quedó en el árbol.

- **Verificado:** `wtouch` abre su propio ejecutable por su nombre, y
  `files` no lo tiene. Los programas de la imagen están en el bootfs, que
  solo lee el servidor `os2` para cargarlos (D-53); `files` guarda archivos
  en RAM y empieza vacío.
- **Inferido, sin verificar:** que `wtouch` lee los mensajes de los
  recursos agregados a su ejecutable, como sugiere el texto «message
  resource file», y que con el archivo accesible imprimiría el texto de uso
  de ArcaOS.

## Llamadas a `VIOCALLS` y `KBDCALLS` (verificado en los registros)

Un segundo experimento sin commit compiló la consola de la imagen `n4` con
`OS2_TEXT_REGISTRO`, que registra en COM2 cada petición de `text` al
recibirla (`out/test-n4-experimento-text.log`). Los tres programas
terminaron igual, y el registro no tiene ninguna línea `consola: text`.
Ninguna corrida tiene una línea del monitor con `cs=`, que aparecería con
una falla en código de 16 bits. Toda entrada de los dos mapas que llega al
servidor hace una petición de `text`; una llamada que el despacho rechaza
antes de la petición, por ejemplo con un handle distinto de 0, no dejaría
registro. El experimento se deshizo.

## Pendiente para el hito 7 (D-260)

Como necesidad funcional, no como solución: un programa debe poder abrir
su propio ejecutable cargado. Cómo se integran los ejecutables con el
espacio de nombres y la semántica de archivos de OS/2 se decide en el
hito 7.

## Lo que no se sabe

- Qué haría `wtouch` en os2sel4 si `DosOpen` encontrara su ejecutable.
- Qué entradas provisionales llamarían los tres programas con argumentos.
- El nombre de NLS 5 (sin fuente en el corpus consultado, como en los
  hitos 5 y 6).
