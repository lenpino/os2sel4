# Volcado de importaciones y referencia de ArcaOS del hito 5 (D-259)

Fecha: 13 de noviembre de 2026. Spec H5, R1 de H5b (D-259).

Los archivos `*.lxdump.txt` son la salida de `out/tools/lxdump` sobre
`out/guest/HITO5.EXE`, `out/guest/HITO5.DLL` y `out/guest/HITO5BM.EXE`,
compilados por `scripts/ci.sh` con la corrección de `guest/hito5/` de D-259.

## Comparación con el volcado del 8 de noviembre

Se compararon las líneas `importa` (tabla de módulos) e `import`
(importaciones) de cada volcado con las de `../2026-11-08/`.

- `HITO5.EXE`: las mismas 17 importaciones (15 ordinales de DOSCALLS,
  `HITO5.1` y `HITO5.2`) y los mismos dos módulos. Cambian solo el tamaño
  de los objetos 1 (código, de `0x65D` a `0x721` bytes) y 2 (datos, de
  `0x7C` a `0xB0` bytes) y las huellas `fnv` de sus páginas.
- `HITO5.DLL`: el volcado completo es idéntico, incluidos los indicadores
  `40008004` de D-148. Su fuente no cambió.
- `HITO5BM.EXE`: las mismas 23 importaciones y los mismos dos módulos.

El «Mapa de APIs del hito 5» de `docs/specs/H5.md` no cambia (D-259, 5).

## Referencia de ArcaOS

Fecha: 13 de noviembre de 2026. `HITO5.CMD` ejecutó los binarios nuevos
(`scripts/h5-paquete.sh`, commit `0f00c49`) en la VM de ArcaOS de la carpeta
compartida, en un directorio de trabajo vacío. Esta corrida reemplaza a la
del 8 de noviembre como referencia de H5b (D-259, 6). Los archivos son los
mismos que en `../2026-11-08/`:

| Archivo | Contenido |
| --- | --- |
| `SALIDA.TXT` | Handle 1 del programa, sin cambios |
| `RESULTADO.TXT` | Código de retorno y tamaño de `HITO5.DAT` |
| `VERSION.TXT` | Salida de `VER /R` en 4OS2 y en `CMD.EXE` |

SHA-256 de los binarios copiados: `HITO5.EXE`
`e8d4c1ea4c388919336b9aad8dabc5ffec38a7734fcec012c91839df05c45e54` y
`HITO5.DLL`
`10260dd890b466215d1604acf6c32418412e82eecaa0805c38e11a6c6c48c4d4`.

El sistema informa «The Operating System/2 Version is 4.50» y «Revision
14.103», como el 8 de noviembre.

**Resultado observado.** El código de retorno es 0 y `HITO5.DAT` mide
210 361 bytes. La salida tiene tres líneas: `hito5: esperas cero=4
invalido=0`, el resumen y, después, `hito5.dll: terminacion`. Las cuatro
esperas dieron 0: en esta corrida, ningún hilo terminó antes de que el hilo 1
lo esperara. Los valores de la línea de diagnóstico dependen de la
planificación y el comparador no los compara (D-259, 3).

**`HITO5.DAT`.** Su SHA-256 es
`ec67bc8af49bf3e82b4ee758fe2c51d54ec5669b48cdc3b1aadb00db3296c224`, el mismo
de la corrida del 8 de noviembre. El archivo es idéntico byte a byte, así que
vale para él la comprobación de los patrones hecha entonces en macOS. Esa
comprobación encontró 4000 registros íntegros y la alternancia estricta de
los hilos. No se versiona.

**Limitación.** Es una sola corrida en una VM con un procesador. No muestra
el camino de 309 en ArcaOS: `invalido=0`.
