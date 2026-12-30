# Núcleo del servidor de archivos (`lib/files/`)

Módulos puros, en C y sin seL4, del servidor `files` (Spec S12, R2; Spec
H7, R1; D-140, D-254 a D-256, D-280 a D-283, D-288 y D-289). Se prueban en
el host (`test/files/`) con ASan y UBSan, y son autónomos: no usan más
símbolos externos que `lib/objref`, el lector CPIO `roottask/cpio.c` y
`files_nombres_iguales`.

| Archivo | Contenido |
| --- | --- |
| `files.h`, `files.c` | El sistema de archivos lógico (LFS): volúmenes montados, rutas `/<volumen>/<nombre>`, objetos abiertos, compartición, retenciones, reservas de espacio y posiciones. |
| `pfs.h` | La interfaz LFS ↔ PFS (Spec SF, interfaz 2): capacidades del volumen y operaciones que copian a búferes del llamador. |
| `ram.h`, `ram.c` | El PFS del volumen `ram`: archivos en cadenas de bloques de 4 KB, de lectura y escritura. |
| `bootfs.h`, `bootfs.c` | El PFS del volumen `bootfs`: el CPIO de D-53, de solo lectura, con el mismo lector que el cargador (D-280, 2). |
| `fat16.h`, `fat16.c` | (H9b R2, in English) The PFS of a FAT16 volume, with a small read cache since Spec SC, over the block contract of `lib/bloques` (the view of the partition), read-only or read/write (H9c R2). Mounted by `files` since H9b R3, read/write since H9c R3. Since H10b, existing subdirectories along their chain, never extended (D-339, 5), with the end mark of BUG-021 across their clusters (D-339, 7). |

- **Volúmenes y rutas (D-283, D-288):** `files_montar` agrega un volumen con
  su PFS. Una ruta es `/<volumen>/<nombre>`, sin subdirectorios. El LFS no
  conoce letras de unidad: la fachada OS/2 traduce `C:` a `/ram/` y `D:` a
  `/bootfs/` (`lib/os2name`).
- **Directories (Spec H10, H10b; D-344, 3, 4 and 8; in English):** a path is
  `/<volume>/<c1>/.../<cn>`. The LFS walks the components; the PFS looks up
  one name in one directory (`buscar(dir, name)`), with `FILES_ROOT` for the
  root. A component before the last that is missing or a file gives
  `PATH_NOT_FOUND`; a directory is never opened (`ACCESS_DENIED`), and only a hold of its
  own kind holds it (Spec SG, R4, below);
  `files_existe` answers `dir = 1` for a directory, the root included. «.»
  and «..» are resolved by the OS/2 facade before the path reaches `files`.
  `files_list` enumerates one entry per call from a cursor that the caller
  keeps. With a path, `files` keeps no state of a search; the searches of
  OS/2 use a hold (below).
- **Identities (D-344, 8):** the identity a PFS gives is opaque to the LFS.
  Every `OS_OK` of `buscar` or `crear` gives one use, and the LFS returns it
  with `release` when its user ends: an open object at its last reference, a
  hold at the end of its process, a walk or a call of `files_list` when the
  call ends, failures included. `ram` and `bootfs` need no release; the FAT
  PFS counts the uses in a table of `FAT16_IDS_MAX` elements, which
  `servers/files` checks against its open objects and holds.
- **Interfaz LFS ↔ PFS (D-283):** los datos cruzan solo como copias a
  búferes del llamador, nunca como punteros a datos que el PFS guarda, para
  que pueda agregarse un pager (D-19). Cada volumen declara sus capacidades:
  solo lectura, conservación del nombre, comparación de nombres, longitud
  máxima de un nombre y tamaño máximo de un archivo.
- **Reglas de nombres (D-282):** `ram` conserva la forma escrita al crear el
  archivo y compara sin distinguir mayúsculas ASCII; abrir con otra
  combinación no cambia el nombre guardado, y un reemplazo lo conserva
  (inferido, no documentado). `bootfs` conserva el nombre del CPIO y compara
  igual que el cargador (D-149). Un nombre tiene de 1 a 255 bytes, sin `/` ni
  byte cero.
