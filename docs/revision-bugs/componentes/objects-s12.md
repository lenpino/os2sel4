# Apertura de handles de S12

## BUG-008 — P2: una apertura rechazada elimina la tabla vacía de un proceso vivo

Estado actual: **cerrado y verificado en host**, corregido en `9c48bfc`.
Véase la [verificación de cierre](../cierre-bug008-2026-11-13.md).

Introducido por la apertura dinámica de S12 R2 (`cf00973`). Cruce con spec:
**S12 R2, apertura y cancelación de handles, D-256**. La descripción y las
líneas que siguen conservan la evidencia histórica de `292399f`, anterior
a la corrección.

Ubicación del diff: [servers/objects/objects.c:187](../../../servers/objects/objects.c#L187),
llamada a `tabla_cancelar` ante un rechazo del dueño. Esa función preexistente
en [tabla.c:106](../../../servers/objects/tabla.c#L106) marca la tabla como no
viva cuando su contador de entradas llega a cero. El siguiente
[objects.open:162](../../../servers/objects/objects.c#L162) exige una tabla viva
y devuelve `OS_NOT_FOUND` antes de contactar al dueño si ya no existe.

### Reproducción

Dentro del contenedor:

```sh
make -C test/review -f s12.mk run
```

1. Preparar el proceso con los tres handles iniciales de consola, como al
   arrancar un proceso OS/2.
2. Cerrar 0, 1 y 2 mediante los handlers reales. La tabla sigue viva y vacía.
3. Intentar abrir `\AUSENTE.TMP` sin la acción de crear. El dueño simulado
   devuelve `OS_NOT_FOUND`, que es un rechazo normal para ese caso.
4. Restaurar la respuesta del dueño a `OS_OK` e intentar una apertura válida.
5. Comprobar el estado y cuántas peticiones recibió el dueño.

Observado en `out/review-s12-objects.log`:

```text
control_without_rejection=OK
after_close used=0 process_tables=1
rejected=NOT_FOUND next=NOT_FOUND owner_calls=1 process_tables=0
```

El control ejecuta una apertura válida después de cerrar todos los handles,
sin el rechazo intermedio, y funciona. En el caso defectuoso, la siguiente
apertura ni siquiera llama al dueño: este recibe una sola petición en total.
La tabla desaparece durante la cancelación de la primera reserva.

### Causa e impacto

`tabla_reservar` toma una entrada en una tabla ya existente. Al cancelarla,
`tabla_cancelar` interpreta `n == 0` como si la tabla hubiera sido creada
para esa reserva, aunque pertenecía al proceso vivo desde antes. Esa
suposición era propia del uso anterior de instalación y deja de ser válida
en la apertura dinámica añadida por S12.

El proceso puede quedarse sin capacidad de abrir archivos tras un error
normal de aplicación. Los reintentos no recuperan la tabla por sí solos.
La fachada traduce `OS_NOT_FOUND` a 110 (`ERROR_OPEN_FAILED`) para `DosOpen`,
según `api/doscalls.toml`; esa traducción se comprobó por lectura del mapa.
El fallo no requiere concurrencia ni un error inesperado de IPC.

Una corrección debe distinguir una tabla recién creada de una tabla viva
que ya existía al reservar y conservar esta última al cancelar. La prueba
dirigida debe pasar junto con las pruebas existentes de cancelación de
instalaciones y terminación del proceso.
