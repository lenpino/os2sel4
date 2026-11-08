# Handles y referencias de objetos

## BUG-002 — P2: los errores del dueño pierden la información de limpieza

Estado: confirmado en dos rutas de los handlers reales, sin corrección.

Ubicaciones:

- [servers/objects/objects.c:118](../../../servers/objects/objects.c#L118):
  `objects.close` libera el handle local antes de comprobar `gen_objref_drop`.
- [servers/objects/objects.c:144](../../../servers/objects/objects.c#L144):
  `salida` borra la tabla aunque algún `gen_objref_drop_all` haya fallado.
- [servers/objects/objects.c:154](../../../servers/objects/objects.c#L154):
  un reintento sin tabla convierte `NOT_FOUND` en `OK`.

Contrato local: el encabezado de `objects.c` exige liberar una entrada después
de que el dueño acepte la baja. D-198 requiere que la limpieza fallida pueda
reintentarse. La tabla local contiene la lista de dueños que recibe `drop_all`.

### Reproducción

Ejecutar `out/review/objects_retry close` y `out/review/objects_retry exit`
según las [instrucciones](../../../test/review/README.md).

1. Registrar un handle tanto en la tabla real de `objects` como en la tabla
   real de `lib/objref` del dueño simulado.
2. Inyectar `OS_INTERNAL` en la primera baja, antes de modificar al dueño.
3. Restaurar el servicio y repetir exactamente el cierre o la salida.
4. Consultar la referencia en el dueño y contar las llamadas que recibió.

Observado en `out/review/objects_close.log`:

```text
case=close first=INTERNAL retry=INVALID_HANDLE owner_calls=1 handles=0 owner_refs=1 stale_handle=OK
```

Observado en `out/review/objects_exit.log`:

```text
case=exit first=INTERNAL retry=OK owner_calls=1 handles=0 owner_refs=1 stale_handle=OK
```

El dueño recibe una sola llamada pese al reintento. La referencia real sigue
presente y `objref_validar` acepta el handle anterior con derecho de escritura.
Ambas ejecuciones fallan en la aserción que exige una segunda llamada al dueño.

### Impacto y límites

En el cierre se pierde la posibilidad de repetir la baja por ese handle.
En la salida, el siguiente reintento informa éxito aunque la limpieza del
dueño siga pendiente. Quedan referencias ocupando su cuota y autorizaciones
que la tabla central ya no conoce. No se demostró una explotación entre
procesos ni se presupone que el dueño de consola actual produzca ese fallo
en condiciones normales: el escenario requiere un error de servicio.

Una corrección debe conservar las entradas o los dueños cuya baja quedó
pendiente y completar esas bajas antes de confirmar el éxito. Los dos casos
se agrupan porque comparten la pérdida prematura de esa información.
