# Servidor de memoria (S5; enmienda S8)

Servidor nativo dueño de todos los frames de los espacios (Spec S5 y S8;
D-18, D-54, D-75, D-77, D-81 a D-86, D-131, D-132). Atiende `vmctl`
(`idl/core/vmctl.toml`, id 7) y `vm` (`idl/core/vm.toml`, id 4) con un solo
hilo. No tiene política de ninguna personalidad: la de OS/2 (64 KB,
`DosAllocMem`, región de la GDT) está en `lib/os2mem/` y en la fachada.

![Espacio lineal del invitado y ventanas](../../docs/arquitectura/memoria-invitado-s5.svg)

## Módulos

| Archivo | Contenido |
| --- | --- |
| `reservas.c` | Reservas de un espacio: rangos de 64 bits alineados a página, dirección exacta o primer hueco desde una cota con una alineación, 128 por espacio. C autónomo, probado en el host (`test/memory/`). |
| `objetos.c` | Pool de Untyped (D-54), ranuras, listas libres por tipo, conteo de referencias de frames y puesta en cero (D-83). Tipos neutros en `objetos.h` (Spec SP, R6): `OBJ_FRAME`, `OBJ_HOST_TABLE_1/2` y `OBJ_GUEST_TABLE_1/2/3`, por espacio y nivel contado desde la hoja (una tabla de nivel n mapea 2^(12 + 9·n) bytes). |
| `presupuesto.c` | Presupuestos de D-211 (Spec S10, R4): reserva crítica, cuota por espacio y resto compartido, con sus objetos y sus ranuras; contabilidad por espacio y causa del último `NO_MEMORY`. Todo objeto de un espacio pasa por `pres_nuevo` y `pres_soltar`. Ver «Presupuestos». |
| `mapeo.c` | Backends: espacio del invitado y ventana host (invitado) o VSpace de la tarea (nativo); ventana de carga y mapa de páginas de cada invitado (D-18, D-77, D-82, D-84, D-86); desde S11, ventanas de transferencia (D-221). Código neutro: los frames del host se mapean con `lib/sel4arch`; las tablas y los frames del invitado, con `arch.h`. |
| `memory.c` | Espacios por `procid`, permisos y operaciones de `vm` y `vmctl` (desde S13, R1, también `epoch_clear`: la B2 de D-213, `S[k]` = 0 para un TCB que la personalidad detuvo de forma definitiva, con `mapeo_epoca_limpiar`; D-251, 3). Sin invitados (`arch_guest_supported()` = 0, configuración A), `space_create` de un invitado responde `NOT_SUPPORTED`. |
| `arch.h` | Interfaz de arquitectura (Spec SP, R6; D-181, D-182): `arch_guest_supported()`, `arch_obj_type`, `arch_table_map`, `arch_table_unmap` y `arch_guest_page_map` (devuelven `seL4_Error`, precisión de D-182). |
| `arch/x86_64/arch.c` | Tipos de seL4 de cada tipo neutro; tablas del invitado en la EPT (PDPT, PD y PT, solo con VT-x) y del host (PD y PT) con `lib/sel4arch`; frames en la EPT con R y X siempre (D-81). |
| `arch/x86_64/soporte.c` | `arch_guest_supported()`: 1 con VT-x (B), 0 sin él (A); aparte para que lo enlace `s5test`. |

## Servicios

- **Permisos:** `vmctl` solo para el servidor con `personality` (badge de
  servidor con su id y tid 0); `vm` solo para procesos nativos, sobre el
  espacio de su índice de PID (badge). Otro llamador recibe `ACCESS_DENIED`.
- **Espacios (D-131, D-132):** `vmctl.space_create(proc, kind)` crea el
  espacio del índice de `proc` y guarda su generación. `kind` 1 (invitado):
  rango `[0x1000, 0x1_0000_0000)`, PDPT de la EPT en la ranura
  `1024 + pid × 2` y mapa de páginas; sin VT-x, `NOT_SUPPORTED`. `kind` 2
  (nativo): rango `[0x50_0000_0000, 0x51_0000_0000)` en la VSpace de la
  tarea (ranura `1025 + pid × 2`, D-56). Repetido, `ALREADY_EXISTS`; un
  `procid` sin espacio o de otra generación, `NOT_FOUND`.
