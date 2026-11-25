# EXEPACK (grupo E)

Observa si el loader acepta el mismo programa sin comprimir, con EXEPACK:1 y
con EXEPACK:2, y si los tres escriben lo mismo (D-44, D-48; S6a).

- **Dual:** sí (`reglas.txt` compara todas las líneas).
- **Importaciones:** `DosWrite`, `DosQuerySysInfo` y `DosExit` (DOSCALLS
  282, 348 y 234).
- **Excluido de la comparación:** nada (los casos `cabecera`, `ctx` y `fin`
  nunca se comparan).
- **Casos:** `pagina0` a `pagina3` (suma de los bytes, XOR de los dwords y los
  primeros 8 bytes de cada página de datos) y `total`. Los datos (16 KB, cuatro
  páginas: ceros, un patrón repetido, una secuencia seudoaleatoria y una
  mezcla) los genera `datos.py` al compilar; son datos de prueba, no de
  compatibilidad.

- **Variante de 64 KB** (Spec S6a-2, R4): `EXEPAKG.EXE`, el mismo programa
  compilado con `-dEXEPACK_G`, con 64 KB de datos variados en 16 páginas
  (`datos.py --grande`: tiradas de muchas longitudes, repeticiones cercanas
  y lejanas hasta el tamaño de página, texto, tablas, datos dispersos, bytes
  parecidos a código y ruido), para que EXEPACK:2 use todos los tipos de
  token y los rangos de sus campos. Casos `pagina00` a `pagina15` y
  `total`; en `S0.CMD`, `EXEPACK-G`, `EXEPACK-G1` (`EXEPKG1.EXE`) y
  `EXEPACK-G2` (`EXEPKG2.EXE`).

## Procedimiento

`scripts/s0-build.sh` deja `EXEPACK.EXE` sin comprimir en `Y:\S0\`. Las
versiones comprimidas se hacen en ArcaOS a partir de ese archivo, con las
herramientas que estén instaladas (D-159):

1. **lxLite**, si está instalado: `lxlite /?` muestra las opciones. Copie
   `EXEPACK.EXE` a `EXEPK1.EXE` y a `EXEPK2.EXE` y comprima cada copia con la
   opción que fija el método de compresión de páginas: EXEPACK:1 (páginas
   iteradas, tipo 01h) para `EXEPK1.EXE` y EXEPACK:2 (tipo 05h) para
   `EXEPK2.EXE`.
2. **Linker de IBM** (`ILINK`), si existe: sus opciones `/EXEPACK:1` y
   `/EXEPACK:2` producen los mismos dos formatos, pero necesita volver a
   enlazar los objetos de la sonda. Se usa solo si falta lxLite.

Para la variante de 64 KB, lo mismo a partir de `EXEPAKG.EXE`: `EXEPKG1.EXE`
(EXEPACK:1) y `EXEPKG2.EXE` (EXEPACK:2).

Con los archivos en `Y:\S0\`, `S0.CMD E` ejecuta `EXEPACK`, `EXEPACK-1`,
`EXEPACK-2`, `EXEPACK-G`, `EXEPACK-G1` y `EXEPACK-G2`. Si falta uno, su salida es la línea
`S0 EXEPACK.ausente programa="EXEPK1.EXE"` (o `EXEPK2.EXE`). Si ArcaOS no
tiene ninguna de las dos herramientas, se anota qué falta y EXEPACK queda
pendiente sin bloquear el resto (Spec S0, «Riesgos»).

`scripts/s0-collect.sh --exepack` copia `EXEPACK.EXE`, `EXEPK1.EXE` y `EXEPK2.EXE` a
`test/fixtures/s0/exepack/` (los fixtures de los tres formatos de D-44). Son
el programa propio de la sonda, no binarios de IBM. Con `lxdump` (o
`scripts/dump-imports.sh`) se comprueba qué tipo de página tiene cada uno.
