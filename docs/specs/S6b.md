# Spec S6b: servidor OS/2 (hito 4)

- Estado: implementada (18 de octubre de 2026)
- Depende de: S2, S3, S4, S5, S6a-1, S7, S8. Desbloquea: S9 (servidor de
  procesos) y el camino al hito 5 (D-142).
- Decisiones aplicables: D-02, D-14, D-19, D-26 a D-29, D-37, D-38, D-40 a
  D-47, D-60, D-63, D-67 a D-74, D-76, D-80, D-81, D-87, D-90, D-103, D-116,
  D-121, D-126, D-128 a D-134, D-143 a D-157.

S6b construye la personalidad OS/2 de producción como fachada sobre los
servicios de S8: un servidor OS/2 que carga `hello.exe` y sus DLL desde el
*bootfs*, las ubica con un registro global de módulos, arranca el proceso con
un trampolín en DOSCALLS y lo termina con la secuencia neutra de D-133.
Lleva al hito 4: en B, `hello.exe` imprime y termina.

## Decisiones

Aprobadas el 18 de octubre de 2026 y registradas en `docs/decisiones.md`.

| ID | Resumen |
| --- | --- |
| D-147 | El servidor OS/2 lanza la lista `startup` de `servers.toml` con `os2_exec`; `DosExecPgm` no se exporta. |
| D-148 | Registro global de módulos (identidad, dirección, metadatos, dependencias, conteos) e instancias por proceso; fixups invariantes; rechazo de objetos compartidos y de inicialización o terminación globales. |
| D-149 | Módulos `X.DLL` en la raíz del *bootfs*, sin distinguir mayúsculas; importaciones por ordinal y por nombre; constantes absolutas de `gen_constants`. |
| D-150 | Bloque de arranque privado y no confiable; inicialización de DLL según LX; entrada al EXE exacta según D-37; `start_fail` y `start_done`. |
| D-151 | Pila del EXE; `tib_pexchain` = `0xFFFFFFFF`; `tib2_ulpri` = `0x0200`. |
| D-152 | Entorno vacío por omisión; ruta `C:\<NOMBRE>`; sin argumentos. |
| D-153 | `DosQueryCp` = `[437, 437, 850]`; `DosQuerySysInfo` con valores de Warp 4, provisionales hasta S0. |
| D-154 | `lib/os2exec/` común al servidor OS/2 y a `s4test`. |
| D-155 | Terminación por `DosExit`, `exception` y `start_fail` con D-133 y registro del motivo. |
| D-156 | Criterios de aceptación del hito 4 (ver «Pruebas»). |
| D-157 | Las direcciones globales no se reutilizan en la sesión; la arena privada respeta el límite global. |

## Objetivo y alcance

- **Incluye:** `servers/os2/` (servidor de producción con `os2proc`,
  `os2mem` y `os2sys`); `lib/os2exec/`; DOSCALLS.DLL real (stubs generados y
  trampolín) y NLS.DLL (`DosQueryDBCSEnv` local, D-46); enmiendas de
  `stubgen` (operaciones privadas), de `idl/os2/os2proc.toml`, de
  `servers.toml` (`startup`) y de `lib/os2mem/` (límite global); la regla
  estática de portabilidad (D-146); pruebas en el host y en B.
- **Excluye:** `DosExecPgm` exportado, procesos hijos y herencia; servidor de
  procesos (S9); `DosCreateThread` y épocas (S10); ventana de 64 KB (S11,
  D-134); archivos (S12); terminación de DLL, `DosExitList` y DLL de usuario
  (S13); objetos compartidos y frames compartibles (D-83, D-114); EXEPACK:2
  (S6a-2: ningún módulo del hito 4 está comprimido); *forwarders* de la tabla
  de entradas; entrega de excepciones a la aplicación (D-105); la separación
  en `arch/` y el build AArch64 (spec propia, D-146).

## Dónde corre cada pieza

| Pieza | Dónde |
| --- | --- |
| `stubgen`, pruebas en el host de `lib/os2exec/` y regla de portabilidad | Contenedor Docker |
| DOSCALLS.DLL, NLS.DLL y DLL de prueba (Open Watcom) | Contenedor Docker |
| Imagen S6b (`hello.exe`, invitados de prueba) | Solo B (VMware Fusion) |
| Regresión de S1, S3, S5, S7 y S8 | A y B, como en S8 |

## Modelo

### Componentes

| Componente | Responsabilidad |
| --- | --- |
| `servers/os2/` | ELF `os2`, servidor con `personality` y `bootfs`. Bucle de servicio para `os2proc`, `os2mem` y `os2sys`; ejecuta `startup`; dueño del registro global y de las instancias. |
| `lib/os2exec/` | Registro global, carga de instancias sobre `lib/lx`, resolución de importaciones, bloque de arranque, TIB, secuencias de creación y terminación. C autónomo; los servicios se llaman a través de una interfaz que en el host es falsa (como D-52). |
| `lib/os2mem/` | Arenas y `PAG_*` (S8) con el límite global de D-157. |
| `guest/doscalls/` | DOSCALLS.DLL: stubs generados, stubs privados y trampolín en `wasm`. |
| `guest/nls/` | NLS.DLL: `DosQueryDBCSEnv` local en C de Open Watcom. |
| `s4test` | Personalidad de prueba del monitor; pasa a usar `lib/os2exec/` para crear y terminar procesos. |

### Arranque del servidor (D-147)

- La entrada `os2` de `idl/servers.toml` admite `startup`, una lista de
  nombres del *bootfs* (por ejemplo, `["HELLO.EXE", "HELLO.EXE",
  "HELLO.EXE"]`), y opcionalmente `startup_env`, lista de cadenas del
  entorno. `stubgen` la valida (nombres no vacíos, máximo 32 entradas) y la
  genera en la tabla de arranque.
- Tras `task.ready`, el servidor ejecuta las entradas **en serie**: llama a
  `os2_exec`, atiende su bucle hasta que el proceso termina y sigue con la
  siguiente. Una entrada que falla al cargar se registra y no detiene la
  lista.
- Registros en COM2 (formato fijo, los leen las pruebas):
  - `os2: exec <NOMBRE> pid=<n> hmod=<n>`
  - `os2: fin pid=<n> motivo=exit codigo=<c>`
  - `os2: fin pid=<n> motivo=excepcion tipo=<k> eip=<x> modulo=<M> offset=<x>`
  - `os2: fin pid=<n> motivo=init codigo=295 modulo=<M>`
  - `os2: carga <NOMBRE> falla <estado> <detalle>`
  - `os2: arranque terminado`
- Al terminar la lista, el servidor sigue atendiendo su endpoint (inactivo).

### Registro global de módulos (D-148, D-157)

Entrada por módulo distinto, identificada por su ruta canónica en el
*bootfs* (nombre en mayúsculas):

