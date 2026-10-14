# Fase 0 del plan de incógnitas: REA frente a LX

Fecha: 14 de octubre de 2026. Resultado: **B**. Ningún camino leyó el LX; el
riesgo del Capítulo 1 (REA no lee LX) queda **materializado**. Se propone
`wdump` como sustituto para las tablas del LX.

La salida de Ghidra (proyecto y logs) está en `~/os2lab/fase0/` y no se
versiona (propuesta de D-34).

## Versiones

| Componente | Versión |
| --- | --- |
| Node | v22.22.2 |
| Java | OpenJDK 21.0.8 (Homebrew) |
| ghidra-manager | 0.2.1 (`~/.local/bin/ghidra-manager`) |
| Ghidra | 12.1.4, en `~/Library/Application Support/ghidra-manager/ghidra/12.1.4` |
| Cargador LX | `ghidra-lx-loader`, tag v12.0.1, commit `d64fca5e`, compilado para Ghidra 12.1.4 |
| Plugin GhidraMCP | No instalado (`ghidra-manager doctor`: "MCP plugin is not installed") |
| REA | No disponible en la sesión: no había skill ni herramientas `binary_session`/`open_binary` |

## Paso 2: cargador de Ghidra sin REA

Comando:

```sh
"$GHIDRA/support/analyzeHeadless" ~/os2lab/fase0/ghidra-proj fase0 \
    -import ~/os2sel4/test/fixtures/hello.exe -overwrite \
    -log ~/os2lab/fase0/logs/headless-app.log
```

Resultado:

- ¿Eligió el cargador LX? **Sí**: `Using Loader: Linear Executable (LX-Style OS/2)`.
- ¿Importó el programa? **No**. Lee las cabeceras MZ y LX, pero al crear los
  bloques de memoria del primer objeto lanza `java.io.IOException: Invalid
  index: -3536` (`LinearLoader.createObjectBlock`). Ghidra termina con
  `No memory blocks were defined` e `Import failed`.

Hipótesis, sin verificar: -3536 = 0x230 − 0x1000. En `hello.exe`, 0x230 es el
offset de las páginas de datos y 0x1000 el tamaño de página; la primera página
del objeto 1 tiene valor de mapa 0. El cargador parece tratar esa entrada como
número de página base 1 (estilo LE) y no como desplazamiento (estilo LX). Si es
así, el fallo afecta a cualquier LX enlazado con wlink.

## Pasos 3 a 6: REA y GhidraMCP

No se ejecutaron. REA no estaba disponible en la sesión y GhidraMCP requiere
instalar antes su plugin. En ambos casos el binario pasa por el mismo cargador
de Ghidra, que falla en el paso 2.

## Comparación de importaciones

Lista esperada: `test/fixtures/hello.imports.txt` (11 entradas, de `wdump -f -p`).

| MÓDULO.ordinal | wdump | REA / GhidraMCP |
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

## Consecuencias y propuesta

- **Riesgo del Capítulo 1 materializado:** REA no puede abrir `hello.exe`, así
  que el criterio de S1 "REA abre `hello.exe` y lista las mismas importaciones"
  no se cumple.
- **Sustituto para tablas:** `wdump` de Open Watcom (`scripts/dump-imports.sh`,
  `tools/lxdump/`), que ya produce las 11 importaciones, los tipos de página y
  la compresión.
- **Pendiente fuera del repositorio:** decidir si se diagnostica el cargador
  (y se reporta a su autor) para recuperar REA sobre LX.
