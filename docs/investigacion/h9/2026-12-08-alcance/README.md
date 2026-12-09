# H9 — Propuesta de alcance: almacenamiento persistente

- Fecha: 8 de diciembre de 2026. Autor: arquitecto (chat de diseño).
- Estado: **cerrada** el 9 de diciembre de 2026. Q1 a Q8 aprobadas con
  precisiones: D-318 a D-325 y la Spec `docs/specs/H9.md`. Donde esta
  propuesta difiere de lo aprobado, rige lo aprobado.
- Repositorio: `3450821` (H8 cerrada).

## 1. Contexto consultado

- **Mecanismo de conocimiento** (T0, publicación `d70ff1d`, con el rodeo
  de I-3): D-140, D-255, D-256, D-19 y S12 `extracted_uninterpreted`, sin
  relaciones; D-283 y SF fuera del piloto. Se consultaron los originales.
  Paquete: `out/contexto-h9-2026-12-08/`.
- **Originales:** `docs/specs/SF.md` (secciones 1 a 6), D-19, D-116,
  D-140, D-254 a D-256, D-280 a D-283, D-289; `lib/files/README.md`,
  `lib/files/pfs.h`, `servers/files/README.md`, `api/doscalls.toml`,
  `scripts/fusion/os2sel4.vmx.in`, `scripts/run-qemu.sh`.
- **OS/2 PPC:** *Physical File System Programming Guide and Reference*
  (`os2powerpc/PHYFSREF.INF`, IBM, diciembre de 1994; procedencia sin
  revisar en el corpus, texto sin verificar). Leído completo desde el índice
  del corpus. Nodos citados: `toc:14` a `toc:23` (marco, LIBFS, interfaces
  del PFS, VFS++), `toc:255` a `toc:403` (operaciones VFS++ y de VFS),
  `toc:405` a `toc:417` (pager), `toc:463` a `toc:524` (E/S del PFS, DMU,
  `dmu_doIO`), `toc:527` a `toc:640` (biblioteca del PFS, Unicode),
  `toc:724` a `toc:758` (PFS de arranque, Hardware Resource Manager,
  Volume Manager, inicialización de File Services).

## 2. Lo que establece el documento de IBM

```
 Cliente (personalidad + LIBFS, FS_*) ── mensaje ──► File Services server (una tarea)
                                                     ├─ LFS: intérprete, rutas, pool de vnodes
                                                     ├─ PFS (VFS++): vnodeops + vfsops
                                                     └─ Pager: memory objects, EMMI, DMU
                                                              │ pfs_memobj_doIO (propio) o
                                                              │ DMU: pfs_backobj_getlayout + pfs_obj_convert
                                                              ▼
                                                     controlador de dispositivo (puerto, CDDI) ── disco
 Arranque: Hardware Resource Manager → Volume Manager (particiones) → File Services monta volúmenes
```

1. LFS, pager y PFS forman una sola tarea (`toc:14`). os2sel4 ya lo sigue
   (D-283).
2. El PFS implementa `vnodeops` (`toc:19`): crear, borrar, renombrar,
   buscar, directorios (`mkdir`, `rmdir`, `readdir`, `finddir`), atributos
   (`getattr`, `setattr`), datos (`rdwr`, `fsync`, `ftrunc`, `grow`,
   `lockctl`) y atributos de usuario (EA). También `vfsops` (`toc:955`):
   `mount`, `unmount`, `root`, `getvolstat`, `sync`, `vget`, `cntl`,
   `setlabel`. Los nombres llegan en Unicode (`toc:640`).
3. El PFS no habla con el hardware: el pager hace la E/S de página y el DMU
   la del dispositivo, con un arreglo de bloques (`layout`) por petición
   síncrona a un puerto de dispositivo (`toc:463` a `toc:465`, `toc:524`).
   VFS+ quita `vn_strategy`, `vn_bmap`, `vn_bread` y `vn_brelse` (`toc:21`).
