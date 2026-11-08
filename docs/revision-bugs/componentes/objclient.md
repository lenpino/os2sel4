# Caché de rutas del cliente

## BUG-003 — P3: carrera en el contador de consultas

Estado: confirmado con ThreadSanitizer, sin corrección.

Ubicación principal: [lib/objclient/objclient.c:57](../../../lib/objclient/objclient.c#L57).
`consultas++` está fuera del cerrojo y no es atómico. La lectura en
[objclient.c:84](../../../lib/objclient/objclient.c#L84) tampoco está sincronizada.

Contrato local: `objclient.h` permite compartir la caché entre los hilos del
proceso. Las consultas a `objects` se hacen fuera del cerrojo. El contador
global permanece compartido entre esas consultas.

### Reproducción

Ejecutar `out/review/objclient_race` con
`TSAN_OPTIONS=halt_on_error=1:exitcode=66`, según las
[instrucciones](../../../test/review/README.md).

La prueba arranca cuatro hilos con una barrera. Cada uno invalida y consulta
su propio índice 10 000 veces. El servicio simulado de consulta no comparte
estado mutable. Esto aísla la carrera del contador de cualquier competencia
por un mismo handle.

En `out/review/objclient_race.log`, ThreadSanitizer reportó una lectura y una
escritura concurrentes de cuatro bytes en `objclient_route`, línea 57,
sobre la variable global `consultas`. El proceso terminó con código 66.

### Impacto y límites

El contador puede perder incrementos; el programa contiene además una carrera
de datos según el modelo de memoria de C. Su uso declarado es diagnóstico y
de pruebas. No se observó corrupción de rutas, handles ni datos del invitado,
por lo que este hallazgo tiene prioridad menor que los dos errores de limpieza.

Una corrección debe sincronizar tanto los incrementos como la lectura del
contador. No requiere mantener el cerrojo durante la llamada al servicio.
