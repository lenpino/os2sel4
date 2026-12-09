# H9 — R1: evidencia

Estado: **los ocho puntos están completos, para revisión antes de H9a.**
Los puntos 3 y 5 se completaron con la imagen que volvió de ArcaOS y con el
registro del promotor (`arcaos/registro-promotor.md`). Las decisiones que
quedan abiertas son del promotor: el formato (D-321, sección 6.3), su
procedencia (D-04, sección 7), el tratamiento de la pista 0 (D-322, sección
8.4) y el estado del volumen al comprobarlo en H9c (sección 13).

**Resumen.** El IDE del canal primario funciona en A (QEMU) y en B
(Fusion) con la configuración del proyecto, así que D-319 se cumple. En las
dos configuraciones, la IRQ 14 se atribuye al pin de la MADT con los pasos
de D-326. Cada sector cuesta entre 1,2 ms y 1,4 ms, casi todo en la
transferencia por el puerto de datos. ArcaOS creó en la imagen un MBR con
una partición primaria, un sector de LVM al final de la pista 0 y, con
`FORMAT /FS:FAT`, un volumen FAT16; `FORMAT` también creó HPFS y JFS sobre
el mismo volumen compatible. Para la estructura en disco, el corpus solo
tiene una descripción parcial de FAT; no hay nada de HPFS, JFS, LVM ni MBR.

- Fecha: 9 de diciembre de 2026. Spec: `docs/specs/H9.md`, ronda R1.
  Decisiones: D-318 a D-326.
- Commit de la sonda y de las corridas: `cddf067`.
- Rótulos: **[OBS]** es lo observado, con la ruta de la evidencia; **[INF]**
  es lo que infiero; **[DESC]** es lo que no sé.
- Línea de base: antes de la primera corrida de `ci.sh` guardé en
  `out/baseline-H9-R1/` las 83 salidas de la corrida `ci.sh --run` del
  mantenimiento posterior a H8 (sobre `23e5f82`).

## 1. Qué se construyó

| Archivo | Contenido |
| --- | --- |
| `test/h9/` | Imagen de sonda `h9` (A y B). La root task es `arch/x86_64/sonda.c`, sin servidores. Todo su registro va por COM2. No está en las listas de `ci.sh`. |
| `scripts/run-qemu.sh` | Opción `--disco ARCHIVO`, solo con `--imagen`: agrega `-drive file=ARCHIVO,format=raw,if=ide,index=0,media=disk`. Sin ella, los argumentos de QEMU no cambian. |
| `scripts/test-h9.sh` | Corre la sonda en A o en B con su propia imagen, apaga la máquina y comprueba la imagen desde el anfitrión. En B agrega `ide0:0` a una copia del `.vmx` de la corrida. No usa VNC. |
| `scripts/h9_imagen.py` | Imagen base, descriptor VMDK `monolithicFlat` y comprobación después de apagar. |
| `scripts/h9r1_comprobar.py` | Resumen de COM2: MADT, atribución de la IRQ 14, IDENTIFY decodificado, sectores y latencias. |
| `docs/reglas-arquitectura.toml`, `docs/decisiones.md` | Las excepciones de N1 de la sonda y D-326. |

### `--disco` con `--tcg`

Con `--tcg` desde macOS, `run-qemu.sh` se vuelve a ejecutar dentro del
contenedor. Allí solo está montado el repositorio, en `/os2sel4`.

- **Opción tomada:** si la imagen está dentro del repositorio, se pasa al
  contenedor con su ruta relativa al repositorio. Si está fuera, la
  combinación se rechaza con un mensaje explícito, como `--qmp` con
  `--tcg`.
- **Por qué:** las imágenes de R1 viven en `out/discos-h9/`, que está
  dentro del repositorio. Montar otras carpetas en el contenedor cambiaría
  `common.sh` para todas las pruebas.
- **[OBS]** Con una imagen fuera del repositorio, el script termina con
  «--disco con --tcg: … está fuera del repositorio y no existe dentro del
  contenedor».
- **[OBS]** Con `out/discos-h9/tcg.img`, una copia más de la base que solo
  se usó para esta prueba, la sonda terminó en el contenedor (QEMU 10.0.13,
  TCG) con los mismos conteos que en hvf. Después de detener el contenedor,
  la imagen tenía el patrón de la sonda y el mismo SHA-256 que la de A
  (`tcg/`). En TCG, el TSC es emulado: sus latencias no son comparables.

## 2. Imágenes de disco

Las imágenes son crudas, de 257 040 sectores de 512 bytes: 16 cilindros,
255 cabezas y 63 sectores por pista, unos 125,5 MiB. La base tiene ceros,
salvo LBA 1024 a 1087, que llevan el patrón del anfitrión. La sonda escribe
LBA 2048 a 2111 y ningún otro sector. Cada uso tiene su propio archivo
(precisión C), y todos los SHA-256 están en `imagenes-sha256.txt`.

| Archivo (`out/discos-h9/`) | Uso | SHA-256 antes | SHA-256 después |
| --- | --- | --- | --- |
| `base.img` | Referencia; nunca se conecta a una máquina | `43997bac…` | sin cambios |
| `A.img` | (1) La sonda en A | `43997bac…` (copia de la base) | `6def292e…` |
| `B.img` | (2) La sonda en B | `43997bac…` (copia de la base) | `580c5c05…` |
| `tcg.img` | Prueba de `--disco` con `--tcg` | `43997bac…` (copia de la base) | `6def292e…` |
| `arcaos/h9-arcaos.img` | (3) Copia para ArcaOS | `43997bac…` (copia de la base) | `9de4c4cf…` |
| `arcaos/h9-arcaos-vuelta.img` | (4) Copia de (3) al volver de ArcaOS; solo lectura, nunca se conecta ni se monta | `9de4c4cf…` | sin cambios |
| `arcaos/trabajo/h9-arcaos-lectura.img` | (5) Copia de (4) para el análisis; solo lectura, no se montó | `9de4c4cf…` | sin cambios |

- **[OBS]** El SHA-256 de (3) al volver coincide con el que informó el
  promotor. Después del análisis, (3), (4) y (5) siguen con `9de4c4cf…` y la
  base con `43997bac…` (`imagenes-sha256.txt`).
