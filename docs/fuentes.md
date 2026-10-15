# Fuentes de compatibilidad (D-04)

Cada dato de compatibilidad tiene al menos una fuente IBM o un registro
observado. Las fuentes de terceros son evidencia secundaria (enmienda a D-04).

| Dato | Fuente | Respalda |
| --- | --- | --- |
| TIB en arena privada; `0x150B` mapea el TIB y es el valor por omisión de FS; formato de TIB y TIB2 | *OS/2 Debugging Handbook, Vol. 4* (SG24-4643), §3.5.8, p. 151 | D-17, D-20 |
| `0x53` R3DS, `0x5B` R3CS, `0x63` R3PDS, `0x6B` R3THKDS, `0x150B` TIB, compuertas de 16 bits en `0x1D10`–`0x1E78` | *OS/2 Debugging Handbook, Vol. 4*, Tabla 164, pp. 245–247 | D-17, D-21 |
| DS/ES/SS = `0053` con límite `ffffffff`; FS = `150b` con límite `00000030`; CS = `005b`; punteros sobre 0x20000000 | [Registro de trap real, lista fpc-pascal (2005)](https://lists.freepascal.org/fpc-pascal/2005-August/008969.html) | D-16, D-17 |
| EXE reubicado en base 64 KB; primeros 64 KB inválidos; secuencia del loader en `DosExecPgm` | Kogan y Deitel, *Design of OS/2*, §6.3.4.2 | D-16, D-19, D-26 |
| Arenas privada, compartida y de sistema; límite de 512 MB por compatibilidad de 16 bits | *Design of OS/2*, §6.3.4.1 | D-16 |
| Tiling: 8192 descriptores × 64 KB; base = índice × 64 KB; LDT dispersa | *Design of OS/2*, §10.9 | D-03, D-16, D-17 |
| Memoria alta de 512 MB a 1 GB o VIRTUALADDRESSLIMIT, con OBJ_ANY (0x400) | Garfinkle, *OS/2 Architecture: A Programmer's Overview* (IBM, 2000) | D-16 |
| Null RPC del IBM Microkernel: 14 µs en PowerPC 604 a 100 MHz | Fleisch y Co, *Workplace Microkernel and OS: A Case Study* (1997), Tabla 5 | Referencia de rendimiento |
| Servidor OS/2 multihilo, DLL cliente, File I/O directo a File Services | [IBM Redbook SG24-4630](https://web-docs.gsi.de/~kraemer/COLLECTION/OS2/os2ppc.txt), §4.1.1–4.1.3 | D-13, D-14 |
| Pila y registros de entrada del EXE; entrada de DLL con `[ESP+8]` = 0 inicialización, 1 terminación | [Especificación LX de IBM, Toolkit Warp 4](https://archive.org/stream/IBMOS2Warp4ToolkitDocuments2/32-bit%20Linear%20eXecutable%20Module%20Format%20%28LX%29%20Specification), §2.3 | D-28, D-37 |
| Bloque de entorno contiguo con la línea de comandos detrás de la ruta | Especificación LX §2.3; [Open Watcom maino32.c](https://github.com/open-watcom/open-watcom-v2/blob/master/bld/clib/startup/c/maino32.c) (secundaria) | D-38 |
| Tamaños TIB 0x18 y TIB2 0x10; `tib_version` = `tib2_version` = 20; `tib_ordinal` único en el sistema; palabra alta de `tib2_ulpri` en 0; Must Complete hasta 65535, error 650 | *OS/2 Warp Control Program API*, pp. 46–47 y 280–285 | D-40, D-41 |
| Prioridad mantenida por el sistema en el TIB (no existe `DosGetPrty` en 32 bits) | *Design of OS/2*, §5.4 | D-41 |
| Lecturas directas de FS por runtimes: `fs:[0]`, `fs:[4]`, `fs:[0Ch]` | [Open Watcom maino32.c y stack386.c](https://github.com/open-watcom/open-watcom-v2/tree/master/bld/clib/startup/c); [kLIBC gettid.s](https://github.com/bitwiseworks/libc/blob/master/src/emx/src/lib/process/386/gettid.s) (secundarias) | D-40 |
| Constantes absolutas de DOSCALLS (`DosTIB` 419, `DosFlatCS` 369, `DosFlatDS` 370) | [kLIBC dos-data.imp](https://github.com/bitwiseworks/libc/blob/master/src/emx/src/libos2/dos-data.imp); [osFree doscalls.def](https://github.com/osfree-project/osfree/blob/81e2f166d00d83bcc56514e431c5edd074fd43a8/OS2/Shared/libs/os2386/doscalls.def) (secundarias; falta fuente IBM) | D-42 |
| Ordinales `DosWrite` 282, `DosExit` 234, `DosQuerySysInfo` 348, `DosEnterMustComplete` 380 | osFree `doscalls.def` (secundaria); 380 confirmado en *Control Program API*, p. 46 | S1, S2 |
| División cliente/servidor de la personalidad OS/2 | Holland, "What is the OS/2 Personality?", *OS/2 Technical Update '94*, pp. 1028–1032 | D-43 |
| EXEPACK:2 introducido por el nuevo linker; el loader acepta ambos métodos | *OS/2 Technical Update '94*, pp. 971–972 (sesión OS06) | D-44 |
| `DosAllocThreadLocalMemory`; `DosQuerySysInfo` índice 26 = número de procesadores | *OS/2 Technical Update '94*, p. 986 | D-45, S2 |
| Nombres de las 11 importaciones de `hello.exe`: DOSCALLS 224 `DosQueryHType`, 234 `DosExit`, 254 `DosResetBuffer`, 256 `DosSetFilePtr`, 257 `DosClose`, 282 `DosWrite`, 291 `DosQueryCp`, 299 `DosAllocMem`, 304 `DosFreeMem`, 348 `DosQuerySysInfo`; NLS 6 `DosQueryDBCSEnv` | [osFree doscalls.def](https://github.com/osfree-project/osfree/blob/81e2f166d00d83bcc56514e431c5edd074fd43a8/OS2/Shared/libs/os2386/doscalls.def); kLIBC [dos.imp](https://github.com/bitwiseworks/libc/blob/master/src/emx/src/libos2/dos.imp) y [nls.imp](https://github.com/bitwiseworks/libc/blob/master/src/emx/src/libos2/nls.imp) (dos secundarias independientes que coinciden; falta fuente observada, fase 2) | D-46, D-47, S2 |
| Firmas de las 11 APIs de `hello.exe`; ordinales DOSCALLS 224, 234, 256, 257, 291, 304 y NLS 6 | *OS/2 Warp Control Program API*: `DosQueryHType` pp. 95–96; `DosExit` pp. 277–278 (no retorna); `DosResetBuffer` pp. 153–154; `DosSetFilePtr` pp. 84–85; `DosClose` p. 64; `DosWrite` pp. 90–91 (y pp. 227–229 para pipes); `DosQueryCp` pp. 205–206; `DosAllocMem` pp. 162–164; `DosFreeMem` p. 165; `DosQuerySysInfo` pp. 109–110; `DosQueryDBCSEnv` pp. 211–212. Número de argumentos corroborado por kLIBC `dos.imp` y `nls.imp` (secundaria). Tamaño de `COUNTRYCODE` (8 bytes): sin fuente IBM aún | S2, D-47 |
| Valores de error `ERROR_INVALID_FUNCTION` (1), `ERROR_INVALID_PARAMETER` (87), `ERROR_INVALID_ADDRESS` (487) | *Control Program API*: 1 en p. 85 (`DosSetFilePtr`), 87 en p. 156, 487 en p. 165 (`DosFreeMem`) | D-23, D-51, S2 |
| Valores de error `ERROR_ACCESS_DENIED` (5) y `ERROR_NOT_ENOUGH_MEMORY` (8) | *Control Program API*: 5 en p. 64 (`DosClose`, ordinal 257); 8 en p. 186 (`DosAllocThreadLocalMemory`, ordinal 454) | D-56, S3 (servicio `task`) |
| `DosQueryDBCSEnv`: el búfer termina en dos bytes en cero si cabe; errores posibles 397, 398, 399, 401 y 476 (`ERROR_CODE_PAGE_NOT_FOUND`) | *Control Program API*, pp. 211–212. Cuál aplica a una página no soportada se confirma con S0 | D-46 |
| Formato LX para S6a: campos del encabezado, CPU 02h/03h, OS 01h, orden de bytes y palabras, nivel 0, máscara de tipo de módulo 00038000h, indicadores 10h, 20h y 2000h (§2.2, pp. 4–9); objetos (§2.4); tipos de página 00h–05h y cálculo del offset con el desplazamiento (§2.5, pp. 12–13); *bundles* 00h–04h y 80h (§2.8, pp. 14–18); tabla de páginas de fixups (§2.11, pp. 20–21); orígenes 02h–08h, 10h y 20h, destinos 00h–03h e indicadores 04h–80h; offset de origen relativo a la página y negativo en la página siguiente cuando el fixup la cruza (§2.12, pp. 21–27); registro iterado `#ITERATIONS` DW, `DATA LENGTH` DW (máximo, la mitad del tamaño de página), `DATA` (§2.17, p. 28, figura 3-26) | [Especificación LX de IBM, Toolkit Warp 4](https://archive.org/stream/IBMOS2Warp4ToolkitDocuments2/32-bit%20Linear%20eXecutable%20Module%20Format%20%28LX%29%20Specification) (PDF y texto OCR; páginas según el marcador «N of 30») | D-69 a D-72, S6a |
| La GPL de seL4 se detiene en la frontera kernel/usuario | [Modelo de licencias de seL4](https://sel4.systems/Legal/license.html) | D-33 (abierta) |

Notas:
- El manual da longitud 2 a `tib_ptib2`; la estructura del Toolkit lo define
  como puntero de 4 bytes (`PTIB2`) en 0x0C. Resuelto.
- Los PDF citados están en la biblioteca local del autor y no se versionan.
