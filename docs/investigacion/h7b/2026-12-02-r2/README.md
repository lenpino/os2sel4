# H7b R2: entrega de las fallas del hardware

**Necesito que revises R2 y que decidas cómo seguir con el fallo
intermitente del temporizador (sección 6).** R2 está completa, con
`scripts/ci.sh --run` en verde en el cuarto intento. No empecé R3.

**Resumen.**
- El monitor informa cada falla a `os2`. `os2` la traduce por causa y responde entregar o terminar. Con entregar, el monitor escribe el marco bajo SS:SP y entra a `DOS_XCPT_ENTRY` de DOSCALLS.
- Las 23 variantes de `EXCEPCIONES` que corre `XCLANZA` coinciden con ArcaOS, `ANIDADA` incluida. `VIOKBDP` también coincide, con las exclusiones de la sección 2.2. Las pruebas propias del marco, de la pila de 16 bits y de los rechazos pasan.
- Hubo tres intentos fallidos de `ci.sh --run` antes del verde. Sus registros se conservaron y están versionados en `os2sel4/` (sección 5).

Spec H7b, R2 (`docs/specs/H7b.md`, fila R2 de «Rondas»; D-297, D-299,
D-302, D-305). Commit del código: `c0b2435`. Evidencia: `os2sel4/` en esta
carpeta.

## 1. Qué se implementó y dónde

| Pieza | Dónde | Qué hace |
| --- | --- | --- |
| Respuesta de `os2proc.exception` | `idl/os2/os2proc.toml` | Devuelve `action`, `number`, `nparam`, `info0`, `info1` y `entry`. El informe agrega `datos`: los cuatro bytes en el EIP lineal, el acceso del puntero de una API y `tib_pexchain` del hilo. `kind` 7 es un marco inválido |
| Traducción por causa (D-302) | `servers/os2/arch/x86_64/excepcion.c` (`arch_traducir`, `arch_privilegiada`) | Da el número `XCPT_*` y sus parámetros para cada causa. Cada fila lleva su marca ([OBS], [DOC], [INF] o [PROV]) en el comentario de cabecera |
| Decisión de entregar | `servers/os2/os2.c` (`os2proc_exception`) | Entrega si la causa tiene número, la cadena del hilo no está vacía, DOSCALLS exporta `DOS_XCPT_ENTRY` y el proceso no está terminando. Si no, termina como antes de H7b, con el número traducido en los `RESULTCODES`. No hace IPC saliente |
| Marco | `monitor/marco.c` y `marco.h` | `marco_ubicar` ubica el marco bajo SS:SP solo con las partes ocultas de SS del VMCS. `marco_llenar` arma el registro y el contexto con los valores exactos de la falla. `marco_respuesta_valida` valida la respuesta de `os2` |
| Entrega | `monitor/monitor.c` (`entregar`) | Informa la falla, escribe el marco con `gen_guest_write` y carga el vCPU en `DOS_XCPT_ENTRY` con ESP en el marco, DF sin cambio y TF en 0 |
| Fallas de comunicación (sección 7 de la spec) | `monitor/monitor.c` (`entregar`) | Un error de seL4 del informe se registra y el hilo no vuelve, sin segundo informe. Una respuesta mal formada se informa una sola vez como `kind` 5 |
| Puntero inválido de una API | `tools/stubgen/gen_c.py`, `monitor/monitor.c` (`gen_raise_exception`) | El gancho recibe si el despacho escribía y, para un puntero 16:16, su valor. `gen_monitor_ptr16` dice si el selector tiene descriptor. Así `os2` da la fila de la causa |
| Entrada en DOSCALLS | `guest/doscalls/xcptasm.asm` (`DOS_XCPT_ENTRY`, ordinal `0xFFF9`), `xcpt.c` (`xcpt_hw_c`) | Recibe el marco y despacha con el mismo despachador de 356. Continuar carga el contexto con `monitor.context`. Una falla sin resolver termina con la ruta de D-303 |
| Ordinal privado | `guest/doscalls/privadas.lnk`, `lib/os2exec/proceso.c` | El cargador guarda en `eip_xcpt` la dirección de `DOS_XCPT_ENTRY` de la DOSCALLS del proceso |
| Imagen `h7b` | `test/h7b/`, `scripts/test-h7b.sh`, `scripts/h7b_comprobar.py` | `XCLANZA` corre las variantes con fallas del hardware, los casos nuevos de `XCPRUEBA` y `VIOKBDP.EXE` |