- Los archivos de (5) se leyeron con `scripts/h9r1_arcaos.py`, que lee la
  imagen como bytes y no la monta.

- **[OBS]** Las tres corridas de A (dos antes del commit y una sobre
  `cddf067`) y la de TCG dejaron el mismo SHA-256: la escritura es
  determinista. Las dos corridas de B también coinciden entre sí.

## 3. ATA en A (QEMU) — punto 1

Corrida `A/` (`2026-12-09T144402-A`, sobre `cddf067`, QEMU 9.2.3 con hvf y
la máquina `pc` por omisión).

- **[OBS] Canal primario:** al arrancar, el estado alternativo es 0x00 y el
  registro de unidad vale 0xB0. Después de seleccionar el maestro, el
  estado es 0x50 (`A/serial.log`).
- **[OBS] IDENTIFY:** modelo «QEMU HARDDISK», serie «QM00001», firmware
  «2.5+». Informa LBA28 y LBA48 con 257 040 sectores, y anuncia `FLUSH
  CACHE` con la caché de escritura activa. La geometría informada es 255
  cilindros, 16 cabezas y 63 sectores. Con interrupción y sin ella dio las
  mismas 256 palabras (`A/resumen.txt`).
- **[OBS] IRQ 14 y MADT:** hay un IOAPIC (índice 0, base de GSI 0). La MADT
  no tiene override para la IRQ 14; tiene los de las IRQ 0, 5, 9, 10 y 11.
  El manejador se pidió con IOAPIC 0, pin 14, flanco y polaridad alta (los
  valores ISA por omisión) y vector 14, sin error.
- **[OBS] Atribución al pin (D-326):**
  - las 130 esperas con nIEN = 0 recibieron la notificación con el badge de
    la IRQ 14;
  - ninguno de los 146 comandos con nIEN = 1 dejó una notificación;
  - antes de cada comando no había nada pendiente.

  **La interrupción se atribuye al pin 14 del IOAPIC 0.**
- **[OBS] Sectores:** las 128 lecturas del patrón del anfitrión, 64 con
  interrupción y 64 por sondeo, dieron el patrón esperado. Los 64 sectores
  escritos se releyeron iguales. Después de apagar con `quit` por QMP,
  `h9_imagen.py comprobar` encontró el patrón de la sonda en los 64
  sectores y los otros 256 976 iguales a la base.
- **[OBS]** El sector 0 de la base es todo ceros, sin la firma 0x55AA.
- **[INF]** La máquina `pc` de QEMU trae el IDE PIIX en los puertos
  heredados: no hizo falta cambiar la máquina ni agregar dispositivos.

## 4. ATA en B (Fusion) — punto 2

Corrida `B/` (`2026-12-09T144407-B`, sobre `cddf067`, vmrun 1.17.0). El
disco está en `ide0:0`, sobre la imagen cruda, con un descriptor
`monolithicFlat` (`B/B.vmdk`). El CD sigue en `ide1:0` (`B/os2sel4.vmx`).
No se usó VNC.

- **[OBS] Fusion acepta la imagen cruda.** `vmware.log` registra «DISK:
  OPEN ide0:0 … Geo (16/255/63)», una capacidad de 257 040 sectores de 512
  bytes, «has no UUID» e «identified as Virtual SSD device».
- **[OBS] Canal primario:** al arrancar, el estado alternativo es 0x50, el
  conteo 0x42, LBA 0xFF 0xFF 0x00 y la unidad 0xA0: el BIOS dejó el canal
  usado.
- **[OBS] IDENTIFY:** modelo «VMware Virtual IDE Hard Drive», serie
  «00000000000000000001», firmware «00000001». Informa LBA28 con 257 040
  sectores, sin LBA48.
  - La geometría informada es 272 cilindros, 15 cabezas y 63 sectores. No es
    la del descriptor (16/255/63) ni la de QEMU.
  - No anuncia `FLUSH CACHE` (palabra 83, bit 12) ni caché de escritura
    activa (palabra 85, bit 5). Aun así, los 17 `FLUSH CACHE` terminaron sin
    error.
  - Con interrupción y sin ella dio las mismas 256 palabras.
- **[OBS] IRQ 14 y MADT:** hay un IOAPIC (índice 0, id 1, base de GSI 0).
  La MADT tiene un solo override, el de la IRQ 0. Para la IRQ 14 rigen los
  valores ISA: pin 14, flanco y polaridad alta.
- **[OBS] Atribución al pin:** los mismos conteos que en A: 130 esperas con
  el badge, ninguna notificación en 146 comandos con nIEN = 1 y nada
  pendiente. **La interrupción se atribuye al pin 14 del IOAPIC 0.**
- **[OBS] Sectores:** las 128 lecturas y la relectura de los 64 sectores
  escritos dieron lo esperado. Después de apagar con `vmrun stop hard`, la
  imagen tiene el patrón de la sonda en los 64 sectores y los demás iguales
  a la base.
- **[INF]** La geometría que informa IDENTIFY depende de la máquina
  virtual, no de la imagen. Esto importa si ArcaOS o LVM guardan la
  geometría en el disco (sección 8).
- **[DESC]** No sé si `vmrun stop hard` sin un `FLUSH CACHE` previo habría
  perdido datos: la sonda siempre envió `FLUSH CACHE` antes de terminar.

### Para H9a: `FLUSH CACHE`

Las dos configuraciones anuncian capacidades distintas:

- QEMU anuncia la caché de escritura activa y `FLUSH CACHE`;
- Fusion no anuncia ninguna de las dos, pero el comando funciona.

Por eso, el backend de H9a debe:

1. enviar `FLUSH CACHE` antes de responder a una escritura (D-323);
2. tolerar que el dispositivo no lo anuncie: enviarlo igual y tratar como
   error solo un estado con ERR o DF;
3. comprobar la persistencia real después de apagar, en A y en B, leyendo
   la imagen desde el anfitrión como en R1.

## 5. ArcaOS — punto 3

Configuración: la VM «ArcaOS 5.0.8» de VirtualBox, con la copia (3) como
esclavo del canal IDE primario (PIIX4), según `arcaos.md`. Hay dos fuentes
de observación, y las separo:

- **[OBS-P]** lo que el promotor vio en la VM y escribió en su mensaje,
  copiado en `arcaos/registro-promotor.md` (las capturas no están en el
  repositorio);
- **[OBS]** lo que leí en la imagen (5), en `arcaos/analisis.txt` y en las
  salidas de ArcaOS copiadas de la imagen a `arcaos/salidas/`.

Un resultado de ArcaOS no establece el comportamiento de Warp 3 ni de
Warp 4 (E7).

### 5.1 VirtualBox: geometría

- **[OBS-P]** Al conectar la imagen, VirtualBox reescribió la geometría del
  descriptor: de 16/255/63 (cilindros, cabezas, sectores) pasó a 0/16/63.
  Al soltarla quedó en 255/16/63, también en las entradas `bios*`.
  `showmediuminfo` no muestra la geometría. La imagen no cambió hasta que
  arrancó ArcaOS.
- **[OBS]** El descriptor después del uso tiene 255/16/63 en las dos
  entradas y los UUID que agregó VirtualBox (`arcaos/h9-arcaos-despues.vmdk`).
- **[OBS]** Es la misma geometría que informa IDENTIFY en A (QEMU),
  255/16/63, y distinta de la de B (Fusion), 272/15/63 (secciones 3 y 4).

### 5.2 LVM: disco, partición y letra

- **[OBS-P]** ArcaOS arrancó sin mensajes. El disco vacío no recibió letra.
  LVM lo mostró como `[ D2 ]`, con 125 MB libres, y no pidió inicializarlo.
  `E:` estaba libre; las letras ocupadas eran `C:`, `S:`, `T:`, `Y:` y `Z:`.
- **[OBS]** `LVM1.TXT`, de antes de los cambios, muestra `[ D2 ]` con
  125 MB libres, como un espacio `[ FS1 ]` de tipo «Logical» y estado
  «Available». Muestra además `[ D3 ]` a `[ D10 ]`, de 96 MB cada uno, que
  el promotor no identificó y no tocó.
- **[OBS-P]** En LVM en modo texto, con «does not need to be bootable» y
  luego «compatibility volume», LVM crea una partición **lógica** sin
  preguntar. Se descartó sin guardar. Con «can be made bootable», LVM no
  deja elegir `[ D2 ]`. LVM no permite crear particiones desde la vista
  física.
- **[INF del promotor]** Un volumen arrancable fuera del disco 1 necesitaría
  Boot Manager. No está verificado.
- **[OBS-P]** Con MiniLVM («Installation Volume Manager») se eligió
  «Standard (bootable) volume», 126 MB, «Use primary partition» y la letra
  `E:`, sin «Allocate from end of free space». El resultado fue una
  partición y un volumen llamados `H9R1`, primarios, de 125 MB.
- **[OBS]** `LVM2.TXT` muestra `E: H9R1`, de tipo «Compatibility», sin
  sistema de archivos («None»), de 125 MB, sobre una partición `H9R1`
  «Primary», «In use», en `[ D2 ]`. El estado del volumen está vacío: no
  dice «Startable» ni «Bootable», a diferencia de `C:`.
- **[INF]** Para obtener una partición **primaria** en un disco que no es
  el de arranque hizo falta MiniLVM con la opción arrancable. Lo que eso
  escribió en el disco está en la sección 8.

### 5.3 `DIR E:` antes de formatear

- **[OBS-P]** Antes de formatear, `DIR E:` en el intérprete 4OS2 mostró el
  número de serie 534E:4A52 y 31 MB libres, en lugar de un error de disco
  sin formato.
- **[OBS]** En la base, todos los sectores de la partición (LBA 63 a
  257 039) son ceros, salvo LBA 1024 a 1087, que tienen el patrón del
  anfitrión. El sector 63 de la base es todo ceros.
- **[OBS]** Los bytes 52 4A 4E 53 no aparecen en la imagen que volvió ni
  en la base, ni en ese orden ni en el inverso (`arcaos/analisis.txt`).
- **[DESC]** No sé de dónde salieron ese número de serie y esos 31 MB. No
  salieron del contenido de la base. Pudo escribirlos MiniLVM en el
  sector 63, que `FORMAT` sobrescribió después, o pudo calcularlos 4OS2 o
  el sistema sin leer el disco. Con la evidencia que hay no se puede
  distinguir.

### 5.4 `FORMAT` y `CHKDSK`

Las tres veces se formateó el mismo volumen compatible `E:`. Los totales y
las salidas son los de `arcaos/salidas/`.

| Sistema de archivos | `FORMAT` | `CHKDSK` | Archivo |
| --- | --- | --- | --- |
| HPFS | Terminó bien: 128 488 KB en total y 125 042 KB disponibles (OBS-P) | Sin `/F`: «found and corrected a minor file system error», «Errors found», 126 437 KB disponibles | `CHK-HPFS.TXT` |
| HPFS | — | Con `/F`: el mismo mensaje, sin «Errors found»; crea `CHKDSK.LOG` | `CHKHPFSF.TXT` |
| HPFS | — | Segundo, sin `/F`: sin errores, 126 436 KB disponibles | `CHK-HPF0.TXT` |
| JFS | Funcionó sobre el volumen compatible: 128 488 KB en total y 127 108 KB disponibles | «File system is clean», con el aviso JFS0138; bloques de 4096 bytes, 32 122 bloques | `CHK-JFS.TXT` |
| FAT | Unidad de 2048 bytes, 64 110 unidades, número de serie CE2C-7403, sin etiqueta | Sin errores, antes y después de crear dos archivos | `CHK-FAT1.TXT`, `CHK-FAT2.TXT` |

- **[OBS]** JFS no necesitó un volumen LVM: `FORMAT /FS:JFS` funcionó sobre
  el volumen compatible.
- **[OBS]** El mensaje de error menor de HPFS apareció en el primer
  `CHKDSK`, justo después de `FORMAT` y sin otra escritura de por medio
  (OBS-P), con el volumen montado. JFS advierte que comprobar un volumen
  montado no es fiable. Ver la sección 13.
- **[OBS]** Desde LBA 678, después del último clúster que usa FAT (el 21),
  hay 6704 sectores distintos de la base. 64 contienen la cadena «HPFS» y
  191 la cadena «JFS» (`arcaos/analisis.txt`).
