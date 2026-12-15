# Escritura FAT16 y propagación de errores en H9c

## BUG-021 · P2 · Crear en el fin de la raíz hace visibles entradas residuales

**Ubicación.** [`crear`](../../../lib/files/fat16.c#L629) y
[`buscar`](../../../lib/files/fat16.c#L275).

**Contrato.** `0x00` en el primer byte de una entrada marca el fin del
directorio. Si la creación consume ese marcador y queda otra ranura, la
siguiente ranura debe seguir marcando el fin. Véanse D-334 (10) y
[las reglas de entradas libres y de fin](../../fuentes.md#L232).

**Reproducción.** `fin_de_raiz` monta una copia de la plantilla con una
entrada residual `RESIDUO.TXT` en la ranura 5, después del marcador de la
ranura 4. Intenta abrir `RESIDUO.TXT`, crea `NUEVO.TXT`, remonta y abre ambos
nombres.

**Observación.** La primera apertura del residuo devuelve `NOT_FOUND`. La
creación y la apertura de `NUEVO.TXT` devuelven `OK`. Tras remontar,
`RESIDUO.TXT` también devuelve `OK`. `crear` escribe la ranura 4 y deja
intacto el primer byte de la ranura 5.

**Impacto.** Una creación exitosa puede añadir al directorio archivos que
el volumen ya daba por libres. La plantilla sin modificar tiene cero en
todas las ranuras posteriores y no reproduce el fallo.

## BUG-022 · P2 · Una lectura fallida de la FAT se informa como falta de espacio

**Ubicación.** [`libre`](../../../lib/files/fat16.c#L900),
[`files_abrir`](../../../lib/files/files.c#L267) y
[`files_escribir`](../../../lib/files/files.c#L471).

**Contrato.** D-333 (5) preserva los estados de error. D-334 (14) y D-255
(1) reservan `OK` con cero bytes en el primer tramo para la falta de espacio.
Una lectura fallida del dispositivo se registra como `IO_ERROR` en el PFS.

**Reproducción.** `lectura_de_espacio` crea un archivo vacío en una copia de
la plantilla y comprueba que normalmente puede escribir un byte. Repite el
caso con un dispositivo simulado que falla al leer el primer sector de
FAT1. Con el mismo fallo intenta crear otro archivo con `cbFile=1`.

**Observación.** La escritura devuelve `OK`, cero bytes y ninguna escritura
al disco pese a que el contador del PFS registra un fallo. La creación con
`cbFile` devuelve `NO_MEMORY`. `libre` convierte el `IO_ERROR` en cero bytes
libres antes de que el LFS decida si hay espacio.

**Impacto.** El cliente recibe una escritura corta aparentemente normal o
un error de disco lleno ante una falla de lectura. La reproducción verifica
el estado en el LFS.