`DosExit` no cambió en R2. Las personalidades de prueba de `s4` y `s10p`
responden siempre terminar.

## 2. Comparación dual por variante

`EXCEPCIONES.EXE` es el binario de R0 que corrió en ArcaOS (SHA-256
`662a18d6…`, en `os2sel4/h7b-sha256.txt`). Los resultados son de
`os2sel4/h7b-comparacion.txt`. `h7b_comprobar.py` terminó con «ok».

### 2.1 Variantes de `EXCEPCIONES`

| Variante | Líneas iguales | `RESULTCODES` en os2sel4 |
| --- | --- | --- |
| `CADENA` | 34 | `TC_EXIT`, 0 |
| `QUITAR_MEDIO` | 39 | `TC_EXIT`, 0 |
| `DESENROLLAR` | 35 | `TC_EXIT`, 0 |
| `UNWIND0` | 3 | `TC_EXIT`, 0 |
| `NOCONT` | 19 | `TC_EXCEPTION`, 4660 |
| `DESORDEN` | 14 | `TC_EXIT`, 0 |
| `DIRECTO_USR` | 1 | `TC_EXCEPTION`, 4660 |
| `NOCONT_HIJO` | 46 | `TC_EXCEPTION`, 4660 |
| `BUSCAR` (R2) | 33 | `TC_EXCEPTION`, 5 |
| `CONTINUAR` (R2) | 12 | `TC_EXIT`, 0 |
| `PILA` (R2) | 15 | `TC_EXIT`, 0 |
| `ANIDADA` (R2) | 43 | `TC_EXIT`, 0 |
| `LEER0` (R2) | 7 | `TC_EXIT`, 99 |
| `RESERVADO` (R2) | 8 | `TC_EXIT`, 99 |
| `SOLOLECTURA` (R2) | 8 | `TC_EXIT`, 99 |
| `SEL_LIBRE` (R2) | 9 | `TC_EXIT`, 99 |
| `SEL_RESERVADO` (R2) | 8 | `TC_EXIT`, 99 |
| `SEL_GDT` (R2) | 7 | `TC_EXIT`, 99 |
| `SEL_LIMITE` (R2) | 11 | `TC_EXIT`, 99 |
| `SEL_SOLOLECTURA` (R2) | 9 | `TC_EXIT`, 99 |
| `DIVISION` (R2) | 5 | `TC_EXIT`, 99 |
| `ILEGAL` (R2) | 5 | `TC_EXIT`, 99 |
| `PRIVILEGIADA` (R2) | 5 | `TC_EXIT`, 99 |

- En las once fallas por causa, el manejador de la sonda termina con 99
  (`S0_XCPT_SALIDA`). Lo que se compara con ArcaOS son las líneas `xcpt=`,
  `info0` e `info1`.
- `ANIDADA` es la primera comparación con una falla del hardware dentro de
  un manejador. En R1, `EH_NESTED_CALL` solo se había probado con una
  excepción de software (`ANIDADA_SW`).
- Las distancias de `PILA` respecto del ESP de la falla no se comparan
  (criterio de aceptación 2).

### 2.2 `VIOKBDP`

`VIOKBDP.EXE` es la forma dual de `PUNTERO`: llama a `VioGetCurPos` con un
puntero 16:16 sin descriptor, bajo un manejador. La referencia es
`test/fixtures/s0/VIOKBD-PUNTERO.txt`, derivada de
`docs/investigacion/s0/2026-12-01b/VIOKBDP-VENTANA.TXT`. El resultado fue
«VIOKBD-PUNTERO.txt: 40 líneas iguales».

- Se comparan `xcpt` (0xC0000005) e `info0` (8, `XCPT_SPACE_ACCESS`).
- Se excluyen `puntero.dir`, la dirección lineal de la instrucción, que
  depende de cada sistema. También se excluye `puntero.info1`
  (`test/s0/viokbd/reglas.txt`).
- `info1` es 0x5C en ArcaOS y 0x54 en os2sel4. En os2sel4 es el selector
  sin descriptor con RPL 0 (el puntero usa 0x57) [PROV, D-279 (2)]. Qué
  selector es el 0x5C de ArcaOS sigue [DESC].
- El volcado completo está en `os2sel4/h7b-VIOKBDP.TXT`.

