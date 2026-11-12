# ARCHIVOS (grupo J)

Observa en ArcaOS el comportamiento de `DosOpen`, `DosRead` y `DosWrite`
sobre archivos regulares que la documentación no fija (Spec S12, R0;
D-254): la matriz de los modos de compartir, la atomicidad y las posiciones
con escrituras concurrentes, el código por falta de espacio y los casos
básicos. Lo medido vale solo para archivos regulares (D-254, 5). Una
ausencia de intercalado es evidencia, no prueba de atomicidad (D-254, 6).

- **Dual:** no. Corre solo en ArcaOS (D-160): lanza procesos hijos y una
  variante llena una unidad.
- **Importaciones:** `DosWrite` (282), `DosQuerySysInfo` (348), `DosExit`
  (234), `DosOpen` (273), `DosRead` (281), `DosSetFilePtr` (256), `DosClose`
  (257), `DosDelete` (259), `DosAllocMem` (299), `DosCreateThread` (311),
  `DosWaitThread` (349), `DosSleep` (229), `DosExecPgm` (283),
  `DosWaitChild` (280), `DosKillProcess` (235), `DosAllocSharedMem` (300) y
  `DosGetNamedSharedMem` (301). Todas tienen fila en `docs/fuentes.md`; las
  constantes `OPEN_*` y `FILE_*` nuevas, en las filas de S12 R0.
- **Excluido de la comparación:** no aplica.

## Carpeta de trabajo

Los archivos van en `%TMP%\S0ARCH\` o, sin `TMP`, en `C:\S0ARCH\` (decisión
de implementación 10 de S0), nunca en `Y:`. `S0.CMD` crea la carpeta si
falta y borra sus `*.TMP` antes de cada variante; la sonda borra sus
archivos al terminar.

Los handles del padre se abren con `OPEN_FLAGS_NOINHERIT`. Según `cp1.inf`
(`toc:762`), un hijo que hereda un handle hereda también sus restricciones de
compartir; sin ese bit, el hijo no sería un «otro proceso» limpio.

## Variantes

Cada variante es un proceso propio y deja su salida en
`OUT\ARCHIVOS-<VARIANTE>.TXT`.

| Variante | Caso de la spec | Qué hace |
| --- | --- | --- |
| `BASICOS` | 7 | `pulAction` al crear, abrir y reemplazar; lectura corta y en el fin; `cbWrite` y `cbRead` en 0; `DosWrite` sobre un handle de solo lectura; reemplazo con `cbFile` = 100 y acceso de solo lectura; modos de compartir 0 y `0x50` y acceso 3; un archivo inexistente sin `OPEN_ACTION_CREATE_IF_NEW`; al final, `DosClose(0)` y una apertura, para ver si el sistema devuelve el handle 0 |
| `COMPARTIR` | 1 | Para cada par de los 12 modos (4 de compartir por 3 de acceso), la segunda apertura desde el mismo proceso (`mismo`) y desde un hijo (`hijo`, el APIRET es su código de salida). Si se deniega, se repite después de `DosClose` del primer handle (`mismo_cerrado`, `hijo_cerrado`) |
| `HILOS` | 2, 3 y 5 | Fases `mismo` (dos hilos, el mismo handle) y `propios_cero` (dos handles propios, ambos desde la posición 0), con 64 KB y 1 MB por escritor; después, 20 repeticiones de las cuatro con un hilo de carga de CPU |
| `PROCESOS` | 4 y 5 | Fase `proceso_cero`: como `propios_cero`, con el segundo escritor en un hijo (`ESCRITOR`), con 64 KB y 1 MB; después, 20 repeticiones con el hilo de carga |
| `LLENO` | 6 | Con la variable `S0_LLENO` de la sesión (`SET S0_LLENO=A:`) y la imagen `S12-LLENO.IMG` del paquete conectada como disquete. Llena la unidad con escrituras de 64 KB, 4 KB, 512 bytes y 1 byte, y registra la primera de cada tamaño que no se completa. Solo si la variable no está definida, `S0.CMD` registra el caso como hueco del experimento, sin ejecutar la sonda |
| `FACHADA` | R4 | Para la fachada de R4 (revisión de la detención de R4): cada bit de `fsOpenMode` y de `fsOpenFlags` por separado sobre un archivo existente de 10 bytes, con la base `OPEN_SHARE_DENYNONE \| OPEN_ACCESS_READONLY` y `OPEN_ACTION_OPEN_IF_EXISTS` (un bit que ya está en la base la repite); la unidad `Q:` inexistente, una carpeta inexistente, el nombre vacío, los comodines `*` y `?`, `/` como separador, `.`, `..` y los caracteres `<`, `>`, `|`, `"`, `:` y 0x01 en un nombre; componentes de 255, 256, 260 y 261 caracteres y rutas completas de 259, 260 y 261; `abc.tmp` creado y `ABC.TMP` abierto; aperturas repetidas con `OPEN_SHARE_DENYNONE` hasta que una falle (tope 10000); con `S0_LLENO`, un archivo nuevo con `cbFile` de 2 MB en esa unidad. Desde S12 R5, cada apertura fallida registra también `handle`, el valor de `phf` (precisión de D-128) |

Cada fase empieza con el archivo vacío, de modo que los dos escritores
parten de la posición 0. No hay una fase que mueva antes el puntero al fin
del archivo: sobre un archivo vacío repetiría la fase desde 0.

### Sistemas de archivos

