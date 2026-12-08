# H8 — R3: memoria de dispositivo y backend de texto VGA

Necesito que revises R3. Quedan para ti tres puntos que no decido: qué hacer
con el costo de escribir celdas en QEMU, si `h8v` entra en `ci.sh` y cómo
manejar `console.write` en una imagen con VGA (sección 7).

**Resumen.** `console` recibe de la root task los frames de 0xB8000 sin
retipar nada. Su backend VGA escribe solo las celdas que cambiaron y mueve
el cursor por el CRTC. En A, en los 8 casos, la memoria real del dispositivo
y el cursor leídos desde QEMU son iguales a la pantalla que calcula la
prueba, con todos los atributos. `ci.sh --run --limpio` terminó en verde, y
las diferencias con la línea de base son de tiempo.

- Fecha: 8 de diciembre de 2026. Spec: `docs/specs/H8.md`, ronda R3, con
  «Lo que fija R1 para R3 y R4» y «Lo que fija R2 para R3» (`bf1dc86`).
  Decisiones: D-307, D-308, D-311, D-312 (2) y D-314.
- Código: `0eae9ba`. Rótulos: **[OBS]** es lo observado, con la ruta de la
  evidencia; **[INF]** es lo que infiero.

## 1. Qué se construyó

| Archivo | Contenido |
| --- | --- |
| `tools/stubgen/modelo.py`, `gen_c.py` | Clave `device_memory = [[primero, último]]` en `servers.toml`: un solo rango por servidor, alineado a 4 KB y por debajo de 2^52. Genera `.has_devmem`, `.devmem_first` y `.devmem_last` en la tabla de arranque, y `GEN_DEVMEM_PADDR_<SERVIDOR>` y `GEN_DEVMEM_BYTES_<SERVIDOR>`. Tiene 4 pruebas de esquema nuevas. |
| `roottask/main.c`, `tareas.c` | `dar_memoria_dispositivo`: busca el Untyped de dispositivo que cubre el rango, avanza su marca de agua con Untyped hijos de potencia de dos, retipa los frames y los mapea sin caché en `KAL42_DEVMEM_BASE` (`0x8000_0000`) del servidor. Escribe en COM2 «S3 memoria de dispositivo …». |
| `lib/sel4arch` | `sel4arch_page_map_device`, con `seL4_X86_CacheDisabled` en x86_64, el atributo de la sonda de R1. |
| `lib/consola/celdas.{h,c}` | La parte pura del backend: sombra propia, diferencias por celda con el atributo tal cual, y posición del cursor solo cuando cambia. |
| `servers/console/arch/x86_64/vga.c`, `vga.h` | El backend VGA detrás del contrato de salida: escribe las celdas en `KAL42_DEVMEM_BASE` y el cursor en los índices 0x0E y 0x0F del CRTC (0x3D4 y 0x3D5), con los valores de `docs/fuentes.md`. |
| `servers/console/console.c` | Elige VGA si la imagen da `device_memory` a `console` (D-311) y mide cada petición que dibuja. |
| `test/h8v/`, `scripts/test-h8v.sh`, `scripts/h8v_qemu.py` | Imagen `h8v` (A) y su prueba según D-312 (2). |

No se tocaron VIO, KBD, la IDL ni las imágenes de CI. `idl/servers.toml` y
los `servers.toml` de las demás imágenes no cambiaron. `console` no retipa
memoria: no hay excepciones nuevas en `docs/reglas-arquitectura.toml`, y
siguen las 18 de antes.

### Decisiones de implementación

1. **La selección del backend sale del recurso.** Una imagen que da
   `device_memory` a `console` dibuja en VGA. Las demás dibujan por COM1. La
   imagen agrega `vga.c` con `target_sources(console PRIVATE
   ${CONSOLA_VGA})`, como `h6ba` agrega su definición. Es una sola salida
   por imagen (D-311). El requisito 5 de la spec, la selección declarada en
   la configuración de la imagen, queda cubierto así para la salida. La
   entrada se elige en R4 y R5.
2. **Avance hasta 0xB8000.** La root task no gasta un frame por página
   antes del rango, como hacía la sonda. Retipa 4 Untyped hijos (512, 128,
   64 y 32 KB) y después los 8 frames.
3. **`io.write` con VGA.** Va siempre al búfer y se dibuja, también en modo
   flujo, porque la pantalla muestra la sesión. `console.write` se acepta y
   no se muestra (sección 7, punto 3).
4. **Contadores en la imagen VGA.** `com1` y `rafaga_max` de `text.stats`
   cuentan los bytes que escribe el backend VGA, 2 por celda. `redibujos`
   cuenta los dibujos que escribieron las 2000 celdas. La IDL no cambia.
5. **Éxito por backend** («Lo que fija R2 para R3»). El backend VGA informa
   su propio resultado. Si falla un puerto del CRTC, escribe «consola: vga:
   puertos del CRTC fallidos en …» y la petición responde `IO_ERROR`.

## 2. Comprobación en A (D-312, 2)

