# Servidor objects (S8)

Servidor nativo del núcleo, dueño de una tabla de handles por proceso (Spec
S8, R6; D-111, D-113, D-119, D-122 a D-124). Atiende `objects`
(`idl/core/objects.toml`, id 8) con un solo hilo y una petición a la vez.
Arranca después de memoria y antes de la consola (`boot_order` 2).

## Módulos

| Archivo | Contenido |
| --- | --- |
| `tabla.c` | Tablas por proceso: entradas libres, reservadas u ocupadas, menor libre o índice exacto, generación que crece al liberar. C autónomo, probado en el host (`test/objects/`). |
| `objects.c` | Permisos, llamadas síncronas a `objref` en el dueño y operaciones de `objects`. |

## Servicio

- **Handle (D-124):** índice en los bits 0–31 y generación en los 32–63. El
  HFILE de OS/2 es el índice. Índices válidos: `0 .. max_handles - 1`
  (`servers.toml`, 256).
- **`install(proc, index, owner, obj, rights) → h`** (solo la personalidad):
  reserva el índice exacto, o el menor libre con `0xFFFFFFFF`; crea la tabla
  de `proc` si no existe (una de otra generación del mismo índice da
  `NOT_FOUND`). Llama a `objref.add` en `owner` y publica la entrada solo si
  el dueño acepta; si rechaza, devuelve su estado (`NOT_FOUND`,
  `ACCESS_DENIED` o `QUOTA_EXCEEDED`). Un dueño que no implementa `objref`
  (`GEN_IMPLEMENTS_OBJREF`) o derechos reservados dan `INVALID_ARGUMENT`;
  índice exacto ocupado, `ALREADY_EXISTS`; tabla llena, `QUOTA_EXCEEDED`.
- **`query(index) → h, owner, rights`** (el proceso del badge): entrada
  ocupada; libre o reservada, `INVALID_HANDLE`; fuera de rango,
  `INVALID_ARGUMENT`; sin tabla (o un llamador que es servidor), `NOT_FOUND`.
- **`close(h)`** (el proceso del badge): valida índice y generación (si no,
  `INVALID_HANDLE`), llama a `objref.drop` en el dueño y, si el dueño
  acepta, libera la entrada; su generación crece. Si la baja falla, la
  entrada se conserva y el cierre puede repetirse (BUG-002). Tras `OK`, el
  cliente borra el índice de su caché (`invalidates`, D-123).
- **`open(owner, flags, mode, cbfile, name) → h, action`** (Spec S12, R2;
  D-256; el proceso del badge, como `close`): toma el `procid` de la tabla
  viva del índice del badge (sin tabla, o un llamador que es servidor,
  `NOT_FOUND`), reserva el menor índice libre (tabla llena,
  `QUOTA_EXCEEDED`) y llama a `objref.open` en `owner` con los parámetros de
  apertura como datos opacos, que `objects` no lee. Publica la entrada con el
  objeto y los derechos del dueño; si el dueño rechaza, cancela la reserva y
  devuelve su estado. Un dueño que no implementa `objref` da
  `INVALID_ARGUMENT`. Si el dueño responde `OK` con derechos reservados, o
  una respuesta inválida, `objects` le pide `objref.drop` (un handle que el
  dueño no conoce no cambia nada) y devuelve `INTERNAL`. Si la baja
  procede, cancela la reserva; si falla, la entrada queda pendiente con su
  dueño: no es visible para `query` ni `close`, conserva el índice y
  `proclife.exit` la incluye (BUG-002).
  Cancelar una reserva no elimina la tabla del proceso, aunque quede vacía:
  solo se elimina la tabla que esa misma reserva creó, como en un `install`
  rechazado. Después de un rechazo, la apertura siguiente vuelve a llamar al
  dueño (BUG-008).
  No hay `objref.add` después de una apertura.
- **`proclife.exit(proc)`** (Spec S9, D-198; antes `objects.proc_exit`,
  retirada en S9): solo `proc` (`callers`), idempotente. `objref.drop_all(proc)`
  en cada dueño con entradas ocupadas o pendientes del proceso. Las entradas
  de un dueño se liberan cuando acepta; la tabla se borra cuando todos
  aceptaron. Si alguno falla, devuelve `INTERNAL` y conserva la tabla con
  las entradas de ese dueño: `proc` deja el proceso en `CLEANUP_PENDING` y
  el reintento repite solo esas bajas (D-198, BUG-002). Sin tabla, `OK`.
- **`stats() → used, procs`** (solo la personalidad): entradas ocupadas y
  tablas vivas, para las pruebas de fugas.
- Derechos neutros: bit 0 `READ`, bit 1 `WRITE`, bit 2 `SEEK`, bit 3
  `QUERY`.
- Un dueño que no responde bien a `objref` da `INTERNAL` y se registra con
  «objetos: ». En `install`, la entrada reservada se cancela; en `close`,
  `open` y `proclife.exit`, la entrada se conserva como se describe arriba. Con `GEN_CHECK_STATUS`, un estado no
  declarado también.

## Orden y concurrencia (D-119)

Un solo hilo. Las llamadas a `objref` son síncronas y ningún implementador
llama a `objects` al atenderlas, de modo que no hay ciclo. Una entrada
reservada no es visible para `query` ni `close` hasta publicarse.