| Campo | Contenido |
| --- | --- |
| `ruta` | Nombre canónico |
| `lx` | Vista de `lx_open` sobre el *bootfs* (sin copia; D-68) |
| `base` y `tam` | Dirección global asignada y tamaño de la región, múltiplo de 64 KB |
| `delta` | `base` − menor base de enlace de sus objetos |
| `deps` | Índices de los módulos importados |
| `instancias` | Conteo de instancias vivas |
| `compartido`, `init_global` | Reservados (siempre falsos en S6b) |

- La región de un módulo abarca todos sus objetos conservando su
  disposición relativa, de modo que un único `delta` reubica todo el módulo.
- La dirección se asigna en la primera carga, por primer hueco desde el tope
  de la arena compartida hacia abajo (D-80), y **no se reutiliza** en la
  sesión. La entrada sobrevive con `instancias` = 0; una recarga usa la misma
  `base` (D-157).
- Límite global: `lib/os2mem/` expone el piso de lo asignado en la arena
  compartida a todos los procesos; ninguna reserva privada puede superarlo.
  Si una asignación global alcanza el techo de la arena privada de algún
  proceso vivo, o si se agota la arena, falla con `NO_MEMORY`.
- Rechazos (estado interno `INVALID_ARGUMENT`, detalle registrado): un objeto
  con el indicador `0020h`; `EIP OBJECT #` ≠ 0 sin `00000004h` y
  `40000000h`; entrada de DLL en un objeto sin `2000h` (16 bits); tipo de
  módulo distinto de EXE o DLL; un *forwarder* en una entrada usada.

### Carga de una instancia (D-148, D-149)

1. Buscar `X` como `X.DLL` (o el nombre del EXE) en la raíz del *bootfs*, sin
   distinguir mayúsculas. Si no existe: `NOT_FOUND`.
2. `lx_open` y comprobaciones de rechazo.
3. EXE: se ubica en sus bases de enlace, en la arena privada, con reservas
   exactas de `lib/os2mem/` (`hello.exe`: `0x10000`). DLL: entrada del
   registro (nueva o existente).
4. Dependencias: recorrido en profundidad por la tabla de módulos importados;
   un módulo ya instanciado en el proceso no se vuelve a cargar (se admiten
   ciclos). El **orden de carga** es el orden en que cada módulo se instancia
   por primera vez en el proceso; el orden de inicialización es el inverso
   (*Control Program API*, p. 10).
5. Para cada objeto: `vmctl.reserve` exacta en `base + (base_enlace −
   menor_base)` (o la base de enlace en el EXE), compromiso de todas sus
   páginas, `load_map`, `lx_page` y `lx_fixups` sobre la ventana de carga,
   `load_unmap`. Derechos: R y X siempre (D-81), W si el objeto tiene
   `0002h`.
6. Resolución de importaciones: por ordinal, con la tabla de entradas del
   módulo destino (dirección global + offset del objeto); por nombre, con las
   tablas de nombres residentes y no residentes del destino; las constantes
   absolutas (D-42), con `gen_constants`. Un ordinal de DOSCALLS en el rango
   privado (`0xFF00`–`0xFFFF`) es rechazado si lo importa cualquier módulo.
   Un ordinal inexistente: `NOT_FOUND`.
7. Si cualquier paso falla, se deshace todo lo hecho para el proceso con la
   secuencia de terminación; las entradas nuevas del registro se conservan
   (D-157) con `instancias` = 0.

Invariante (D-148): los bytes de una DLL reubicada son idénticos en todo
proceso que la cargue. La prueba del host la verifica.

### Bloque de arranque y trampolín (D-150)

El bloque es una estructura privada entre `lib/os2exec/` y
`guest/doscalls/`, definida en `lib/os2exec/arranque.h` y en
`guest/doscalls/arranque.inc` (ambas escritas a mano). Una prueba del host
compara sus desplazamientos.

| Campo (u32) | Contenido |
| --- | --- |
| `magia`, `version` | `'OSBK'`, 1 |
| `n_init` | Número de DLL con rutina de entrada, en orden de inicialización |
| `init[i].hmod`, `init[i].entrada` | Hmod y dirección de la rutina |
| `exe_hmod`, `exe_entrada`, `exe_esp` | Del EXE (ESP = tope exacto del objeto de pila) |
| `entorno`, `linea` | Direcciones del bloque de D-38 |

- El bloque ocupa una reserva propia de 64 KB en la arena privada, con
  lectura y escritura.
- `os2proc.thread_start` devuelve EIP = trampolín (`DOS_TRAMPOLINE`,
  ordinal privado `0xFFF2` exportado por DOSCALLS; el servidor obtiene su
  dirección de la tabla de entradas), ESP = `exe_esp − 4` con `[ESP]` =
  dirección del bloque, y la dirección del bloque TIB.
- El trampolín:
  1. Para cada `init[i]`: pone EAX a EDI y EBP en 0, empuja 0 y `hmod`,
     llama a la entrada y restablece ESP. Si EAX = 0, llama al stub privado
     de `os2proc.start_fail(hmod, eax)` (no retorna).
  2. Copia del bloque los datos del EXE, coloca ESP en `exe_esp` y construye
     el marco de D-37: `[ESP+16]` línea, `[ESP+12]` entorno, `[ESP+8]` 0,
     `[ESP+4]` `exe_hmod`, `[ESP+0]` = `DOS_EXIT_STUB`, rutina del trampolín
     que llama a `DosExit(1, EAX)`.
  3. Pone en cero la zona de pila que usó por debajo del marco.
  4. Llama al stub privado de `os2proc.start_done()`. Desde aquí no lee el
     bloque.
  5. Pone EAX a EDI y EBP en 0, EFLAGS = `0x202` y salta a `exe_entrada`.
- El servidor, en `start_fail`: valida que el proceso no haya llamado a
  `start_done` y que `hmod` esté en **su** copia del orden; los módulos
  anteriores quedan inicializados y el resto no; termina con D-133 y
  registra el motivo 295. En `start_done`: marca las instancias como
  inicializadas y libera la reserva del bloque. Cualquier otro uso
  (repetido, fuera de orden o con `hmod` desconocido) termina el proceso
  con `motivo=excepcion tipo=6` (protocolo de arranque).

### Enmiendas de la IDL, del mapa y de `stubgen`

- `idl/os2/os2proc.toml`: `start_fail` (id 5; `hmod` u32, `eax` u32; sin
  respuesta) y `start_done` (id 6; con respuesta; `errors = []`).
- `api/doscalls.toml`: entradas `kind = "private"` con ordinal en el rango
  `0xFF00`–`0xFFFF`: `0xFFF0` → `os2proc.start_fail` y `0xFFF1` →
  `os2proc.start_done`. `stubgen` genera sus stubs con la convención de D-22,
  pero **no** las agrega a `doscalls_exports.lnk`; rechaza un ordinal privado
  fuera del rango y un ordinal público dentro de él.