- **[INF]** `FORMAT /FS:FAT` no borró el área de datos: esos sectores son
  restos de los formatos HPFS y JFS anteriores. No afectan a FAT, que solo
  lee los clústeres que asigna su tabla.

## 6. Comparación de formatos — punto 4 (D-321)

### 6.1 Documentación primaria en el corpus

Las consultas, los localizadores, los resultados negativos, la cobertura y
los controles positivos están en `corpus-consultas.md`. El plan E7 no tenía
cobertura temática para sistemas de archivos, y E7 no tiene hallazgos sobre
ellos.

| Formato | Lo documentado en el corpus | Estructura en disco |
| --- | --- | --- |
| FAT | **Interfaz:** campos de `BIOSPARAMETERBLOCK` (`OS2DOC/cp/cp2.inf`, la estructura en `toc:10` y sus campos desde `toc:17`); `FDATE` y `FTIME` «for directory entry» (`cp2.inf`, `toc:202` y `toc:367`); reglas de nombres (`os2powerpc/APIREF.INF`, `toc:1021`). **Estructura:** *OS/2 Filesystem Debuging notes* (`OS2DOC/filesys/FILESYS.HTM`, sección «FAT»), documento interno de servicio de IBM. | **Parcial:** áreas del disco, datos del encabezado, entrada de directorio de 0x20 bytes (nombre, extensión, primer clúster en 0x1A, tamaño en 0x1C) y valores de las entradas de FAT. Faltan los desplazamientos del BPB en el sector de arranque, los atributos, la fecha y la hora en la entrada, el empaquetado de FAT12 y el límite entre FAT12 y FAT16. |
| HPFS | Nombres de estructuras: Super Block, Spare Block, Root Fnode, Root Dirblk y hotfix (`FILESYS.HTM`, bloques 61 a 80; `OS2DOC/HPFS386.HTM`, bloques 140 y 239). Presentación «HPFS Internals» sin texto extraído (`OS2DOC/filesys/fshpfs.prs`). | No localizada. **[DESC]** No sé qué trae la presentación. |
| JFS | Uso: `format d: /fs:jfs /l` (`OS2DOC/SG245135.PDF`, p. impresa 244, física 268). | No localizada. |
| LVM | Uso: letras permanentes por volumen (`SG245135.PDF`, p. impresa 28, física 52). IOCtl de reubicación de bloques dañados (`OS2DOC/cp/addendum.inf`, `toc:76`). Basic Volume Manager de PPC (`os2powerpc/os2ppc_first_look.pdf`, física 69). | No localizada. |
| MBR | Mención del registro de arranque maestro en PPC (`os2powerpc/PHYFSREF.INF`, `toc:726`). | No localizada. |

- **[OBS]** El texto de todas estas fuentes está marcado «sin verificar» en
  el corpus. `cp2.inf`, `sg244640.inf` y `FILESYS.HTM` tienen procedencia
  sin revisar.

### 6.2 Tabla de criterios de D-321

| Criterio | FAT (FAT16) | HPFS | JFS | Propio |
| --- | --- | --- | --- | --- |
| Fidelidad OS/2 | Alta: formato por omisión de OS/2, con nombres 8.3 | Alta: el formato nativo de OS/2 desde la versión 1.2 | Alta para ArcaOS y Warp Server for e-business; no existe en Warp 3 ni en Warp 4 | Ninguna |
| ArcaOS como oráculo (sección 5.4) | `FORMAT` crea FAT16; `CHKDSK` sin errores con el volumen montado | `FORMAT` funciona; el primer `CHKDSK` informa un error menor con el volumen montado | `FORMAT` funciona sobre el volumen compatible; `CHKDSK` limpio, con el aviso JFS0138 | No: ArcaOS no lo lee |
| Documentación primaria en el corpus | La interfaz, más una estructura parcial en un documento interno de IBM | Solo nombres de estructuras | Solo uso | No hace falta |
| PFS de lectura, estimado **[INF]** | 400 a 600 líneas de C | 1500 a 2500 | 3000 o más | 200 a 300 |
| PFS de escritura, adicional **[INF]** | 400 a 700 | 3000 a 5000 | 8000 o más, con el diario | 300 a 500 |
| Uso posterior en C y en la Developer Preview | Intercambio y volúmenes simples; sin EA nativos (OS/2 los guarda en `EA DATA. SF`) | Volumen principal | Volumen principal y discos grandes | Desechable: contradice D-318 («sin formatos desechables») |

- **[INF]** Las líneas son estimaciones mías, para un solo directorio raíz,
  sin EA ni subdirectorios, comparadas con el tamaño de `lib/files`. No
  están medidas.
- **[OBS]** `FORMAT /FS:FAT` de ArcaOS creó FAT16 en esta imagen (sección
  6.4).

### 6.3 Candidato y recomendación

**Recomiendo FAT16; la decisión de D-321 es tuya.** Es el formato que
menos cuesta entre los que no son desechables (D-318). El corpus tiene su
interfaz y parte de su estructura, y ArcaOS lo crea y lo valida sobre esta
imagen sin errores (sección 5.4). HPFS y JFS son más fieles a ArcaOS, pero
el corpus no tiene su estructura en disco y costarían de cinco a diez veces
más. La procedencia de lo que falta en el corpus sigue abierta (sección 7):
la imagen de ArcaOS es un ejemplo de la opción A, y ya confirma varios
campos (sección 6.4).

### 6.4 FAT16 en la imagen de ArcaOS

Todo sale de `arcaos/analisis.txt`. Las posiciones de los campos son las de
esta imagen: son observaciones, no una especificación.

- **[OBS] Partición:** la entrada 0 del MBR tiene el tipo 0x06 (sección 8).
- **[OBS] Sector de arranque de la partición (LBA 63):** termina en
  0x55AA. Los bytes 3 a 10 dicen «IBM 4.50». Desde el byte 0x0B hay 25
  bytes que, leídos en el orden de los campos de `BIOSPARAMETERBLOCK`
  (`OS2DOC/cp/cp2.inf`, `toc:10`), dan: 512 bytes por sector, 4 sectores
  por clúster, 1 sector reservado, 2 FAT, 512 entradas en el directorio
  raíz, 0 sectores en el campo corto, el descriptor de medio 0xF8, 251
  sectores por FAT, 63 sectores por pista, 16 cabezas, 63 sectores ocultos
  y 256 977 sectores en el campo largo.
