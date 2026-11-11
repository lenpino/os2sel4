# Corrida de `ARCHIVOS` del 11 de noviembre de 2026 (S12 R4)

Grupo J completo (`S0.CMD J`) en ArcaOS 20.45, con la VM en **4
procesadores** (`sistema procesadores=4`, índice 26 de `DosQuerySysInfo`).
Unidad de trabajo `C:` con JFS; disquete FAT de 1,44 MB en `A:` con
`S0_LLENO=A:`. Es observación de ArcaOS, no documentación de IBM, y vale
solo para archivos regulares (D-254, 5). Sonda en el commit `ff3af76`;
variante `FACHADA` en `548e4e6` (revisión de la detención de R4).

Archivos: `ARCHIVOS-BASICOS.TXT`, `-COMPARTIR`, `-HILOS`, `-PROCESOS`,
`-LLENO` y `-FACHADA`.

## Comparación con la corrida del 10 de noviembre

`BASICOS`, `COMPARTIR` y `LLENO` dan los mismos APIRET, acciones,
posiciones y tamaños que `../2026-11-10/`, salvo dos diferencias sin efecto:
- El valor que ArcaOS deja en `pulAction` cuando `DosOpen` falla cambia
  (`0x5975` antes, `0x588D` ahora). No es un valor con sentido: la sonda lo
  inicializa en `0xEEEEEEEE`; según el caso, ArcaOS lo deja, borra los 16
  bits altos (`0x0000EEEE`) o escribe una palabra de 16 bits variable.
- En `LLENO`, la escritura de 512 bytes que no cabe llega 512 bytes antes
  (`tam=0x163C00`, antes `0x163E00`). El resultado es el mismo: APIRET 0 con
  `pcbActual` = 0, sin cambios en el tamaño ni en la posición.

## Concurrencia (casos 2 a 5; D-254, 3 y 6)

Regla del README de la sonda: hubo solapamiento si algún escritor vio al
otro «en curso» (1), o lo vio «sin empezar» (0) al empezar y «terminado»
(2) al terminar.

| Fase | Corridas | Con solapamiento | Con intercalado (`saltos` > 0) |
| --- | --- | --- | --- |
| `mismo_64k` | 21 | 0 | 0 |
| `mismo_1m` | 21 | 1 | 0 |
| `propios_cero_64k` | 21 | 1 | 0 |
| `propios_cero_1m` | 21 | 1 | 0 |
| `proceso_cero_64k` | 21 | 14 | 0 |
| `proceso_cero_1m` | 21 | 17 | 0 |

**Observado.** En las 34 corridas con solapamiento, todas las llamadas
devolvieron 0 con todos los bytes, y ninguna tuvo intercalado:
- `mismo_1m`: dos segmentos enteros, primero el del escritor que empezó
  antes y a continuación el otro (tamaño `0x200000`).
- `propios_cero_*` y `proceso_cero_*`: un solo segmento, entero, del
  escritor que terminó último. El archivo mide un tamaño y la posición de
  cada handle es el tamaño que escribió.

En cada una, un escritor vio al otro en curso al empezar y terminado al
terminar, y el otro lo vio sin empezar al empezar y en curso al terminar:
el primero en marcar «en curso» terminó antes que el segundo.

**Qué casos distinguen serializar de intercalar.** Solo el solapamiento
con el mismo handle, es decir, la única corrida de `mismo_1m`. Con handles
propios, los dos escritores escriben desde 0 el mismo tamaño: el que
termina último cubre todo el archivo tanto si las llamadas se serializan
como si se intercalan por trozos, así que esas 33 corridas no distinguen
los dos modelos (corrección de la revisión de la detención de R4).

**Lo que se infiere, sin demostrar.** Que ArcaOS no intercaló las dos
escrituras de 1 MB con el mismo handle de la corrida de `mismo_1m`. Es
una sola corrida y evidencia, no prueba (D-254, 6): la marca «en curso» se
pone justo antes de la llamada, y el solapamiento de las marcas no
garantiza que las dos llamadas compitieran dentro del sistema de archivos.

**Consecuencia para la spec.** «Riesgos y preguntas abiertas» de S12 pedía
reabrir D-255 (4) con solapamiento sin intercalado. La revisión de la
detención de R4 mantiene D-255 (4), la atomicidad por trozo, y el chat de
diseño registra esta evidencia en D-255.

## Variante `FACHADA` (R4)

Nombres de error: IBM, Toolkit 4.5, `bseerr.h`, líneas 61–63, 73, 142,
164, 175 y 255. Constantes `OPEN_*`: `bsedos.h`, líneas 713–724.