- **`reserve(addr, size, align, prot, flags) → base`:** `prot` bit 0 R, bit 1
  W, bit 2 X (al menos uno); `flags` bit 0 `EXACT`, bit 1 `COMMIT`. Con
  `EXACT`, en `addr` (alineada a `align`); si no, primer hueco desde `addr`
  alineado a `align` (potencia de 2, al menos 4 KB). Fuera del rango del
  backend, `INVALID_ADDRESS`; ocupado con `EXACT`, `ALREADY_EXISTS`; sin
  hueco, `NO_MEMORY`; tabla llena (128 reservas por espacio), `QUOTA_EXCEEDED`. Con `COMMIT`
  compromete todo el rango; si falla, deshace la reserva.
- **`commit(addr, size, prot)`:** compromete las páginas de un rango que cae
  en una sola reserva (si no, `INVALID_ADDRESS`); las ya comprometidas
  quedan como están. En la EPT, R y X van siempre (D-81) y W según `prot`;
  en el nativo, X sin NX se acepta. En `vmctl`, desde S10 (R3), con un
  argumento `flags` más (ver «Regiones `internal`»).
- **`release(addr)`:** solo la base de una reserva del mismo espacio
  (`INVALID_ADDRESS` si no); desmapea y devuelve sus frames. En `vmctl`,
  desde S10 (R3), con `flags`.
- **`vmctl.load_map(proc, addr, size) → off` y `load_unmap(proc)` (D-82):**
  solo invitado; rango alineado a página, en una sola reserva y comprometido
  (`INVALID_ADDRESS` si una página no lo está); se mapea en páginas contiguas
  (primer hueco) de la ventana de carga, `KAL42_LOAD_WINDOW + off` en el
  VSpace de la personalidad. Sin hueco, `QUOTA_EXCEEDED`.
- **`proclife.exit(proc)` (D-84, D-198; antes `vmctl.space_destroy`, retirada en S9):** solo `proc` (`callers`), idempotente. Retira la ventana de carga,
  desmapea frames y tablas (frames primero, luego PT, PD y PDPT), los
  devuelve a sus listas y borra el espacio. Va entre `task.quiesce` y
  `task.destroy`. Desde S11 también quita las ventanas de transferencia del
  proceso. Memoria es el último servidor de `exit_order`, así que los demás
  dueños de ventana ya las drenaron (D-223).
- **`vmctl.window_create(proc, k) → created` y `window_destroy(proc, k)`
  (Spec S11; D-221, D-222):** solo la personalidad (`callers`). Ver
  «Ventanas de transferencia».
- **`vmctl.stats() → free_frames, used_frames, spaces, tables`:** frames en
  la lista libre más los que aún caben en el pool y en las ranuras; frames
  entregados; espacios vivos; y, desde S10 (R1), por cada tipo de tabla
  (invitado de niveles 3, 2 y 1; host de niveles 2 y 1), tres u32: activas
  (creadas de ese tipo menos las de su lista libre), retenidas (en su lista
  libre) y creadas (tomadas del pool, acumuladas). Las tablas nunca se
  destruyen (D-83): las retenidas no cuentan como frames libres, así que
  `libres + Σ retenidas` no depende de cuántas tablas quedaron en las listas.
- **`vmctl.space_stats(proc)` (Spec S10, R4; D-211), solo para la
  personalidad (`callers` en la IDL):** frames de la aplicación, frames
  internos y tablas activas del espacio, y la causa de su último
  `NO_MEMORY` (ver «Presupuestos»).
- **`vmctl.pool_stats()` (Spec S10, R4), diagnóstico, solo para la
  personalidad:** índice del Untyped del pool en uso, cantidad de Untyped
  del pool, tamaño en bytes del que está en uso (0 si se agotaron todos) y
  bytes entregados de él. Los objetos se crean con una marca de agua, un
  Untyped después del otro (`crear()` de `objetos.c`). La root task pasa el
  tamaño de cada Untyped del pool en `pool_bits` de la página de arranque
  (versión 4). `s5test` lo usa para exigir que su commit de 4 GB cruce de un
  Untyped al siguiente.
- Un error de seL4 que no es de memoria da `INTERNAL`. El demultiplexor se
  compila con `GEN_CHECK_STATUS`: un estado no declarado se registra con
  «memoria: » (D-128).