4. Los volúmenes los descubre el Volume Manager leyendo las particiones;
   File Services monta y la personalidad asigna las letras (`toc:732`,
   `toc:734`). El arranque desde un PFS usa un mini PFS en el cargador
   (`toc:724`, `toc:757`).

## 3. Lo que existe en os2sel4 y lo que falta

| Responsabilidad (PPC) | os2sel4 hoy | Falta para persistencia |
| --- | --- | --- |
| Tarea única LFS + PFS | `servers/files` con `lib/files` (LFS) y `pfs.h` | — |
| Interfaz LFS ↔ PFS con copias (sin punteros residentes) | `pfs.h`: buscar, crear, quitar, tam, leer, escribir, crecer, truncar, libre (D-283) | `fsync`/`sync`, montaje y desmontaje, atributos; directorios y EA más adelante |
| Volúmenes y montaje | Tabla fija: `ram` y `bootfs`; `C:` → `/ram`, `D:` → `/bootfs` en `lib/os2name` | Volumen de disco, descubrimiento (partición) y letra |
| Directorios | No hay subdirectorios; nombres de 1 a 255 bytes en una raíz | Solo raíz en el primer incremento |
| Pager y caché | No hay; D-19 reserva el protocolo; el cargador lee el CPIO (D-149) | No hace falta para persistir con copias |
| Dispositivo de bloques | No hay controlador ni contrato; Fusion tiene IDE (`ide1:0`, CD); QEMU arranca con `-kernel` sin disco | Contrato de bloques y un primer controlador |
| Sincronía | `files` síncrono (D-255, 4); `objects` espera a `files` al abrir (D-256, 5) | Medir la latencia de disco en el bucle; decisión A5 de SF |
| API OS/2 | `DosOpen`, `DosRead`, `DosWrite`, `DosSetFilePtr`, `DosClose`, `DosResetBuffer`, `DosQueryHType` | Para persistir no hace falta API nueva; `DosResetBuffer` pasa a sincronizar |
| Hora de los archivos | No hay reloj de pared ni `DosGetDateTime` | Valor fijo documentado o leer el RTC |

## 4. Dependencias

- **Necesarias:** contrato de bloques y un controlador; volumen de disco
  con montaje al arrancar; un PFS con formato en disco; `fsync` en la
  interfaz LFS ↔ PFS; imágenes de disco en A y B.
- **Decisiones vigentes que tocan:** D-255 (4) y D-256 (5): un `files`
  síncrono con E/S de disco alarga la espera de `objects`. SF A5 dejó esto
  para «el primer PFS con E/S». D-283: copias a búferes, sin pager.
  D-282: reglas de nombres por volumen. D-116: nombres UTF-8 neutros.
- **No necesarias para el primer incremento:** pager (D-19), cargador como
  cliente de `files` (SF A4), arranque desde disco, EA, subdirectorios,
  `DosFindFirst`.
- **D-106:** no se encontró una dependencia concreta. La única relación es
  futura: una llamada bloqueada en disco que reciba una señal debe dar
  `ERROR_INTERRUPT`, y eso solo importa cuando exista la entrega de señales.
  D-106 se mantiene como siguiente prioridad funcional.

## 5. Incremento mínimo propuesto

Escribir un archivo en un volumen de disco, reiniciar la máquina y leerlo,
con las API de archivos que ya existen, y que un sistema OS/2 real
reconozca el contenido del disco.

```
 h9.exe ─ DosOpen/DosWrite/DosResetBuffer/DosRead (sin API nueva)
   │
 objects ─► files: LFS ── volumen /disk ── PFS de disco ── caché de bloques mínima
                                                        │ contrato de bloques (lib, neutral)
                                                        ▼
                                              backend de disco (arch/x86_64) ── IRQ / puertos
```

Etapas, cada una con su detención:

| Etapa | Contenido | Validación |
| --- | --- | --- |
| R1 evidencia | Controlador posible en A y B (sonda como la de H8 R1); imagen de disco en QEMU y en Fusion; acceso de ArcaOS a la misma imagen; formato candidato con documentación primaria | Revisión |
| H9a bloques | Contrato de bloques neutral y backend; volumen crudo; sectores escritos que sobreviven a un reinicio | Lectura de la imagen desde el host |
| H9b PFS lectura | PFS de disco de solo lectura; montar una imagen creada por ArcaOS y leer sus archivos | Contenido igual al de ArcaOS |
| H9c PFS escritura | Crear, escribir, truncar y `fsync`; persistencia entre arranques | `CHKDSK` de ArcaOS sobre la imagen escrita por os2sel4 |

La validación en tres pasos sigue el método de H8: primero el dispositivo,
después la lectura contra un oráculo externo y al final la escritura.

## 6. Preguntas para decidir antes de la spec

| Id | Pregunta | Opciones (recomendación primero) |
| --- | --- | --- |
| Q1 | Primer controlador | (a) ATA PIO por los puertos heredados (QEMU IDE y el IDE de Fusion; sin DMA ni PCI), detrás de un contrato neutral; (b) AHCI (A, B y probablemente C; DMA y PCI); (c) virtio-blk (solo A). C con UEFI suele no tener IDE heredado: AHCI queda para C. |
| Q2 | Dónde vive el controlador | (a) Backend dentro de `files`, como `console` con VGA y PS/2 (D-307), con contrato en forma de petición de bloques; reevaluar con DMA; (b) servidor de bloques propio, como el controlador separado de PPC (`toc:465`). |
| Q3 | Formato del primer PFS | No se decide aquí. R1 lo evalúa con criterios: fidelidad OS/2, oráculo externo (ArcaOS lee y comprueba la imagen), documentación primaria disponible, tamaño del trabajo y uso posterior en C. Candidatos: FAT, HPFS, JFS y un formato propio. Evaluación preliminar: FAT es el más pequeño con oráculo externo; JFS e HPFS tienen más fidelidad con ArcaOS actual pero más trabajo; un formato propio no tiene oráculo. |
| Q4 | Partición | (a) MBR con una partición primaria, como un disco de OS/2 que ArcaOS reconoce; (b) volumen sin tabla de particiones. |
| Q5 | Letra de unidad | (a) Letra nueva para `/disk` (por ejemplo `E:`), sin cambiar `C:` ni `D:` ni las imágenes de CI; (b) `C:` pasa al disco. |
| Q6 | Durabilidad | (a) Escritura inmediata de datos y metadatos al terminar cada petición; `DosResetBuffer` y el cierre no esperan nada más; caché solo de lectura; (b) caché con escritura diferida y `fsync`. Se mide antes de optimizar. |
| Q7 | Sincronía de `files` (SF A5) | (a) Síncrono, midiendo la ocupación del bucle y la espera de `objects`; el disparador para cambiar es una medición; (b) respuestas diferidas desde el inicio. |
| Q8 | Hora de los archivos | (a) Valor fijo documentado como desviación; (b) leer el RTC en `time` (amplía el alcance). |

## 7. Fuera de alcance

Pager y archivos mapeados; ejecutar programas desde el disco; arrancar
desde el disco; subdirectorios, `DosFindFirst`, `DosDelete`, `DosMove` y
EA; varios discos; AHCI, NVMe y USB; configuración C; utilidades
(`CHKDSK`, `FORMAT`) propias; Unicode en disco más allá de lo que pida el
formato elegido.

## 8. Incertidumbres

| Id | Tema | Cierre |
| --- | --- | --- |
| V1 | Fusion acepta un segundo disco IDE con imagen cruda reutilizable entre corridas | R1 |
| V2 | ArcaOS en VirtualBox puede montar la misma imagen | R1 |
| V3 | Documentación primaria del formato elegido en el corpus | R1 |
| V4 | Latencia por sector de ATA PIO en A y B | R1 y H9a |
| V5 | Texto de `PHYFSREF.INF` sin verificar; procedencia sin revisar | Cotejo si una cita sostiene una decisión |
