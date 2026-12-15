# Comprobador de consistencia de H9c

## BUG-023 · P3 · El comprobador acepta un subdirectorio sin `.` ni `..`

**Ubicación.** [`entradas`](../../../test/comprobador/comprobador.c#L221).

**Contrato.** El comprobador de H9c valida entradas de directorio como parte
del criterio de aceptación 1 y de D-333 (6). El propio comprobador establece
que las dos primeras entradas de un subdirectorio son `.` y `..`.

**Reproducción.** `subdirectorio_sin_puntos` añade a la plantilla un
subdirectorio con un clúster marcado como fin de cadena en ambas FAT. El
control contiene las dos entradas válidas. El segundo caso elimina ambas y
deja todos los bytes del clúster en cero.

**Observación.** Ambos casos dan cero hallazgos. En el segundo caso se toma
el retorno por fin de directorio antes de validar sus dos primeras entradas.

**Impacto.** El control de host puede aprobar una imagen con un subdirectorio
inválido. El PFS de H9c opera sobre la raíz y el criterio de aceptación también
exige una comprobación independiente con `CHKDSK`.