- `DOS_TRAMPOLINE` (`0xFFF2`) se exporta desde un archivo de enlace escrito a
  mano en `guest/doscalls/`, para que el servidor encuentre su dirección.
- `api/doscalls.toml`: `DosQueryCp` agrega el error 474 (D-153).

### TIB, pila y entorno (D-151, D-152)

- Bloque por hilo (D-40) en la arena privada: `tib_pexchain` = `0xFFFFFFFF`;
  `tib_pstack` y `tib_pstacklimit` = base y tope del objeto de pila;
  `tib_ptib2` = bloque + 0x18; `tib_version` = 20; `tib_ordinal` único en el
  sistema (contador del servidor). TIB2: `tib2_ultid` = 1, `tib2_ulpri` =
  `0x0200`, `tib2_version` = 20, `usMCCount` = 0, `fMCForceFlag` = 0.
- Bloque de D-38: `startup_env` (vacío por omisión: `\0\0`), ruta
  `C:\<NOMBRE>`, `argv0` = ruta y argumentos vacíos (`\0\0`), en una
  reserva de la arena privada.

### Servicios del servidor OS/2

| Operación | Comportamiento |
| --- | --- |
| `os2proc.exit` | EXIT_PROCESS, o EXIT_THREAD del hilo 1 (único): terminación con el código `result` |
| `os2proc.thread_start` | Estado inicial de «Bloque de arranque» |
| `os2proc.exception` | Terminación con el motivo; módulo y offset desde el registro (D-90) |
| `os2proc.flush_all` | `NO_ERROR` (la consola no guarda búfer) |
| `os2proc.start_fail`, `start_done` | «Bloque de arranque» |
| `os2mem.alloc`, `free` | Como `s4test` (S8), sobre `lib/os2mem/` con el límite global |
| `os2sys.query_cp` | `[437, 437, 850]`; 473 si el búfer no alcanza (se llena hasta su capacidad) |
| `os2sys.query_sysinfo` | Índices 1 a 31 con la tabla de abajo (enmienda E12); 87 con un rango inválido o un índice mayor que 31; 111 si el búfer no alcanza |

Tabla de `DosQuerySysInfo` (*Control Program API*, pp. 110–112; valores
marcados «S0» son provisionales; «observado», iguales a ArcaOS 5.0.8;
«propio de os2sel4», desviación registrada de ArcaOS, D-170):

| Índice | Valor | Índice | Valor |
| --- | --- | --- | --- |
| 1 `MAX_PATH_LENGTH` | 260 (observado) | 14 `MS_COUNT` | 0, provisional hasta el servicio de tiempo; S0 |
| 2 `MAX_TEXT_SESSIONS` | 16 (observado) | 15, 16 `TIME_LOW/HIGH` | 0 (sin reloj civil; S0) |
| 3 `MAX_PM_SESSIONS` | 0 (propio de os2sel4) | 17 `TOTPHYSMEM` | memoria del *pool* de memoria |
| 4 `MAX_VDM_SESSIONS` | 0 (propio de os2sel4) | 18 `TOTRESMEM` | 0 |
| 5 `BOOT_DRIVE` | 3 (C:; observado) | 19 `TOTAVAILMEM` | libre del *pool* |
| 6 `DYN_PRI_VARIATION` | 1 (observado) | 20 `MAXPRMEM` | hueco de la arena privada del llamador |
| 7 `MAX_WAIT` | 1 (observado) | 21 `MAXSHMEM` | hueco de la arena compartida |
| 8, 9 `MIN/MAX_SLICE` | 32, 32 (observado) | 22 `TIMER_INTERVAL` | 310 (observado) |
| 10 `PAGE_SIZE` | 4096 | 23 `MAX_COMP_LENGTH` | 255 (observado) |
| 11, 12 `VERSION_MAJOR/MINOR` | 20, 45 (observado, `SYSINFO`; sin fuente escrita de IBM, D-178; E12) | 24 `FOREGROUND_FS_SESSION` | 1 (propio de os2sel4) |
| 13 (sin documentar) | 0 (S0) | 25 `FOREGROUND_PROCESS` | PID del llamador |
| 27 `MAXHPRMEM` | 0 (propio de os2sel4: sin memoria alta, D-16; ArcaOS informa la memoria alta libre; Toolkit 4.5, `bsedos.h`; E12) | 26 `NUMPROCESSORS` | 1 |
| 28 `MAXHSHMEM` | 0 (propio de os2sel4, como el 27; E12) | 29 `MAXPROCESSES` | máximo de procesos OS/2 simultáneos: `os2_max_procs` de `servers.toml`, 16 desde S9 (propio de os2sel4; ArcaOS: 1025, `SYSINFO-Q31`; D-179, D-199; E12) |
| 30 `VIRTUALADDRESSLIMIT` | 512 MB (propio de os2sel4: la región *tiled*; ArcaOS: 1536; E12) | 31 `INT10ENABLED` | 0 (propio de os2sel4: sin VDM; ArcaOS: 1; E12) |

### NLS.DLL (D-46)

`DosQueryDBCSEnv` local: con página de códigos 0, 437 u 850 escribe `0,0`
si caben dos bytes y retorna 0; con otra página retorna 476
(`ERROR_CODE_PAGE_NOT_FOUND`, provisional hasta S0, `fuentes.md` fila de
`DosQueryDBCSEnv`). No tiene rutina de entrada.

### Enlace de las DLL del invitado

- DOSCALLS (`0x1C000000`) y NLS conservan bases de enlace propias que no se
  solapan; la dirección real la decide el registro (D-70, D-148).
- Sin objetos compartidos; si una DLL tiene rutina de entrada, `INITINSTANCE
  TERMINSTANCE`. `scripts/stubgen.sh` (o su sucesor) comprueba con `lxdump`
  que ninguna DLL del invitado viole D-148.

### Portabilidad (R0; D-145, D-146)

`scripts/check-portability.sh` falla si un archivo fuera de las zonas de
D-143 contiene `seL4_X86_`, `<sel4/arch/`, `vmx`, `VMX`, `EPT` o `ept_` como
identificador o cabecera. Las excepciones actuales se listan con su ruta en
`scripts/portability-exceptions.txt`: `roottask/tareas.c`,
`roottask/main.c`, `roottask/elf.c`, `roottask/vtx_probe.c`,
`lib/uart/uart.c`, `lib/uart/uart.h`, `servers/memory/objetos.c`,
`servers/memory/objetos.h`, `servers/memory/mapeo.c`,
`servers/memory/mapeo.h`, `servers/memory/memory.c` y los que la primera
ejecución revele (se informan antes de agregarlos). Ningún archivo nuevo de
S6b puede figurar en la lista. Lo llama `test-host.sh`.

## Pruebas

### Host (`test-host.sh`, ASan y UBSan)