## Frames, tablas y ranuras (D-83)

- Todos los objetos miden 4 KB y salen del pool a demanda: frames y tablas de
  la EPT (PDPT, PD, PT), de la ventana host (PD y PT dentro del PDPT que creó
  la root task), de la VSpace nativa (PD y PT dentro del PDPT de la tarea) y
  de la ventana de carga (un PD y sus PT, permanentes). Nunca se destruyen;
  los devueltos esperan en la lista libre de su tipo.
- CNode de 2^18 ranuras (`cnode_bits = 18`, Untyped de 2^24 bytes para que
  quepa). Desde la 4096: una ranura por página de la ventana de carga (2^16
  con `load_window_bits = 28`) y después dos por objeto (cap de la EPT, de la
  VSpace nativa o de la tabla, y copia para la ventana host). Con esos valores
  caben 96 255 objetos (unos 376 MB); más allá, `NO_MEMORY` (desde S10, R4;
  antes, `QUOTA_EXCEEDED`).
- Un frame reutilizado se pone en cero mapeándolo un momento en
  `0x30_0000_0000` del VSpace de memoria; los nuevos ya vienen en cero.
- Las copias de la ventana de carga se derivan de la cap de la ventana host.
  Al devolver un frame se revoca esa cap, de modo que ninguna copia
  transitoria sobrevive al frame aunque falte `load_unmap`.
- Conteo de referencias por frame: siempre 1 hasta los objetos de memoria
  compartidos (D-114).
- Límite fijo de 512 regiones de 2 MB en todo el sistema; al agotarse,
  `QUOTA_EXCEEDED`.

## Presupuestos (D-211, Spec S10, R4)

- **Configuración:** `[memory_policy]` de `servers.toml`, generada por
  `stubgen` en `GEN_POLICY_*` de `gen_cspace.h`. `critical_reserve` y
  `space_quota` aceptan `{ percent }`, `{ bytes }` o `{ percent, min, max }`
  (en bytes, páginas enteras); `critical_slots`, `{ percent }`, `{ slots }` o
  `{ percent, min, max }` (en ranuras). Valor efectivo = mín(máx(base ×
  percent / 100, min), max). Sin la sección, o sin una clave, rigen los
  valores iniciales de experimentación: 12 %, 25 % y 12 %.
- **Bases:** la capacidad de objetos, el menor entre las páginas del pool y
  los objetos que caben en las ranuras (en B, 96 255: limitan las ranuras),
  para la reserva crítica y la cuota; las ranuras de objetos (dos por
  objeto) para `critical_slots`. El resto compartido es lo que queda: la
  capacidad menos la reserva crítica, y las ranuras menos las críticas.
- **Mínimo absoluto (`pres_minimo`):** las tablas permanentes de memoria,
  una página de la ventana de carga y la infraestructura de un espacio
  invitado con un hilo: mapa de páginas y sus tablas, raíz de la EPT,
  centinela y las regiones `internal` de `lib/os2exec/internas.h`, con las
  tablas de cada 2 MB y de cada 1 GB que tocan. Se calcula con las mismas
  constantes que usa la infraestructura; hoy son 93 objetos. La
  configuración puede subirlo, no bajarlo. En R5 y R7 se suman las páginas
  de épocas y lo que agregue la creación de hilos.
- **Arranque:** memoria escribe en COM2 «memoria: presupuestos pool=<p>
  objetos=<o> capacidad=<c> minimo=<m> critica=<k>,<ks> cuota=<q>
  resto=<r>,<rs>» (objetos y ranuras). Si no caben, escribe «memoria: los
  presupuestos no caben: …» y no responde `ready`: el arranque se detiene.
- **Partición por contadores, no por depósitos físicos:** un objeto de una
  lista libre se carga al presupuesto que lo pide. Clases: frame de la
  aplicación (`commit` sin `INTERNAL`, de `vmctl` o de `vm`), cargado a la
  cuota de su espacio y al resto; frame interno (regiones `internal`, mapa
  de páginas, centinela), cargado a la reserva crítica y, solo como
  contabilidad, a los frames internos de su espacio; tabla, cargada a la
  reserva crítica cuando se crea del pool. Una tabla retenida en su lista
  libre sigue contando contra la reserva crítica mientras está retenida, y
  la que vuelve de la lista no se carga otra vez. Las tablas permanentes y
  las de la ventana de carga son infraestructura global (espacio 0).