### 2.3 No comparadas en R2, y lo que queda para R3

- `DOSEXIT` y `HIJO_DOSEXIT` quedan para R3, porque el aviso en un
  `DosExit` normal está reservado a R3 (D-303, 5).
- R3 empieza por las variantes duales `DOSEXIT_HILO` y `LISTA` y un punto
  de detención (fila R3 de la spec). También debe agregar el caso del
  retorno de la entrada del EXE (spec, final de la sección «Decisiones del
  agente en R1»).
- `DIRECTO` y la `PADRE` completa (`SINMAN_ACC`, `SINMAN_DIV` y
  `HIJO_BUSCAR`) no corren en `XCLANZA`. El informe de R1 las asignaba a R2.
  No sé por qué no se agregaron: no encontré el motivo en el código ni en
  `test/h7b/README.md`. Las fallas sin manejador terminan por la misma ruta
  que antes de H7b. `BUSCAR` cubre una falla del hardware sin resolver.
- `ANIDADA` no deja nada pendiente para R3.

## 3. Pruebas

### 3.1 Marco y respuesta, en el host

`test/monitor/test_monitor.c`, en `out/ci/test-host.log` del cuarto intento:

- `marco_ubicacion`:
  - con la pila plana, el marco queda bajo ESP y alineado a 4;
  - con B = 0, solo cuenta SP, en la base lineal más SP;
  - se rechazan un SP menor que el marco, un marco fuera del límite y un
    SS inutilizable;
  - un segmento expand-down admite desplazamientos sobre el límite hasta
    0xFFFF;
  - no se pasa de 4 GB ni se envuelve.
- `marco_contenido`: banderas 0, `NestedExceptionReportRecord` 0, el ESP de
  la falla con sus bits altos, y los parámetros en 0 cuando no hay.
- `marco_respuestas`: una respuesta con número 0, más de dos parámetros o
  una entrada fuera del límite es mal formada.
- `marco.c` no tiene símbolos externos (`nm -u` vacío).

### 3.2 Traducción por causa, en el host

`test/host/test_arch_xcpt.c` usa como entrada los datos en bruto que el
monitor informó para cada variante. Las expectativas son las filas de la
spec, con las constantes de `bsexcpt.h`. Pasan los cinco grupos:
`filas_observadas`, `punteros_de_api`, `filas_documentadas`, `sin_numero` y
`privilegiadas`.

### 3.3 Pila de 16 bits y marco inválido, en la imagen `h7b`

Casos nuevos de `XCPRUEBA`. El número es 0xC000001C (UD2), y 28 son sus 16
bits bajos.

| Caso | Qué prueba | Resultado en os2sel4 |
| --- | --- | --- |
| `MARCO_MEMORIA` | ESP plano en memoria que no es del proceso | `monitor: marco invalido motivo=memoria`; `TC_EXCEPTION`, 28, causa 5 |
| `PILA16_CORTA` | SS de la LDT (B = 0) con SP menor que el marco | `motivo=sp`; `TC_EXCEPTION`, 28, causa 5 |
| `PILA16_LIMITE` | SS de la LDT con SP fuera del límite | `motivo=limite`; `TC_EXCEPTION`, 28, causa 5 |
| `PILA16_MEMORIA` | Otro hilo libera el objeto de 64 KB con SS cargado | `motivo=memoria` con `ss_base=0x60000`; `TC_EXCEPTION`, 28, causa 5 |
| `PILA16_ENTREGA` | SP = 0x8000 con basura en la mitad alta de ESP | Entrega correcta; continuar se rechaza; `TC_EXCEPTION`, 28, causa 4 |

En `PILA16_ENTREGA`, el manejador comprobó seis cosas, todas con 1:

- el contexto tiene el selector de SS de la falla;
- el contexto tiene CS plano;
- el registro está bajo la base más SP;
- el contexto está bajo la base más SP;
- el manejador corre con SS plano;
- el manejador corre con CS plano.

Además, `ctx_esp` es 0xABCD8000, el ESP exacto de la falla.

`PILA16_MEMORIA` comprueba además que el hilo 2 cargó SS, que `DosFreeMem`
devolvió 0 y que el proceso no siguió.

### 3.4 Rechazos

- COM2 registra los rechazos de `monitor.context` que esperaba
  `h7b_comprobar.py`. El de SS pasó de 2 a 3 por `PILA16_ENTREGA`.
