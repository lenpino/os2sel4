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
  `INVALID_HANDLE`), llama a `objref.drop` en el dueño y libera la entrada;
  su generación crece. Tras `OK`, el cliente borra el índice de su caché
  (`invalidates`, D-123).
- **`open(owner, flags, mode, cbfile, name) → h, action`** (Spec S12, R2;
  D-256; el proceso del badge, como `close`): toma el `procid` de la tabla
  viva del índice del badge (sin tabla, o un llamador que es servidor,
  `NOT_FOUND`), reserva el menor índice libre (tabla llena,
  `QUOTA_EXCEEDED`) y llama a `objref.open` en `owner` con los parámetros de
  apertura como datos opacos, que `objects` no lee. Publica la entrada con el
  objeto y los derechos del dueño; si el dueño rechaza, cancela la reserva y
  devuelve su estado. Un dueño que no implementa `objref` da
  `INVALID_ARGUMENT`. Si el dueño responde `OK` con derechos reservados,
  `objects` cancela la reserva, le pide `objref.drop` y devuelve `INTERNAL`.
  No hay `objref.add` después de una apertura.
- **`proclife.exit(proc)`** (Spec S9, D-198; antes `objects.proc_exit`,
  retirada en S9): solo `proc` (`callers`), idempotente. `objref.drop_all(proc)`
  en cada dueño con entradas del proceso y borra la tabla.
- **`stats() → used, procs`** (solo la personalidad): entradas ocupadas y
  tablas vivas, para las pruebas de fugas.
- Derechos neutros: bit 0 `READ`, bit 1 `WRITE`, bit 2 `SEEK`, bit 3
  `QUERY`.
- Un dueño que no responde bien a `objref` da `INTERNAL` (la entrada
  reservada se cancela; en `close` y `proc_exit`, la entrada se libera igual)
  y se registra con «objetos: ». Con `GEN_CHECK_STATUS`, un estado no
  declarado también.

## Orden y concurrencia (D-119)

Un solo hilo. Las llamadas a `objref` son síncronas y ningún implementador
llama a `objects` al atenderlas, de modo que no hay ciclo. Una entrada
reservada no es visible para `query` ni `close` hasta publicarse.