- **Apertura neutral (D-256, D-281):** `files_abrir` recibe la referencia
  (proceso y handle) que `objects` reservó y la registra con `lib/objref`.
  La disposición y el modo son los conceptos neutros de
  `idl/core/objref.toml` (`GEN_OBJREF_OPEN_*`, `GEN_OBJREF_MODE_*`); la
  fachada traduce los bits de `DosOpen`. Valida los modos antes de buscar el
  nombre (un modo sin acceso, `INVALID_ARGUMENT`; `MODE_DEVICE`,
  `NOT_SUPPORTED`), aplica la disposición y comprueba la compartición en los
  dos sentidos contra los objetos abiertos y las retenciones del archivo
  (D-254, 2). En un volumen de solo lectura, crear, reemplazar o abrir con
  escritura da `ACCESS_DENIED` (D-289, 4, provisional), después de la
  compartición. Una apertura fallida no deja objeto ni referencia.
- **Más referencias a una apertura (Spec H7, R3; D-287):** `files_agregar`
  (`objref.add`) da al objeto abierto una referencia más, para la copia de
  `DosDupHandle` o el handle que hereda un hijo, con derechos que el acceso
  del objeto admita (si no, `ACCESS_DENIED`). Todas las referencias
  comparten la posición y cuentan en la compartición como un solo objeto
  abierto (observado en ArcaOS: el hijo lee en la posición del padre y no
  puede abrir con escritura el archivo que el padre tiene con «deny
  write»). El objeto se cierra con su última referencia.
- **Retenciones (D-289):** `files_retener` registra que un proceso usa un
  archivo, con un acceso y un modo de compartir. No es un handle: no está en
  la tabla de `objref`. Se asocia al archivo dentro de su volumen, no al
  texto de la ruta. Solo `files_fin_proceso` (`proclife.exit`) la libera;
  `files_cerrar_proceso` (`objref.drop_all`) no.
- **Escritura (D-255):** con el desplazamiento 0 del trozo, reserva el
  crecimiento de la llamada en el volumen del archivo, o responde `OK` con 0
  bytes si no cabe. Cada trozo se escribe en la posición del handle y la
  avanza. La reserva se libera con el último trozo, con un nuevo
  desplazamiento 0 de la misma ranura, con `files_drenar` y con
  `files_cerrar_proceso`. Si otro escritor movió la posición y el trozo
  necesita más espacio que el reservado y el libre, responde `NO_MEMORY`
  (D-255, 5; D-334, 14, precisión del 14 de diciembre de 2026; antes,
  `IO_ERROR`).
  Since the maintenance before H10e (Spec H10; D-255, 3, and D-334, 16,
  precisions of 24 December 2026), the reservation counts the whole
  allocation units that the growth takes, not bytes of data: a growth inside
  the last unit of the file takes none, and an end that cannot be
  represented does not fit. Each PFS declares its unit in `struct files_pfs`
  (`unit`: the cluster in FAT16, 1 byte in `ram` and `bootfs`), and
  `files_montar` refuses 0. The unit and the growth are of the PFS, as OS/2
  PPC documents; the reservation is a policy of os2sel4; the rounding of the
  sizes is provisional, for FAT16 and `ram`, and lives in one function of
  `files.c` (`growth_space`). The PFS stays the authority: a reservation does
  not guarantee that `crecer` succeeds.
- **Posición:** por objeto abierto. Puede pasar el fin del archivo; una
  escritura allí rellena el hueco con ceros y lo cuenta como crecimiento.
  `files_mover` con un `whence` fuera de 0 a 2 responde `INVALID_REQUEST`,
  que `DosSetFilePtr` traduce a 1, y con una posición resultante negativa,
  `INVALID_ARGUMENT` (precisión de D-128 del 11 de noviembre de 2026).

## Error path and the FAT16 PFS (Spec H9, «H9b», R2)

Since H9b R2 this section is in English (documentation language since 11
December 2026); the rest of the file is not translated.

- **Error path of `pfs.h` (D-332, 3).** `buscar` and `leer` return an
  `os_status`. `ram` and `bootfs` answer only `OS_OK` (and `OS_NOT_FOUND` from
  `buscar`), so their behaviour is unchanged. The LFS returns any other status
  of the PFS unchanged from `files_abrir`, `files_retener`, `files_existe` and
  `files_leer`; a failed read leaves the position where it was and reports 0
  bytes.
- **Paths.** A volume that is not mounted gives `NO_VOLUME` (it was
  `NOT_FOUND`). A name longer than the `nombre_max` of the volume gives
  `NAME_RANGE` (it was `INVALID_ARGUMENT`); an empty name or one with «/» or a
  zero byte stays `INVALID_ARGUMENT`, and is checked first. A path longer than
  `FILES_RUTA_MAX` stays `INVALID_ARGUMENT`.