- Los casos de R1 de rechazo con selectores de la LDT
  (`RECHAZO_LDT_CS`, `RECHAZO_LDT_SS` y `RECHAZO_LDT_DS`) siguen dando
  `TC_EXIT`, 0.
- La terminación por un `#SS` de un marco de 16 bits de `VMCALL` pasa por
  `entregar`. Con la cadena vacía, `ABIFSS` de `test-h6ba` termina igual que
  antes. La entrega de ese `#SS` a un manejador no tiene una prueba propia.

### 3.5 No regresión

En el cuarto intento pasan `test-s13` (seis programas con sus rutinas de
terminación, 147 líneas en COM1) y las demás pruebas de `run-A` y `run-B`.
Las pruebas propias de R1 de `XCPRUEBA` dan los mismos `RESULTCODES` que en
R1.

## 4. Decisiones de implementación de R2

### 4.1 Aprobadas durante la ronda

1. **La continuación con selectores de la LDT sigue rechazada [PROV].**
   `monitor.context` no cambió. `PILA16_ENTREGA` lo comprueba: el
   manejador continúa, el monitor rechaza SS y el proceso termina con la
   causa 4.
2. **La pila de 16 bits se valida sin leer la LDT.** `marco_ubicar` usa
   solo la base, el límite y los derechos de acceso de SS que guarda el
   VMCS. `ldt_leer` conserva un solo lector (A8.2, D-279 (1)).
3. **La continuación en 16 bits es un pendiente obligatorio.** La forma
   prevista es `descriptor_ldt`. R2 no la implementa.

### 4.2 Tomadas por el agente en R2, para tu revisión

1. **Cadena vacía:** con `tib_pexchain` en `END_OF_CHAIN`, `os2` responde
   terminar sin entregar. El fin es el mismo que antes de H7b, con el número
   traducido [PROPIA].
2. **Manejador de una falla en código de 16 bits:** corre con CS, SS, DS y
   ES planos y FS en el TIB del hilo. El contexto conserva los valores de la
   falla [PROPIA].
3. **TF en 0 al entrar a `DOS_XCPT_ENTRY`** [PROPIA]. El paso a paso
   (`XCPT_SINGLE_STEP`) tiene número, pero ninguna prueba lo produce.
