# H9 R1: consultas al corpus del punto 4

Búsqueda de documentación primaria de la estructura en disco de FAT, HPFS,
JFS y LVM. Sigue la guía E7 y su receta `search-negative-result`.

## Alcance y método

- MCP `os2-library` 1.5.0. Generación del índice:
  `sha256:dc664a73dded6e9d307a039fe4534e5991fb8add75117f62c2b2b269969984b1`.
  Fecha: 9 de diciembre de 2026. El corpus tiene 1356 documentos y 116 834
  fragmentos; 10 documentos esperan OCR.
- Planes E7, los dos con `--mcp`, que alcanzó el MCP:
  - `--task-type binary_format`: solo la ruta por omisión `loader.lx-ne`;
  - `--task-type document_research --subsystem filesystem`: solo la ruta
    por omisión `api.doscalls`, con la receta `search-negative-result`.
  - En los dos casos, E7 dice «thematic coverage is not established».
- Hallazgos de E7 (`findings list`) para los componentes `filesystem`,
  `fat`, `hpfs`, `jfs`, `lvm` y `disk`: ninguno.
- **Paginación:** el servidor devolvió un resultado por consulta, aun con
  `limit` mayor, e indicó `next_offset` cuando había más. Solo leí la
  primera página de cada consulta. Las búsquedas `substring` recorrieron 50
  000 fragmentos sin completar el corpus (`complete: false`), salvo cuando
  se filtraron por archivo.
- **Controles positivos** en el mismo alcance: `BIOSPARAMETERBLOCK`, `FDATE`
  y `FTIME` se encuentran (`cp2.inf`). La búsqueda funciona para la
  interfaz de OS/2 con los sistemas de archivos.
- Un resultado vacío significa «no localizado con esta consulta en la
  primera página», no «no existe».
- El texto de todas las fuentes está marcado «sin verificar» en el corpus.

## Documentos encontrados con estructura en disco

**`OS2DOC/filesys/FILESYS.HTM`, *OS/2 Filesystem Debuging notes***
(SHA-256 `0f45979b…`; copia idéntica en `FILESYS2.HTM`).

- **Procedencia:** el pie dice «OS/2 Service IBM Internal home page». El
  encabezado dice que viene del «Filesystem Script» de Skip Nizinski y
  remite al Redbook SG24-4640. En el corpus figura con origen desconocido y
  procedencia sin revisar.
- **Qué cubre de FAT (sección «FAT», bloques 28 a 55):**
  - las cinco áreas: sector de arranque en LSN 0, FAT1, FAT2, directorio
    raíz y área de datos;
  - los datos del encabezado del sector de arranque: número de FAT,
    sectores reservados, sectores por FAT, máximo de entradas del
    directorio raíz y sectores por clúster;
  - la fórmula del comienzo del directorio raíz;
  - la entrada de directorio de 0x20 bytes, con el nombre en 0, la
    extensión en 8, el primer clúster en 0x1A y el tamaño en 0x1C;
  - entradas de FAT de 12 o 16 bits. 0000 es libre, FFF7 es un clúster
    dañado y FFF8 a FFFF marcan el último clúster; las entradas 0 y 1 están
    reservadas.
- **Lo que falta para FAT:**
  - los desplazamientos de los campos del BPB dentro del sector de arranque;
  - los atributos, la hora y la fecha dentro de la entrada de directorio;
  - cómo se empaquetan las entradas de 12 bits;
  - el límite entre FAT12 y FAT16;
  - la firma del sector de arranque.

  El documento remite a la *DOS Technical Reference* para más detalles, y
  esa referencia no está en el corpus.
- **Qué cubre de HPFS (bloques 61 a 80):**
  - los nombres de las estructuras: Super Block, Spare Block, Root Fnode,
    Root Dirblk y la tabla de hotfix;
  - los LSN de 32 bits del controlador en memoria y los búferes de 2 KiB.

  No da posiciones ni campos. Remite a *OS/2 V2.0 Design Workbook: Volume
  10* y a *Installable File Systems for OS/2*, que no están en el corpus.

**`OS2DOC/filesys/fshpfs.prs`, presentación «HPFS Internals»**
(SHA-256 `e7b69df2…`). El índice no la extrajo (estado `no_passages`,
formato no soportado). Solo leí sus cadenas imprimibles: el título «HPFS
Internals», «CONFIG.SYS Syntax» y «Undocumented CONFIG.SYS». **No sé** si
trae la estructura en disco.