- **`fat16.c`.** `files_fat16_montar` reads the boot sector of the view and
  refuses the volume with one reason per rule of the BPB (`enum
  fat16_montaje`): only FAT16 by the cluster count of the Microsoft
  specification, with 512-byte sectors (D-321). The PFS reads the root
  directory only (D-318), compares 8.3 names ignoring ASCII case, answers
  `BUSY` for `EA DATA. SF` without reading it and never reads the word at
  0x14 (D-330). Each read follows the whole chain in FAT1 and checks every
  cluster number; metadata that contradict themselves give `CORRUPT`, and any
  failure of the view gives `IO_ERROR`, with the record of the device kept in
  `diag` for COM2. Between requests it keeps the free space, a few sectors
  (D-351, which replaces D-332, 6; both below) and the first cluster and the
  size of each entry that `buscar` found, so that `tam` needs no read. Every rule cites its row in `docs/fuentes.md`.
- **Tests.** `test/files/test_fat16.c`, over the template of
  `test/fixtures/h9/plantilla/` in RAM through `blq_particion_abrir`.

## Writing on the FAT16 volume (Spec H9, «H9c», R2)

- **Error path of the writing operations (D-333, 5).** `crear`, `quitar`,
  `crecer`, `truncar` and `escribir` of `pfs.h` return an `os_status`. `ram`
  answers `OS_OK`, or `OS_NO_MEMORY` where it answered «no space» before;
  `bootfs` has none of them. The LFS returns the status of the PFS
  unchanged from `files_abrir` and `files_escribir`, with 0 bytes and the
  position unchanged for a failed chunk. A failed open leaves no object
  and no reference; a file it had just created is removed with `quitar`.
- **Lack of space inside a write (D-334, 14).** When `crecer` answers
  `NO_MEMORY` although the reservation of D-255 (3) admitted the growth
  (the PFS is the authority on the allocation; since the precision of 24
  December 2026 the reservation counts whole clusters, so two writers of
  different files no longer reach this case), the first chunk answers
  `OS_OK` with 0 bytes, as D-255 (1), and a later chunk ends the call with
  `OS_NO_MEMORY`. `crecer` changes nothing in that case. Every lack of space
  in a later chunk is `OS_NO_MEMORY`, including the path of D-255 (5)
  (precision of 14 December 2026).
- **Mount modes (D-334, 12).** `files_fat16_pfs(f, modo, pfs)` gives the
  PFS read-only (`FAT16_MODO_LECTURA`: every operation that could modify the
  volume answers `ACCESS_DENIED`, and the capability says read-only) or
  read/write (`FAT16_MODO_ESCRITURA`). In R2 the files server mounted the
  disk read-only; since R3 it mounts it read/write in every image that has
  `disk` (h9b, h9bn, h9c and h9cn; `servers/files/disco.c`).
- **Names (D-334, 2 to 5).** One final dot is dropped. Two dots, an empty
  main part, a first byte 0x20 or an illegal byte give `INVALID_NAME`
  (123), before the length; a part longer than 8.3 gives `NAME_RANGE`
  (206): `nombre_max` is now the 255 bytes of the LFS, so the PFS decides.
  A name that is a directory gives `ACCESS_DENIED` (5). New names are
  stored in ASCII upper case.
- **Writing (D-333; D-334).** A request that allocates clusters writes
  data, then FAT1, then the other FATs, then the directory entry; a release
  (`truncar`, `quitar`) writes the directory entry first, then FAT1, then
  the other FATs (D-334, 15). A failure may leave lost clusters, never an
  entry whose chain reaches a free cluster. Every write is one sector
  through the durable `escribir` of the view (D-323). The whole chain is checked in
  every FAT copy before anything is written (`CORRUPT` otherwise, D-334,
  13); for writing, a chain must have exactly the clusters its size needs.
  Allocation is first fit. Every region that no write covered, and the rest
  of every written sector after the size, is written as zeros. New entries:
  upper-case name, attribute 0x20, the date of D-325 in the write fields,
  0 elsewhere. `EA DATA. SF` and word 0x14 are never written; a file whose
  word 0x14 is not 0 is not replaced (`ACCESS_DENIED`). A full root gives
  `DIRECTORY_FULL` (82); a full subdirectory grows (Spec SG, R4). A failure of the view stops the request where it
  happened; nothing is undone (D-323).
- **Tests.** `test/files/test_fat16_escritura.c`, with the host checker of
  `test/comprobador/` on every resulting volume. The rows are «H9c R2: …» of
  `docs/fuentes.md`.