- **Errores:** exceder la cuota del espacio, los objetos o las ranuras del
  resto, o agotar los objetos o las ranuras de la reserva crítica, da
  `NO_MEMORY` (8 en la fachada, `apiret` de `lib/os2mem/os2mem.c`). La causa
  queda en `last_failure` de `vmctl.space_stats`: 1 cuota, 2 resto, 3
  ranuras, 4 reserva crítica, 5 ranuras de la reserva crítica, 6 capacidad
  (el pool o el CNode se agotan con presupuesto disponible). Agotar la
  reserva crítica escribe además en COM2 «memoria: reserva crítica agotada
  pid=<p> para=<uso> objetos=<n>/<k>» (o `ranuras=`). `QUOTA_EXCEEDED`
  queda para los límites fijos: 128 reservas por espacio, 512 regiones de
  2 MB y la ventana de carga.
- **Pruebas:** `test/memory/test_presupuesto.c` (backend simulado: mínimo,
  contabilidad contra `vmctl.stats`, cálculo y cada causa) y la imagen de
  agotamiento `s10a` (`test/s10a/`).

## Ventanas de transferencia (Spec S11; D-220 a D-223, D-253)

- **Tamaño:** `2^window_bits` bytes por ranura de hilo, con `window_bits`
  en `[limits]` de `idl/servers.toml` (14, es decir, 16 KB y 4 frames;
  D-253). Memoria toma el tamaño de `GEN_WINDOW_BYTES` y `GEN_WINDOW_PAGES`,
  que genera `stubgen`, nunca de la personalidad (regla A1).
- **Direcciones (D-221):** en la tarea, `GEN_WINDOW_TASK(k)` =
  `0x12_0000_0000 + k × 0x2_0000`. En cada servidor con `window = true`,
  `GEN_WINDOW_SERVER(pid, k)` = `0x60_0000_0000 + (pid × max_threads + k) ×
  0x2_0000`. El resto de los 128 KB de cada paso queda sin mapear como
  guarda. Hoy solo la consola tiene `window = true` (`GEN_WINDOW_SERVERS`).
- **`window_create(proc, k)`:** crea los frames de la ranura `k` (1 a
  `max_threads − 1`), en cero, y los mapea en la tarea y en cada servidor con
  ventana. El primer servidor usa la cap de la ventana host del frame y los
  demás, copias en `RANURA_XFER` (`objetos.h`). Si la ventana ya existe, no
  hace nada y devuelve `created` = 0. Una falla deshace todo lo que creó, de
  modo que no queda nada a medias. Antes intenta recuperar frames retirados
  (E) y lo vuelve a intentar una vez si la primera falla con `NO_MEMORY`.
- **`window_destroy(proc, k)`:** deshace un `window_create` que devolvió
  `created` = 1 cuando la creación del hilo falla antes de que el hilo
  corra. Una ranura sin ventana no es un error.
- **Vida (D-221, D-223):** la ventana es de la ranura, no del hilo: la crea
  el primer hilo de la ranura y la reutilizan los siguientes. Se quita en
  `proclife.exit`, con el espacio. Quien la pide es la personalidad
  (`lib/os2exec`): al crear el hilo 1 y en `DosCreateThread`, atómicamente
  con el hilo. En un proceso nativo la pide quien crea su espacio, justo
  después de `space_create` y antes de que exista su hilo (Spec S11, R4).
- **Contabilidad (precisión de D-221):** los frames de la ventana son frames
  de la aplicación: cuentan contra la cuota del espacio (D-211) y en
  `used_frames` de `vmctl.stats`, sin una categoría aparte. Las tablas son
  infraestructura y se cargan a la reserva crítica. En la tarea, cada
  proceso con ventanas usa una tabla de nivel 2 y una de nivel 1. En cada
  servidor con ventana, cada proceso usa una o dos tablas de nivel 1, según
  si sus ranuras cruzan un límite de 2 MB, y hay una tabla de nivel 2
  permanente (espacio 0) desde la primera ventana. Las tablas de la tarea
  vuelven a su lista libre cuando el proceso quita su última ventana.
