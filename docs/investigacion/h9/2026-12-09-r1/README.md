# H9 — R1: evidencia (en espera de ArcaOS)

Estado: **en espera de ArcaOS.** Los puntos 3 y 5 dependen de pasos que
hace el usuario en la VM de ArcaOS; las instrucciones están en `arcaos.md`.
Los puntos 1, 2, 6, 7 y 8 están hechos. En el punto 4, FAT16 es solo un
candidato preliminar: el formato no se puede elegir antes de tu decisión
sobre su procedencia (sección 7). R1 se cierra con `scripts/ci.sh --run` en
verde y la evidencia versionada (D-293), cuando vuelva la imagen de ArcaOS.

**Resumen.** El IDE del canal primario funciona en A (QEMU) y en B
(Fusion) con la configuración del proyecto, así que D-319 se cumple. En las
dos configuraciones, la IRQ 14 se atribuye al pin de la MADT con los pasos
de D-326. El patrón escrito por la sonda se lee desde el anfitrión después
de apagar. Cada sector cuesta entre 1,2 ms y 1,4 ms, casi todo en la
transferencia por el puerto de datos. Para la estructura en disco, el corpus
solo tiene una descripción parcial de FAT, en un documento interno de
servicio de IBM; no hay nada de HPFS, JFS ni LVM.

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
| `arcaos/h9-arcaos.img` | (3) Copia para ArcaOS | `43997bac…` (copia de la base) | en espera |
| `arcaos/h9-arcaos-vuelta.img` | (4) Copia de (3) al volver de ArcaOS | en espera | — |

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

## 5. ArcaOS — punto 3 (en espera)

Las instrucciones están en `arcaos.md`. La copia (3) está preparada:
`out/discos-h9/arcaos/h9-arcaos.img`, con su descriptor `h9-arcaos.vmdk`.
La VM de ArcaOS tiene un controlador IDE PIIX4: su disco está en el puerto
0, dispositivo 0, y el CD en el puerto 1, dispositivo 0. El puerto 0,
dispositivo 1, está libre.

Queda por registrar:
- cómo ve ArcaOS el disco y qué geometría le dan VirtualBox y LVM;
- qué necesita para asignarle una letra, en especial la información de LVM;
- qué formatos puede crear y validar con `FORMAT` y `CHKDSK`.

Esta sección no se completa con inferencias (precisión D).

## 6. Comparación de formatos — punto 4 (D-321)

### 6.1 Documentación primaria en el corpus

Las consultas, los localizadores, los resultados negativos, la cobertura y
los controles positivos están en `corpus-consultas.md`. El plan E7 no tenía
cobertura temática para sistemas de archivos, y E7 no tiene hallazgos sobre
ellos.

| Formato | Lo documentado en el corpus | Estructura en disco |
| --- | --- | --- |
| FAT | **Interfaz:** campos de `BIOSPARAMETERBLOCK` (`OS2DOC/cp/cp2.inf`, desde `toc:17`); `FDATE` y `FTIME` «for directory entry» (`cp2.inf`, `toc:202` y `toc:367`); reglas de nombres (`os2powerpc/APIREF.INF`, `toc:1021`). **Estructura:** *OS/2 Filesystem Debuging notes* (`OS2DOC/filesys/FILESYS.HTM`, sección «FAT»), documento interno de servicio de IBM. | **Parcial:** áreas del disco, datos del encabezado, entrada de directorio de 0x20 bytes (nombre, extensión, primer clúster en 0x1A, tamaño en 0x1C) y valores de las entradas de FAT. Faltan los desplazamientos del BPB en el sector de arranque, los atributos, la fecha y la hora en la entrada, el empaquetado de FAT12 y el límite entre FAT12 y FAT16. |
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
| ArcaOS como oráculo | En espera de ArcaOS (sección 5) | En espera de ArcaOS | En espera de ArcaOS | No: ArcaOS no lo lee |
| Documentación primaria en el corpus | La interfaz, más una estructura parcial en un documento interno de IBM | Solo nombres de estructuras | Solo uso | No hace falta |
| PFS de lectura, estimado **[INF]** | 400 a 600 líneas de C | 1500 a 2500 | 3000 o más | 200 a 300 |
| PFS de escritura, adicional **[INF]** | 400 a 700 | 3000 a 5000 | 8000 o más, con el diario | 300 a 500 |
| Uso posterior en C y en la Developer Preview | Intercambio y volúmenes simples; sin EA nativos (OS/2 los guarda en `EA DATA. SF`) | Volumen principal | Volumen principal y discos grandes | Desechable: contradice D-318 («sin formatos desechables») |

- **[INF]** Las líneas son estimaciones mías, para un solo directorio raíz,
  sin EA ni subdirectorios, comparadas con el tamaño de `lib/files`. No
  están medidas.
- **[INF]** Con 257 040 sectores, el volumen sería FAT16. Lo confirmará lo
  que elija `FORMAT` de ArcaOS.

### 6.3 Candidato preliminar

