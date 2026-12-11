# H9a R1: plantilla limpia, reconstrucción y validación en ArcaOS

- Spec H9, sección «H9a», ronda R1. Decisiones: D-322, D-329, D-330 y
  D-331 (6). Incertidumbres que cierra: A1 y A4.
- Fechas: 9 y 10 de diciembre de 2026. Código de la corrida de `ci.sh
  --run`: `e38bbac`.
- Estado: **R1 completa, para revisión.** Quedan dos preguntas para el
  promotor (sección 8).
- Rótulos: **[OBS]** es lo observado, con la ruta de la evidencia;
  **[OBS-P]** es lo que informó el promotor; **[INF]** es lo que infiero;
  **[DESC]** es lo que no sé.

**Resumen.** La plantilla dispersa (57 sectores, 29 KB) está en
`test/fixtures/h9/plantilla/` y no tiene código de arranque. La imagen
reconstruida (SHA-256 `003e0f25…`) montó en `E:` en ArcaOS, con los tres
archivos conocidos intactos y `CHKDSK` sin errores (A1), y ArcaOS no
escribió nada en ella. Para que `COPY` cree `EA DATA. SF` hizo falta 4OS2
con comodín desde `C:`, así que la plantilla salió de tres sesiones sobre la
misma imagen (sección 3).

## 1. Lo pedido

1. Una imagen de ceros del tamaño de la de R1 de H9, su descriptor y las
   instrucciones para una sesión limpia en ArcaOS: MiniLVM, `FORMAT E:
   /FS:FAT`, archivos conocidos propios (uno de varios clústeres y uno con
   nombre largo, D-330).
2. Una herramienta del anfitrión que extraiga los sectores distintos de
   cero, ponga a cero los bytes 0x3E a 0x1FD del sector de arranque de la
   partición y versione la plantilla con su reconstrucción determinista,
   su SHA-256, los sectores autorizados y la comprobación de que no tiene
   código de IBM.
3. La validación en ArcaOS de una copia de la imagen reconstruida (A1) y el
   registro de A4.
4. Este informe, la línea de base y `ci.sh --run` en verde.

## 2. Imágenes

Todas están en `out/discos-h9a/` (no versionado). Sus SHA-256, con fecha y
hora, están en `arcaos/imagenes-sha256.txt`.

| Imagen | Archivo | SHA-256 | Uso |
| --- | --- | --- | --- |
| (1) | `ceros.img` | `e74b4f46…358b21e` | Referencia de ceros; nunca se conectó |
| (2) | `arcaos/h9a-arcaos.img` | `e74b4f46…` antes, `2d9316dd…` después | Primera sesión |
| (3) | `arcaos/h9a-arcaos-vuelta.img` | `2d9316dd…` | Copia de (2) al volver |
| (4) | `arcaos/h9a-arcaos-2.img` | `2d9316dd…` antes, `9c070ee9…` después | Segunda y tercera sesión |
| (5) | `arcaos/h9a-arcaos-2-vuelta.img` | `9c070ee9…` | Copia de (4) al volver; fuente de la plantilla |
| (6) | `validacion/h9a-reconstruida.img` | `003e0f25…` | Reconstruida desde la plantilla |
| (7) | `validacion/h9a-validacion.img` | `003e0f25…` antes y después | Copia de (6) validada en ArcaOS |

- **[OBS]** Cada imagen se conectó a una sola VM, de a una. Las imágenes
  devueltas y sus copias quedaron en solo lectura; el análisis se hizo
  sobre copias de trabajo (`arcaos/trabajo/`).
- **[OBS]** El descriptor se creó con la geometría 255/16/63. VirtualBox
  la conservó y, al desconectar el disco, agregó las líneas `bios*` con
  los mismos valores (`arcaos/descriptor-A5.txt`, `descriptor-C2.txt`,
  `descriptor-sesion3.txt`).

## 3. Sesiones en ArcaOS

El registro de cada sesión está en `arcaos/registro-promotor.md`, que
transcribe las capturas (no están en el repositorio). Las salidas están en
`arcaos/salidas/`.

### 3.1 Primera sesión (4OS2): volumen, FAT y dos archivos

- **[OBS]** MiniLVM creó una partición primaria de 125 MB y el volumen
  compatible `E: H9A` en `[ D2 ]` (`LVM2.TXT`).
- **[OBS]** `FORMAT E: /FS:FAT` pidió confirmación y etiqueta, y dejó
  64 110 unidades de 2048 bytes, con el número de serie D185-DC03.
  `CHKDSK` informó cero errores antes y después de copiar (`CHK1.TXT`,
  `CHK2.TXT`).