1. Registro: dos cargas del mismo módulo devuelven la misma `base`; un
   segundo módulo recibe el hueco siguiente hacia abajo; tras liberar todas
   las instancias, una recarga conserva la `base` y no consume arena.
2. Invariancia: una DLL de prueba con fixups internos y una importación se
   carga en dos instancias falsas; las páginas resultantes son idénticas byte
   a byte.
3. Importaciones: por ordinal, por nombre, constante absoluta, ordinal
   inexistente (`NOT_FOUND`), módulo inexistente (`NOT_FOUND`), ordinal
   privado importado (rechazo), ciclo de dos DLL (se admite; orden de
   inicialización inverso al de carga).
4. Rechazos de D-148 y D-150: objeto `0020h`; inicialización global;
   terminación global; entrada en objeto de 16 bits; *forwarder* usado.
5. Bloque de arranque: contenido y orden de `init[]`; desplazamientos iguales
   en `arranque.h` y `arranque.inc`; `thread_start` coherente.
6. TIB y bloque de D-38 byte a byte.
7. Límite global de `lib/os2mem/`: una reserva privada no puede superar el
   piso de la arena compartida.
8. Mutaciones del LX de `hello.exe` y de las DLL del invitado sin fallos de
   ASan ni UBSan.
9. `stubgen`: operaciones privadas fuera de `exports.lnk`; rechazos de rango.

### Imagen S6b (`test/s6b/`, solo B)

`servers.toml` de producción con `startup` de prueba y estos invitados en el
*bootfs*:

| Caso | Programa | Resultado esperado |
| --- | --- | --- |
| 1 a 3 | `HELLO.EXE` (tres veces) | COM1: `Hola desde OS/2 sobre seL4` en cada vuelta (normalizando `\r\n`, D-63); COM2: `motivo=exit codigo=0` |
| 4 | `ENTRADA.EXE` (Open Watcom, `wasm`): guarda registros, EFLAGS y `[ESP+0..16]` al entrar, los escribe con `DosWrite` y termina | Registros y EFLAGS según D-37 y D-150; `[ESP+4]` = hmod, `[ESP+8]` = 0, entorno y línea válidos; `[ESP+0]` dentro de DOSCALLS |
| 5 | `INITFAIL.EXE`, que importa `INITFAIL.DLL` cuya rutina devuelve 0 | `motivo=init codigo=295 modulo=INITFAIL`; no aparece salida de la aplicación |
| 6 | `NOEXIST.EXE`, que importa un módulo ausente | `os2: carga NOEXIST.EXE falla NOT_FOUND …`; la lista sigue |

Tras cada caso, y comparando la primera y la última vuelta de `HELLO.EXE`:
`vmctl.stats`, `objects` (tabla vacía del PID), `console.stats` (`refs`) y
`task.stats` vuelven a sus valores; el piso de la arena compartida no cambia
después de la primera vuelta.

## Requisitos

1. **R0. Portabilidad.** `scripts/check-portability.sh` y su lista de
   excepciones, llamado desde `test-host.sh`.
2. **R1. `stubgen` e IDL.** Operaciones privadas, `startup` y
   `startup_env` en `servers.toml`, `os2proc.start_fail` y `start_done`,
   error 474 de `DosQueryCp`; con pruebas en el host.
3. **R2. `lib/os2mem/`.** Límite global (D-157) con su prueba.
4. **R3. `lib/os2exec/`: registro y carga.** Registro, instancias,
   importaciones, rechazos e invariancia, con las pruebas 1 a 4 y 8.
5. **R4. `lib/os2exec/`: arranque.** Bloque de arranque, TIB, bloque de
   D-38 y secuencias de creación y terminación, con las pruebas 5 a 7.
6. **R5. Invitado.** DOSCALLS.DLL real (stubs, stubs privados, trampolín y
   `DOS_EXIT_STUB`), NLS.DLL y la comprobación de D-148 en el build;
   `ENTRADA.EXE`, `INITFAIL.EXE`, `INITFAIL.DLL` y `NOEXIST.EXE`.
7. **R6. Servidor OS/2.** `servers/os2/` con `startup`, los servicios de la
   tabla y los registros de COM2.
8. **R7. `s4test` sobre `lib/os2exec/`.** `test-s4.sh B` sigue pasando con
   los casos 1 a 17.
9. **R8. Imagen y prueba.** `test/s6b/`, `scripts/build.sh B s6b` y
   `scripts/test-s6b.sh B`, que termina con 0 si COM1 y COM2 cumplen la tabla
   de casos y las comprobaciones de fugas, sin líneas `memoria: `,
   `objetos: ` ni `consola: `, en menos de 60 s.
10. **R9. Regresión y documentación.** `test-host.sh`, S1, S3, S5, S7 y S8 en
    A y B, y S4 en B; READMEs de `servers/os2/`, `lib/os2exec/`,
    `guest/doscalls/` y `guest/nls/`; `docs/arquitectura.md` actualiza el
    estado (hito 4).

## Criterios de aceptación

- [x] `scripts/test-host.sh` pasa, incluidas la regla de portabilidad y las
  pruebas 1 a 9.
- [x] `scripts/test-s6b.sh B` termina con 0 en Fusion (hito 4).
- [x] `scripts/test-s4.sh B` termina con 0 con los casos 1 a 17.
- [x] S1, S3, S5, S7 y S8 pasan en A y B.
- [x] Ningún archivo escrito a mano contiene marshalling de mensajes (D-32).
- [x] Ningún archivo de `servers/os2/` ni de `lib/os2exec/` figura en la
  lista de excepciones de portabilidad.
- [x] El build rechaza una DLL del invitado con un objeto compartido o con
  inicialización global.

## Precondiciones

- **Fuentes:** cumplida (18 de octubre de 2026). Filas de la especificación
  LX (*Toolkit*, pp. 180–189), orden de inicialización y error 295,
  `END_OF_CHAIN`, `tib2_ulpri`, `DosQuerySysInfo` y `DosQueryCp` en
  `docs/fuentes.md`.
- **Provisionales hasta S0:** significado del valor de retorno de la
  inicialización de DLL (0 = fallo); `tib_pexchain` inicial; delta 0 de
  `tib2_ulpri`; valores de `DosQuerySysInfo` marcados «S0»; error 476 de
  `DosQueryDBCSEnv`; código de país de `COUNTRYCODE` ignorado (decisión 10); palabra de atributos de `DosQueryHType` (sigue en 0);
  conversión `\n` → `\r\n` por el runtime (D-63).
- S2, S3, S4, S5, S6a-1, S7 y S8 implementadas.

## Riesgos y preguntas abiertas

- **Rutina de entrada de Open Watcom:** si `hello.exe` o el runtime de Open
  Watcom esperan algo del entorno de arranque no descrito en D-37 (por
  ejemplo, campos del TIB o del PIB fuera de D-40, o `DosGetInfoBlocks`),
  Claude Code se detiene y pregunta; no agrega APIs ni campos sin decisión.