## Free space kept by the FAT16 PFS (Spec SC, R2; D-351, 1 and 2)

- **What is kept.** The number of free clusters of FAT1 and a *hint*, a cluster
  below which FAT1 has none free. `libre` answers from the count, and the search
  of `crecer` starts at the hint.
- **When it is known.** Neither is known after the mount. The first request that
  needs them reads FAT1 once (251 sectors in the H9 template); a failed
  read there is returned (BUG-022) and both stay unknown. A request that changes
  FAT1 makes them unknown before its first write there, and known again only if
  all of it succeeds.
- **What does not change.** The allocation is still first fit from the start of
  the FAT (D-333, 2), and the bytes written and their order are the same. A
  read-only mount still answers 0 and reads nothing.
- **A change made behind a mounted PFS is not seen** (D-351, 4): a test that
  changes the disk does it before the mount.
- **Tests.** `test_fat16_state.c` compares the count and the hint with a full
  reading of FAT1 after every request, with failures at every write and in the
  scan; `test_fat16_same_writes.c` compares the writes, the image and the
  answers with those of the PFS before this spec; `test_fat16_sectors.c` counts
  the sectors of each request.

## Read cache of the FAT16 PFS (Spec SC, R3; D-351, 3 to 5)

- **What is kept.** Copies of the last 32 sectors used of the FATs and of the
  directories (`FAT16_CACHE_SECTORS`), the least recently used going out first,
  and of the last data sector that `leer` read. It takes about 17 KB of `files`,
  only in the images that build `fat16.c`.
- **One path.** After the mount, every read goes through `leer_sector` and every
  write through `escribir_sector`. The caller of a read says what it reads: a
  FAT or a directory, data for `leer`, or a sector that is not to be kept (the
  scan of FAT1, and the data that a write completes).
- **Writes.** The disk comes first, by the durable `escribir` (D-323); only after
  `BLQ_OK` does the copy take the new bytes. No byte waits in memory.
- **Failures.** A failed write forgets every copy, because what the disk holds is
  in doubt. A failed read adds none.
  If it was the write of a directory entry, the copy of its size, first cluster and
  attributes is in doubt too, and is read again before its next use (I-17).
- **What it costs.** A read failure, or damage of the disk, under a sector that
  has a copy is not seen until that sector is read again. A chain that needs
  more than 32 sectors of the two FATs gets no benefit when it is written; the
  result is still right.
- **Tests that change the disk behind a mounted PFS** empty the cache first
  (`forget_copies`).
- **Tests.** `test_fat16_state.c` compares every copy with the disk after every
  request, and covers the failures, the capacity and a chain longer than the
  cache.

## Removal, rename and metadata (Spec SG, R2 to R4; D-352)

- **`files_remove`** removes a file by its path. A read-only file, a directory,
  a file of a read-only volume, and an entry that FAT16 cannot remove whole
  (extended attributes or a long name) give `OS_ACCESS_DENIED`. Nothing is
  written before every check has passed.
- **A file in use.** `MODE_DENY_REMOVE` of an open or a hold says that its user
  needs the file to stay; the removal then gives `OS_BUSY`. The flag is asked
  by the personality, and is no part of the sharing of the opens. Without it
  the PFS decides with its capability `remove_in_use`, which is 0 in the
  volumes of today: their identity is the place of the entry, which a new file
  could take. A search is a user of neither kind.
- **Read-only files.** `files_abrir` refuses with `OS_ACCESS_DENIED` an open
  that writes, replaces or truncates one.
- **A replacement needs write access** (I-16). With read access only, an
  existing file gives `OS_ACCESS_DENIED` and is not changed, as in ArcaOS.
- **A replacement can have a condition** (D-352, 12). `refuse_attrs` of the open is a set
  of attributes: an existing file that has one of them is not replaced
  (`OS_ACCESS_DENIED`), and keeps its data and metadata. The caller chooses the set, and
  `files` gives it no meaning. The check and the replacement are one request of a server
  with one loop, on the attributes that the lookup just read.
- **Metadata.** `struct files_stat` has the neutral attributes, two 64-bit
  sizes, and three times in nanoseconds since 1970 of the civil time of the
  volume, without a time zone. `valid` says which times exist: 0 is a time like
  any other. The FAT16 PFS converts the fields of the entry; a field with an
  impossible date is not valid. `ram` and `bootfs` keep no times.