## Consultas

| Consulta (modo, filtro) | Resultado de la primera página | Localizador |
| --- | --- | --- |
| Títulos «HPFS», «JFS», «LVM», «FAT», «Installable», «IFS», «filesys» | *PD/PSI For HPFS386*; `FATTRS` (no aplica); *OS/2 Filesystem Debuging notes* y `fsfat.txt` (notas de cambios de FAT); ninguno para JFS, LVM, Installable ni IFS | `OS2DOC/HPFS386.HTM`; `OS2DOC/filesys/` |
| `BIOS Parameter Block` (words) | Glosario: el BPB se usa en la E/S de disco de bajo nivel | `OS2DOC/os2toolkit45/book/sg244640.inf`, `toc:3265` |
| `BIOSPARAMETERBLOCK` (literal) | Campos de la estructura, por ejemplo `bMedia` | `OS2DOC/cp/cp2.inf`, `toc:17` y siguientes |
| `BPB` (literal) | `DSK_GETDEVICEPARAMS` (63h): el BPB del dispositivo | `cp2.inf`, `toc:1998` |
| `File Allocation Table` (words) | FAT es el sistema de archivos por omisión de OS/2 | `sg244640.inf`, `toc:3267` |
| `directory entry starting cluster` (words) | Campos `sfdFAT_*` de la SFT del núcleo (memoria, no disco) | `sg244640.inf`, `toc:3212` |
| `root directory sectors` (words) | Fórmula del comienzo del directorio raíz | `OS2DOC/filesys/FILESYS.HTM`, bloque 34 |
| `directory entry` (words, `FILESYS.HTM`) | Tamaño de la entrada de directorio: 0x20 | `FILESYS.HTM`, bloque 36 |
| `DOS Technical Reference` (words) | Solo la remisión desde `FILESYS.HTM` | `FILESYS.HTM`, bloque 48 |
| `FAT16` (literal) | Un comentario de osFree (tercero, no aplica) | `osfree/OF-017_roadmap.html`, bloque 106 |
| `FAT12 FAT16 cluster`, `FAT boot sector cluster directory entry` (words) | Ninguno | — |
| `FAT file system` (words, `os2powerpc`) | Reglas de nombres en FAT | `os2powerpc/APIREF.INF`, `toc:1021` |
| `EA DATA. SF` (words) | Libro de terceros sobre el archivo de EA en FAT (calidad dudosa) | `OS2DOC/The Art of OS2 Warp Programming.pdf`, física 35 |
| `FDATE`, `_FDATE`, `FDATE Data Structure` | `day:5`, `month:4`, `year:7` (años desde 1980), «for directory entry» | `cp2.inf`, `toc:202`; `bsedos.h`, líneas 901 a 996 |
| `FTIME Data Structure` (words) | `twosecs:5`, `minutes:6`, `hours:5` | `cp2.inf`, `toc:367` |
| `HPFS superblock fnode` (words) | Ninguno | — |
| `SuperBlock`, `FNODE` (substring) | Nombres de estructuras en el PD/PSI de HPFS386, sin formato | `OS2DOC/HPFS386.HTM`, bloques 140 y 239 |
| `Spare Block` (words) | Menú de HPUTIL (Super Block, Spare Block, Root Fnode, Root Dirblk) | `FILESYS.HTM`, bloque 76 |
| `HPFS` (words, `FILESYS.HTM`) | UHPFS.DLL tiene FORMAT y CHKDSK de HPFS | `FILESYS.HTM`, bloque 61 |
| `LSN 16` (words, `HPFS386.HTM`) | Ninguno | — |
| `CHKDSK` (literal) | Mensajes de `CHKDSK` de HPFS | `sg244640.inf`, `toc:3233` |
| `Journaled File System` (words) | Glosario del Redbook | `OS2DOC/SG245135.PDF`, física 297 |
| `FORMAT /FS:JFS` (words) | `format d: /fs:jfs /l` en la migración de HPFS a JFS | `SG245135.PDF`, p. impresa 244 (física 268) y física 269 |
| `aggregate inode fileset` (words) | Ninguno | — |
| `inode` (literal) | `va_serialno` de la interfaz del PFS de PPC (no es JFS) | `os2powerpc/PHYFSREF.INF`, `toc:927` |
| `JFS` (literal) | Referencia de osFree (tercero) | `OS2DOC/os2_api_research_english.html`, sección 398 |
| `Drive Letter Assignment` (words) | Letras permanentes por volumen con LVM | `SG245135.PDF`, p. impresa 28 (física 52), y física 271 |
| `Logical Volume Manager` (words) | Basic Volume Manager de OS/2 PPC | `os2powerpc/os2ppc_first_look.pdf`, física 69 |
| `Bad Block Relocation` (words) | IOCtl de LVM para habilitar, deshabilitar y consultar la reubicación (interfaz, no formato) | `OS2DOC/cp/addendum.inf`, `toc:76` |
| `Master Boot Record` (words) | El cargador de arranque al comienzo de una partición de arranque (PPC) | `os2powerpc/PHYFSREF.INF`, `toc:726` |
| `partition table` (words) | Un resultado de la API gráfica (no aplica) | `os2_api_research_english.html`, sección 1398 |

