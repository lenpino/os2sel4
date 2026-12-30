# Servidor de archivos `files` (S12, H7)

Servidor neutral de archivos (Spec S12; Spec H7, R1; D-140, D-254 a D-256,
D-280 a D-283, D-288, D-289), con dos volúmenes: `ram` (archivos en RAM) y
`bootfs` (el CPIO, de solo lectura, que la root task mapea también aquí por
`bootfs = true`, D-280, 1). No
incluye cabeceras de la personalidad OS/2 (A1): responde con estados neutros,
y la traducción a APIRET está en `api/errors.toml` y en el mapa (D-128).

- **One thread, one turn for each volume (Spec SR, R2; D-358; in English).** A request runs with the
  turn of its volume, on the stack of that turn, and may wait there for a block of the disk. Meanwhile
  the requests of the other volumes run (`lib/requests`, `lib/turns`). In one volume they go in order of
  arrival, and a chunk of a write or a read is done whole before the next request (D-255).
  - Without a turn: `io.query`, `xfer.drain`, `objref.add` of a new reference, and what is
    refused by an invalid path or handle.
  - `io` checks the handle on arrival and again with the turn. If the reference is of another
    process by then, it gives `INVALID_HANDLE`.
  - `rename` between two volumes looks for the source in the turn of the first and for the target in
    that of the second, with the precedence of errors of always. It is refused in the end, as before.
  - `drop_all` and `proclife.exit` are one step in each volume where the process has something, before the
    requests in line. After `FIRST_LIMIT` (4) steps in a row an ordinary request goes.
  - With the present port driver every block is complete on return, so no request waits yet.
- **Protocolos:** `io` (`read`, `write`, `seek`, `query` y `flush`),
  `objref` (`open`, `drop` y `drop_all`; desde H7 R3, `add` agrega una
  referencia a un objeto ya abierto, para `DosDupHandle` y la herencia,
  D-287; todo objeto sigue naciendo de una apertura), `xfer`, `proclife` y `files` (`hold`,
  las retenciones de D-289, solo para la personalidad). No llama a ningún
  servidor (D-256, 3).
- **Directories and enumeration (Spec H10, H10b; D-344, 3 and 4; in
  English):** paths have components (`lib/files/README.md`). `files.list`
  answers one entry of a directory from a cursor that the caller keeps.
  Its callers are the personality and
  native clients; `hold`, `release`, `exists` and `read` stay with the
  personality, and so does `list` with a hold (Spec SG, R4).
- **Apertura (D-256, D-281):** `objects` llama a `objref.open` con un handle
  ya reservado. `files` interpreta la ruta `/<volumen>/<nombre>`, la
  disposición y el modo neutros de `idl/core/objref.toml` y `cbFile`, y
  devuelve el objeto, los derechos y la acción.
- **Retenciones (D-289):** la personalidad retiene el EXE y cada DLL de un
  proceso (lectura con «deny write») entre `proc.create` y el primer hilo.
  `proclife.exit` las libera; `objref.drop_all` no.
- **Ventana (D-222):** con `window = true`. El demultiplexor generado toma
  la ventana del badge; la ranura del llamador (el TID del badge) es la
  clave de la reserva de D-255 (3). Since the maintenance before H10e, the
  reservation counts whole allocation units of the volume (the cluster of
  `disk`, 1 byte in `ram`), not bytes of data (D-255, 3, precision of 24
  December 2026; `lib/files/README.md`).
- **Límite:** `files_space` de `[limits]` en `idl/servers.toml` (D-245, 8),
  `GEN_FILES_SPACE` en el código generado.
