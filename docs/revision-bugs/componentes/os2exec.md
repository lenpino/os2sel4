# Carga y ciclo de vida de procesos OS/2

## BUG-001 — P2: una terminación pendiente borra el registro local

Estado: confirmado en host con servicios simulados, sin corrección.

Cruce con spec en curso: **S13, fase 3 de la terminación**. Este hallazgo
afecta una ruta que S13 acaba de modificar. Queda pendiente decidir si la
corrección se incorpora a S13 o se programa antes de H5b; esta ficha no fija
esa decisión ni autoriza cambios en la implementación de la spec.

Ubicación principal: [lib/os2exec/proceso.c:311](../../../lib/os2exec/proceso.c#L311),
en `os2exec_terminar`, especialmente la descarga incondicional de la línea 313.
La descarga en [registro.c:371](../../../lib/os2exec/registro.c#L371) reduce las
instancias, vacía la arena y marca la entrada como libre. El llamador de
[servers/os2/os2.c:265](../../../servers/os2/os2.c#L265) también descarta su estado
de terminación y fichas aunque el retorno sea un error.

Contrato local: D-198 y `servers/proc/procesos.c`, función `limpiar`. Un fallo
de limpieza devuelve `OS_BUSY` y conserva el proceso en `CLEANUP_PENDING` para
reintentar. Ese retorno no equivale a destrucción completada.

### Reproducción

Ejecutar `out/review/exec_terminate` dentro del contenedor después de compilar
las [pruebas dirigidas](../../../test/review/README.md).

1. Crear `HELLO.EXE` con el cargador real y los fixtures existentes.
2. Sustituir únicamente `ops.proc_terminate` por un servicio que devuelve `OS_BUSY`.
3. Invocar `os2exec_terminar` y consultar de nuevo el PID en el registro local.

Observado en `out/review/exec_terminate.log`:

```text
regions_before=11 regions_after=11 alive=0 modules=0 lookup=missing
```

Las once regiones del servicio de memoria simulado siguen presentes. El estado
local del proceso y sus módulos ya se borró. La aserción que exige conservar
la entrada para el reintento falla.

### Impacto y límites

Un error de limpieza deja recursos externos sin el registro local que los
describe, permite reutilizar esa ranura local y adelanta la reducción de los
contadores de instancias. `proc` puede completar su propia limpieza en una
operación posterior; no se afirma que toda retención sea permanente.
El defecto comprobado es que ambos estados dejan de coincidir antes de que
la terminación se complete. No se reprodujo en una máquina virtual completa.

Una corrección debe conservar el estado necesario para reintentar hasta
confirmar la destrucción, y revisar también el descarte de estado del llamador.