**FAT16 es el candidato preliminar, no una recomendación.** Es el único
formato que no es desechable (D-318), tiene en el corpus su interfaz y
parte de su estructura, y cabe en H9b y H9c. HPFS y JFS son más fieles a
ArcaOS, pero no tienen estructura documentada en el corpus y costarían de
cinco a diez veces más. Para pasar de candidato a recomendación falta:

- tu decisión sobre la procedencia del formato (sección 7);
- que ArcaOS cree y valide FAT sobre la imagen (sección 5).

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
| B. Usar las fuentes del corpus | Implementar FAT con lo que documenta el corpus. `OS2DOC/filesys/FILESYS.HTM` (sección «FAT», bloques 28 a 55) cubre las cinco áreas del disco, los datos del encabezado (número de FAT, sectores reservados, sectores por FAT, entradas del directorio raíz y sectores por clúster), la fórmula del comienzo del directorio raíz, la entrada de directorio de 0x20 bytes (nombre en 0, extensión en 8, primer clúster en 0x1A y tamaño en 0x1C) y los valores de las entradas de FAT de 12 y 16 bits. `cp2.inf` agrega los campos del BPB (`toc:17`), `FDATE` y `FTIME` (`toc:202` y `toc:367`). Falta: los desplazamientos del BPB en el sector de arranque, los atributos, la fecha y la hora dentro de la entrada, el empaquetado de las entradas de 12 bits, el límite entre FAT12 y FAT16 y la firma del sector de arranque. | No aplica: las fuentes del corpus son válidas, curadas por el promotor; se citan con su localizador según E7. | Una entrada en `docs/fuentes.md` por cada campo usado, con su localizador; y otra opción (A o D) para lo que falta. |
| C. Agregar al corpus una especificación pública que no es de IBM | Por ejemplo, la especificación de FAT publicada por su fabricante. | Medio: no es de IBM, así que exige enmendar o aclarar D-04. Describe el formato de otro sistema, que puede diferir del comportamiento de OS/2. | Una enmienda de D-04; ingresar el documento al corpus con su procedencia; y cotejar con ArcaOS (opción A) cada diferencia con OS/2. |
| D. Conseguir documentación pública de IBM que no está en el corpus | Las obras que citan los documentos del corpus: *DOS Technical Reference* (IBM), *OS/2 V2.0 Design Workbook: Volume 10* e *Installable File Systems for OS/2*. | Bajo, si son públicas y de IBM. | Encontrarlas, comprobar que son públicas e ingresarlas al corpus. **[DESC]** No sé si existen copias públicas. |
| E. Formato propio | Diseñar un formato de os2sel4. | Ninguno. | Nada, pero contradice D-318 (sin formatos desechables) y pierde a ArcaOS como oráculo. |

- Las opciones se pueden combinar. Por ejemplo, A más B: la observación
  confirma lo que dicen las fuentes del corpus y cubre lo que les falta.
- Para HPFS y JFS, solo A, C y D son posibles, y para JFS solo A y C: el
  corpus no tiene nada de su estructura.

## 8. MBR y LVM — punto 5 (en espera)

Se completará con la imagen (4), la copia de (3) al volver de ArcaOS,
comparando byte a byte el sector 0 y cualquier sector distinto de la base.
Antes de decidir cómo tratar el MBR se registrará la geometría que ven
VirtualBox y LVM (`arcaos.md`). Lo que se sabe hoy:

- **[OBS]** La base no tiene MBR: el sector 0 es todo ceros.
- **[OBS]** La geometría que ve el invitado cambia con la máquina: 255/16/63
  en QEMU, 272/15/63 en Fusion, y 16/255/63 en el descriptor.
- **[DESC]** No sé qué escribe ArcaOS en el disco ni si guarda la
  geometría. Si la guarda, la misma imagen podría verse distinta en cada
  máquina (U3).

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

- **[DESC]** No sé dónde van la fecha y la hora dentro de la entrada de
  directorio: el documento del corpus no lo dice (sección 6.1).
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
  arquitectura (18 de antes y 3 de D-326) (`ci-cddf067.txt`). Se confirmará con `ci.sh --run`
  y la comparación con `out/baseline-H9-R1/` al cerrar R1.

## 12. Evidencia versionada

| Archivo | Contenido |
| --- | --- |
| `A/`, `B/` | Corridas de `scripts/test-h9.sh` sobre `cddf067`: `serial.log`, `com1.log`, `resumen.txt`, `sha256-imagenes.txt`, `commit.txt`, `sha256.txt` y `maquina.txt`; en A, además, `run-qemu.txt`; en B, `os2sel4.vmx` y `B.vmdk` |
| `tcg/` | Prueba de `--disco` con `--tcg`: `serial.log` y la salida de `run-qemu.sh` |
| `imagenes-sha256.txt` | Registro de los SHA-256 de cada imagen, antes y después de cada uso |
| `ci-cddf067.txt` | Resumen de `scripts/ci.sh` sin `--run` sobre el código de `cddf067` |
| `arcaos.md` | Instrucciones para conectar la copia (3) a la VM de ArcaOS |
| `corpus-consultas.md` | Consultas al corpus del punto 4, con localizadores, negativos y cobertura |