## Consultas del cierre, con la imagen de ArcaOS

Hechas el 9 de diciembre de 2026 con el mismo MCP y la misma generación del
índice, para interpretar lo observado en la imagen (informe, sección 6.4).

| Consulta (modo, filtro) | Resultado de la primera página | Localizador |
| --- | --- | --- |
| `BIOSPARAMETERBLOCK usBytesPerSector bSectorsPerCluster` (words) | La estructura completa, con el orden y el tipo de cada campo, de `usBytesPerSector` a `fsDeviceAttr` (texto completo, sin truncar) | `OS2DOC/cp/cp2.inf`, `toc:10` |
| `.LONGNAME` (words) | «The .LONGNAME Standard Extended Attribute»: quien escribe un nombre largo en un sistema de archivos que no los admite genera un nombre corto y guarda el largo en `.LONGNAME` (texto completo) | `cp2.inf`, `toc:881` |
| `EAT_ASCII` (literal) | Un ejemplo de atributos de tipos de archivo; no da el valor numérico | `cp2.inf`, `toc:872` |
| `EA DATA SF extended attributes FAT file` (words) | Solo el libro de terceros ya registrado (calidad dudosa) | `OS2DOC/The Art of OS2 Warp Programming.pdf`, física 35 |
| `FILE_ARCHIVED` (literal, `cp2.inf`) | Un ejemplo de `DosOpen`; no da los valores de los atributos | `cp2.inf`, `toc:958` |

- Corrección: la estructura `BIOSPARAMETERBLOCK` está en `toc:10`;
  `toc:17` y los siguientes son las descripciones de sus campos.
- **Negativos de esta ronda:** no localicé el formato de `EA DATA. SF` en
  documentación de IBM, ni el valor numérico de `EAT_ASCII`, ni los valores
  de los bits de atributo, en la primera página de estas consultas.

## Conclusión acotada

- **FAT:** en el corpus hay una descripción parcial de la estructura en
  disco, en un documento interno de servicio de IBM
  (`OS2DOC/filesys/FILESYS.HTM`). No alcanza para implementar FAT sin otra
  fuente. La interfaz (BPB, FDATE, FTIME y nombres) está en documentación
  de IBM con procedencia sin revisar.
- **HPFS:** solo hay nombres de estructuras, y una presentación de IBM que
  no se extrajo y cuyo contenido no sé.
- **JFS:** no localicé la estructura en disco; solo hay documentación de
  uso.
- **LVM:** no localicé el formato de los sectores de LVM; hay
  documentación de uso y los IOCtl de reubicación de bloques.
- **MBR:** en mi búsqueda no localicé el formato de la tabla de
  particiones. Ese negativo era incorrecto; la corrección es del
  arquitecto. `os2powerpc/SG244592.PDF` (*IBM PC & ThinkPad Power Series*,
  mismo documento que `os2powerpc/IBM_PC_&_ThinkPad_Power_Series.pdf`),
  sección 3.8.4 «Boot Record», p. impresa 115, física 137, describe el
  registro de arranque de PC: 446 bytes de código, una tabla de particiones
  de cuatro entradas que suman 64 bytes y dos bytes de firma. Calidad del
  texto: «unverified»; origen `ibm_official`, rol `primary`.
  - **[DESC]** Los campos de cada entrada están en la figura 36 (p. impresa
    116, física 138), que no se extrajo como texto. No sé qué dice.
- Pendiente de revisión: la primera página de cada consulta; la
  presentación `fshpfs.prs`; y las obras que citan los documentos y que no
  están en el corpus (*DOS Technical Reference*, *OS/2 V2.0 Design
  Workbook: Volume 10*, *Installable File Systems for OS/2*).