### Bits de `fsOpenMode`

Cada bit solo, sobre `OPEN_SHARE_DENYNONE | OPEN_ACCESS_READONLY` (0x40) y
`OPEN_ACTION_OPEN_IF_EXISTS`, sobre un archivo existente de 10 bytes.

| Bits | Nombre (`bsedos.h`) | APIRET |
| --- | --- | --- |
| 0, 1 | acceso (`WRITEONLY`, `READWRITE`) | 0 |
| 2 | acceso 4 (no definido) | 12 |
| 3 | reservado | 0 |
| 4, 5 | compartir `0x50` y `0x60` (no definidos) | 12 |
| 6 | `DENYNONE` (la base) | 0 |
| 7 | `OPEN_FLAGS_NOINHERIT` | 0 |
| 8, 9 | localidad `SEQUENTIAL`, `RANDOM` | 0 |
| 10 | localidad 4 (no definida) | 87 |
| 11 | reservado | 87 |
| 12 | `OPEN_FLAGS_NO_CACHE` | 0 |
| 13 | `OPEN_FLAGS_FAIL_ON_ERROR` | 0 |
| 14 | `OPEN_FLAGS_WRITE_THROUGH` | 0 |
| 15 | `OPEN_FLAGS_DASD` | 3 |
| 16 | sin nombre | 0 |
| 17 | sin nombre | 87 |
| 18 | `OPEN_FLAGS_NONSPOOLED` | 0 |
| 19 a 27, 29, 31 | sin nombre | 87 |
| 28 | `OPEN_SHARE_DENYLEGACY` | 87 |
| 30 | `OPEN_FLAGS_PROTECTED_HANDLE` | 87 |

Las aperturas que dieron 0 informaron `accion` 1 y el tamaño 10.

### Bits de `fsOpenFlags`

Cada bit solo, sobre `OPEN_ACTION_OPEN_IF_EXISTS` (0x01). El bit 0 es la
base y el bit 4 (`OPEN_ACTION_CREATE_IF_NEW`, 0x11) abre el archivo
existente (acción 1). Todos los demás dan 87: los bits 1 a 3 (0x03, 0x05 y
0x09, acciones «si existe» no definidas), 5 a 7 (acciones «si no existe»
no definidas) y 8 a 31 (reservados).

### Nombres

| Caso | APIRET |
| --- | --- |
| `Q:\X` (unidad inexistente) | 15 `ERROR_INVALID_DRIVE` |
| `<trabajo>\NOEXISTE\X.TMP` | 3 `ERROR_PATH_NOT_FOUND` |
| `<trabajo>\NOEXISTE/X.TMP` | 3 |
| `<trabajo>\B.TMP/` | 3 |
| `""` (nombre vacío) | 2 `ERROR_FILE_NOT_FOUND` |
| `A*.TMP`, `A?.TMP` | 2 |
| `<`, `>`, `\|`, `"`, `:` o 0x01 dentro del nombre | 123 `ERROR_INVALID_NAME` |
| `<trabajo>\.` y `<trabajo>\..` | 5 `ERROR_ACCESS_DENIED` |
| Rutas completas de 259 caracteres (componente de 240) | 0, acción 2 |
| Rutas completas de 260 y 261 caracteres | 206 `ERROR_FILENAME_EXCED_RANGE` |
| Componentes de 255, 256, 260 y 261 (rutas de 274 a 280) | 206 |

Con la carpeta de trabajo de 19 caracteres, el límite que se observa es
el de la ruta completa: 259 caracteres sin el NUL, como `CCHMAXPATH`. La
corrida no separa el límite de un componente: todo componente de 255 o más
ya excedía la ruta.

`abc.tmp` creado y `ABC.TMP` abierto: 0 con acción 1, el mismo archivo.

### Aperturas repetidas y espacio

- `OPEN_SHARE_DENYNONE` sobre el mismo archivo: 60 aperturas proceden y la
  siguiente da 4 `ERROR_TOO_MANY_OPEN_FILES`. Es el límite de handles del
  proceso, no del archivo: la sonda ya tenía abiertos los handles 0 a 2 y
  quizás otros del entorno.
- Un archivo nuevo en `A:` con `cbFile` de 2 MB: 112 `ERROR_DISK_FULL`, y el
  archivo no queda creado (la apertura posterior da 110 y el borrado da 2).

### Lo que no se observó

- `pszFileName` con un puntero inválido, `ulAttribute` y `peaop2` distinto
  de nulo.
- El límite de un componente con una ruta corta, y un nombre con bytes fuera
  de ASCII.