- **Importaciones nuevas:** si al enlazar DOSCALLS o NLS reales aparecen
  importaciones o exportaciones fuera de las 11 de D-47 y de las privadas,
  se detiene y pregunta.
- **Disposición de los objetos de una DLL:** si los objetos de una DLL del
  invitado no son contiguos en sus bases de enlace, de modo que la región
  supere 1 MB, se informa antes de cambiar la regla de un único `delta`.
- **Pila del trampolín:** si alguna rutina de inicialización deja ESP
  desbalanceado, el trampolín lo restablece desde su propia copia; si no
  puede, termina con `start_fail`. Si esto ocurre con una DLL propia, se
  informa.
- **Orden en `startup`:** si `test-s6b.sh` necesitara ejecución concurrente
  de procesos, se pregunta (D-147 fija la ejecución en serie).
- **VM entry en el trampolín:** EFLAGS = `0x202` se fija con `popfd` en el
  invitado; si Fusion o el monitor muestran otro valor en el caso 4, se
  informa sin cambiar D-87.

## Enmienda S0 (18 de octubre de 2026)

Aplica D-165 a D-170, resultado de la primera entrega de S0. No cambia la
arquitectura de S6b.

| Requisito | Cambio | Decisión |
| --- | --- | --- |
| E1 | Bloques por hilo separados por `0x30` en `lib/os2exec` (TIB, TIB2, cola en cero) | D-165 |
| E2 | `nls.c`: búfer completo en ceros con 0, 437 y 850; 398 con otra página o con país distinto de 0 y 1, escribiendo `0,0` si caben dos bytes; el mapa y `fuentes.md` dejan de citar 476 | D-166 |
| E3 | `os2sys.query_cp`: solo entradas ULONG completas | D-167 |
| E4 | `DosQueryHType`: palabra de atributos `0x8083` para la consola, con fuente en `fuentes.md` | D-168 |
| E5 | `os2_exec`: `argv0` = nombre de la entrada de `startup` | D-169 |
| E6 | Tabla de `DosQuerySysInfo`: 7 = 1, 9 = 32; las filas 3, 4 y 24 se marcan «propio de os2sel4»; las demás «S0» que ya coinciden con ArcaOS (1, 2, 5, 6, 8, 22, 23) pasan a «observado» | D-170 |
| E7 | `test-s6b.sh` compara `ENTRADA` y `DLLENT` con sus referencias de `test/fixtures/s0/` mediante `s0-compare.py`; las reglas de `ENTRADA` excluyen la cola del bloque (+0x28) y el contenido del entorno; `DLLENT` se compara sin el orden de inicialización (pendiente de la variante de S0) | D-156, D-158 |

Criterios: `test-host.sh`, `test-s6b.sh B` (con los casos comparados) y
`test-s4.sh B` terminan con 0; las líneas `S0 ENTRADA.*` y `S0 DLLENT.*`
de os2sel4 coinciden con las referencias salvo las exclusiones declaradas.

### Decisiones de implementación de la enmienda

Propuestas por Claude Code al implementar la enmienda; el usuario las aceptó
el 19 de octubre de 2026.

1. **Palabra de atributos por valor (E4).** La tabla `bits` del mapa no
   admite que un bit neutro dé varios bits OS/2 (`stubgen` rechaza el bit
   repetido), y el significado de cada bit de `0x8083` no tiene fuente. Por
   eso `pAttr` de `DosQueryHType` usa una tabla `values` sobre la palabra
   completa: las propiedades de la consola (caracteres y salida, `0x3`, D-60)
   dan `0x8083`, ninguna propiedad da 0 y cualquier otro valor rompe el
   contrato de `io.query` (`INTERNAL`, como `pType`).
2. **Casos comparados (E7).** La sonda `ENTRADA.EXE` de S0 y el invitado del
   caso 4 tenían el mismo nombre en el *bootfs*, y S0 ubica la comparación de
   `ENTRADA` en el caso 4: la sonda reemplaza al invitado
   (`test/s6b/entrada.asm` se borra) y `DLLENT.EXE` es el caso 7.
   `scripts/guest.sh` compila las sondas con `s0-build.sh` y la imagen las
   toma de `out/s0/`. `s6b_comprobar.py` conserva las comprobaciones de la
   decisión 13 sobre los valores crudos de las líneas `S0 ENTRADA.*`; el
   caso 4 termina con código 42 (retorno de la entrada con EAX = 42, D-37),
   la línea es `ENTRADA.EXE` (D-169) y la ruta `C:\ENTRADA.EXE`. En el caso 7
   exige `efl=0x00000202` en las tres rutinas de DLL (D-171), incluida
   `DLLENTB`. `--hasta` admite 3 o 7. Con todos los casos, `test-s6b.sh`
   compara `ENTRADA` y `DLLENT` con `s0-compare.py`, que aplica las
   exclusiones vigentes también a la referencia (recolectada con menos
   reglas). Las reglas de `DLLENT` excluyen `orden.*` y, temporalmente,
   `DLLENTB.*` (indicado por el usuario el 19 de octubre de 2026), hasta que
   se procese la variante de `DLLENT` de R5 de S0.

Decisiones de la enmienda S0-2, propuestas por Claude Code; el usuario las
aceptó el 20 de octubre de 2026:

3. **`DLLENT-PROPIA` en os2sel4 (E10).** os2sel4 no pasa argumentos a los
   programas de `startup`, y la variante `PROPIA` se elige por argumento. Por
   eso `s0-build.sh` compila además `DLLENTP.EXE`, del mismo `dllent.c` con
   `-dDLLENT_PROPIA` (modo `PROPIA` fijo), que es el caso 8 de la imagen. Las
   dos corridas escriben líneas `S0 DLLENT.*` en el mismo COM1:
   `s0-compare.py --ocurrencia N` elige la N-ésima (cada corrida empieza en su
   línea `cabecera`; con varias corridas y sin la opción, es un error de
   uso). `test-s6b.sh` compara `DLLENT` con la ocurrencia 1 y
   `DLLENT-PROPIA` con la 2, y el revisor exige `efl=0x00000202` en las nueve
   líneas de DLL de las dos corridas (D-171).

## Enmienda S0-2 (19 de octubre de 2026)

Aplica D-172 a D-174. No cambia la arquitectura de S6b.