- **Tablas del servidor por región (BUG-007):** cada tabla de nivel 1 de un
  servidor con ventana pertenece a su región de 2 MB, con la cuenta de los
  espacios que la usan. La crea el primero y se desmapea cuando la suelta el
  último. Con 16 ranuras, el bloque de un PID ocupa una región entera: la
  tabla es de un solo espacio y se le carga a él, como antes. Con menos
  ranuras, las ventanas de varios PID comparten una región, que el kernel
  admite con una sola tabla, y esa tabla se carga al espacio 0. Las
  direcciones de D-221 no cambian.
- **Aislamiento (D-222):** un servidor con `window = true` tiene mapeadas
  las ventanas de todos los procesos. Uno defectuoso podría acceder a
  cualquiera de ellas. El servidor deduce la ventana de una petición solo
  del badge (pid y tid).
- **Pruebas:** `test/memory/test_ventana.c` (backend simulado: creación
  idempotente, contabilidad, reversión ante falla y desmapeo en
  `proclife.exit`, con una y dos ventanas por servidor) y las imágenes
  `s11` y `s11n` (`test/s11/`, `test/s11n/`).

## Épocas (D-207, D-213; Spec S10, R5b)

- **Páginas:** cada espacio de invitado tiene dos frames internos: `G`, en
  solo lectura en la tarea (`KAL42_EPOCH_GLOBAL`, `0x11_0004_0000`), y las
  ranuras, en lectura y escritura (`KAL42_EPOCH_SLOTS`, `0x11_0004_1000`).
  En memoria están en `0x40_0100_0000 + pid × 0x2000`. Ninguna tiene
  dirección del invitado.
- **Retiro:** un frame del invitado que se desmapea queda inválido en el
  mapa (atómica seq_cst) y fuera de la EPT. Después del centinela recibe el
  `t` de `epoch_retire` del lote y queda `RETIRED(t)` en la ventana host,
  cargado a su espacio.
- **Recuperación:** según (E), al empezar `reserve`, `commit` y
  `space_create`, antes de responder `NO_MEMORY` y en `proclife.exit`.
- **Supuesto de confianza (D-207):** un monitor ya no puede escribir `G`.
  Memoria sigue confiando en que el monitor de cada espacio escribe solo su
  propia ranura: un monitor defectuoso que escribiera la suya o la de otro
  TCB podría hacer que memoria recupere un frame que un hilo de ese proceso
  todavía usa, y ese frame podría entregarse a otro espacio. Ver
  `lib/epoch/epoch.h`.
- **Sonda `OS2_PRUEBA_EPOCA` (solo en la imagen `s10p`):** memoria anota
  qué espacio recuperó cada frame por (E). Cuando ese frame se compromete a
  otro espacio, lo cuenta para el espacio de origen. Al destruir un espacio
  que recuperó frames mientras vivía o en el que (E) retuvo alguno, escribe
  «memoria: prueba de épocas pid=<p> recuperados=<r> entregados=<n>
  retenciones=<k>», donde `k` cuenta las evaluaciones de (E) que retuvieron
  un frame. La usa el caso 10 de `s10ptest`.

## Regiones `internal` (D-205, Spec S10, R3)

- `vmctl.reserve` acepta en `flags` el bit 2, `INTERNAL`, y `vmctl.commit` y
  `vmctl.release` tienen un argumento `flags` (0 o `INTERNAL`). `vm` no lo
  acepta: `INVALID_ARGUMENT`.
- Una reserva `internal` se mapea en la EPT con los derechos pedidos (y en
  la ventana host, como cualquier frame), pero no aparece como comprometida
  ni escribible en el mapa de páginas de D-86. El atributo se guarda en la
  reserva (`attr` de `reservas.h`, que `reservas.c` no interpreta).
- `commit` y `release` sobre una reserva `internal` sin el indicador dan
  `INVALID_ARGUMENT`. También lo dan con el indicador sobre una reserva
  que no es `internal` (decisión de implementación de R3). El orden de los
  errores es el de siempre: primero `INVALID_ADDRESS` (rango fuera de toda
  reserva, o una dirección que no es base), y después la discrepancia del
  indicador. `load_map` alcanza las regiones `internal`.
- Memoria no conoce su contenido: la personalidad decide qué regiones son
  `internal` (`lib/os2exec`: la GDT y el bloque por hilo de cada hilo).