- **[OBS]** `H9A.TXT` y `VARIOS.TXT` se copiaron desde la carpeta
  compartida (`Y:`). `COPY Y:\H9A\NOMBRE-LARGO-H9A.TXT E:\` falló con
  `SYS0206: The file name or extension is too long.`
- **[OBS]** Comparada con la imagen de ceros, la imagen difiere en 51
  sectores, todos antes del 646: sectores 0 y 62, sector de arranque, FAT,
  directorio raíz y los clústeres 2 a 13 (`arcaos/analisis-sesion1.txt`).
  No hay restos de HPFS ni de JFS.
- **[OBS]** El MBR es idéntico byte a byte al de R1 de H9: una entrada de
  tipo 0x06, activa, en LBA 63, con 256 977 sectores; los bytes 444 y 445
  son 0x33 0xCC. El sector 62 tiene la estructura de R1, con `[ D2 ]`, la
  letra `E` y el nombre `H9A`; sus valores de 32 bits sin identificar
  cambiaron.

### 3.2 Segunda sesión (`CMD.EXE`)

- **[OBS]** `COPY C:\H9A\NOMBRE*.TXT E:\`, con comodín y desde `C:` (JFS),
  falló con `SYS0206`. La imagen no cambió (`2d9316dd…` antes y después).
- **[OBS]** `NOMBRE-LARGO-H9A.TXT` llegó a `C:` desde la carpeta compartida
  y volvió a ella con el mismo SHA-256.

### 3.3 Tercera sesión (4OS2)

- **[OBS]** `COPY C:\H9A\NOMBRE*.TXT E:\` en 4OS2 mostró
  `C:\H9A\NOMBRE-LARGO-H9A.TXT => e:\NOMBRE-L.TXT` y copió el archivo.
- **[OBS]** En la imagen (`arcaos/analisis-sesion3.txt`):
  - la entrada de `NOMBRE-L.TXT` tiene la palabra 0x14 en 1;
  - `EA DATA. SF` tiene 4096 bytes, los atributos 0x27 y un registro
    `.LONGNAME` con `NOMBRE-LARGO-H9A.TXT`;
  - frente a la imagen (3) cambiaron 9 sectores: las dos FAT (LBA 64 y
    315), el directorio raíz (566) y los clústeres 14 a 16 (LBA 646 y 650
    a 654).
- **[OBS]** `CHKDSK` informa 3 archivos de usuario, 4096 bytes en
  atributos extendidos y ningún error (`CHK6.TXT`).
- **[OBS-P]** La primera sesión usó 4OS2 y la segunda `CMD.EXE`.

| Intérprete | Comodín | Origen | Resultado |
| --- | --- | --- | --- |
| 4OS2 | No | `Y:` (carpeta compartida) | `SYS0206` |
| `CMD.EXE` | Sí | `C:` (JFS) | `SYS0206` |
| 4OS2 | Sí | `C:` (JFS) | `NOMBRE-L.TXT` y `EA DATA. SF` |

- **[INF]** En ArcaOS 5.0.8, quien acorta el nombre y escribe `.LONGNAME`
  es `COPY` de 4OS2; `cp2.inf` (`toc:881`) pone esa tarea en la aplicación
  que escribe el archivo. **[DESC]** No sé si 4OS2 lo hace por el comodín o
  por el origen en `C:`: esa combinación no se probó.

### 3.4 Desvíos de las instrucciones

- La plantilla no sale de una sola sesión sino de tres sobre la misma
  imagen. Entre la primera y la tercera, la imagen solo recibió la copia
  del tercer archivo; la segunda no la cambió. No hubo HPFS, JFS ni
  archivos de ArcaOS en `E:` (sección 4.3).
- En la tercera sesión, el promotor ejecutó `e:`, `dir` y `c:` de forma
  interactiva; `dir` solo lee. La captura no muestra el `VER` del paso 1;
  el título de la ventana muestra el logotipo de 4OS2.

## 4. Plantilla

### 4.1 Contenido

`scripts/h9a_plantilla.py extraer` sobre la imagen (5) escribió
`test/fixtures/h9/plantilla/`:

- `sectores.bin`: los 57 sectores distintos de cero (29 184 bytes);
- `indice.txt`: los 7 rangos (LBA 0; 62 a 64; 315; 566; 598; 602 a 646;
  650 a 654) y el total de 257 040 sectores;
- `sha256.txt`: el SHA-256 de la imagen reconstruida,
  `003e0f259f7521f0c09cc18fd06f1227aaa0a8065dbd09c745c9a24987e4b91b`;
- `autorizados.txt`: los sectores autorizados (sección 4.4).

`test/fixtures/h9/.gitattributes` impide que git convierta los fines de
línea de la plantilla y de los archivos conocidos.

### 4.2 Código de arranque

- **[OBS]** La reconstrucción difiere de la imagen (5) solo en el sector 63
  (sector de arranque de la partición): 369 bytes, de 0x41 a 0x1E3, todos
  dentro de 0x3E a 0x1FD. La firma 0x55AA y los bytes 0 a 0x3D (salto,
  `IBM 4.50` y el BPB) se conservan.
- **[OBS]** El sector 0 no tiene código de arranque: los bytes 0 a 443 son
  cero. Los bytes 444 y 445 (0x33 0xCC) se conservan; **[DESC]** no sé qué
  son. La comprobación admite exactamente esas dos posiciones.

### 4.3 Comprobación (`comprobar`, 21 puntos en verde)

`scripts/h9a_plantilla.py comprobar test/fixtures/h9/plantilla
test/fixtures/h9/conocidos` comprueba:

- que la reconstrucción tiene el SHA-256 registrado y 257 040 sectores;
- que el sector 0 no tiene código y que el sector de arranque tiene en
  cero los bytes 0x3E a 0x1FD, los dos con la firma 0x55AA;
- que las dos FAT son iguales;
- que **todo sector distinto de cero** está en una zona conocida: MBR,
  sector 62 (LVM), sector de arranque, FAT, directorio raíz o un clúster de
  una entrada del directorio raíz; y que ningún clúster ocupado está sin
  dueño;
- que los archivos del volumen son solo los tres conocidos, con el mismo
  contenido que `test/fixtures/h9/conocidos/`, más `EA DATA. SF` con
  `.LONGNAME` (D-330);
- que los sectores autorizados son coherentes con el MBR, están libres en
  la FAT, fuera de toda zona ocupada y en cero.

`test/host/test_h9a_plantilla.py` (8 pruebas, en `scripts/test-host.sh`)
comprueba la plantilla versionada, que dos reconstrucciones son iguales y
que cada mutación es detectada por la comprobación que le corresponde:
código en el sector 0, código en el sector de arranque, un sector fuera de
zona, un sector autorizado distinto de cero, un archivo conocido alterado y
un SHA-256 distinto.

- **[INF]** «Sin código de IBM» se comprueba por exclusión: los únicos
  bytes de ArcaOS en la plantilla son estructuras de datos (MBR sin código,
  sector de LVM, encabezado y BPB, FAT, directorio y `EA DATA. SF`). La
  herramienta no puede distinguir código de datos dentro de esas zonas.

### 4.4 Sectores autorizados

- Regla: los 16 clústeres libres consecutivos desde el primero libre a
  partir del clúster 1024, lejos de los ocupados (2 a 16).
- **[OBS]** Resultado: clústeres 1024 a 1039; LBA absoluto 4686 a 4749;
  LBA relativo a la partición 4623 a 4686 (64 sectores, todos en cero).
- El contenido esperado es cero. La prueba integrada de R3 los lee con la
  vista de la partición (relativo) y el anfitrión los compara en absoluto.

### 4.5 El MBR frente a las reglas de D-331 (5)

- **[OBS]** Firma 0x55AA; entrada 0 de tipo 0x06; entradas 1 a 3 en cero;
  inicio 63, mayor que 62; fin 63 + 256 977 = 257 040, igual al número de
  sectores del disco. La plantilla cumple las cinco reglas.

## 5. Validación en ArcaOS (A1) y archivos copiados (A4)

Registro en `validacion/registro-promotor.md`; salidas en `validacion/`.

- **[OBS] A1 se cumple.** Con la copia (7) conectada:
  - LVM muestra `E: H9A`, compatible, con sistema de archivos FAT16, en la
    partición primaria de `[ D2 ]` (`LVM-V.TXT`);
  - `DIR E:` lista los tres archivos y `DIR E: /A` agrega `EA DATA. SF`
    (`DIR-V.TXT`, `DIRA-V.TXT`);
  - `TYPE` muestra el texto esperado de `H9A.TXT` y de `NOMBRE-L.TXT`;
  - `CHKDSK E:` sin `/F` informa 3 archivos de usuario, 4096 bytes en
    atributos extendidos y ningún error (`CHK-V.TXT`).
- **[OBS]** La copia (7) tiene después de la sesión el mismo SHA-256 que
  antes y es idéntica byte a byte a la reconstruida (6): montar, listar,
  leer y comprobar no escribieron nada en el volumen.
- **[OBS] A4 se cumple** en los dos sentidos. Los tres archivos copiados
  de `E:` a la carpeta compartida tienen los SHA-256 del repositorio
  (`validacion/sha256-archivos-copiados.txt`). Los copiados del Mac a
  `E:` por la carpeta compartida tienen en la imagen los mismos SHA-256
  (sección 4.3).
- **[OBS]** Al copiar `NOMBRE-L.TXT` a la carpeta compartida, `COPY`
  informó que descartó los atributos extendidos porque el destino no los
  admite. El archivo quedó como `NOMBRE-L.TXT`, sin el nombre largo.
- **[INF]** La carpeta compartida no transporta atributos extendidos de
  OS/2. Por eso el atributo `com.apple.provenance` de macOS no llegó a la
  imagen: `EA DATA. SF` solo tiene el registro `.LONGNAME`.

## 6. Incertidumbres de H9a

| Id | Estado |
| --- | --- |
| A1 | Cerrada: ArcaOS monta la imagen con el código de arranque en cero, lista y lee los archivos, y `CHKDSK` no informa errores (sección 5). |
| A2 | Abierta, para R3. |
| A3 | Abierta, para R3. |
| A4 | Cerrada: los archivos pasan por la carpeta compartida sin alterarse, en los dos sentidos; los atributos extendidos no pasan (sección 5). |

Nuevas, sin cierre previsto:

- **[DESC]** Qué son los bytes 0x33 0xCC del MBR y los valores de 32 bits
  sin identificar del sector 62.
- **[DESC]** Si 4OS2 acorta los nombres por el comodín o por el origen.

## 7. Cierre

- **[OBS]** Línea de base: `out/baseline-H9a-R1/`, las 83 salidas de la
  corrida `ci.sh --run` del cierre de R1 de H9 (`ecf5015`), guardadas
  antes de esta ronda. Desde entonces el código no cambió; esta ronda
  agrega una herramienta del anfitrión, una prueba de Python y datos.
- **[OBS]** `scripts/ci.sh --run` sobre `e38bbac` terminó en `ci: OK`
  (`ci-run-cierre.txt`): `test-host` con 129 comprobaciones, incluidas las
  8 pruebas de `test_h9a_plantilla.py`; builds de A y B; análisis y
  arquitectura sin hallazgos nuevos; corridas en A (QEMU) y B (Fusion). La
  VM de ArcaOS estaba apagada.
- **[OBS] Comparación con `out/baseline-H9a-R1/`**
  (`compare-baseline-resumen.txt`): de 82 archivos, 79 son iguales con las
  reglas de `scripts/compare-baseline.py`. Los otros 3 tienen solo
  variaciones de medición y de tiempo ya aceptadas en H8 (informe de H8,
  R6) y en R1 de H9. Lo comprobé línea por línea:
  - `A-h6s.com1`: el COM1 nuevo es prefijo exacto del de la línea de base,
    con menos redibujos;
  - `B-h6b.com2`: 3 líneas, la calibración `time: tsc hz` y los ns de
    `ldt cerrojo`;
  - `B-h6bk.com2`: 105 líneas, la calibración `time: tsc hz` y 104 líneas
    `S0 VIOKBD.*` (95 `car_*` y 9 `tecla_*`) que difieren solo en los bytes
    6 y 7 del campo `bytes`, que es la marca de tiempo.
- **[OBS]** El COM1 de las demás imágenes no cambió.

## 8. Preguntas para el promotor

1. **`docs/fuentes.md` (D-321).** La herramienta usa campos del MBR, del
   BPB y de la entrada de directorio, con las posiciones observadas en R1
   de H9. D-321 pide registrar cada campo en `docs/fuentes.md`. Recomiendo
   registrarlos en R2, junto con `lib/bloques/particion.c`, que usa los
   mismos campos del MBR, porque así cada entrada cita a la vez el código
   del sistema y el de las pruebas. La alternativa es registrarlos ahora,
   para la herramienta.
2. **Instrucciones de ArcaOS en H9b y H9c.** Las copias que deban crear
   `EA DATA. SF` necesitan 4OS2 con comodín desde `C:`. Propongo dejarlo
   escrito en las instrucciones de esas rondas, sin cambiar la Spec.

## 9. Evidencia

| Archivo | Contenido |
| --- | --- |
| `arcaos.md`, `arcaos-2.md`, `arcaos-3.md` | Instrucciones de las tres sesiones |
| `arcaos/registro-promotor.md` | Transcripción de las capturas de las tres sesiones |
| `arcaos/salidas/` | `LVM`, `CHK` y `DIR` de las tres sesiones |
| `arcaos/analisis-sesion1.txt`, `analisis-sesion3.txt` | Salida de `scripts/h9r1_arcaos.py` contra la imagen de ceros |
| `arcaos/descriptor-*.txt` | Descriptor VMDK antes, durante y después |
| `arcaos/imagenes-sha256.txt` | SHA-256 de cada imagen, con fecha y hora |
| `validacion.md` | Instrucciones de la validación |
| `validacion/` | Registro, salidas y SHA-256 de los archivos copiados |
| `ci-run-cierre.txt`, `compare-baseline-resumen.txt` | `ci.sh --run` del cierre y su comparación con `out/baseline-H9a-R1/` |