| Requisito | Cambio | Decisión |
| --- | --- | --- |
| E8 | `api/doscalls.toml`: `on_bad_pointer = "exception"` en `DosWrite` y `DosQuerySysInfo`, con fuente; el generador no valida rangos de tamaño 0 (prueba en el host); el monitor informa la excepción con `os2proc.exception` y el servidor termina el proceso con `motivo=excepcion` | D-172 |
| E9 | `DosSetFilePtr`: `method` inválido pasa al dueño como valor neutro «inválido» (`io.seek` lo define; la consola responde `NOT_SUPPORTED` → 132); posición resultante mayor que `0x7FFFFFFF` → 25 (`ERROR_SEEK`). Si `stubgen` necesita un límite de rango distinto de 32 bits, se agrega de forma declarativa (D-129) | D-173 |
| E10 | `test/s0/dllent/reglas.txt`: exclusiones permanentes de `orden.*` y `DLLENTB.*` con la justificación de D-174; referencia `DLLENT-PROPIA` agregada a la comparación de `test-s6b.sh` | D-174 |
| E11 | `test-s6b.sh`: casos nuevos con las sondas duales de la segunda entrega que os2sel4 puede cargar hoy (`ALLOCORD` y `EXEPACK` sin comprimir), comparadas con sus referencias; un invitado que llama a `DosWrite` con búfer `NULL` y 5 bytes termina con `motivo=excepcion` y otro con tamaño 0 devuelve 0 | D-156, D-172 |

Criterios: `test-host.sh`, `test-s6b.sh B` y `test-s4.sh B` terminan con 0; los
casos 10 a 17 de `test-s4.sh` que esperaban 487 se actualizan a la excepción
si corresponde a `DosWrite` o `DosQuerySysInfo`.

## Enmienda D-178/D-179 (20 de octubre de 2026)

| Requisito | Cambio | Decisión |
| --- | --- | --- |
| E12 | `os2sys.query_sysinfo`: índices 1 a 31; versión 20.45 (índices 11 y 12); 27 = 0, 28 = 0, 29 = máximo de procesos OS/2 de `lib/os2exec`, 30 = 512, 31 = 0; un índice mayor que 31 da 87. La tabla de la spec se actualiza con la fuente de cada fila (observado, Toolkit 4.5 o propio de os2sel4) | D-178, D-179 |

### Decisiones de implementación de E12

Implementada el 20 de octubre de 2026, antes de R6 de S9 (que cambia la
fuente del índice 29 a `os2_max_procs`).

1. El índice 29 devuelve `OS2EXEC_MAX_PROCS`, el límite de `lib/os2exec`
   (4 hasta S9; desde R6 de S9, `os2_max_procs` = 16, comprobado por
   `test-s9p.sh` con la regla `desvio` de `SYSINFO`).
2. Regresión contra la línea base de S9 (`scripts/compare-baseline.py`):
   solo cambian las salidas de `DosQuerySysInfo` (ver el commit de E12).

## Decisiones de implementación aceptadas

Tomadas por Claude Code al implementar y aceptadas el 18 de octubre de 2026.
El usuario fijó la 1 (excepciones de portabilidad), la 6 (`hmod`), la 7
(DOSCALLS implícita), la parte de `COUNTRYCODE` de la 10 y la 11
(`QSV_MS_COUNT`); al cerrar aceptó la 2, la 3, la 4, la 5, la 8, la 9, la 10,
la 12 y la 14, y la 13 con un ajuste (`hmod` en la línea `os2: exec`).

1. **Excepciones de portabilidad (R0)** (indicada por el usuario el 18 de
   octubre de 2026). La lista de la spec omitió `roottask/tareas.h` y tres
   pruebas de S3 y del host que usan la disposición de la EPT
   (`test/host/test_cspace.c`, `test/s3/s3echo_mem.c` y
   `test/s3/s3echo_os2.c`); se agregan a
   `scripts/portability-exceptions.txt`. `roottask/elf.c` se mantiene por
   `EM_X86_64`, que la regla no detecta, y `servers/memory/memory.c` solo
   nombra la EPT en comentarios; el script avisa de las dos sin fallar. La
   regla revisa archivos C y de ensamblador versionados o nuevos no
   ignorados, sin comentarios ni cadenas; divide cada identificador en
   palabras (por `_` y por cambios de mayúsculas), de modo que `ROOT_DEPTH`
   no cuenta como EPT y `seL4_TCB_SetEPTRoot` sí. Fuera de la regla quedan
   `monitor/`, `guest/`, todo directorio `arch/`, `kernel/`, `out/` y
   `docs/`.
2. **Ordinales privados (R1).** `kind = "private"` lleva las mismas claves
   que `remote` (`op`, `on_bad_pointer`, `params`) y se despacha igual; la
   regla del rango vale para toda DLL del mapa. Nombres: `DOS_START_FAIL`
   (`0xFFF0`) y `DOS_START_DONE` (`0xFFF1`), como `DOS_TRAMPOLINE`. Su
   `source` cita la spec: no son datos de compatibilidad. El rango se publica
   en `loader/gen_constants.h` (`GEN_PRIVATE_ORDINAL_FIRST` y `_LAST`) para
   que el cargador rechace su importación. Un export sin parámetros
   (`start_done`) ya no declara el arreglo `a[]` en el despacho.
3. **`startup` y `startup_env` (R1).** Solo en el servidor con
   `personality`; cadenas no vacías de ASCII imprimible (van como literales
   C). `startup` admite hasta 32 entradas (eran 16; subido por el usuario el
   20 de octubre de 2026 para los casos de EXEPACK-G de S6a-2); `startup_env`
   no tiene límite de
   cantidad en la spec y no se le fija uno. Se generan en
   `roottask/gen_boot_table.c/.h` como `gen_startup[]` y `gen_startup_env[]`,
   terminadas en 0, con `GEN_STARTUP_N`, `GEN_STARTUP_ENV_N` y
   `GEN_STARTUP_MAX`. El `servers.toml` de producción no lleva `startup`.
4. **Error 474 de `DosQueryCp` (R1).** El mapa no declara errores por API:
   las operaciones de `os2/` responden APIRET sin traducción y los declaran
   en la IDL (decisión 19 de S8). Por eso 474 se declara en
   `os2sys.query_cp.errors` y se agrega `ERROR_CP_NOT_MOVED` a
   `api/errors.toml`; `api/doscalls.toml` solo lo anota en un comentario. El
   servidor no lo devuelve hoy (la tabla de servicios solo usa 473).
5. **`s4test` entre R1 y R7.** Su demultiplexor de `os2proc` exige ahora
   `start_fail` y `start_done`; se agregan como falla de la prueba (los
   invitados de S4 no tienen trampolín) para que la imagen S4 siga enlazando
   hasta R7. `test-s4.sh B` pasa con R1.
