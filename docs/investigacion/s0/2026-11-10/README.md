# Sonda `ARCHIVOS` en ArcaOS (Spec S12, R0), 10 de noviembre de 2026

Salidas crudas de la segunda corrida de `S0.CMD J` (binario del commit
`af4f213`), recolectadas con `scripts/s0-collect.sh 2026-11-10`. La
cabecera informa la versión 20.45 de `DosQuerySysInfo`. Es una observación
de ArcaOS, no documentación de IBM, y no establece Warp 3, Warp 4 ni
os2sel4.

- **Sistemas de archivos.** Los casos 1 a 5 y 7 corrieron en
  `C:\var\temp\S0ARCH\`. El usuario debe anotar el sistema de archivos de
  esa unidad (JFS, HPFS o FAT); hasta entonces queda **pendiente**. El caso 6
  corrió en FAT, sobre la imagen de disquete de 1,44 MB `S12-LLENO.IMG`
  conectada como `A:`. Lo observado vale solo para esos sistemas de archivos
  y para archivos regulares (D-254, 5).
- **Corridas.** En la primera corrida (mismo día, binario de `75ac746`), la
  carpeta de trabajo no existía y solo el caso 6 dejó datos válidos;
  `corrida1/ARCHIVOS-LLENO.TXT` es esa salida. Es idéntica, salvo la
  cabecera y la línea de la carpeta, a `ARCHIVOS-LLENO.TXT` de la segunda.
  Las demás salidas de la primera corrida no se versionan
  (`out/s12-r0-corrida1/`).
- `RECOLECCION.txt` nombra además `DLLSCAN-RESUMEN.txt`,
  `DOSCALL1-ORDINALES.txt` y los fixtures de EXEPACK. `s0-collect.sh` los
  generó a partir de restos de corridas anteriores en la carpeta compartida.
  Los dos resúmenes se quitaron de esta fecha porque no son de esta corrida.
  Los fixtures quedaron sin cambios en git.

Los nombres de los códigos salen de `bseerr.h` del Toolkit 4.5: 5
`ERROR_ACCESS_DENIED`, 12 `ERROR_INVALID_ACCESS` y 32
`ERROR_SHARING_VIOLATION` (líneas 59–104 del fragmento indexado), 110
`ERROR_OPEN_FAILED` y 112 `ERROR_DISK_FULL` (líneas 150–193).

## Para la revisión antes de R1

### Falta de espacio (caso 6; D-254, 1)

**Observado.** En las dos corridas, la sonda llenó el disquete hasta
1 457 664 bytes (`0x163E00`) con 22 escrituras de 64 KB, 3 de 4 KB y 7 de
512 bytes. La primera escritura de cada tamaño que no cabía, y una de 1 byte
con el disco ya lleno, devolvió **APIRET 0 con `pcbActual` = 0**. En los
cuatro casos, la posición y el tamaño del archivo después de la llamada son
los mismos que antes. `DosClose` y `DosDelete` devolvieron 0.

**Contraste con la documentación.** Coincide con `cp1.inf` («no escribe
ningún byte y `pcbActual` vuelve en cero»). Contradice a `addendum.inf`, que
agrega «se devuelve un error», aunque esa entrada describe el sistema de
archivos crudo. ArcaOS no devolvió 112 (`ERROR_DISK_FULL`).

**Lo que no se sabe.** Si JFS o HPFS se comportan igual que FAT. Si un
escritor que no comprueba `pcbActual` puede distinguir esta situación de
otra con APIRET 0.

**Decisión pendiente (D-254, 1).** El «código de error» por falta de espacio
es 0, y la señal es `pcbActual` = 0 sin cambios en el archivo. Hay que
decidir si `files` imita ese contrato o devuelve un código, por ejemplo 112,
como desviación documentada.

### Matriz de compartir (caso 1; D-254, 2)

**Observado.** De las 144 combinaciones, 25 se permiten (APIRET 0) y 119 se
deniegan con 32 (`ERROR_SHARING_VIOLATION`). La matriz desde el mismo
proceso es idéntica, celda por celda, a la matriz desde un proceso hijo.
Después de `DosClose` del primer handle, las 119 aperturas denegadas
proceden en los dos casos (APIRET 0).

Filas: modo y acceso del handle abierto. Columnas: modo y acceso de la
segunda apertura. `drw`, `dw`, `dr` y `dn` son `OPEN_SHARE_DENYREADWRITE`,
`DENYWRITE`, `DENYREAD` y `DENYNONE`; `r`, `w` y `rw` son los accesos.
0 = permitida; 32 = denegada.

| | drw_r | drw_w | drw_rw | dw_r | dw_w | dw_rw | dr_r | dr_w | dr_rw | dn_r | dn_w | dn_rw |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| drw_* | 32 | 32 | 32 | 32 | 32 | 32 | 32 | 32 | 32 | 32 | 32 | 32 |
| dw_r | 32 | 32 | 32 | 0 | 32 | 32 | 32 | 32 | 32 | 0 | 32 | 32 |
| dw_w | 32 | 32 | 32 | 32 | 32 | 32 | 0 | 32 | 32 | 0 | 32 | 32 |
| dw_rw | 32 | 32 | 32 | 32 | 32 | 32 | 32 | 32 | 32 | 0 | 32 | 32 |
| dr_r | 32 | 32 | 32 | 32 | 0 | 32 | 32 | 32 | 32 | 32 | 0 | 32 |
| dr_w | 32 | 32 | 32 | 32 | 32 | 32 | 32 | 0 | 32 | 32 | 0 | 32 |
| dr_rw | 32 | 32 | 32 | 32 | 32 | 32 | 32 | 32 | 32 | 32 | 0 | 32 |
| dn_r | 32 | 32 | 32 | 0 | 0 | 0 | 32 | 32 | 32 | 0 | 0 | 0 |
| dn_w | 32 | 32 | 32 | 32 | 32 | 32 | 0 | 0 | 0 | 0 | 0 | 0 |
| dn_rw | 32 | 32 | 32 | 32 | 32 | 32 | 32 | 32 | 32 | 0 | 0 | 0 |

La fila `drw_*` resume las tres filas `drw_r`, `drw_w` y `drw_rw`, que son
iguales.

**Contraste con la hipótesis.** La hipótesis de dos sentidos de D-254 (2)
predice exactamente las 144 celdas: la apertura nueva procede solo si el
modo de los handles abiertos permite su acceso y si su propio modo permite el
acceso que esos handles ya tienen. La comparación es un cálculo sobre la
salida, no una prueba de la sonda.

**Lo que contradice la documentación.** `addendum.inf` dice que el modo
restringe a «otros procesos». En ArcaOS restringe igual a otra apertura del
mismo proceso, como advertía `dos12.hlp`, que no está en el corpus.

**Lo que no se observó.** Más de dos aperturas a la vez. Un handle heredado
por un hijo: los handles del padre se abrieron con `OPEN_FLAGS_NOINHERIT`.
`DosDupHandle`.

### Concurrencia: intercalado y posiciones (casos 2 a 5; D-254, 3 y 6)

**Observado: ninguna corrida tuvo solapamiento.** En las 126 corridas
(6 fases, cada una una vez y 20 veces más con el hilo de carga), un
escritor vio al otro «sin empezar» (0) antes y después de su `DosWrite`, y
el otro lo vio «terminado» (2) en los dos puntos. Las dos llamadas nunca
estuvieron en curso a la vez. El hilo de carga corrió (`vueltas_no_cero=1`)
y las 20 repeticiones se completaron en las dos variantes.

| Fase | Corridas | Con solapamiento | Orden w1 → w2 | Orden w2 → w1 |
| --- | --- | --- | --- | --- |
| `mismo_64k` | 21 | 0 | 21 | 0 |
| `mismo_1m` | 21 | 0 | 20 | 1 |
| `propios_cero_64k` | 21 | 0 | 20 | 1 |
| `propios_cero_1m` | 21 | 0 | 21 | 0 |
| `proceso_cero_64k` | 21 | 0 | 20 | 1 |
| `proceso_cero_1m` | 21 | 0 | 21 | 0 |

**Consecuencia para la atomicidad.** Por la regla de la revisión del
diseño, una ausencia de intercalado solo cuenta como evidencia en las
corridas con solapamiento, y no hubo ninguna. Esta corrida **no aporta
evidencia sobre la atomicidad** entre hilos ni entre procesos (D-254, 6).
Que no hubiera intercalado (`saltos=0` en todas) es la consecuencia de
llamadas que no compitieron.

**Posiciones y contenido, en las 126 corridas.** Todas las llamadas
devolvieron 0 y escribieron todos los bytes pedidos.
- Con el mismo handle (`mismo`), el segundo escritor escribió a
  continuación del primero. El archivo mide el doble del tamaño (`0x20000`
  o `0x200000`), con un segmento entero de cada escritor, y la posición
  final del handle compartido es ese total.
- Con handles propios desde 0, en otro hilo (`propios_cero`) o en otro
  proceso (`proceso_cero`), el segundo escritor sobrescribió al primero
  desde la posición 0. El archivo mide un tamaño y contiene solo al último
  escritor. La posición de cada handle es el tamaño escrito por ese handle:
  la escritura del otro no la movió.

**Lo que se infiere, sin demostrar.** La VM tiene un solo procesador: la
fila `SYSINFO` da 1 en el índice 26, aunque esta corrida no lo registró. Con
un procesador, cada `DosWrite` sobre un archivo en caché terminó sin ceder
la CPU, ni siquiera ante un hilo de carga de la misma prioridad.

**Decisiones pendientes.** Para decidir D-254 (3) hace falta evidencia con
solapamiento, o aceptar que no la hay. Opciones para el diseño:
1. Repetir la sonda en una VM con dos o más procesadores, sin cambiar el
   código.
2. Forzar llamadas que bloqueen, por ejemplo con
   `OPEN_FLAGS_WRITE_THROUGH` o con escrituras mayores que la caché. Eso
   exige cambiar la sonda.
3. Decidir sin esta evidencia. Por ejemplo, un servidor síncrono que
   serializa cada `DosWrite` completo, que es lo que se observó y lo que
   D-254 (3) prefiere.

### Casos básicos (caso 7)

**Observado** (`ARCHIVOS-BASICOS.TXT`):
- **`pulAction`.** Crear da 2, abrir un archivo existente da 1 (también
  con `OPEN_ACTION_CREATE_IF_NEW` y `OPEN_ACTION_OPEN_IF_EXISTS` a la vez), y
  reemplazar da 3 con tamaño final 0.
- **Escribir y leer.** `DosWrite` de 10 bytes deja la posición en 10.
  `cbWrite` = 0 devuelve 0 con `pcbActual` = 0 y no mueve la posición.
  `cbRead` = 0 devuelve 0 con `pcbActual` = 0. Pedir 100 bytes de un
  archivo de 10 devuelve 0 con `pcbActual` = 10 y los datos escritos. Leer
  en el fin devuelve 0 con `pcbActual` = 0.
- **Aperturas que fallan.** Un archivo existente con
  `OPEN_ACTION_FAIL_IF_EXISTS` da 110. Un archivo inexistente sin
  `OPEN_ACTION_CREATE_IF_NEW` da 110. Al fallar, `DosOpen` escribe 0 en el
  handle y un valor sin significado en `pulAction` (`0xFFFF` o `0x5975`).
- **Solo lectura.** `DosWrite` sobre un handle de solo lectura da 5, con
  `pcbActual` = 0 y sin mover la posición. Reemplazar con `cbFile` = 100 y
  acceso de solo lectura da 5.
- **Modos inválidos.** Modo de compartir 0 o `0x50`, o acceso 3, dan 12.
- **Handle 0.** `DosClose(0)` devuelve 0. La apertura siguiente recibe el
  handle 0, que lee y escribe con normalidad; otra apertura recibe el 3.

**Contraste.** Coincide con `cp1.inf` en `pulAction`, en la lectura corta,
en el fin del archivo, en `cbWrite` = 0, en `cbRead` = 0 y en que un handle 0
es válido. Los códigos 110, 5 y 12 no están escritos para esas situaciones;
110 y 5 figuran en la lista de retornos de `DosOpen` (fila «DosOpen,
ordinal 273») y 12 no.

**Observado en la primera corrida, sin la carpeta de trabajo.** Los mismos 5
y 12 salieron aunque la ruta no existía, y las demás aperturas dieron 3.
Indica que ArcaOS valida los modos antes de buscar la ruta. Es una
observación de una corrida con la ruta inexistente, no un orden de
validación establecido.