4. **Causas sin número** (#MF, #XM, #AC y los `kind` 3 a 5): el proceso
   termina sin entrega y con `codeResult` 0 [PROV].
5. **`XCPT_BREAKPOINT`** usa el valor de `bsexcpt.h`. `cp2.inf` (`toc:835`)
   da 0xC0000006, que en `bsexcpt.h` es `XCPT_IN_PAGE_ERROR`. La fila está en
   `docs/fuentes.md`.
6. **Línea de COM2 de una falla que termina:** `os2` no escribe una línea
   propia, solo la de «os2: fin … motivo=excepcion». Así no cambia el COM2
   de las imágenes anteriores a R2 (S13, H6b, S10 y S11).

## 5. Intentos de `scripts/ci.sh --run`

Los registros de los intentos 1 a 3 estaban en el directorio temporal de la
sesión anterior. Están copiados en `os2sel4/ci-intento1.txt` a
`ci-intento3.txt`, con el resumen y el fragmento del paso que falló.

| Intento | Fin | Paso que falló | Árbol |
| --- | --- | --- | --- |
| 1 | 08:08:22 | `run-B`, `test-s13` (S13XCP, en los dos intentos internos) | Anterior a `c0b2435` |
| 2 | 08:12:04 | `build-A`: `xcpasm.asm(171)`, «Invalid instruction with current CPU setting» | Anterior a `c0b2435` |
| 3 | 08:34:06 | `run-B`, `test-s11n`: «falta time: irq pin=<n> observada» | El de `c0b2435`, según las fechas |
| 4 | 09:00:26 | Ninguno: `ci: OK` | El de `c0b2435` |

**Intento 1.** `test-s13` informó «S13XCP: rutinas [], se esperaban
['S13A interrumpida', 'S13C', 'S13B']» en los dos intentos internos. En el
COM2 de ese intento, después de `os2: exec S13XCP.EXE`, hay una línea
`os2: excepcion pid=5 … -> terminar` que no está en los intentos 3 y 4. En
los intentos 3 y 4, las tres líneas `terminacion` siguen directamente a
`exec`. `servers/os2/os2.c` cambió a las 08:09:11, después del intento 1. Su
comentario actual dice que una falla que termina no escribe una línea propia
para no cambiar el COM2 de S13. Infiero que esa línea rompía la lectura del
COM2 de S13, pero no lo verifiqué.

**Intento 2.** Falló la compilación, no una prueba. `test/h7b/xcpasm.asm`
cambió a las 08:12:33.

**Intento 3.** El COM2 de `test-s11n` tiene «time: irq pin=2 sin
interrupción en 100 ms». Es el mismo síntoma del primer intento de R1
(`docs/investigacion/h7b/2026-12-01-r1/os2sel4/ci-intento1.txt`) y del
riesgo «CI intermitente» de la spec. El intento 4 corrió sobre el mismo
árbol y pasó.

**El fallo intermitente del temporizador sigue abierto.** El intento 3 lo
muestra con el árbol de R2. Nada de R2 lo explica ni lo corrige. No atribuyo
a él los intentos 1 y 2, que tienen otras causas registradas.

## 6. Lo que necesito que decidas

El fallo del temporizador apareció en el primer intento de R1 y en el
tercero de R2. Opciones:

- **A. Seguir como hasta ahora:** cada ronda cierra con una corrida completa
  en verde y versiona los intentos fallidos. Recomiendo esta opción para R3,
  porque el fallo no afecta a H7b y la regla de D-293 ya lo cubre.
- **B. Abrir una tarea propia** para diagnosticarlo antes de R3. Daría una
  causa, pero retrasa R3 por algo ajeno a la spec.

## 7. Verificado, inferido y desconocido

**Verificado:**

- El cuarto intento terminó con `ci: OK`, con la VM de ArcaOS en pausa
  antes y después (`os2sel4/ci-resumen.txt`, `os2sel4/h7b-commit.txt`).
- El árbol corrido es `c0b2435` más la fila nueva de `docs/fuentes.md`.
  Ningún archivo cambió después de las 08:14, y la corrida empezó a las
  08:34:23. `git diff HEAD` después del commit lista solo `docs/fuentes.md`.
- La lista de cambios que registró `test-h7b.sh` es igual a la lista de
  archivos de `c0b2435`.
- Las 23 variantes y `VIOKBDP` coinciden con ArcaOS, y `h7b_comprobar.py`
  dio «ok» (`os2sel4/h7b-comparacion.txt`).
- `EXCEPCIONES.EXE` es el binario de R0 (`662a18d6…`).

**Inferido:**

- El intento 1 falló por la línea `os2: excepcion … -> terminar` en el COM2
  de S13.
- El intento 3 corrió sobre el mismo árbol que el intento 4. La base es su
  duración y la fecha del último cambio: empezó hacia las 08:13:34, y el
  último cambio fue a las 08:13:30.
- La regla del `codeResult` (16 bits bajos), ya inferida en R1.

**Desconocido:**

- La causa del fallo del temporizador.
- Por qué `DIRECTO` y la `PADRE` completa no se agregaron a `XCLANZA` en R2.
- Qué selector es el 0x5C de `VIOKBDP` en ArcaOS.
- La entrega del `#SS` de un marco de 16 bits a un manejador, que ninguna
  prueba produce.
- Lo que la spec ya lista como desconocido (`pDespachador`, `DESORDEN`,
  `EH_STACK_INVALID`, `EXIT_THREAD` y varios hilos, entre otros).

## 8. Evidencia (`os2sel4/`)

| Archivo | Contenido |
| --- | --- |
| `ci-resumen.txt` | Resumen del cuarto intento |
| `ci-intento1.txt` a `ci-intento3.txt` | Resumen y fragmento del paso que falló en cada intento |
| `h7b-commit.txt` | Árbol corrido y su verificación |
| `h7b-commit-corrida.txt` | Lo que registró `test-h7b.sh`: el commit base `907631c` y los cambios sin commit |
| `h7b-comparacion.txt` | Salida de `s0-compare` y de `h7b_comprobar.py` |
| `h7b-sha256.txt` | SHA-256 de la ISO, el kernel, la root task, DOSCALLS y los tres EXE |
| `h7b-com1.log`, `h7b-serial.log` | COM1 y COM2 de `test-h7b` |
| `h7b-VIOKBDP.TXT` | Salida de `VIOKBDP` volcada por `files` |