`scripts/test-h8v.sh A` (evidencia en `A/`, sobre `0eae9ba`, con el árbol
limpio salvo `docs/conocimiento/`; `A/commit.txt`). Después de cada caso, el
proceso de prueba espera una tecla por COM1. Mientras tanto,
`h8v_qemu.py`:

- detiene el invitado;
- lee 4000 bytes de 0xB8000 con `pmemsave` y los registros 0x0E y 0x0F del
  CRTC con el monitor, restaurando el índice;
- reanuda el invitado;
- compara lo leído con la pantalla que calcula su propio modelo de las
  operaciones del caso, sin usar `read_cells`.

| Caso | Operación | Bytes distintos | Cursor leído = esperado |
| --- | --- | --- | --- |
| 1 `celdas` | 2000 celdas con 95 caracteres y 256 atributos, el bit 7 incluido | 0 | 994 = 994 (12, 34) |
| 2 `una_celda` | «Z» 0x4E en (24, 79) | 0 | 0 = 0 |
| 3 `sin_cambio` | lo mismo otra vez | 0 | 0 = 0 |
| 4 `caracteres` | «HOLA» en (5, 10), sin cambiar los atributos | 0 | 0 = 0 |
| 5 `desplazamiento` | toda la pantalla una línea arriba, fila nueva « » 0x1F | 0 | 0 = 0 |
| 6 `tty` | «abc», CR, LF, «xyz» con el atributo de ANSI | 0 | 1683 = 1683 (21, 3) |
| 7 `io_write` | «io» por el handle 1 | 0 | 1685 = 1685 (21, 5) |
| 8 `peor_caso` | 2000 celdas con 0xFF y 0xFE alternados | 0 | 1999 = 1999 (24, 79) |

- **[OBS]** En los 8 casos, los 4000 bytes leídos de la memoria real son
  iguales a los esperados, caracteres y atributos
  (`A/resultados.txt`, `A/vga-caso<n>.bin` y `A/esperado-caso<n>.bin`).
  El CRTC está en 0x3D4.
- **[OBS]** COM1 no recibió nada de la imagen. Solo tiene los 306 bytes del
  firmware (SeaBIOS e iPXE, hasta «Booting from ROM..»), como en R1
  (`A/com1.log`).
- **[OBS]** Las capturas `A/pantalla-caso<n>.png` muestran la misma
  pantalla.
- **[OBS]** La root task escribió «S3 memoria de dispositivo console
  0xb8000 bytes=32768» antes de arrancar `console` (`A/serial.log`).

## 3. Mediciones (spec, «Lo que fija R2 para R3»)

Las mide `console` con `lib/clock`, por petición que dibuja. La
actualización de `lib/textses` va desde la recepción de la petición hasta
el dibujo. El dibujo VGA es la llamada al backend. Los valores son el
máximo y el total por caso, en ns (`A/mediciones.txt`). B no se midió: R3
se comprueba en A.

| Caso | Peticiones que dibujan | `lib/textses`, máximo | Dibujo VGA, máximo | Dibujo VGA, total | Celdas escritas |
| --- | --- | --- | --- | --- | --- |
| 1 `celdas` | 2 | 16 957 | 28 011 538 | 28 049 906 | 2000 |
| 2 `una_celda` | 2 | 485 | 24 587 | 45 999 | 1 |
| 3 `sin_cambio` | 2 | 793 | 5 438 | 10 262 | 0 |
| 4 `caracteres` | 1 | 679 | 61 879 | 61 879 | 4 |
| 5 `desplazamiento` | 1 | 9 729 | 26 814 422 | 26 814 422 | 2000 |
| 6 `tty` | 2 | 1 093 | 107 060 | 132 071 | 6 |
| 7 `io_write` | 1 | 508 | 67 240 | 67 240 | 2 |
| 8 `peor_caso` | 2 | 12 999 | 27 389 462 | 27 413 671 | 2000 |

- **[OBS]** Actualizar `lib/textses` cuesta como máximo 17 µs, en una
  escritura de toda la pantalla.
- **[OBS]** Recorrer la sombra sin cambios cuesta unos 5 µs (caso 3).
- **[OBS]** Escribir celdas cuesta unos 14 µs por celda. 2000 celdas
  tardan de 27 a 28 ms, y 4 celdas 62 µs.
- **[INF]** El costo por celda viene de QEMU: con hvf, cada escritura en
  la memoria VGA emulada sale de la máquina virtual. El backend escribe 2
  bytes por celda. No lo verifiqué con un perfil de QEMU.
- **Comparación con la serie:** el peor caso por COM1 tardó 386 ms en
  `h6s` (`H6S med peor_redibujo`, H6), y en VGA 27 ms. No optimicé nada,
  como pide la spec.

## 4. Pruebas de host

En `test/consola` pasaron las pruebas `celdas_diferencias` y
`celdas_cursor`, 86 comprobaciones en total con las de R2. Comprueban lo
siguiente:

- la primera actualización escribe las 2000 celdas, sea cual sea el
  contenido del dispositivo;
