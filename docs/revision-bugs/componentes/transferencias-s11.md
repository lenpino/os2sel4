# Transferencias generadas de S11

Los tres hallazgos de esta ficha se introducen en `f1b00f6`, S11 R3.
Estado actual: **BUG-004, BUG-005 y BUG-006 cerrados y verificados en host**
sobre `5fd1297`. Correcciones: `d4209f7`, `0fdfb16` y `388af0c`,
respectivamente. Véase la [verificación de cierre](../cierre-s11-2026-11-10.md).

Cruce con spec: S11 R3 y sus contratos de R4 sobre aislamiento y vida de la
ventana. La descripción y las líneas que siguen conservan la evidencia
histórica de la revisión de `31b572c`, anterior a las correcciones.

## BUG-004 — P1: la ranura global permite copiar en la ventana de otro hilo

Ubicación: [tools/stubgen/gen_c.py:911](../../../tools/stubgen/gen_c.py#L911),
que emite `static uint32_t gen_ventana_k`, y
[línea 959](../../../tools/stubgen/gen_c.py#L959), que asigna el TID en cada
entrada a `gen_dispatch`. La [línea 764](../../../tools/stubgen/gen_c.py#L764)
usa ese global para obtener el puntero de la ventana después de validar los
argumentos y punteros del invitado.

### Reproducción

Ejecutar `out/review-s11/s11_generated race` después de compilar con
`make -C test/review -f s11.mk all` dentro del contenedor.

1. El hilo A entra al despacho generado con TID 1 y una escritura de 441 bytes
   con patrón `a1`.
2. La prueba lo pausa en `gen_guest_check`, después de asignar la ranura y
   antes de calcular el puntero de la ventana. No hay un tramo de copia abierto.
3. El hilo B ejecuta una escritura válida de longitud cero con TID 2 y termina.
4. A continúa, copia sus datos y recibe `OK` del servicio simulado.

Observado en `out/review-s11/race.log`:

```text
return=0 slot1=00 slot2=a1 count=441
```

La ventana 1 conserva ceros y la ventana 2 recibe los datos de A. Los mutex y
la condición del reproductor fuerzan el orden: el resultado no depende de
que un estrés aleatorio encuentre la intercalación. No se modifica el código
generado. El servicio de prueba solo confirma la cantidad; las ventanas reales
en las direcciones fijas se inspeccionan directamente.

### Impacto y límite

El servidor deriva la ventana del badge del hilo A, por lo que lee su ventana
1 mientras el monitor escribió en la 2. Esto permite enviar datos anteriores
o ceros y alterar datos de otra transferencia, con éxito aparente de la API.
En salidas, el mismo global también determina de qué ventana se copia.
No es una carrera confinada a estadísticas. Afecta el despacho compartido por
los hilos del monitor, incluida la ruta de `DosWrite` de producción.

La prueba demuestra la selección incorrecta sin ejecutar el invitado completo.
El estado de ranura debe pertenecer a la llamada o al hilo; un global compartido
no conserva la identidad del llamador durante la validación.

## BUG-005 — P2: el cliente nativo acepta éxito sin las salidas requeridas

Ubicación: [tools/stubgen/gen_c.py:1494](../../../tools/stubgen/gen_c.py#L1494)
y [línea 1498](../../../tools/stubgen/gen_c.py#L1498), en `_cliente_ventana`.
Solo se rechaza una respuesta sin ninguna palabra. Si existe `OK` pero falta
el contador, se sustituye por cero y se devuelve éxito. El cliente ordinario
de `_cliente` sí exige las palabras de salida cuando el estado es `OK`.

### Reproducción

Ejecutar `out/review-s11/s11_generated native-short`.

1. Invocar el cliente generado de escritura con 441 bytes y un contador
   inicial de `0xcafe`.
2. Responder con una sola palabra, `OS_OK`, sin la salida `escritos`.
3. Comprobar estado y contador.

Observado en `out/review-s11/native-short.log`:

```text
status=OK count=0
```

Se esperaba `OS_INTERNAL` y conservar el contador del llamador. El mensaje
malformado parece una escritura parcial válida de cero bytes. La generación
nueva sustituye también la implementación de `gen_io_write`; el ejemplo
aislado usa `ven.escribir` para evitar depender del enrutador.

### Impacto y límite

Un fallo de protocolo del servidor queda oculto como éxito y modifica las
salidas. Esto puede hacer perder o repetir datos cuando el consumidor interpreta
el resultado como una escritura parcial. Requiere una respuesta incompleta;
no se afirma que la consola actual la produzca normalmente. Deben validarse
las salidas requeridas antes de usarlas o confirmar el éxito.

## BUG-006 — P2: una salida pequeña copia bytes que no llegaron en la respuesta

Ubicaciones: [tools/stubgen/gen_c.py:791](../../../tools/stubgen/gen_c.py#L791)
para el monitor y [línea 1501](../../../tools/stubgen/gen_c.py#L1501) para el
cliente nativo. Si el trozo viaja por IPC, el código limita la cantidad al
pedido, pero no verifica que `rep.nsegs` y `rep.seg_len` contengan esos bytes.

### Reproducción

Ejecutar `out/review-s11/s11_generated monitor-truncated` y
`out/review-s11/s11_generated native-truncated`.

1. Pedir una lectura de 100 bytes, por debajo del umbral de 440.
2. Preparar el búfer de transporte con bytes residuales `ee` y el destino con `a1`.
3. Responder con `OK` y cantidad 100, pero con cero segmentos y cero bytes.
4. Inspeccionar el destino, el estado y el contador.

Observado en los logs `monitor-truncated.log` y `native-truncated.log`:

```text
return=0 count=100 data=ee internal=0
status=OK count=100 data=ee
```

### Impacto y límite

La llamada informa 100 bytes leídos, pero entrega residuos del búfer de
transporte. Es corrupción de salida ante una respuesta truncada. La cantidad
es válida respecto del pedido, de modo que la comprobación de `parte > n` no
detecta el problema. El soporte de salidas por ventana es parte de S11 y hoy
lo ejercen sus APIs de prueba; el servidor de archivos está previsto para S12.

La reproducción demuestra un segmento completamente ausente; un segmento
menor que la cantidad declarada requiere la misma comprobación antes de copiar.
Este hallazgo es distinto de BUG-005: aquí están todas las palabras de salida,
pero faltan los bytes que esas palabras prometen.