- Prueba: los casos «interno» de `test/memory/test_centinela.c` (backend
  simulado) y la imagen `s10p` (`test/s10p/`).

## Frame centinela (D-212, Spec S10, R1)

- seL4 17.0.0 ejecuta `invept` al mapear un frame de la EPT
  (`performEPTPageMapPTE`) y al desmapear una tabla, pero no al desmapear un
  frame (`unmapEPTPage`, `src/arch/x86/kernel/ept.c`).
- Cada espacio de invitado tiene un frame centinela mapeado en solo lectura en
  la EPT en `0xF800_0000` (`MAPEO_CENTINELA`), en la región de sistema, fuera
  de las arenas. No tiene mapeo en la ventana host ni figura en el mapa de
  páginas, y no está presente en la paginación del invitado (D-205). Su
  página queda reservada en `space_create`: `commit` sobre ella da
  `INVALID_ARGUMENT`, `release` da `INVALID_ADDRESS` y `reserve` en esa
  dirección, `ALREADY_EXISTS`.
- Después de cada lote de desmapeos de frames del invitado (`release`, y el
  deshacer de un `commit` o de un `reserve` con `COMMIT` que fallan),
  memoria desmapea el centinela y lo vuelve a mapear antes de responder; el
  mapeo ejecuta un `invept` de contexto único (todos los VPID de esa EPT).
  `proclife.exit` no lo necesita: suelta el centinela sin volver a mapearlo.
  Desmapear en el host (`unmapPage`) ya invalida la TLB del host: los espacios
  nativos no tienen centinela.
- El frame centinela se toma de la reserva crítica y se anota en los frames
  internos de su espacio, solo como contabilidad: nunca descuenta de la
  cuota de la aplicación (Spec S10, R4; D-211). Si la reserva crítica se
  agota al crearlo, `space_create` da `NO_MEMORY` con el aviso en COM2.
- Costo por espacio de invitado: un frame y, como la región de 2 MB de
  `0xF800_0000` no tiene otros mapeos, una tabla de la EPT de nivel 1 (que al
  destruirse el espacio queda retenida en su lista libre, D-83).
- Prueba: `test/memory/test_centinela.c` (backend simulado) comprueba que el
  centinela se desmapea y se vuelve a mapear exactamente una vez por lote,
  después del último desmapeo, que sin desmapeos no se toca y que un espacio
  nativo nunca lo tiene. En B (VT-x anidado de Fusion) la prueba de
  integración `LIBERA.EXE` no distingue si hubo invalidación (`test/s10/`).

## Mapa de páginas (D-86, enmienda S4)

- Por invitado, 2 bits por página (bit 0 comprometida, bit 1 escribible por
  el invitado): 256 KB en 64 frames, creados en `space_create` y devueltos
  en `space_destroy`. La página `p` está en el byte `p / 4`, bits
  `(p % 4) × 2` (`KAL42_PAGE_BITS` en `kal42_boot.h`).
- Cada frame tiene dos caps: una mapeada en lectura y escritura en
  `0x40_0000_0000 + pid × 256 KB` del VSpace de memoria (el PD y las PT de
  ese lado se crean al arrancar, para que el consumo no dependa del PID) y
  otra en solo lectura en `0x11_0000_0000` de la tarea.
- Se actualiza al comprometer y liberar cada página; una página comprometida
  sin W figura comprometida y no escribible. `lib/guestmem/` lo consulta en
  el monitor.

## Pruebas

- `test/memory/` (en `scripts/test-host.sh`): reservas con ASan y UBSan y
  autonomía de `reservas.c` (`nm -u` vacío); desde S10, `test_centinela`
  (D-212 y, desde R3, las regiones `internal` de D-205) con `memory.c`,
  `mapeo.c` y `reservas.c` sobre el backend simulado de `test/memory/sim/`;
  desde R4, `test_presupuesto` (D-211) sobre el mismo backend, con
  `presupuesto.c`; desde S11, `test_ventana` (D-221).
- Imagen S5 (`scripts/build.sh A|B s5`, `scripts/test-s5.sh A [--tcg] | B`):
  ver `test/s5/`. En A, la parte nativa; en B, además, la fachada OS/2 de
  `s5test` con `s5probe`.