- **`files_rename`** (R3) gives a file another name in its own directory. It
  checks everything first, and then writes once: the 11 bytes of the name in
  the entry. The file keeps its place, and with it its identity, so it can be
  renamed while it is open, unless a user asked for `MODE_DENY_REMOVE`. An
  existing name is never replaced. An entry with extended attributes or a long
  name is refused, as in a removal. Another directory gives `OS_NOT_SUPPORTED` (R3b).
- **`files_set_stat` and `files_set_stat_handle`** (R3) change the attributes
  and the times that a mask names, in one write of the entry. By path, the
  caller is a user of the file for the time of the request, with the access and
  the sharing that it asks for. By handle, it needs the right `WRITE`. The
  directory bit never changes. A time out of 1980 to 2107 is refused in FAT16.
- **ARCHIVE** (R3). The first change of the data of a file sets it. A growth or
  a truncation writes the entry anyway; a write inside the size adds one write,
  before the data, only if the attribute was clear.
- **Order of the writes of a removal in FAT16.** First the entry, marked as free; then
  its chain, as in a truncation. A failure leaves lost clusters, which the host
  checker reports, and never an entry whose clusters are free.
- Host tests: `test/files/test_remove.c` and `test_change.c`, with a fault in
  every access to the disk: a write that is lost, a write that is done and
  gives an error, and a read that fails.

### Directories (R4)

- **`files_make_dir`** makes an empty directory; `ram` has none and gives
  `OS_NOT_SUPPORTED`. In FAT16 the order is: a cluster with zeros, `.` and `..`; FAT1;
  FAT2; and the entry, last. A failure can leave a lost cluster, but never an entry
  without its directory. The free clusters that the request needs are counted
  first (`OS_NO_MEMORY`).
- **`files_remove_dir`** removes an empty one, with the order of a file. An entry of any
  kind gives `OS_NOT_EMPTY`; one that no enumeration shows, of a long name or a volume
  label, `OS_ACCESS_DENIED`. The read-only attribute does not refuse it, as in ArcaOS.
- **Rename.** One write, as a file. A target below the directory itself gives
  `OS_INVALID_REQUEST`; another directory, `OS_NOT_SUPPORTED`.
- **A full subdirectory grows** by one cluster of zeros, when a file or a directory is
  made in it, up to 65 536 entries.
- **Reservations.** The cluster of a new directory, and the one of a directory that grows,
  never take the space that a write in progress has reserved (D-255, 3), nor the one of the
  file that is made: `OS_NO_MEMORY`, with nothing written. The LFS passes to `crear` and
  `make_dir` how many bytes must stay free, and the PFS, which knows what it takes, compares.
- **Two kinds of hold.** `HOLD_DIRECTORY` protects a directory: its removal, and the
  rename of it or of a directory above it, give `OS_BUSY` to every client.
  `HOLD_SEARCH` protects nothing. It follows its directory through a rename, and the
  removal ends it in the same request: `files` deletes its identity, and from then on it
  lists nothing. So it never reaches a new directory with the same name, entry or
  cluster. `files_release` frees one of either kind, and its number is not valid again.
- **What is above a directory in use.** For the rename of a directory, `files` follows the
  parents of each protected user of the volume to the root (`parent` of the PFS). The
  walk has as many steps as a path can have, so a damaged volume ends it with
  `OS_CORRUPT`.
- **Capacity.** `FILES_MAX_DIR_HOLDS` is 193: 16 processes, each with a current directory
  in 4 volumes and 8 searches, and one more for a change of directory. They have their own
  part of the table, so files and directories do not take the place of each other.
- Host tests: `test/files/test_dirs.c`, with the same faults in every access.

## Requests that wait (Spec SR, R2; D-358)

A PFS may wait for a block, and meanwhile the requests of the other volumes run. The LFS keeps no
thread and no line: `servers/files` runs each request with the turn of its volume. Here there is what
that needs.

- **The volume of a request**, from the tables only: `files_volume_of_path`, `_handle`, `_index` and
  `_hold`. They call no PFS.
- **Nothing is chosen before a wait and marked after it.** An open takes its object with `reserved`
  before it calls the PFS. Nobody sees that object until the open ends, and a failure frees it.
- **The parts of an operation on several volumes**, one for each volume: `files_rename_source` and
  `files_rename_target`; `files_close_process_in` and `files_end_process_in`, for the volumes of
  `files_volumes_of_process`; and `files_free_ended` for the searches that are in none.
  `files_rename`, `files_cerrar_proceso` and `files_fin_proceso` are made of them.

What the others may change while a request waits is in the report of R2,
`docs/investigacion/sr/2026-12-30-sr-r2/`.