- **[OBS]** El byte 0x26 vale 0x29. Los bytes 0x27 a 0x2A, leídos como un
  entero de 32 bits, valen 0xCE2C7403, el número de serie que muestra
  `CHKDSK` (CE2C-7403). Siguen «NO NAME» en 0x2B y «FAT» en 0x36. El resto
  del sector es código de arranque de IBM. No se reproduce en el repositorio
  (D-04).
- **[OBS] Coherencia con ArcaOS:** con esos valores, el volumen tiene 64 110
  clústeres de 2048 bytes. Es lo mismo que informa `CHKDSK`: 64 110
  unidades de asignación de 2048 bytes. La FAT1 empieza en LBA 64, la FAT2
  en LBA 315, el directorio raíz en LBA 566 y los datos en LBA 598. Las dos
  FAT son iguales.
- **[OBS] Entradas de FAT de 16 bits:** la FAT1 empieza con F8 FF FF FF.
  Las cadenas de clústeres de los 12 archivos se leen con entradas de 16
  bits y terminan en un valor de FFF8 a FFFF. Con ellas se extrajeron los
  archivos, y su contenido coincide con lo que informó el promotor.
- **[INF] FAT16:** lo indican tres hechos independientes. La partición es
  de tipo 0x06, las entradas son de 16 bits y el volumen tiene 64 110
  clústeres. El límite exacto entre FAT12 y FAT16 no está en el corpus
  (sección 6.1). Este volumen lo supera con holgura.
- **[OBS] Entrada de directorio:** el nombre está en 0, la extensión en 8,
  el primer clúster en 0x1A y el tamaño en 0x1C, como dice `FILESYS.HTM`.
  En todos los archivos, la palabra 0x18 leída como `FDATE` da el 9 de
  diciembre de 2026, y la palabra 0x16 leída como `FTIME` da horas entre
  las 15:54 y las 17:11. Coinciden con la sesión del promotor. El byte 0x0B
  vale 0x20 en los archivos comunes y 0x27 en `EA DATA. SF`.
- **[INF]** La fecha está en 0x18, la hora en 0x16 y los atributos en 0x0B.
  El significado de cada bit de los atributos no está verificado con una
  fuente.

#### Atributos extendidos en FAT (fuera del alcance de H9, D-318)

- **[OBS]** Hay una entrada `EA DATA. SF` en el directorio raíz: 6144
  bytes, tres clústeres (10, 13 y 16) y el byte 0x0B en 0x27.
- **[OBS]** Dos archivos tienen un valor distinto de cero en la palabra
  0x14 de su entrada de directorio: `CHK-HPF0.TXT` vale 1 y `CHKDSK-H.LOG`
  vale 2. En los otros diez, incluido `CONFIG.H9`, vale 0.
- **[OBS]** `EA DATA. SF` empieza con «ED». En el byte 2048 hay un registro
  que empieza con «EA» y el número 1, el nombre corto `CHK-HPF0.TXT`, el
  nombre de atributo `.LONGNAME`, el valor 0xFFFD y el texto
  `CHK-HPFS2.TXT`. En el byte 4096 hay otro con el número 2,
  `CHKDSK-H.LOG`, `.LONGNAME` y `CHKDSK-HPFS.LOG`.
- **[INF]** La palabra 0x14 de la entrada es el número del registro de
  atributos en `EA DATA. SF`. Los dos registros guardan el nombre largo
  original de un archivo cuyo nombre acortó `COPY` a 8.3. Es el uso del
  atributo estándar `.LONGNAME` que describe `cp2.inf` (`toc:881`): quien
  escribe un nombre largo en un sistema de archivos que no los admite genera
  un nombre corto y guarda el largo en `.LONGNAME`.
- **[OBS]** Esto corrige un punto del registro del promotor: `EA DATA. SF`
  no lo generó la copia de `CONFIG.SYS`. `CONFIG.H9` no tiene atributos en
  la imagen.
- **[INF] Para os2sel4:** un PFS de FAT sin atributos extendidos (D-318)
  tendría que dejar intactos `EA DATA. SF` y la palabra 0x14 de las
  entradas que no crea. Si el PFS muestra `EA DATA. SF` como un archivo más
  es una pregunta para H9b. Qué hacer al borrar o reemplazar un archivo con
  atributos queda fuera de H9, porque `DosDelete` también está fuera
  (D-318).
- **[DESC]** El formato de `EA DATA. SF` no está en el corpus. Solo hay un
  libro de terceros de calidad dudosa (`corpus-consultas.md`).

## 7. Procedencia del formato (D-04)

D-04 y su enmienda permiten la documentación pública de IBM y las
especificaciones de comportamiento derivadas de REA. El código de terceros
solo se lee como evidencia y nunca se copia. Los documentos del corpus son
fuentes válidas, curadas por el promotor, incluido
`OS2DOC/filesys/FILESYS.HTM`; se citan con su localizador según E7. Aun
así, ningún formato se puede implementar completo con lo que el corpus
tiene hoy. Estas son las opciones; **la
decisión es tuya y no elijo ninguna.**