6. **Registro, carga y fixtures (R3).** El EXE también tiene entrada en el
   registro (para el orden, los nombres y la búsqueda de direcciones de
   D-90), pero sin dirección global: `base` = su menor base de enlace y
   `delta` = 0. **`hmod`** (indicado por el usuario el 18 de octubre de
   2026): índice del registro global + 1 (`os2exec_hmod`), con la misma
   numeración para el EXE y las DLL; nunca vale 0 ni supera `0xFFFF` (el
   registro rechaza más entradas con `NO_MEMORY`); es estable durante la
   sesión porque las entradas no se reutilizan (D-157); es opaco y no
   codifica direcciones. Las APIs futuras que reciban un `hmod` lo validarán
   contra las instancias del proceso llamador. `os2exec_buscar_dir` informa
   el offset respecto de la base de la región del módulo. Los demás límites
   fijos (16 instancias, 16 importaciones, 16 objetos, 31 caracteres, 4
   procesos) dan `QUOTA_EXCEEDED`. Las DLL del registro se reservan con `vmctl.reserve`
   exacta y `COMMIT` (alineación de 4 KB) por objeto; el EXE, con
   `os2mem_objeto`. Un objeto de tamaño virtual 0 no se reserva. Las pruebas
   en el host usan DLL y EXE propios compilados con Open Watcom en
   `test/os2exec/` (bases de enlace de prueba, no de compatibilidad), un
   `FWD.DLL` sintético (*forwarder* y entrada 01h, que `wlink` no emite), una
   `NLS.DLL` de prueba hasta R5 y un `gen_constants` falso con una constante
   de prueba (el mapa real no tiene constantes). La prueba 8 recorre 9251
   variantes (bytes invertidos, campos al azar y truncamientos cada 64 bytes)
   de `hello.exe`, dos programas de prueba y seis DLL; R5 agrega las DLL
   reales del invitado.
7. **DOSCALLS implícita** (indicada por el usuario el 18 de octubre de
   2026). `os2exec` instancia `DOSCALLS.DLL` después del recorrido desde el
   EXE si nadie la importó, porque todo proceso la necesita para el
   trampolín y para `DOS_EXIT_STUB` (retorno de la entrada del EXE). Es la
   única DLL con carga implícita; recibe entrada en el registro, instancia,
   `hmod` y conteo como cualquier otra. Si falta en el *bootfs*, `os2_exec`
   falla con `NOT_FOUND` y el detalle «DOSCALLS». La prueba
   `doscalls_implicita` carga un EXE sin importaciones (`PNADA.EXE`).
8. **Bloque de arranque, TIB y entorno (R4).** En el bloque van primero los
   campos fijos (`magia` … `linea`, de `0x00` a `0x1C`) y después `init[]`
   (desde `0x20`, 8 bytes por elemento, hasta 16), para que los
   desplazamientos no dependan de `n_init`. `magia` son los bytes `'OSBK'`
   en memoria (`0x4B42534F`). `init[]` lleva solo las DLL con rutina de
   entrada, en el orden inverso al de carga; el servidor guarda su propia
   copia de los `hmod` (`orden[]`) para validar `start_fail`. El bloque TIB,
   el de D-38 y el de arranque son reservas propias de la arena privada por
   primer hueco (en ese orden), de 64 KB cada una, R y W, que `DosFreeMem`
   no libera (`os2mem_objeto_hueco` y `os2mem_objeto_liberar`, agregadas a
   `lib/os2mem`). `tib_pstack` = base del objeto de pila y
   `tib_pstacklimit` = base + tamaño virtual; `exe_esp` = ESP del encabezado
   LX (en `hello.exe`, `0x306A0`, el tope exacto). `tib_ordinal` empieza en
   1. El bloque de D-38 se arma en un búfer de 2 KB (un entorno mayor da
   `INVALID_ARGUMENT`) y su reserva es del tamaño justo redondeado a 64 KB.
   La GDT del hilo 1 se reserva en la creación (`0xF000_2000`, D-131).
9. **Protocolo de arranque (R4).** `thread_start` solo vale para el hilo 1 y
   una vez; `start_fail` y `start_done`, solo entre `thread_start` y el
   primer `start_done` o `start_fail` (después, toda llamada de arranque es
   `INVALID_ARGUMENT` y el servidor termina el proceso con `tipo=6`).
   `start_fail` exige un `hmod` de `orden[]`: el de una DLL sin rutina de
   entrada se rechaza. Terminación: los cuatro pasos de D-133 corren aunque
   uno falle y `objects.proc_exit` con `NOT_FOUND` (proceso sin tabla, como
   tras un fallo de carga) no cuenta como falla. Si falla `space_create`, se
   llama a `quiesce` y `destroy` de la tarea. Las pruebas usan una DOSCALLS
   de prueba con un `DOS_TRAMPOLINE` mínimo hasta R5; la prueba 8 recorre
   desde R4 la secuencia completa (creación, `thread_start`, `start_done` y
   terminación) en cada variante.
10. **Invitado (R5).** DOSCALLS.DLL queda con dos objetos: código y un
    objeto de datos escribible, no compartido, donde el trampolín guarda su
    propio estado (bloque, ESP de referencia, índice, `hmod` y destino), de
    modo que puede poner los registros en 0 antes de cada llamada y
    restablecer ESP sin confiar en el bloque. El paso 3 pone en cero 64
    bytes por debajo del marco de D-37, sin bajar de `tib_pstack`
    (`FS:[4]`); tras `start_done` y `popfd` se borra también la palabra
    `[ESP−4]` (retorno de `start_done` y EFLAGS), sin tocar los
    indicadores. `DOS_TRAMPOLINE` también figura por nombre en la tabla de
    nombres no residentes; su importación por nombre se rechaza igual
    (prueba con `PPRIVN.EXE`). **`COUNTRYCODE`** (indicada por el usuario el
    18 de octubre de 2026; fuente: *Control Program API*, «National Language
    Structures», pp. 213–214, fila nueva en `fuentes.md`): NLS lee
    `codepage` en el offset 4; el código de país se ignora (un solo país
    configurado), provisional hasta S0, que lo observa en la sonda
    CODEPAGE. `scripts/guest.sh` (llamado por `stubgen.sh`) compila
    DOSCALLS, NLS y los invitados de prueba de `test/s6b/` en `out/guest/`,
    y `tools/lxdump/d148.py` revisa las DLL con `lxdump`, que ahora muestra
    los indicadores del módulo (línea `flags`). Las pruebas de `os2exec`
    usan desde R5 las DLL reales (y sus mutaciones).
11. **`QSV_MS_COUNT`** (indicada por el usuario el 18 de octubre de 2026).
    El índice 14 de `DosQuerySysInfo` devuelve 0, provisional hasta el
    servicio de tiempo, igual que 15 y 16: seL4 sin MCS no da reloj a los
    servidores y no se agregan campos ni operaciones. La fila de la tabla
    se corrigió.
