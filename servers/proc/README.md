# Servidor de procesos (S9)

Servidor neutral que coordina el ciclo de vida de todo proceso, OS/2 o
nativo, sin ser dueño de sus recursos (Spec S9; D-112, D-197 a D-201).

## Módulos

| Archivo | Contenido |
| --- | --- |
| `procesos.c/.h` | Máquina de estados (R3): tabla por índice de PID, dueño, padre, estados `RUNNING`, `CLEANUP_PENDING` y `EXITED`, terminación (`task.quiesce`, `proclife.exit` en `exit_order` y `task.destroy`), reintento de los pasos pendientes, `wait` inmediato o diferido, padre que termina, avisos al dueño y `cancel`. C autónomo: los servicios llegan en `struct procs_ops`. Probado en el host (`test/proc/`, con ASan, UBSan y autonomía). |

| `proc.c` | Servidor (R4a): enlaza la máquina con el código generado (servicio `proc`, clientes de `task` y `proclife`, banco de respuestas diferidas de `lib/srvloop` con `GEN_DEFERRED_SLOTS_PROC`). Registra en COM2 «proc: fin pid=… motivo=… codigo=…» para los resultados sin padre. |

`proc` arranca en todas las imágenes (id 6, orden 3, después de memoria y
`objects`). Llama a `root` (`task`), `objects` y memoria (`proclife`), y
responde `wait` en diferido con un banco de 63 ranuras (`deferred_slots`).

## Arranque y notificaciones

- La root task crea solo servidores. Al terminar el arranque señala la
  notificación de `proc` con `OS2SEL4_NOTIFY_BOOT`, y `proc` lanza en orden
  los `boot_task` de `servers.toml` (tabla generada `gen_proc_table`), sin
  padre, con `proc` como dueño y el hilo 1 con la prioridad de su entrada.
  Si uno falla, registra «proc: arranque <nombre> falla <estado>».
- Las fallas de los procesos cuyo dueño es `proc` llegan con
  `OS2SEL4_NOTIFY_FAULT`: `proc` las vacía con `task.fault_info` y termina
  cada proceso con `FAULT` y el tipo de falla como código.
- La root task acuña en el CNode de `proc` la notificación de cada otro
  servidor (`GEN_SLOT_NOTIFY_OWNER(id)`, bit `OS2SEL4_NOTIFY_PROC`); con
  ella `proc` avisa a un dueño servidor cuando uno de sus procesos termina
  sin que lo pida. En S9 ningún flujo lo produce.

## Registros en COM2

```
proc: fin pid=<n> motivo=<m> codigo=<c>    resultado de un proceso sin padre
proc: <paso> pid=<n> falla <estado>         paso de limpieza fallido (CLEANUP_PENDING)
proc: arranque <nombre> falla <estado>      boot_task que no se pudo lanzar
```

## Reglas

- **Dueño:** el servidor con `personality` que llama a `create` (procesos
  OS/2 o nativos; la personalidad arranca sus hilos), o `proc` si quien
  llama es un proceso nativo o se trata de un `boot_task`. En ese caso
  `proc` arranca el hilo 1: los `boot_task` con la prioridad de
  `servers.toml` y los hijos de un nativo con la prioridad exacta del padre
  (decisión de implementación de S9).
- **Terminación:** un paso que no responde `OK` ni `NOT_FOUND` deja el
  proceso en `CLEANUP_PENDING`; `terminate` responde `BUSY`. Los pasos ya
  hechos no se repiten, y cada `terminate` y cada `query` reintentan todos
  los procesos pendientes. El índice del PID se libera recién con
  `task.destroy`.
- **Fin:** con padre vivo, el proceso queda `EXITED` hasta que el padre lo
  recoge con `wait`, o se responde en ese momento el `wait` diferido. Sin
  padre, el resultado se registra y se descarta. Los hijos de un proceso que
  termina pierden el padre: sus resultados `EXITED` se descartan, y un
  `wait` pendiente del padre se responde con `INTERRUPTED` para liberar la
  ranura del banco.
- **`wait`:** solo del padre (proceso nativo); un hilo por hijo. Con el
  banco lleno o con otro hilo esperando ese hijo, `QUOTA_EXCEEDED`.
- **Avisos:** si un proceso con dueño servidor termina sin que el dueño lo
  pida (`proc.exit` o falla), se señala al dueño (`OS2SEL4_NOTIFY_PROC`). Las
  fallas de los procesos de `proc` terminan con `FAULT` y el tipo de falla
  como código.