| Opción | Qué es | Riesgo de sala limpia | Qué haría falta |
| --- | --- | --- | --- |
| A. Observar imágenes creadas por ArcaOS | Deducir la estructura de los bytes que escriben `FORMAT`, `COPY` y `CHKDSK` de ArcaOS en una imagen, comparando estados antes y después. | Bajo: es observación de comportamiento, como el teclado de H8, no código. El riesgo está en lo que no se observa (casos límite, FAT12, errores), que quedaría sin fuente. | Un protocolo de observación con pasos fijos en ArcaOS, sus imágenes y SHA-256 versionados, y una entrada en `docs/fuentes.md` por cada campo, que cite la observación. |
| B. Usar las fuentes del corpus | Implementar FAT con lo que documenta el corpus. `OS2DOC/filesys/FILESYS.HTM` (sección «FAT», bloques 28 a 55) cubre las cinco áreas del disco, los datos del encabezado (número de FAT, sectores reservados, sectores por FAT, entradas del directorio raíz y sectores por clúster), la fórmula del comienzo del directorio raíz, la entrada de directorio de 0x20 bytes (nombre en 0, extensión en 8, primer clúster en 0x1A y tamaño en 0x1C) y los valores de las entradas de FAT de 12 y 16 bits. `cp2.inf` agrega los campos del BPB (la estructura en `toc:10` y sus campos desde `toc:17`), `FDATE` y `FTIME` (`toc:202` y `toc:367`). Falta: los desplazamientos del BPB en el sector de arranque, los atributos, la fecha y la hora dentro de la entrada, el empaquetado de las entradas de 12 bits, el límite entre FAT12 y FAT16 y la firma del sector de arranque. | No aplica: las fuentes del corpus son válidas, curadas por el promotor; se citan con su localizador según E7. | Una entrada en `docs/fuentes.md` por cada campo usado, con su localizador; y otra opción (A o D) para lo que falta. |
| C. Agregar al corpus una especificación pública que no es de IBM | Por ejemplo, la especificación de FAT publicada por su fabricante. | Medio: no es de IBM, así que exige enmendar o aclarar D-04. Describe el formato de otro sistema, que puede diferir del comportamiento de OS/2. | Una enmienda de D-04; ingresar el documento al corpus con su procedencia; y cotejar con ArcaOS (opción A) cada diferencia con OS/2. |
| D. Conseguir documentación pública de IBM que no está en el corpus | Las obras que citan los documentos del corpus: *DOS Technical Reference* (IBM), *OS/2 V2.0 Design Workbook: Volume 10* e *Installable File Systems for OS/2*. | Bajo, si son públicas y de IBM. | Encontrarlas, comprobar que son públicas e ingresarlas al corpus. **[DESC]** No sé si existen copias públicas. |
| E. Formato propio | Diseñar un formato de os2sel4. | Ninguno. | Nada, pero contradice D-318 (sin formatos desechables) y pierde a ArcaOS como oráculo. |

- Las opciones se pueden combinar. Por ejemplo, A más B: la observación
  confirma lo que dicen las fuentes del corpus y cubre lo que les falta.
- La imagen de ArcaOS de R1 ya cubre por observación parte de lo que le
  falta a B: dónde empieza el BPB en el sector de arranque, la firma, la
  fecha y la hora en la entrada de directorio, y la posición de los
  atributos, sin el significado de cada bit (sección 6.4). Es un ejemplo de
  la opción A; no elige ninguna opción.
- Para HPFS y JFS, solo A, C y D son posibles, y para JFS solo A y C: el
  corpus no tiene nada de su estructura.

## 8. MBR y LVM — punto 5 (D-322)

Comparé la imagen (5), copia de (4), con la base, sector por sector
(`arcaos/analisis.txt`). En la base, la pista 0 (LBA 0 a 62) es todo ceros.
Fuera de la partición, ArcaOS cambió solo dos sectores: el 0 y el 62.

### 8.1 Sector 0 (MBR)

- **[OBS]** Termina en 0x55AA. De los bytes 0 a 445, solo dos no son cero:
  0x33 y 0xCC, en los bytes 444 y 445. **No hay código de arranque.**
- **[OBS]** La entrada 0 de la tabla, en el byte 446, es
  `80 01 01 00 06 0F 3F FE 3F 00 00 00 D1 EB 03 00`:
  - estado 0x80 (activa);
  - tipo 0x06;
  - CHS de inicio 0/1/1 y de fin 254/15/63;
  - LBA de inicio 63 y 256 977 sectores, hasta el último sector del disco
    (257 039).
- **[OBS]** Las entradas 1 a 3 son ceros. La lectura del promotor (firma
  0x55AA; una partición primaria de tipo 0x06, activa, en LBA 63, de
  256 977 sectores) es correcta.
- **[OBS]** El corpus describe la división del sector: 446 bytes de
  código, una tabla de particiones de cuatro entradas que suman 64 bytes y
  dos bytes de firma (`os2powerpc/SG244592.PDF`, sección 3.8.4, p. impresa
  115, física 137; texto «unverified»). Lo observado coincide: la tabla
  empieza en el byte 446 y la firma ocupa los bytes 510 y 511.
- **[DESC]** Los campos de cada entrada están en la figura 36 del mismo
  documento (p. impresa 116, física 138), que no se extrajo como texto. La
  lectura de la entrada 0 de arriba sale de la observación, no de esa
  figura (`corpus-consultas.md`).
- **[DESC]** No sé qué significan los bytes 0x33 0xCC en 444 y 445.

### 8.2 Sector 62 (información de LVM)

- **[OBS]** LBA 1 a 61 siguen en ceros. El sector 62 es el último de la
  pista 0 con 63 sectores por pista, y ArcaOS lo escribió:
  - bytes 0 a 7: 02 y la cadena «RMBPMFD»;
  - en 0x18, 0x1C y 0x20, enteros de 32 bits con los valores 255, 16 y 63;
  - en 0x24, el nombre del disco, «[ D2 ]»;
  - en 0x44, 256 977, y en 0x48, 63: el tamaño y el inicio de la
    partición;
  - en 0x4E, la letra «E»;
  - en 0x50 y en 0x64, «H9R1», el nombre del volumen y el de la partición;
  - en 0x08, 0x0C, 0x10, 0x3C y 0x40, cinco valores de 32 bits que no
    identifico.
- **[OBS]** No cambió ningún otro sector fuera de la partición. El último
  sector del disco sigue igual a la base.
- **[INF]** Es la información de LVM que anticipaba el promotor al final de
  la pista 0. Guarda el nombre del disco, la posición de la partición, la
  letra `E:` y los nombres del volumen y de la partición. Es lo que permite
  a ArcaOS recordar la letra.
- **[DESC]** El formato de este sector no está en el corpus. No sé si
  alguno de los cinco valores no identificados es una suma de comprobación
  o un número de serie. Si hay una suma, escribir este sector exige saber
  calcularla.

### 8.3 Geometría

- **[OBS]** Las tres estructuras guardan la geometría de VirtualBox,
  255/16/63. El MBR la usa en sus campos CHS. El sector 62 guarda 255, 16 y
  63, y el BPB guarda 63 sectores por pista y 16 cabezas.
- **[OBS]** QEMU informa la misma geometría en IDENTIFY. Fusion informa
  272/15/63 (secciones 3 y 4).