Lo observado en el caso 6 vale para FAT en un disquete de 1,44 MB
(`S12-LLENO.IMG`, creada con `mformat` en `scripts/s0-build.sh`). Los demás
casos corren en la unidad de trabajo, cuyo sistema de archivos (JFS, HPFS o
FAT) anota el usuario al entregar los resultados; la sonda no lo averigua.
El registro de resultados en `docs/investigacion/s0/<fecha>/` y en
`docs/fuentes.md` declara los dos.

`ABRIR` y `ESCRITOR` son los hijos: leen lo que deben hacer de la memoria
compartida `\SHAREMEM\S0ARCH.MEM` y no escriben en la salida.

### Escritores concurrentes

Cada palabra del búfer de un escritor vale `(tag << 28) | índice`, con
`tag` 1 para el primero y 2 para el segundo. Cada escritor hace una sola
llamada a `DosWrite` con todo su búfer. Antes de escribir, cada uno marca
que está listo y espera la señal de inicio con `DosSleep(0)`; el hilo 1 da la
señal cuando los dos están listos.

Cada escritor (hilo, o hijo por la memoria compartida) tiene un estado: 0 sin
empezar, 1 en curso y 2 terminado. Justo antes de su `DosWrite` pasa a 1 y
lee el estado del otro (`otro_al_empezar`); justo después lee de nuevo el
estado del otro (`otro_al_terminar`) y pasa a 2. Las dos llamadas estuvieron
en curso a la vez si algún escritor vio al otro en 1, o lo vio en 0 al
empezar y en 2 al terminar. Si los dos vieron al otro en 0 al empezar o en 2
ya al empezar, las llamadas no se solaparon. `QSV_MS_COUNT` (`t0`, `t1`)
avanza por tics de unos 32 ms y no basta para esa conclusión.

El resumen de cada fase separa las repeticiones con solapamiento observado
de las que no lo tuvieron. Una ausencia de intercalado solo cuenta como
evidencia sobre la atomicidad en las repeticiones con solapamiento; en las
otras, las llamadas no compitieron.

## Salida

- **Sistema:** `sistema procesadores`, el índice 26 de `DosQuerySysInfo`
  (`QSV_NUMPROCESSORS`), al empezar cada variante. Sin más de un procesador,
  dos escritores difícilmente se solapan.
- **Por fase** (`<fase>_<tamaño>`, y `_c<n>` en las repeticiones):
  `w1_*` y `w2_*` con `rc_open`, `rc`, `pcb` (bytes escritos según
  `DosWrite`), `pos` (posición del handle después de la fase, por
  `DosSetFilePtr` con `FILE_CURRENT`; en `mismo` es la del único handle),
  `otro_al_empezar` y `otro_al_terminar` (estado del otro escritor), y `t0`
  y `t1` (`QSV_MS_COUNT` antes y después de la llamada). Después,
  `tam_final`, los primeros segmentos y el resumen del archivo releído.
- **Segmentos** (`<fase>_s<k>`): `tag` (0 = palabras en cero), `off`
  (desplazamiento en el archivo), `len` (bytes) e `idx` (índice de la
  primera palabra en el búfer de su escritor). Se imprimen los 64
  primeros de cada fase y los 16 primeros de cada repetición.
- **Resumen de todo el archivo:** `segmentos` (total), `tag1_bytes`,
  `tag1_segmentos`, `tag2_bytes`, `tag2_segmentos`, `ceros_bytes` y
  `saltos`: palabras de un escritor cuyo índice no es el de la palabra
  anterior del mismo escritor, en el orden del archivo, más uno (las
  palabras del otro escritor entre medio no cuentan). `otros_bytes` solo
  aparece si hay palabras que no son de ningún escritor ni cero.
- **Carga:** `carga repeticiones` es la cantidad de repeticiones
  completadas; `vueltas_no_cero` indica que el hilo de carga corrió.
- **Matriz:** `mismo`, `hijo`, `mismo_cerrado` y `hijo_cerrado`, con el campo
  `<modo>_<acceso>__<modo>_<acceso>` (primer handle, segunda apertura) y el
  APIRET. Modos: `drw`, `dw`, `dr`, `dn` (`OPEN_SHARE_DENY*`); accesos: `r`,
  `w`, `rw`.
- **Fachada:** por caso (`modo_bit<n>`, `flags_bit<n>`, `unidad_q`,
  `carpeta_inexistente`, `nombre_vacio`, `comodin_*`, `barra_*`,
  `caracter_*`, `punto`, `punto_punto`, `componente_<n>`,
  `ruta_<n>`, `mayusculas_abrir`, `sin_espacio`, `sin_espacio_despues`):
  `flags` y `modo` usados, `apiret`, `accion` (`pulAction`; `0xEEEEEEEE` si
  `DosOpen` no lo escribió) y, si abrió, `tam` y `cerrar`. Los nombres largos
  registran `componente` y `largo_ruta`. `repetidas` registra `abiertas`
  (aperturas logradas antes de la que falló) y `apiret`. Sin `S0_LLENO`,
  `sin_espacio sin_unidad=1`. Con la carpeta de trabajo en `%TMP%`, un
  componente de 255 caracteres ya da una ruta de más de 260: la sonda no
  separa los dos límites si la carpeta es larga.
- **Disco lleno:** `lleno_<tamaño>` con `escrituras` (las completas de ese
  tamaño antes de la que falló), `apiret`, `pcb`, `pos_antes`, `pos` y `tam`
  (tamaño del archivo).
