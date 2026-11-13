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

Pendiente: la corrida de `HITO5.CMD` con los binarios nuevos reemplaza a la
del 8 de noviembre como referencia de H5b (D-259, 6).