12. **Servidor OS/2 (R6).** Bucle propio por proceso (`srv_loop` no
    retorna): la terminación decidida al atender una petición corre después
    de responder, y el bucle vuelve cuando el proceso termina. Prioridad de
    los hilos OS/2 (el monitor): 100, como en `s4test`. `os2proc.exit`
    termina el proceso con cualquier `action` (un solo hilo). Una falla del
    monitor notificada por la root task (`task.fault_info`) termina con
    `tipo=5` y `eip` = IP del host; `thread_start`, `start_fail` o
    `start_done` fuera de protocolo, con `tipo=6`, `eip=0x0`, `modulo=-` y
    `offset=0x0` (`thread_start` responde además 1, y el monitor no entra al
    invitado). La línea de una carga fallida es `os2: carga <NOMBRE> falla
    <ESTADO> <detalle> <módulo> <valor>`, con el nombre del estado que
    `stubgen` genera ahora en `os_tipos.h` (`os_status_name`, desde
    `idl/core/status.toml`). `DosQuerySysInfo`: 17 y 19 = frames del *pool*
    (`vmctl.stats`) × 4096 (total y libres), 20 = mayor hueco de la arena
    privada del llamador bajo el piso (`arena_mayor_hueco`, agregada a
    `lib/os2mem`), 21 = piso − mayor techo privado de los procesos vivos, 25
    = índice del PID; 111 sin escribir nada. `DosQueryCp` llena el búfer
    hasta su capacidad en bytes. `os2mem` y `os2sys` de un llamador que no
    es un hilo OS/2 vivo responden 87 (487 en `free`). Con `OS2_ESTADISTICAS`
    (solo la imagen S6b) el servidor registra tras cada proceso `os2:
    estadisticas …` para las comprobaciones de fugas de `test-s6b.sh`: la
    tabla de registros de la spec no tiene una línea de contadores y las
    pruebas los necesitan.
13. **Imagen y prueba S6b (R8).** `os2sel4_cpio` admite `FILES` para meter
    en el CPIO los módulos OS/2 con su nombre; `hello.exe` va con su nombre
    versionado en minúsculas y `startup` lo pide como `HELLO.EXE` (búsqueda
    sin mayúsculas, D-149). La root task arranca la imagen como S3.
    `test-s6b.sh` delega la revisión en `scripts/s6b_comprobar.py`:
    compara cada línea de contadores con la del caso 1 (tablas de `objects`
    vacías) y el piso en las tres vueltas de `HELLO.EXE`; en el caso 4 exige
    EAX a EDI y EBP en 0, EFLAGS `0x202`, FS `0x150B`, GS 0, ESP =
    `exe_esp − 20`, `[ESP+4]` = el `hmod` de la línea `os2: exec` de
    `ENTRADA.EXE`, `[ESP+8]` = 0,
    `[ESP+0]` dentro del código de DOSCALLS (primera DLL registrada, en el
    primer hueco bajo `0x2000_0000`), entorno vacío (`\0\0`) y línea =
    entorno + 17 con `C:\ENTRADA.EXE`. `--hasta 3` revisa solo los casos 1
    a 3 de una imagen con una lista más corta (primera corrida pedida en el
    prompt). Se comprobó que el revisor detecta EFLAGS, `hmod`, fugas,
    líneas `objetos: `, salida de INITFAIL y un cambio de piso. **Ajuste**
    (pedido por el usuario el 18 de octubre de 2026 al aceptar la decisión):
    la línea de arranque pasa a `os2: exec <NOMBRE> pid=<n> hmod=<n>`
    (también en la tabla de registros), y `s6b_comprobar.py` compara
    `[ESP+4]` con ese `hmod` en lugar de exigir 4, porque el `hmod` es opaco
    (decisión 6).
14. **`s4test` sobre `lib/os2exec` (R7).** Los casos de S4 cargan código
    crudo y no un LX, así que `lib/os2exec` expone las secuencias en
    funciones aisladas: `os2exec_proc_crear` (`task.create`,
    `space_create` y el proceso con su arena), `os2exec_iniciar_hilo` (GDT
    del hilo 1, `objects.install` de 0 a 2, `create_thread` y
    `start_thread`) y `os2exec_terminar`; `os2exec_crear` las compone con
    la carga y los bloques de arranque. La GDT pasa a reservarse después de
    escribir los objetos, junto con el hilo. Los servicios sobre seL4
    (`os2exec_ops_sel4`) salen del servidor a `lib/os2exec/servicios.c`,
    compartido con `s4test`. `s4test` conserva su `os2proc` (regresión del
    monitor, sin trampolín) y sus objetos de prueba en la arena del proceso.
    El cambio de `os2sel4_cpio` (`FILES`) quedó en el commit de R6 en lugar
    del de R8, y la documentación de R7, en un commit aparte.

## Resultado

Implementada el 18 de octubre de 2026 (commits «S6b R0» a «S6b R9»; R7 con un
commit aparte de documentación). Hito 4: en B, `hello.exe` imprime y termina
con código 0 en tres vueltas, sin fugas.

| Prueba | A con TCG | A con hvf | B (Fusion) |
| --- | --- | --- | --- |
| `test-host.sh` | 0 (contenedor; incluye la regla de portabilidad, `test/os2exec` y `test_d148.py`) | | |
| Humo de S1 (`run-qemu.sh`, `run-fusion.sh`) | 0, 3 s | 0, 2 s | 0, 3 s |
| `test-s3.sh` | 0, 5 s | 0, 3 s | 0, 5 s |
| `test-s5.sh` | 0, 29 s | 0, 5 s | 0, 7 s |
| `test-s7.sh` | 0, 10 s | 0, 3 s | 0, 5 s |
| `test-s8.sh` | 0, 4 s | 0, 5 s | 0, 5 s |
| `test-s4.sh` | — | — | 0, 7 s (casos 1 a 17, tres veces) |
| `test-s6b.sh` | — | — | 0, 6 s (casos 1 a 6) |

Todas las imágenes compilan en A y B (S4 y S6b solo en B). `test/os2exec`
hace 221 comprobaciones de las pruebas 1 a 7 y recorre 9259 variantes de la
prueba 8 bajo ASan y UBSan. En el caso 4, `ENTRADA.EXE` entra con EAX a EDI
y EBP en 0, EFLAGS `0x202`, FS `0x150B`, GS 0, `[ESP+0]` = `DOS_EXIT_STUB`
(dentro de DOSCALLS), `[ESP+4]` = el `hmod` registrado, `[ESP+8]` = 0, entorno vacío y línea
`C:\ENTRADA.EXE`: Fusion no mostró otro valor de EFLAGS (riesgo «VM entry en
el trampolín»). No aparecieron importaciones ni exportaciones fuera de D-47 y
de las privadas, y ninguna DLL propia dejó ESP desbalanceado.

Pendientes que pasan a otras specs:

- **S0:** valores marcados «S0» en `DosQuerySysInfo` (incluido `MS_COUNT`,
  decisión 11), significado de EAX = 0 en la inicialización de DLL,
  `tib_pexchain` inicial, delta de `tib2_ulpri`, error 476 y código de país
  de `COUNTRYCODE` (decisión 10).
- **Spec de portabilidad (D-146):** `arch/` y build AArch64; vaciar
  `scripts/portability-exceptions.txt`.
- **S13:** terminación de DLL y `DosExitList`; **`DosExecPgm`:** traducción
  de los estados de carga a APIRET (126, 127) y argumentos de `os2_exec`.
