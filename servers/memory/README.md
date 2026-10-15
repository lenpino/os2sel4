# Servidor de memoria (S5)

Servidor nativo dueño de todos los frames del invitado (Spec S5; D-16,
D-18, D-19, D-54, D-75 a D-85). Atiende `mem` (`idl/mem.toml`, id 4) y
`memctl` (`idl/memctl.toml`, id 7) con un solo hilo. No entra al invitado:
la EPT se ejercita con el monitor de S4 (hito 3).

![Espacio lineal del invitado y ventanas](../../docs/arquitectura/memoria-invitado-s5.svg)

## Módulos

| Archivo | Contenido |
| --- | --- |
| `arena.c` | Tabla de reservas por PID (128 como máximo), primer hueco, 64 KB y compromiso por páginas (D-80). C autónomo, probado en el host (`test/memory/`). |
| `flags.c` | Validación de flags de `alloc` y `map` (D-81). C autónomo, probado en el host. |
| `objetos.c` | Pool de Untyped (D-54), ranuras, listas libres por tipo, conteo de referencias de frames y puesta en cero (D-83). |
| `mapeo.c` | EPT, ventana host, ventana de carga y mapa de páginas de cada PID (D-18, D-77, D-82, D-84, D-86). |
| `memory.c` | Estado por PID, permisos (D-79) y operaciones de `mem` y `memctl`. |

## Servicios

- **Permisos (D-79):** `mem` solo para hilos OS/2 (badge de tipo 1) cuyo PID
  tiene estado (`proc_create`); el PID sale del badge. `memctl` solo para el
  servidor con `personality` (badge de servidor con su id y tid 0). Otro
  llamador recibe `ERROR_ACCESS_DENIED` (5).
- **`mem.alloc(size, flags) → addr` (D-80, D-81):** reserva `size`
  redondeado a 64 KB en el primer hueco de la arena privada desde `0x10000`;
  con `PAG_COMMIT` crea y mapea `size` redondeado a 4 KB. Si no hay hueco,
  frames, ranuras o regiones, devuelve 8 y deshace lo hecho.
- **`mem.free(addr)`:** solo la base de una reserva de `alloc` del mismo PID;
  otra dirección (incluida una reserva de `map`) da `ERROR_INVALID_ADDRESS`
  (487).
- **`memctl.proc_create(pid)`:** crea el PDPT de la EPT en la ranura
  `1024 + pid × 2` y mapea las dos páginas de GDT de los hilos 1 a 15 en
  `0xF000_0000 + tid × 0x2000`, en solo lectura en la EPT y en lectura y
  escritura en la ventana host (D-76, D-77). Sin EPT utilizable (en A no hay
  VT-x), o con estado previo, da 87.
- **`memctl.map(pid, addr, size, flags)`:** reserva en `addr` (alineada a
  64 KB, dentro de `[0x10000, 0x2000_0000)` y sin solapes) y compromete
  `size` redondeado a 4 KB; `PAG_COMMIT` es implícito.
- **`memctl.load_map(pid, addr, size) → off` y `load_unmap(pid)` (D-82):**
  rango alineado a página y comprometido dentro de una sola reserva; se mapea
  en páginas contiguas (primer hueco) de la ventana de carga,
  `OS2SEL4_LOAD_WINDOW + off` en el VSpace de la personalidad. Sin hueco, 8.
- **`memctl.proc_destroy(pid)` (D-84):** retira la ventana de carga del PID,
  desmapea frames y tablas (frames primero, luego PT, PD y PDPT), los
  devuelve a sus listas y borra el estado. Va entre `task.quiesce` y
  `task.destroy`: después de `task.destroy` el PDPT de la ventana host ya no
  existe.
- **`memctl.stats() → free_frames, used_frames, procs`:** frames en la lista
  libre más los que aún caben en el pool y en las ranuras; frames entregados;
  PID con estado.

## Frames, tablas y ranuras (D-83)

- Todos los objetos miden 4 KB y salen del pool a demanda: frames y tablas de
  la EPT (PDPT, PD, PT), de la ventana host (PD y PT dentro del PDPT que creó
  la root task) y de la ventana de carga (un PD y sus PT, permanentes). Nunca
  se destruyen; los devueltos esperan en la lista libre de su tipo.
- CNode de 2^18 ranuras (`cnode_bits = 18`, Untyped de 2^24 bytes para que
  quepa). Desde la 4096: una ranura por página de la ventana de carga (2^16
  con `load_window_bits = 28`) y después dos por objeto (cap de la EPT o de la
  tabla, y copia para la ventana host). Con esos valores caben 96 255 objetos
  (unos 376 MB); más allá, 8.
- Un frame reutilizado se pone en cero mapeándolo un momento en
  `0x30_0000_0000` del VSpace de memoria; los nuevos ya vienen en cero.
- Las copias de la ventana de carga se derivan de la cap de la ventana host.
  Al devolver un frame se revoca esa cap, de modo que ninguna copia
  transitoria sobrevive al frame aunque falte `load_unmap`.
- Conteo de referencias por frame: siempre 1 en el MVP (compartir llega con
  S6b).

## Mapa de páginas (D-86, enmienda S4)

- Por PID, 2 bits por página del invitado (bit 0 comprometida, bit 1
  escribible por el invitado): 256 KB en 64 frames, creados en `proc_create`
  y devueltos en `proc_destroy`. La página `p` está en el byte `p / 4`, bits
  `(p % 4) × 2` (`OS2SEL4_PAGE_BITS` en `os2sel4_boot.h`).
- Cada frame tiene dos caps: una mapeada en lectura y escritura en
  `0x40_0000_0000 + pid × 256 KB` del VSpace de memoria (el PD y las PT de
  ese lado se crean al arrancar, para que el consumo no dependa del PID) y
  otra en solo lectura en `0x11_0000_0000` de la tarea.
- Se actualiza al mapear y desmapear cada página (`map`, `alloc`, `free`); la
  GDT figura comprometida y no escribible. `lib/guestmem/` lo consulta en el
  monitor.

## Desviaciones conocidas del MVP

Respecto de `DosAllocMem` y `DosFreeMem` (*Control Program API*, pp.
162–166; `docs/fuentes.md`):

- `PAG_GUARD` se rechaza con 87; en OS/2 marca la primera página como guarda
  (p. 164).
- El compromiso es inmediato y no por demanda (p. 165): no hay diferencia
  observable salvo el consumo de frames.
- `ERROR_INTERRUPT` (95) no se devuelve hasta D-25.
- `OBJ_ANY` se acepta y se ignora (D-80); la memoria alta llega después del
  MVP.
- La frontera entre las arenas la da su encuentro; no se impone el máximo de
  448 MB de memoria privada (p. 162).

## Pruebas

- `test/memory/` (en `scripts/test-host.sh`): arenas y flags con ASan y
  UBSan, y autonomía de `arena.c` y `flags.c` (`nm -u` vacío).
- Imagen S5 (`scripts/build.sh A|B s5`, `scripts/test-s5.sh A [--tcg] | B`):
  ver `test/s5/`. En B, diez vueltas completas sin fugas tardan unos 4 s en
  total, incluida la puesta en cero de los frames reutilizados.
