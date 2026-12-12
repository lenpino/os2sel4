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
| `fat16.h`, `fat16.c` | (H9b R2, in English) The PFS of a FAT16 volume, read-only and without a cache, over the block contract of `lib/bloques` (the view of the partition). Not mounted by `files` until R3. |

- **Volúmenes y rutas (D-283, D-288):** `files_montar` agrega un volumen con
  su PFS. Una ruta es `/<volumen>/<nombre>`, sin subdirectorios. El LFS no
  conoce letras de unidad: la fachada OS/2 traduce `C:` a `/ram/` y `D:` a
  `/bootfs/` (`lib/os2name`).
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
  necesita más espacio que el reservado y el libre, responde `IO_ERROR`
  (D-255, 5).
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
  `diag` for COM2. Nothing of the volume is kept between requests (D-332, 6),
  except the first cluster and the size of each entry that `buscar` found, so
  that `tam` needs no read. Every rule cites its row in `docs/fuentes.md`.
- **Tests.** `test/files/test_fat16.c`, over the template of
  `test/fixtures/h9/plantilla/` in RAM through `blq_particion_abrir`.