- **Núcleo:** `lib/files/`, puro y probado en el host (`test/files/`).
- **Volcado de prueba (Spec H6b, R7):** compilado con `OS2_FILES_VOLCADO`,
  solo en la imagen `h6bk` (`test/h6bk/README.md`), al cerrarse un handle
  abierto para escritura sobre un archivo de `ram` cuyo nombre empieza con
  `VIOKBD` (la línea conserva la `\` delante del nombre),
  escribe el archivo entero en COM2 entre `files: volcado inicio
  nombre=<n> bytes=<tam>` y `files: volcado fin nombre=<n> bytes=<emitidos>`.
  Cubre el cierre por `objref.drop`, por `objref.drop_all` y por
  `proclife.exit`. Es instrumentación pura: no cambia respuestas, estados ni
  orden de procesamiento.

## ATA PIO backend (Spec H9, «H9a», R3)

- `arch/x86_64/ata_pio.c` implements the block contract of `lib/bloques`
  over the primary ATA channel: master, LBA28, IDENTIFY, READ SECTORS,
  WRITE SECTORS and FLUSH CACHE, by polling the alternate status with
  nIEN = 1 and without IRQ (D-319, D-331, 1). Commands move at most 255
  sectors.
- Each stage of a command (PREVIA, LISTO, DATOS and FIN) has a documented
  limit of status reads (D-331, 2); success, device error (ERR or DF, with
  the status and error registers) and exhausted limit are distinct results
  with their diagnostic record. The waits before the device and the command
  registers and the read discarded after every data block follow
  ATA/ATAPI-6 (7.7.3, 7.4.3, 9.5 and 9.6).
- `escribir` ends with FLUSH CACHE (D-323). If IDENTIFY announces the write
  cache, its failure is returned; if not, it is sent all the same, and an
  abort is accepted and recorded (D-331, 5).
- The logic is plain C, tested in the host over a simulated device
  (`test/ata/`); the seL4 port accesses are in `arch/x86_64/ata_puertos.c`.
- The images h9a (`test/h9a/`), h9b (`test/h9b/`), h9bn (`test/h9bn/`),
  h9c (`test/h9c/`) and h9cn (`test/h9cn/`) build it into `files`;
  production does not. The ATA
  values and their sources are in `docs/fuentes.md`, «ATA PIO». The I/O
  addresses of the primary channel are not from ATA/ATAPI-6: they were
  observed in A and B and are valid only there (D-319).

## The volume disk (Spec H9, «H9b», R3)

- `disco.c`, compiled with `OS2_FILES_DISCO` only in the images h9b, h9bn,
  h9c and h9cn, which declare the ports of the primary ATA channel in their
  `servers.toml`. Production does not change.
- At start, after `ram` and `bootfs`, `files_disco_montar` runs IDENTIFY,
  opens the partition with `blq_particion_abrir` (the only use of the raw
  device; D-331, precision of 11 December 2026) and mounts the FAT16 volume
  of the view (`lib/files/fat16.c`) as `disk`, read/write since H9c R3
  (D-334, 12; read-only before). COM2 gets `files: disco
  identify sectores=<n>` and `files: disco montado volumen=disk inicio=…
  sectores=… clusters=… raiz=… datos=…`. Any refusal leaves `files` without
  `disk`, with `files: disco sin montar motivo=<identify|mbr|fat16|
  files_montar> valor=<n>` and the record of the device when there is one;
  `ram` and `bootfs` are not affected, and `E:` then gives `NO_VOLUME`.
- Since Spec SC (R2; D-351), the PFS counts the free space of `disk` once, in the
  first request that needs it, and not in each write that takes a cluster. That
  first request keeps `files` busy for the whole reading of FAT1. Since R3 it
  also keeps copies of 32 sectors of the FATs and directories and of the last
  data sector read, so a repeated request may not use the disk. Every write is
  still on the disk before the answer (D-323).
- After every `objref.open`, `files.hold`, `files.exists` and `io.read`, and
  since H9c R3 after every `io.write` and `io.flush`, a new
  failure of the device recorded by the PFS goes to COM2 as `files: disco
  falla fallas=<n>` with its record (D-332, 3).
- With `OS2_FILES_FALLA_MARCA` (h9c only; Spec H9, «H9c», R3, item 3), two
  injections for the end-to-end checks of `DosWrite`: a view over the
  partition refuses, as the device would, the write of a sector that starts
  with the 16 bytes `H9C-FALLA-DISCO!` (`files: disco falla inyectada
  lba=<n>`), and the PFS of `disk`, wrapped, answers `NO_MEMORY` to every
  growth of `TARDE.TXT` beyond 32 768 bytes without touching the volume
  (`files: disco sin espacio inyectado tam=<n>`). `H9CR3.EXE` is the only
  program that writes that mark or that name (`test/h9c/README.md`).
- With `OS2_FILES_MEDIDA` (h9bn and h9cm only; D-324; Spec SC, section 6),
  the TSC cycles of each `objref.open` and `files.list` of a path of `/disk`
  and of each `io.read` and `io.write` of a handle of `disk` are recorded and
  written as `files: medida op=open|read|write|list ciclos=<n>` when the
  process ends (`proclife.exit`).

## Removal, rename and metadata (Spec SG, R2 to R4; D-352)

`files.remove`, `files.stat` and `io.stat` give `files_remove`, `files_stat` and
`files_stat_handle` of `lib/files`. `io.stat` needs the right `QUERY`. The
servers `console` and `pipes`, whose objects have no metadata, answer it with
`OS_NOT_SUPPORTED`, which DOSCALLS gives as 6.

`files.rename`, `files.set_stat` and `io.set_stat` (R3) give `files_rename`,
`files_set_stat` and `files_set_stat_handle`. `io.set_stat` needs the right
`WRITE`; `console` and `pipes` answer it with `OS_NOT_SUPPORTED` too.

`files.make_dir` and `files.remove_dir` (R4) give `files_make_dir` and `files_remove_dir`, for
any client. `files.hold` has two modes for a directory, `HOLD_DIRECTORY` and `HOLD_SEARCH`;
`files.release` frees a hold before the end of its process; and `files.list` with a hold
continues a search. The server refuses that form to a caller that is not the
personality, because the holds are of its processes.
