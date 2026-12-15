# Validación de manifiestos de H9c

## BUG-024 · P3 · El verificador acepta casos fuera del inicio y fin del manifiesto

**Ubicación.** [`leer` y `completo`](../../../scripts/h9c.py#L135).

**Contrato.** El contraste de H9c R3 valida el manifiesto de cada arranque
«de inicio a fin». Debe exigir un `inicio` antes de los casos y un `fin`
después del último caso.

**Reproducción.** `h9c_manifiesto.py` pasa al comando `h9c.py w` el manifiesto
archivado del disco W. En una copia quita `inicio` y ajusta el contador. En
otra copia mueve `fin` antes del último caso sin modificar el contador.

**Observación.** Las tres entradas devuelven 0. El validador omite `inicio`
al procesarlo, sigue aceptando casos después de `fin` y sólo verifica que el
contador coincida y que no se repitan IDs de casos.

**Impacto.** La prueba de integración puede aprobar un registro incompleto
o fuera de orden. El defecto se reprodujo con W. El mismo validador también
se usa en los contrastes de X, OS/2 y del cliente nativo.