- **[INF]** os2sel4 usa LBA (D-319), así que los campos CHS no le afectan.
- **[DESC]** No sé si ArcaOS reconoce el volumen con otra geometría, por
  ejemplo en Fusion. No se probó: en R1, ArcaOS solo corre en VirtualBox.

### 8.4 Para D-322: conservar o escribir la pista 0

Necesito que decidas qué hace os2sel4 con la pista 0. Ninguna de estas
opciones está tomada:

- **(a) Solo leer.** os2sel4 lee la entrada 0 del MBR para encontrar la
  partición y nunca escribe la pista 0. El MBR y el sector de LVM los crea
  ArcaOS, como en R1. **Recomiendo esta opción para H9**, porque conserva
  todo lo que ArcaOS necesita para dar la letra `E:`, y no exige el formato
  del sector de LVM, que no tiene fuente.
- **(b) Escribir lo observado.** Una herramienta del anfitrión crea el MBR y
  el sector 62 copiando los valores observados aquí. Exige una entrada en
  `docs/fuentes.md` por campo, citando esta observación (opción A de la
  sección 7), y saber qué son los cinco valores no identificados.
- **(c) Escribir solo el MBR.** No sé si ArcaOS da una letra a una
  partición sin sector de LVM. Solo se observó que ArcaOS acepta un disco
  vacío sin pedir inicializarlo. Exige otro paso en ArcaOS.

Consecuencia de (a) para H9a a H9c: la imagen de prueba tiene que salir de
una plantilla preparada en ArcaOS. Esa plantilla no se puede versionar
completa: mide 125 MB y su sector de arranque contiene código de IBM.
Habría que fijar cómo se guarda y se reproduce, por ejemplo con su SHA-256
en el repositorio y la imagen fuera de él. **[DESC]** No sé si eso basta
para `ci.sh --run`, que hoy no depende de archivos fuera del repositorio.

**La marca activa.**

- **[OBS]** MiniLVM puso 0x80 al elegir «Standard (bootable) volume». Con
  la opción de volumen no arrancable, LVM en modo texto creó una partición
  lógica, no primaria (OBS-P). `LVM2.TXT` no muestra el volumen como
  «Startable».
- **[INF]** En este disco la marca no hace arrancable nada: el MBR no tiene
  código de arranque. Para leer el volumen, os2sel4 no la necesita. Con
  (a), se conserva tal como la dejó ArcaOS.
- **[DESC]** No sé si ArcaOS acepta la misma partición con la marca en
  0x00. Solo importaría con (b) o (c), y se resolvería con otro paso en
  ArcaOS.
- **[INF]** D-322 pide una partición primaria. En ArcaOS, para un disco que
  no es el de arranque, solo se obtuvo con MiniLVM y la opción arrancable.

## 9. Fecha fija — punto 6 (D-325)

Para FAT, la fecha y la hora de un archivo son `FDATE` y `FTIME` (`cp2.inf`,
`toc:202` y `toc:367`):

- `FDATE`: día en 5 bits, mes en 4 bits y año en 7 bits, contado desde 1980.
  El rango válido va de 1980 a 2107.
- `FTIME`: incrementos de dos segundos en 5 bits, minutos en 6 bits y horas
  en 5 bits.

**Propuesta, si el formato es FAT:** el 1 de enero de 1980 a las 00:00:00,
es decir, `FDATE` = 0x0021 y `FTIME` = 0x0000. Es el origen del formato y
se reconoce enseguida como un valor fijo.

- **[OBS]** En la imagen de ArcaOS, la palabra 0x18 de cada entrada de
  directorio, leída como `FDATE`, y la palabra 0x16, leída como `FTIME`, dan
  la fecha y la hora de la sesión del promotor (sección 6.4). El documento
  del corpus no dice dónde van; la posición sale de esta observación.
- **[DESC]** No sé si `CHKDSK` de ArcaOS objeta esa fecha. Se comprobará en
  H9c, cuando os2sel4 escriba entradas de directorio.
- Para HPFS y JFS, el corpus no tiene la representación de la fecha en
  disco.

## 10. Mediciones — punto 7 (D-324)

Medidas con el TSC dentro de la sonda (líneas `H9 med`) sobre `cddf067`, en
µs por sector:

- «datos» es la transferencia de 256 palabras por el puerto 0x1F0;
- «espera» va del comando a la interrupción o al estado listo;
- «fin» va de los datos a la interrupción o al estado listo de una
  escritura.

Los valores son medianas, salvo los rangos entre paréntesis.

| Medida | A: total (mín. a máx.) | A: espera / datos / fin | B: total (mín. a máx.) | B: espera / datos / fin |
| --- | --- | --- | --- | --- |
| Lectura con interrupción (64) | 1420,8 (1344,4 a 1607,6) | 138,1 / 1281,0 / 0 | 1202,5 (1144,4 a 1646,4) | 76,5 / 1121,6 / 0 |
| Lectura por sondeo (64) | 1375,0 (1316,0 a 1708,1) | 102,7 / 1281,9 / 0 | 1161,7 (1121,8 a 1374,7) | 41,2 / 1112,1 / 0 |
| Escritura con interrupción (48) | 1313,6 (1258,1 a 1561,0) | 29,8 / 1191,2 / 91,2 | 1198,2 (1154,2 a 2094,5) | 25,5 / 1106,3 / 58,0 |
| Escritura por sondeo (16) | 1293,2 (1267,5 a 1400,0) | 30,1 / 1214,2 / 47,4 | 1167,9 (1146,2 a 1230,3) | 25,5 / 1114,5 / 22,4 |
| `FLUSH CACHE` (16) | 218,5 (191,5 a 635,0) | — | 48,5 (3,4 a 53,3) | — |
| Escritura y `FLUSH CACHE` (16) | 1543,3 (1503,9 a 1970,1) | — | 1235,9 (1201,9 a 1307,8) | — |

- **[OBS]** En A y en B, la transferencia por el puerto de datos es más del
  85 % del costo de un sector.
- **[INF]** Cada `in16` u `out16` es una llamada a seL4 con una salida de la
  máquina virtual: unos 5,0 µs por palabra en A y 4,3 µs en B. El
  dispositivo virtual responde en decenas de µs.