- después solo se escriben las que cambiaron: un carácter, un atributo
  solo, la primera y la última celda;
- una celda alterada fuera del backend no se reescribe si la sesión no
  cambió, porque la comparación es con la sombra;
- los 256 atributos se escriben tal cual;
- una pantalla entera que cambió se escribe completa, y una reinicialización
  vuelve a escribirlo todo;
- la posición del cursor es fila × 80 + columna, se informa solo cuando se
  mueve, y se reescribe si el backend la olvidó.

La autonomía enlaza `consola.c`, `celdas.c` y `textses.c` y comprueba que
`nm -u` queda vacío. En `stubgen` hay 4 pruebas nuevas de
`device_memory`: válida, no alineada, dos rangos e invertida.

## 5. Calidad y línea de base

- **N1:** `scripts/ci.sh --run --limpio` terminó con «ci: OK»
  (`ci-resumen.txt`):
  - 27 de 27 conjuntos de pruebas del host con ASan y UBSan;
  - `fanalyzer` y `cppcheck` sin hallazgos nuevos;
  - reglas de arquitectura con 0 hallazgos nuevos y 18 excepciones, las
    mismas que antes.
- **Mutación de `lib/consola`** (`mutacion-h8r3-consola.txt`): 11
  mutantes, 9 muertos, 1 sobreviviente y 1 sin cobertura.
  - El sobreviviente es el `<` por `<=` de R2, equivalente.
  - El sin cobertura está en `celdas.c`. `mutar.py` no informa la línea, y
    no la ubiqué.
- **Línea de base de COM1** (`compare-baseline-resumen.txt`): comparé
  contra la corrida de cierre de R2, copiada en `out/baseline-H8-R3/`. De
  76 archivos, 4 tienen diferencias.
  - **[OBS]** `B-h6s.com1`: la línea de base es un prefijo exacto del
    nuevo, con 89 redibujos contra 91 en el caso 15. Es la diferencia de
    tiempo aceptada en R2. `A-h6s.com1` es idéntico. Los otros 36 COM1
    son idénticos.
  - **[OBS]** `B-h6b.com2` y `B-h6bk.com2` cambian solo en valores de
    tiempo: los ns de `ldt cerrojo` y los bytes 6 a 9 de `KBDKEYINFO`.
  - **[OBS]** En `B-h7.com2`, la línea `os2: estadisticas` después del fin
    de `EXE2BIN.EXE` (pid 30) dio `objetos=6,1` en lugar de `4,1`; la
    siguiente vuelve a `4,1`.
  - **[OBS]** Repetí `scripts/test-h7.sh B` dos veces con el mismo binario
    de R3. En la segunda repetición, esa línea dio `objetos=4,1`, y el
    COM1 y el COM2 de `h7` son idénticos a la línea de base
    (`h7-repeticion.txt`). De la primera no guardé esa línea.
  - **[INF]** `objects` suelta los handles del hijo durante la secuencia de
    `proclife.exit`. Si la línea de estadísticas llega antes, cuenta 2 más.
    R3 no cambió `objects`, `proc` ni `os2`.

## 6. Evidencia versionada

| Archivo | Contenido |
| --- | --- |
| `A/` | Corrida de `scripts/test-h8v.sh A` sobre `0eae9ba`: `resultados.txt`, `vga-caso<n>.bin`, `esperado-caso<n>.bin`, `pantalla-caso<n>.png`, `mediciones.txt`, `serial.log`, `com1.log`, `conductor.txt`, `commit.txt` y `sha256.txt` |
| `ci-resumen.txt`, `compare-baseline-resumen.txt` | Corrida de `ci.sh --run --limpio` del árbol de R3 (el mismo código que `0eae9ba`) y la comparación con la línea de base |
| `h7-repeticion.txt` | Comparación de la segunda repetición de `h7` con la línea de base |
| `mutacion-h8r3-consola.txt` | Mutación de `lib/consola` |

## 7. Lo que queda para ti

1. **Costo por celda en QEMU.** Escribir la pantalla entera tarda unos
   28 ms en A. Dos opciones:
   - Dejarlo así hasta R5, donde la demostración en B dirá si se nota.
     **Lo recomiendo**, porque no hay todavía una medición en hardware ni
     en Fusion.
   - Escribir cada celda como una palabra de 16 bits. Inferido: la mitad de
     salidas de la VM. Cambia la forma de escribir, no el resultado.
2. **`h8v` en CI.** La imagen no está en `ci.sh`, porque la regla era no
   tocar CI. Sin eso, un cambio futuro puede romperla sin que nadie lo
   note. Dos opciones:
   - Agregarla a `build-A` y `run-A` en R6, al cerrar H8. **Lo recomiendo.**
   - Dejarla como prueba manual.
3. **`console.write` en una imagen con VGA.** Hoy se acepta y no se muestra
   en ninguna parte. D-311 dice que el diagnóstico va por COM2. Dos
   opciones:
   - Copiarlo a COM2.
   - Dejarlo como está.

   Lo veo como parte de la imagen interactiva de R5, y no lo cambié.
