# Fase 0 del plan de incógnitas: REA frente a LX

Fecha: 14 de octubre de 2026.

## Resultado: B

El riesgo del Capítulo 1 se **materializó**. `ghidra-lx-loader` (v12.0.1 sobre
Ghidra 12.1.4) reconoce el formato LX pero no carga sus páginas. REA, que
depende de Ghidra para leer binarios, hereda el problema. El criterio de S1
"REA abre `hello.exe` y lista las mismas importaciones" no se cumple.

La salida de Ghidra (proyecto, logs y la copia del fuente del cargador) está en
`~/os2lab/fase0/` y no se versiona (propuesta de D-34).

## Versiones

| Componente | Versión |
| --- | --- |
| Node | v22.22.2 |
| Java | OpenJDK 21.0.8 (Homebrew) |
| ghidra-manager | 0.2.1 (`~/.local/bin/ghidra-manager`) |
| Ghidra | 12.1.4, en `~/Library/Application Support/ghidra-manager/ghidra/12.1.4` |
| Cargador LX | `ghidra-lx-loader`, tag v12.0.1, commit `d64fca5e`, compilado para Ghidra 12.1.4 |
| Plugin GhidraMCP | No instalado (`ghidra-manager doctor`: "MCP plugin is not installed") |

## Prueba del cargador

```sh
"$GHIDRA/support/analyzeHeadless" ~/os2lab/fase0/ghidra-proj fase0 \
    -import ~/os2sel4/test/fixtures/hello.exe -overwrite \
    -log ~/os2lab/fase0/logs/headless-app.log
```

- ¿Elige el cargador LX? **Sí**: `Using Loader: Linear Executable (LX-Style OS/2)`.
- ¿Lee las cabeceras? **Sí**: MZ y LX.
- ¿Carga el programa? **No**. Falla con `java.io.IOException: Invalid index:
  -3536` en `LinearLoader.createObjectBlock` y termina con `No memory blocks
  were defined` e `Import failed`.

## Causa

Las cuatro fallas están en la lectura de páginas de `createObjectBlock`, en
`yetmorecode/ghidra/lx/LinearLoader.java` (líneas 300–316 del fuente incluido
en la extensión). Aquí solo se describen; no se reproduce código del cargador.

1. **Desplazamiento de página al estilo LE.** Trata la entrada de la tabla de
   páginas como un número de página base 1 y lo multiplica por el tamaño de
   página. En LX esa entrada es un desplazamiento dentro de la zona de páginas
   de datos. En `hello.exe` la primera página vale 0, y el cálculo da
   0x230 − 0x1000 = −3536: es la excepción observada (línea 306).
2. **Ignora el desplazamiento de página (*page offset shift*).** Lee ese campo
   de la cabecera LX como si fuera el tamaño de la última página, como en LE, y
   lo usa como tal en la última página del último objeto (línea 314).
3. **Ignora el tamaño de cada página.** Lee siempre una página completa, sin
   usar el tamaño que da la tabla de páginas. Las páginas parciales de
   `hello.exe` (0x75B y 0x476 bytes) arrastrarían bytes de la página siguiente
   o pasarían el fin del archivo (línea 316).
4. **Ignora el tipo de página.** No distingue páginas iteradas (EXEPACK:1),
   comprimidas (EXEPACK:2), llenas de ceros ni inválidas, y no descomprime
   ninguna. Aunque se corrigieran las tres fallas anteriores, no cargaría los
   LX empaquetados que exige D-44.

## Sustituto

`wdump` de Open Watcom para las tablas del LX, mediante `scripts/dump-imports.sh`
y `tools/lxdump/`. Ya obtuvo las 11 importaciones de `hello.exe`, además de los
tipos de página y la compresión.

| MÓDULO.ordinal | wdump | REA / Ghidra |
| --- | --- | --- |
| DOSCALLS.224 | sí | no leído |
| DOSCALLS.234 | sí | no leído |
| DOSCALLS.254 | sí | no leído |
| DOSCALLS.256 | sí | no leído |
| DOSCALLS.257 | sí | no leído |
| DOSCALLS.282 | sí | no leído |
| DOSCALLS.291 | sí | no leído |
| DOSCALLS.299 | sí | no leído |
| DOSCALLS.304 | sí | no leído |
| DOSCALLS.348 | sí | no leído |
| NLS.6 | sí | no leído |

## Pendiente, sin fecha

Parchear el cargador en una copia propia dentro de `~/os2lab`, con la
descompresión EXEPACK implementada desde la especificación LX, y reportar el
problema al autor. Solo vale la pena si la incógnita 7 lo justifica. El
cargador es una herramienta y no código de OS/2, así que modificarlo no
infringe la sala limpia (D-04).

## Aparte: entorno de la sesión

- REA no está registrado como servidor MCP en Claude Code, aunque el plan lo da
  por instalado: `claude mcp list` no lo muestra y no había skill ni
  herramientas `binary_session`/`open_binary`.
- `ghidra-manager` no está en el `PATH` de la sesión; se usó por su ruta
  completa, `~/.local/bin/ghidra-manager`.