- **[INF]** Para D-324: con un sector por llamada, `files` quedaría ocupado
  unos 1,2 ms por sector. Un archivo de 64 KiB serían unos 150 ms, más los
  sectores de metadatos. Hay tres mejoras posibles, y cada una requiere
  medición y decisión: varios sectores por comando, una sola llamada al
  núcleo por bloque (seL4 no tiene `REP INSW`) o DMA.
- **[DESC]** No medí la ocupación del bucle de `files` ni la espera de
  `objects`: no existen en R1. Quedan para H9a (D-324).

## 11. Diagnóstico — punto 8

- **[OBS]** Todo el registro de la sonda va por COM2. `com1.log` queda
  vacío en A y en B.
- Las imágenes de CI no cambian: `h9` no está en las listas de `ci.sh`, y
  `--disco` solo actúa con `--imagen`. `scripts/ci.sh` sin `--run` terminó
  «ci: OK» sobre el código del commit `cddf067`, con 21 excepciones de
  arquitectura (18 de antes y 3 de D-326) (`ci-cddf067.txt`).
- **[OBS] Cierre:** `scripts/ci.sh --run` terminó «ci: OK» el 9 de
  diciembre de 2026, sobre el código de `e188075`. Antes de la corrida, la
  VM de ArcaOS estaba en `poweroff`. El único archivo fuera del commit era
  `scripts/h9r1_arcaos.py`, que `ci.sh` no usa. Hubo 0 hallazgos nuevos en
  el análisis estático y en la regla de arquitectura, con 21 excepciones
  (`ci-run-cierre.txt`).
- **[OBS] Comparación con `out/baseline-H9-R1/`**
  (`compare-baseline-resumen.txt`): de 82 archivos, 78 son iguales con las
  reglas de `scripts/compare-baseline.py`. Los otros 4 tienen solo las
  variaciones ya aceptadas en H8 (informe de H8, R6):
  - `A-h6s.com1` y `B-h6s.com1`: el COM1 de la línea de base es prefijo
    exacto del nuevo, con más redibujos;
  - `B-h6b.com2`: solo los ns de `ldt cerrojo`;
  - `B-h6bk.com2`: 95 de las 190 líneas `S0 VIOKBD.car_*` difieren, y solo
    en los bytes 6 a 9 (`time`). Lo comprobé campo por campo.
- **[OBS]** El COM1 de las demás imágenes no cambió.

## 12. Evidencia versionada

| Archivo | Contenido |
| --- | --- |
| `scripts/h9r1_arcaos.py` (en el repositorio) | Análisis de la imagen de ArcaOS; lee las imágenes y no las escribe |
| `A/`, `B/` | Corridas de `scripts/test-h9.sh` sobre `cddf067`: `serial.log`, `com1.log`, `resumen.txt`, `sha256-imagenes.txt`, `commit.txt`, `sha256.txt` y `maquina.txt`; en A, además, `run-qemu.txt`; en B, `os2sel4.vmx` y `B.vmdk` |
| `tcg/` | Prueba de `--disco` con `--tcg`: `serial.log` y la salida de `run-qemu.sh` |
| `imagenes-sha256.txt` | Registro de los SHA-256 de cada imagen, antes y después de cada uso |
| `ci-cddf067.txt` | Resumen de `scripts/ci.sh` sin `--run` sobre el código de `cddf067` |
| `ci-run-cierre.txt`, `compare-baseline-resumen.txt` | `scripts/ci.sh --run` del cierre y su comparación con `out/baseline-H9-R1/` |
| `arcaos.md` | Instrucciones para conectar la copia (3) a la VM de ArcaOS |
| `arcaos/registro-promotor.md` | Lo que el promotor vio en VirtualBox y ArcaOS: el registro de las capturas, que no están en el repositorio |
| `arcaos/analisis.txt` | Salida de `scripts/h9r1_arcaos.py` sobre la base y la imagen (5): sectores distintos, MBR, sector 62, cabecera del sector de arranque, directorio raíz y `EA DATA. SF` |
| `arcaos/salidas/` | Las salidas de LVM, `CHKDSK` y `H9R1.TXT` tal como están en la imagen, y el SHA-256 de cada archivo extraído. `CONFIG.H9` (la copia del `CONFIG.SYS` de la VM), `CHKDSK-H.LOG` y `EA DATA. SF` no se copian: figuran solo con su SHA-256 |
| `arcaos/h9-arcaos-despues.vmdk` | El descriptor de la copia (3) después del uso, con la geometría y los UUID de VirtualBox |
| `corpus-consultas.md` | Consultas al corpus del punto 4, con localizadores, negativos y cobertura |

## 13. Para H9c: el estado del volumen al comprobarlo (sin decidir)

D-318 cierra H9 cuando ArcaOS reconoce y valida el volumen. En R1, `CHKDSK`
de ArcaOS se ejecutó siempre con el volumen montado:

- **[OBS]** JFS lo advierte: «JFS0138: CHKDSK Checking a mounted file
  system does not produce dependable results» (`CHK-JFS.TXT`).
- **[OBS]** En HPFS, el primer `CHKDSK`, justo después de `FORMAT`, informó
  «found and corrected a minor file system error» y «Errors found». El
  segundo no informó errores (`CHK-HPFS.TXT`, `CHK-HPF0.TXT`).
- **[OBS]** En FAT, los dos `CHKDSK` con el volumen montado terminaron sin
  errores (`CHK-FAT1.TXT`, `CHK-FAT2.TXT`).
- **[DESC]** No sé si el error de HPFS se debe a que el volumen estaba
  montado o a otra causa.
- **[OBS]** El `CONFIG.SYS` de la VM tiene `/AUTOCHECK` en las líneas de
  HPFS y JFS (`CONFIG.H9` en la imagen).

Por eso, el criterio «`CHKDSK` sin errores» tiene que decir en qué estado se
comprueba el volumen. Posibilidades, sin elegir ninguna: `CHKDSK` sin `/F`
con el volumen montado y nada más escrito desde el arranque; `CHKDSK` al
arrancar ArcaOS (`/AUTOCHECK`), antes de montar; o dos `CHKDSK` seguidos,
exigiendo que el segundo no informe errores. Se decide al planificar H9c.
