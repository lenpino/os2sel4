# Spec SQ: pipeline de calidad del código

- Estado: aprobada el 28 de octubre de 2026; cerrada el 3 de noviembre de
  2026 con R7 diferido (D-243).
- Depende de: S10 cerrada. Desbloquea: SM (nace con el pipeline).
- Orden propuesto (modifica D-225): SK → S10 → **SQ** → SM → S13 → S11 → S12 → H5.
- Decisiones aplicables: D-143 a D-146 y D-183 (regla de portabilidad),
  D-145 y D-185 (`ci.sh`), D-214 (regla `kal42`), D-230 a D-236 (nuevas).

Hasta S10, `ci.sh` responde si el sistema funciona: compila, pasa las pruebas
y compara las salidas con una línea base. SQ agrega tres preguntas: si el
código está bien construido, si respeta la arquitectura y si las pruebas
detectarían un error. No cambia el comportamiento del sistema; las únicas
modificaciones de código permitidas son correcciones de defectos que las
herramientas encuentren, cada una justificada.

## Principio: trinquete

Lo que existe al comenzar SQ queda registrado como línea de partida, con una
justificación por excepción. Desde entonces, un hallazgo nuevo hace fallar
`ci.sh`, y las listas de excepciones solo pueden disminuir. Es el mecanismo
que ya usan `scripts/portability-exceptions.txt` y
`scripts/kal42-exceptions.txt`.

## Requisitos de diseño del pipeline (costo de operación)

- **Salida breve.** Cada comprobador imprime en `ci.sh` una sola línea
  (por ejemplo, «cppcheck: ok, 0 nuevos, 42 excepciones»). El detalle va a
  `out/calidad/<comprobador>.txt` y solo se lee cuando hay hallazgos nuevos.
- **Umbral de ruido.** Si en R0 una herramienta produce más de 100 hallazgos,
  primero se acota su conjunto de comprobaciones, con decisión, y solo
  después se clasifican.
- **Una corrida larga por punto de detención.** `ci.sh --run` se ejecuta una
  vez por punto de detención o cierre, no después de cada cambio pequeño;
  entre puntos basta `ci.sh` sin opciones.

## Niveles

| Nivel | Cuándo | ¿Bloquea? |
| --- | --- | --- |
| N1. Construcción y arquitectura | `ci.sh`, en cada commit | Sí |
| N2. Métricas, cobertura y mutación | `ci.sh --run`, al cerrar una spec | No; una alerta exige justificación |
| N3. Revisión independiente | Al cerrar una spec | Sí, hasta resolver o aceptar cada hallazgo |
| N4. Utilidad con programas reales | En los hitos | Es criterio del hito (lo define H5) |

### N1. Construcción y arquitectura

- El código propio compila con `-Wall -Wextra -Werror`. El kernel, sel4runtime,
  el código generado de terceros y Open Watcom quedan fuera; el código
  generado por `stubgen` queda dentro.
- Análisis estático con `gcc -fanalyzer` (gcc 14 del contenedor) y `cppcheck`
  (paquete de Debian, fijado en `toolchain.lock`), cada uno con su archivo de
  excepciones.
- Las pruebas del host se ejecutan dos veces: como hoy, y compiladas con
  AddressSanitizer y UndefinedBehaviorSanitizer. Los binarios para seL4 no
  usan sanitizadores.
- Reglas de arquitectura declaradas en `docs/reglas-arquitectura.toml` y
  comprobadas por `scripts/check_arquitectura.py`. La lista inicial está en
  «Reglas de arquitectura iniciales» y se aprueba regla por regla.

### N2. Métricas, cobertura y mutación

`scripts/metricas.py` produce `out/calidad/metricas.json` y lo compara con el
de la spec anterior. Mide:

- líneas de código por componente y tamaño de cada binario;
- advertencias suprimidas y excepciones vigentes de cada comprobador;
- cobertura de líneas y ramas de las pruebas del host (gcov);
- costo por hilo y por espacio, tomado de la cadena de líneas base;
- puntuación de mutación de los módulos críticos.

`scripts/mutar.py` es un mutador propio y pequeño. Aplica mutaciones simples
(invertir una comparación, desplazar un límite en uno, eliminar una llamada de
liberación, cambiar un código de retorno) a `servers/memory/`,
`monitor/paginacion.c`, `lib/os2mem/` y la secuencia de cierre de hilos de
S10, y ejecuta las pruebas del host sobre cada mutante. Un mutante que
sobrevive indica una prueba que falta o una mutación equivalente.

En SQ, N2 solo mide y registra la primera serie. Los umbrales de alerta se
fijan al cerrar SM, con dos puntos de datos.

### N3. Revisión independiente

- La revisión la hace un modelo de otra familia (Codex), lanzado con
  `codex exec` desde `scripts/revisar.sh`, en solo lectura y sin red más allá
  de su API. Recibe solo el diff de la spec, la spec, `docs/arquitectura.md`,
  `docs/decisiones.md` y el prompt fijo `docs/prompts/revision-codigo.md`;
  no recibe `docs/sesiones/`, las notas de la implementación ni el corpus.
  El revisor no escribe código (D-04): sus hallazgos describen defectos, y las
  correcciones las hace el agente implementador.
- El modelo y la versión de la CLI se fijan en `toolchain.lock`. El informe
  registra el modelo, el hash del prompt y el commit revisado.
- Salida en JSON con un esquema fijo, que `scripts/revisar.sh` valida y
  convierte en `docs/revisiones/<spec>.md`. Campos por hallazgo:
  identificador, archivo y línea, severidad (defecto, riesgo o mejora),
  categoría (corrección, concurrencia, recursos, arquitectura, prueba
  faltante o spec), una oración de descripción, una oración de evidencia, si
  es verificado o inferido, y el requisito o la decisión afectados. Como
  máximo 20 hallazgos, ordenados por severidad; sin resúmenes, sin repetir
  código y sin elogios; una lista vacía si no hay hallazgos. Un informe que
  no cumple el esquema se rechaza y se vuelve a pedir.
- Dos pasadas: un modelo barato sobre todo el diff (comprobaciones
  mecánicas: cada requisito con código y prueba, reglas de redacción, citas
  de decisiones) y un modelo fuerte solo sobre los archivos críticos de la
  spec (revisión de fondo). R7 compara ambos y fija el esquema por defecto.
- Cada hallazgo se responde en el chat de diseño: se corrige, se acepta con
  justificación o se descarta con su razón. La spec no se cierra con
  hallazgos sin responder.
- El usuario lee dos o tres archivos críticos por spec, elegidos de una lista
  rotativa en `docs/revisiones/README.md`.

### N4. Utilidad

SQ solo reserva el lugar: `docs/revisiones/<hito>-utilidad.md`, con los
programas OS/2 de terceros ejecutados en os2sel4 y en ArcaOS y el resultado
de su comparación. El contenido lo define H5.

## Reglas de arquitectura iniciales

Cada regla cita su origen. Se aprueban, modifican o descartan una por una.

| ID | Regla | Origen | Estado actual |
| --- | --- | --- | --- |
| A1 | La capa `kal42` (root task, `servers/memory`, `objects`, `proc`, `time`, `console` y las bibliotecas `kal42_*`) no incluye ni enlaza nada de la capa OS/2 (`lib/os2*`, `lib/lx`, `lib/guestmem`, `idl/os2/`, `api/`). | D-97, D-205 (3), D-214, D-239 | Una excepción: `servers/memory/presupuesto.c` incluye `lib/os2exec/internas.h` (D-211); se corrige en otra spec (D-239) |
| A2 | `lib/os2mem`, `lib/os2exec` y `lib/lx` solo se enlazan a `servers/os2` y a las personalidades de prueba declaradas; `lib/guestmem`, solo al monitor; `lib/os2tick`, al monitor y a `servers/os2`. Personalidades de prueba declaradas: `s4test`, `s5test`, `s10ptest` y `s10atest`. | D-131, D-154, D-215, D-239 | Se cumple |
| A3 | Las primitivas de IPC de seL4 (`seL4_Call`, `seL4_Send`, `seL4_Recv`, `seL4_ReplyRecv` y sus variantes, como `seL4_NBSend`, `seL4_NBRecv`, `seL4_Reply`, `seL4_Poll`, `seL4_Wait` y `seL4_Signal`) solo aparecen en una lista explícita de módulos autorizados: `lib/transport-sel4`, `lib/srvloop` y la root task. El resto se comunica por los stubs generados de la IDL. Excepciones con su justificación, cada una limitada a un archivo y un símbolo: `s4test`, `s5test` y `s10ptest` (`seL4_Recv`, `seL4_Reply`); `s3echo_os2`, `s8test` y `s10ntest` (`seL4_Wait`); `lib/boot/boot.c` (`seL4_Wait`), `servers/time/time.c` (`seL4_Poll`) y `servers/proc/proc.c` (`seL4_Signal`). Agregar un módulo autorizado o una excepción requiere decisión. | D-57, D-122, D-239 | Nueve archivos con excepción |
| A4 | `seL4_Untyped_Retype` solo aparece en la root task y en `servers/memory`. | D-12, D-54, D-83 | Se cumple |
| A5 | `seL4_VMEnter` y la lectura y escritura del VMCS solo aparecen en `monitor/` (VT-x confinado a la capa de ejecución). | D-100, D-239 | Excepción: `roottask/arch/x86_64/vtx_probe.c` (`s3mon` y `s5probe` solo lo mencionan en comentarios) |
| A6 | `idl/core/` no referencia servicios ni tipos de `idl/os2/`. | D-127 | Por verificar |
| A7 | Ningún servidor incluye cabeceras privadas de implementación de otro servidor. Las dependencias entre servidores usan los contratos de la IDL o bibliotecas compartidas autorizadas de `lib/`. | D-09, D-12 | Por verificar |
| A8.1 | En `monitor/`, `guest_window` y `KAL42_GUEST_WINDOW` solo aparecen en las funciones `paginar` y `preparar` de `monitor/monitor.c`; el resto del acceso a datos del invitado pasa por `lib/guestmem` y las funciones generadas `gen_guest_*`, que aplican la validación del mapa de páginas. | D-86, D-94, D-239 | Una excepción: `sonda_epocas` (solo con `OS2_PRUEBA_EPOCA`) |
| A8.2 | La escritura directa por la ventana host sobre estructuras de control del invitado ocurre en `gdt_llenar` (`monitor/gdt.c`) y `paginacion_llenar` (`monitor/paginacion.c`), y solo `paginar` y `preparar` de `monitor/monitor.c` las llaman. | D-82, D-205, D-239 | Se cumple |

Alcance de A8: la comprobación estática detecta rutas de acceso prohibidas,
pero no demuestra la validez temporal de las referencias ni el
funcionamiento correcto de las épocas (D-207, D-213); eso lo cubren las
pruebas de S10.

## Requisitos

1. **R0. Línea base e inventario.** `out/baseline-SQ` sobre el cierre de S10.
   Se ejecutan las herramientas de N1 sin hacerlas bloqueantes y se entrega el
   inventario de hallazgos por herramienta y componente. No se cambia código.
   *Detención:* revisar el inventario y la clasificación propuesta.
2. **R1. Advertencias.** `-Wall -Wextra -Werror` en el código propio. Cada
   advertencia se corrige o se suprime con una excepción justificada.
3. **R2. Análisis estático.** `gcc -fanalyzer` y `cppcheck` en `ci.sh`, con
   archivos de excepciones. Cada hallazgo se clasifica como defecto real,
   falso positivo o mejora. Los defectos reales se corrigen, con prioridad para
   memoria y monitor. *Detención:* la clasificación, antes de corregir.
4. **R3. Sanitizadores.** Las pruebas del host con ASan y UBSan en `ci.sh`.
   Si un sanitizador encuentra un defecto cuya corrección cambia el
   comportamiento observable, se detiene y se pregunta.
5. **R4. Reglas de arquitectura.** `docs/reglas-arquitectura.toml` con las
   reglas aprobadas y `scripts/check_arquitectura.py` en `ci.sh`. Prueba del
   host con un control negativo por regla.
6. **R5. Métricas y cobertura.** `scripts/metricas.py`, cobertura gcov de las
   pruebas del host y el primer `out/calidad/metricas.json`.
7. **R6. Mutación.** `scripts/mutar.py` sobre los módulos críticos. Se
   informan la puntuación y la lista de mutantes sobrevivientes, cada uno
   clasificado como prueba faltante o mutación equivalente. *Detención:* la
   lista, antes de agregar pruebas.
8. **R7. Revisión independiente** (diferido por D-243; los scripts quedan
   en el repositorio sin usarse en `ci.sh`). `scripts/revisar.sh`, el esquema JSON,
   `docs/prompts/revision-codigo.md` y `docs/revisiones/README.md` con la
   lista rotativa de archivos críticos. Primera aplicación sobre el diff
   completo de S10, con informe en `docs/revisiones/S10.md`. El diff se
   revisa con el modelo barato y con el fuerte, y se comparan sus hallazgos
   confirmados y sus falsos positivos. Además, una pasada de fondo única con
   `gpt-6.1-sol`, sin diff, sobre los archivos críticos completos, para
   cubrir el código anterior a S10 que nunca pasó por el revisor; su informe
   va a `docs/revisiones/base.md`. Control negativo: un defecto sembrado
   en una copia del diff debe aparecer en el informe del modelo fuerte.
   *Detención:* el informe y la comparación de modelos.
9. **R8. Cierre.** Tiempo de `ci.sh` antes y después, comparación con la línea
   base, `docs/arquitectura.md` y «Resultado».

## Criterios de aceptación

1. `ci.sh --run` termina con `ci: OK` y `compare-baseline.py` contra
   `out/baseline-SQ` da 0 diferencias, salvo las que expliquen correcciones de
   defectos aprobadas en R2, R3 o R6.
2. Cada comprobador nuevo tiene un control negativo que falla como se espera.
3. Las listas de excepciones existen, cada entrada tiene justificación, y un
   hallazgo nuevo hace fallar `ci.sh`.
4. Existen el primer `metricas.json`, la puntuación de mutación y el informe
   de revisión de S10 con todos sus hallazgos respondidos.

## Riesgos

- **Volumen de falsos positivos.** Si `-fanalyzer` o `cppcheck` producen
  demasiado ruido en R0, se reduce el conjunto de comprobaciones antes de
  hacerlas bloqueantes, con decisión.
- **Tiempo de `ci.sh`.** `-fanalyzer` y la doble ejecución de las pruebas del
  host lo alargan. Si `ci.sh` sin `--run` supera el doble de su tiempo actual,
  se pregunta si el análisis pasa a `--run`.
- **Defectos reales que cambian el comportamiento.** Su corrección puede
  mover la línea base; se detiene y se pregunta.
- **`-Werror` y cambios del compilador.** Una actualización de gcc puede
  agregar advertencias; queda cubierto porque el compilador está fijado en
  `toolchain.lock`.

## Decisiones de implementación aceptadas

- **R7, `--sembrar` y entrada del revisor.** El control negativo planta el
  defecto en la copia aislada del árbol, nunca en el repositorio ni en una
  rama temporal (el diseño preveía una rama): `scripts/revisar.sh --sembrar`
  quita la liberación `pres_soltar(k)` de la ruta de error de
  `mapeo_pagina` y comprueba que el informe del modelo fuerte ubica un
  hallazgo en esa función. La copia aislada y el diff de la pasada `mecanica` excluyen además
  `CLAUDE.md`, que
  son instrucciones del agente implementador y que D-234 no incluye en la
  entrada del revisor. Los informes de `docs/revisiones/` no cuentan como
  cambios sin commit, porque se escriben entre una pasada y otra y se
  versionan después.
- **R0, línea base.** `out/baseline-SQ` se tomó el 2 de noviembre de 2026 con
  `ci.sh --run` sobre `b74a7aa`, que compila igual que el cierre de S10
  (`138c975`): desde ese commit solo cambiaron `docs/` y `monitor/README.md`.
  Contra `out/baseline-S10-L` había una sola diferencia: en `B-s10w.com1.log`,
  las líneas `S0 ESPERAS.esperas` de los 16 procesos paralelos salían en otro
  orden, con el mismo contenido.
- **R0, regla de `compare-baseline.py`.** En `B-s10w*.com1.log`, las líneas
  `S0 ESPERAS.esperas <campo>=<valor>` se comparan como multiconjunto (se
  ordenan y pasan al final); las demás líneas de COM1 y los valores se
  comparan exactos y en orden. Es la regla análoga a la máscara del pid de
  S10 R9 en COM2. Control negativo en `test/host/test_compare_baseline.py`
  (`SondasParalelasS10`): otro orden pasa; fuera de `B-s10w`, un valor
  distinto, una línea faltante y otras líneas en otro orden fallan.
- **R1, advertencias.** El código propio ya compilaba con `-Wall -Wextra
  -Werror` antes de SQ: lo imponen `add_default_compilation_options` del
  build de seL4 (imágenes, incluido el código de `stubgen`) y el `CFLAGS` de
  cada `Makefile` de `test/`. En R0 se contaron 0 advertencias en 1.509
  compilaciones (producción y pruebas del host). R1 declara esa condición en
  `scripts/ci.sh` y no agrega excepciones ni comprobador.
- **R2, análisis estático.** `scripts/check-analisis.sh` (paso `analisis` de
  `ci.sh`, después de los builds) corre `gcc -fanalyzer` y `cppcheck` 2.17.1-2
  (fijado en `toolchain.lock` y `build/Dockerfile`) sobre el código propio de
  las imágenes y de las pruebas del host, y falla si una compilación no
  termina. Alcance de `cppcheck` según D-238: bloquean `error`, `warning`,
  `portability` y `performance`, con `--check-level=exhaustive`; `style` no
  bloquea. Las rutas `out/gen-*` se normalizan y los hallazgos se deduplican
  por archivo, línea y mensaje. Listas: `scripts/fanalyzer-exceptions.txt`
  (6 entradas) y `scripts/cppcheck-exceptions.txt` (3), todas falsos positivos
  aprobados (cerrojo de giro de `objclient.c`, bucles deliberados de
  `elf_minimo.c` y fallas deliberadas de cuatro procesos de prueba). Controles
  negativos en `test/host/test_analisis.py`: un defecto sembrado por
  herramienta, hallazgo nuevo, excepción obsoleta, línea mal formada y
  normalización.
  - *Costo medido:* el análisis solo, ejecutado aparte, tardó 153 s (de unos
    366 s a unos 520 s para un `ci.sh` sin `--run`, un 42 % más). En la
    corrida completa de cierre de R2 el paso `analisis` tardó 184 s y
    `test-host`, 75 s (antes 55 s, por las pruebas nuevas): 577 s en total,
    un 58 % más que los 366 s de R0 y por debajo del doble que fija la spec.
  - *Decisión de implementación aceptada (literal compuesto):* en
    `test/os2exec/test_arranque.c`, `&(uint32_t){ p->tib + 0x18 }` se
    reemplazó por una variable local, porque `cppcheck` 2.17.1 aborta el
    análisis de todo el archivo con ese literal (`internalAstError`). No
    cambia el comportamiento de la prueba.
  - *Correcciones aprobadas (D-235):* `pit.c` (`in8` escribe `*v` solo sin
    error), 17 asignaciones sin comprobar de las pruebas (`ASIGNADO()` en
    `test/host/prueba.h`), el `%u` de `test_estres.c` y tres `CHECK` de
    `test_arranque.c` que seguían de largo con un puntero o índice inválido
    (ahora retornan, como la línea 607).
  - *Límite de la comparación:* las listas comparan por archivo, comprobación
    y cantidad exacta, sin número de línea, para que mover código no las
    rompa. Por eso un defecto nuevo del mismo tipo que una excepción, en un
    archivo que ya la tiene, solo se detecta si cambia la cantidad; si una
    corrección y un defecto nuevo del mismo tipo coinciden en un commit, la
    cantidad no cambia y el defecto pasa. El control de que la cantidad baje
    (excepción obsoleta) limita el riesgo, pero no lo elimina.
- **R3, sanitizadores.** Antes de SQ, 15 de los 16 `Makefile` de `test/`
  ya compilaban las pruebas del host con ASan y UBSan (D-231). El que
  faltaba era `test/host/Makefile` (código generado de `stubgen`, tanto el de
  la IDL de ejemplo como el de `idl/` y `api/`); ahora usa las mismas
  banderas, y sus 126 + 65 + 37 comprobaciones pasaron con ellas ya en R0, así
  que no hubo defectos que corregir ni cambios de comportamiento. `ci.sh`
  imprime la línea `sanitizadores: ok, 16 de 16 conjuntos de pruebas del host
  con ASan y UBSan` y falla si un `Makefile` de prueba pierde las banderas.
  Controles negativos en `test/host/test_sanitizadores.py`: un desborde de
  montón y un desborde entero sembrados fallan con las banderas y pasan sin
  ellas, y ningún `CMakeLists.txt` ni archivo de configuración de los
  binarios de seL4 menciona sanitizadores.
  - *Excepción existente:* `test_centinela` y `test_presupuesto` de
    `test/memory/` usan solo UBSan, porque el mapa de páginas de `mapeo.c`
    está en una dirección fija que cae en la memoria sombra de ASan (razón ya
    documentada en `test/memory/Makefile`). El mismo `Makefile` corre las
    demás pruebas del servidor de memoria con ASan y UBSan.
  - *Pruebas con ThreadSanitizer:* `test/epoch/` ya corre además un estrés
    con ThreadSanitizer; SQ no lo extiende a los demás conjuntos.
- **R4, reglas de arquitectura.** `docs/reglas-arquitectura.toml` declara las
  reglas A1 a A8.2 y sus excepciones, cada una con su razón;
  `scripts/check_arquitectura.py` las comprueba leyendo los `CMakeLists.txt`
  y las fuentes, sin compilar, y `ci.sh` imprime una línea
  (`arquitectura: ok, 0 nuevos, 16 excepciones`). Las pruebas de
  `test/host/test_arquitectura.py` dan un control negativo por regla con los
  datos reales del archivo. Al comprobar las reglas contra el código, D-239
  corrigió la tabla inicial: A3 incluye `seL4_Signal` y tiene nueve archivos
  con excepción; A5 se limita a `seL4_VMEnter` y al acceso al VMCS, con una
  excepción en `vtx_probe.c`; A2 agrega `os2tick` en `servers/os2` y
  `s10atest`; A1 tiene la excepción de `presupuesto.c`; A8.1 y A8.2 se
  definen por funciones de `monitor/monitor.c`.
  - *Límites:* el comprobador detecta rutas con nombre (enlaces, inclusiones,
    símbolos e identificadores por función), no punteros obtenidos por otro
    camino. Las excepciones se comparan por archivo y símbolo o detalle, sin
    cantidad ni línea; una excepción sin hallazgo falla.
  - *Funciones:* la función que contiene un identificador se reconoce por la
    forma de la cabecera en el nivel de llaves cero, sin analizar C completo;
    una cabecera con una forma inusual cuenta como «fuera de funciones» y
    falla, nunca pasa en silencio.
- **R5, métricas y cobertura.** `scripts/metricas.sh` (en el contenedor) escribe
  `out/calidad/metricas.json` con: líneas de código por componente (sin
  comentarios ni líneas en blanco; en Python es aproximado, porque las
  cadenas de documentación cuentan como código), tamaño en bytes de las
  imágenes y de los ELF de cada compilación, entradas y hallazgos de cada
  lista de excepciones y supresiones en las fuentes, hallazgos de estilo de
  `cppcheck` (D-238), cobertura de líneas y ramas con `gcov` de las pruebas del
  host, costo por hilo y por espacio, puntuación de mutación y avisos de la
  propia medición. Solo mide: ningún umbral hace fallar nada (D-233). No forma
  parte de `ci.sh`; tarda unos dos minutos. Con `--previous` imprime las
  diferencias numéricas con el `metricas.json` de la spec anterior.
  - *Cobertura:* se compilan y ejecutan los 16 conjuntos de `test/` con
    `--coverage`, con un envoltorio de `gcc` que no agrega la instrumentación a
    las compilaciones `-ffreestanding` ni a los enlaces `-nostdlib` (las
    comprobaciones de autonomía de las bibliotecas y el ELF sin libc de
    `test/host`). Se combinan los datos de todos los binarios por archivo y
    línea. Además se lista cada `.c` de `lib/`, `servers/`, `monitor/` y
    `roottask/` que ninguna prueba del host compila: son los que solo se
    ejercitan en las imágenes (`ci.sh --run`).
  - *Costo por espacio:* sale de las líneas `os2: estadisticas vmctl=…` del
    COM2 de `out/baseline-SQ`, como la mediana de la diferencia de «usados»
    entre corridas con un espacio más, por imagen. El costo por hilo sale de
    `S10A hilo costo`. La cifra depende del programa que corre cada imagen y
    no es comparable entre imágenes (D-240, 6): en `B-s10w` cada espacio es un
    `ESPERAS.EXE` con 14 hilos de pila de 16 KB (227 frames) y en `B-s9p` es
    un `HELLO.EXE` de un solo hilo (128 frames). La diferencia es constante
    en cada paso de cada imagen (15 pasos de 227 y 15 de 128, con un último
    de 117 que es `SYSINFQ.EXE`), de modo que no es ruido ni un error de
    `scripts/metricas.py`. Como referencia sirve solo comparar la misma
    imagen entre specs.
  - *Sin umbrales:* no hay alertas definidas. Las observaciones de la primera
    serie están en el informe de R5.
- **R6, mutación.** `scripts/mutar.sh` aplica cuatro operadores a `servers/memory/`,
  `monitor/paginacion.c`, `lib/os2mem/` y la función `os2exec_hilo_salir` de
  `lib/os2exec/proceso.c` (la secuencia de cierre de hilos de S10): `REL`
  (una comparación pasa a su vecina), `LIM` (el literal que sigue a una
  comparación sube en uno), `DEL` (se quita la llamada a una función que
  libera) y `RET` (cambia un código de retorno). Cada mutante corre en una
  copia del árbol bajo `out/mutantes/` (nunca en el repositorio) con las
  pruebas del host del módulo, y primero se comprueba que las pruebas pasan
  sin mutar. Un mutante es inválido si no compila, muerto si las pruebas fallan
  o no terminan, y sobreviviente si pasan. Los de líneas que ninguna prueba
  ejecuta (según la cobertura de R5) no se corren: se cuentan aparte como «sin
  cobertura» y no entran en la puntuación, que es muertos entre muertos más
  sobrevivientes. El resultado va a `out/calidad/mutacion.json` y `.txt`, y
  `metricas.sh` lo incorpora.
  - *Control negativo:* `test/host/test_mutar.py` comprueba los operadores y que
    una prueba que verifica la frontera mata el mutante, una débil lo deja
    sobrevivir, uno que no compila es inválido y uno que no termina muere por
    tiempo. La prueba encontró un defecto del propio mutador: `LIM` tomaba el
    `<` de `<<` como comparación.
  - *Límite:* el mutador trabaja sobre texto, sin analizar C: una mutación
    puede dar un programa equivalente, y la clasificación de los
    sobrevivientes se hace leyendo el código.
  - *Pruebas nuevas (D-240):* `test/memory/sim` lleva un modelo del estado de
    seL4 (qué caps están mapeadas y dónde, qué copias hay en la ventana de
    carga, qué objetos volvieron a su lista) e inyección de errores en las
    invocaciones, y `obj_soltar` falla si un objeto vuelve a su lista con un
    mapeo o una copia vivos. `test/memory/test_liberacion.c` comprueba efectos
    sobre los recursos: tras destruir un espacio, incluso con un error
    inyectado en cada invocación de la creación y del mapeo de páginas, los
    mapeos, copias, frames y tablas son los de antes de crearlo; además, los
    límites de la región de 512 frames, de las 512 regiones, de la ventana de
    carga con un hueco justo y sin hueco, y que `memory.c` recupera los frames
    retirados antes de operar. Sobre las 359 mutaciones cubiertas de
    `servers/memory`, murieron 18 sobrevivientes de la primera serie (los 12
    de la simulación de seL4 de `mapeo.c`, los 5 de la ventana de carga y la
    llamada `recuperar_todo()` de `memory.c:378`); no apareció ninguno nuevo.
    Con todo R6: 541 mutantes, 399 muertos, 114 sobrevivientes, 28 inválidos
    y 166 sin cobertura (77,8 %; antes 74,1 %); `servers/memory` pasa de 73,9 %
    a 79,5 %. No se encontró ningún defecto real en `servers/memory`.
    - *Siguen vivos 5 de los objetivos, todos equivalentes en la práctica:*
      `mapeo.c:587` (los dos): el contador `n` de frames de la región vale 0
      antes de leer `frame[512]`, así que el límite no se alcanza.
      `mapeo.c:622`: `seL4_CNode_Delete` ya desmapea la cap, por lo que quitar
      el desmapeo explícito no cambia el efecto (el modelo es fiel en esto).
      `memory.c:335`: `proclife.exit` ignora el valor que devuelve `salida`.
      `mapeo.c:203` (`<` a `<=`): `test_liberacion` comprueba sobre el registro
      de la simulación que `mapeo_init` mapea exactamente la tabla de nivel 2
      del mapa, una de nivel 1 por cada bloque de 2 MB del mapa, en sus
      direcciones, y una de nivel 1 de las épocas en la dirección siguiente,
      y que su número es el de `mapeo_tablas_permanentes`. El mutante no
      cambia ese registro: la tabla de más se mapea en `MAPA_MEMORIA + N ×
      TABLE1_BYTES`, que es justo la dirección de las épocas, y se
      comprobó aplicando la mutación a mano que el número de mapeos y sus
      direcciones coinciden. Se infiere que `mapa_table_1[N]` ocupa en
      memoria el lugar de `epoca_table_1`, de modo que la segunda llamada a
      `tabla` ve la variable ocupada y no repite el mapeo. Es un mutante
      equivalente en esta disposición de memoria; matarlo pediría un
      guardián de disposición en `mapeo.c`, un cambio de código fuera de D-240.
    - *Repetición:* la mutación de `servers/memory` se repitió sin otro proceso
      en paralelo (D-241) con el mismo resultado: 359 mutantes, 271 muertos,
      70 sobrevivientes, 18 inválidos y 154 sin cobertura (79,5 %).
    - *Limitaciones:* el modelo no reproduce errores de seL4 que no se
      inyectan, ni el orden de caps ocupadas distinto del que usa `memory`;
      una cap solo se copia una vez por ranura. No se fijan umbrales; los 69
      sobrevivientes restantes de `servers/memory` y sus 154 mutantes sin
      cobertura quedan como línea de partida para SM.
- **R7, revisión independiente.** `scripts/revisar.sh` (en macOS, donde está
  Codex; lógica en `scripts/revisar.py`) con los modos `mecanica`, `fondo` y
  `completo`, la opción `--agregar` para la escalada y `--sembrar` para el
  control negativo. Los archivos críticos están en
  `docs/revisiones/criticos.txt` (29 archivos, unas 8000 líneas) y la
  lectura humana rotativa en `docs/revisiones/README.md`. `toolchain.lock`
  fija Codex CLI 0.164.0 como versión mínima (D-241), `gpt-6-luna` para la pasada mecánica,
  `gpt-6.1-sol` para la de fondo y esfuerzo de razonamiento medio
  (`-c model_reasoning_effort`, la clave de `~/.codex/config.toml`). El script
  acepta esa versión o una posterior y registra la usada en el informe.
  - *Aislamiento:* además de lo que fija D-234, la copia aislada no incluye
    `CLAUDE.md` (instrucciones del agente implementador), y una ruta
    absoluta solo cuenta como salida del directorio si su primer componente
    existe en la raíz. Los informes de `docs/revisiones/` no cuentan como
    cambios sin commit, porque se escriben entre pasadas.
  - *Control negativo:* `test/host/test_revisar.py` usa un Codex de
    mentira (`$CODEX_BIN`) y comprueba las comprobaciones previas, el
    contenido del directorio, los archivos de cada pasada, el esquema y su
    reintento, el rechazo de rutas fuera del directorio, el informe, la
    escalada y el control `--sembrar`, que falla si el informe no ubica el
    defecto en la función. Ninguna de esas pruebas llama a un modelo.
  - *Pasada `mecanica` y entorno (D-242):* la primera corrida sobre S10
    (Codex 0.166.0, `gpt-6-luna`) leyó 240 de las 24.629 líneas del diff y no
    informó nada; la pasada no se hizo. Ahora `revisar.py` excluye `docs/` y
    `CLAUDE.md` del diff, lo divide por archivos en fragmentos de unos 100 KB
    y entrega cada uno dentro del prompt de una llamada, con
    `arquitectura.md`; la spec y `decisiones.md` quedan como archivos. Sobre
    S10, la división da 10 fragmentos (853.574 bytes, 190 archivos, entre
    23 y 100 KB cada uno). El tope de 20 hallazgos rige por fragmento, y un
    fragmento sin respuesta válida tras el reintento rechaza el informe. Codex
    corre con `HOME` en el directorio aislado, `CODEX_HOME` en el del usuario
    y `SHELL=/bin/sh`, y el script rechaza un registro con `zsh -l` o
    `bash -l`. La regla de `docs/reglas-arquitectura.toml` se quita del texto
    del prompt, en tiempo de ejecución, si el archivo no existe en el commit
    revisado (así es en `138c975`); `docs/prompts/revision-codigo.md` no se
    modifica. Como el registro de una llamada puede no traer comandos (el
    diff ya va en el prompt), la regla de D-241 de «sin comandos reconocibles»
    se aplica al conjunto de las llamadas de la pasada. Controles
    negativos en `test_revisar.py`: la división cubre cada línea del diff una
    sola vez, `docs/` queda fuera, un fragmento sin respuesta válida rechaza el
    informe, y el entorno lleva `HOME`, `CODEX_HOME` y `SHELL`.
  - *Falla cerrada (D-241):* si el registro `--json` no se puede interpretar o
    no contiene comandos reconocibles, el informe se rechaza con un error; ya no
    existe la salida «NO verificado». El formato real del registro no se
    verificó contra una corrida real: la primera corrida con la versión
    instalada lo hace, y si el formato no coincide, el script lo rechaza en vez
    de afirmar el aislamiento. Controles negativos en `test_revisar.py`: una
    versión anterior a la mínima falla, una posterior pasa, un registro vacío,
    ilegible o sin comandos rechaza el informe, y un comando que lee fuera del
    directorio aislado también.

## Resultado

SQ se cierra el 3 de noviembre de 2026. R0 a R6 y R8 están hechos; R7 se
difiere por D-243: los scripts, el prompt y el esquema de la revisión
independiente quedan en el repositorio, fuera de `ci.sh`, y la revisión se
retoma en una spec propia.

### Commits

| Requisito | Commits |
| --- | --- |
| R0 y R1: línea base, regla de `compare-baseline.py` para `s10w`, `-Wall -Wextra -Werror` | `87d47a1`, `7702fe7` (D-238) |
| R2: `gcc -fanalyzer` y `cppcheck` en `ci.sh`, con correcciones aprobadas | `ad41e90`, `a2784ea` |
| R3: pruebas del host con ASan y UBSan | `0e61e47` |
| R4: reglas de arquitectura A1 a A8.2 | `6384c05` (D-239 en `09decd0`) |
| R5: métricas y cobertura | `e8b5ed3` |
| R6: mutación y pruebas nuevas de liberación y límites | `ee14784`, `c93a6db` (D-240 en `7888d07`), `18700ff` |
| R7 (diferido, D-243): `revisar.sh`, `revisar.py`, `criticos.txt` y su `README.md` | `053ebcc`, `18700ff` (D-241), `0dabdd0` (D-242) |
| R8: cierre | el commit de este cambio |

### Criterios de aceptación

1. **Se cumple.** `scripts/ci.sh --run` termina con `ci: OK`
   (`out/ci/resumen.txt`) y `compare-baseline.py out/baseline-SQ/serial
   out/ci/serial` informa «42 archivos, 0 con diferencias». Ninguna
   corrección de SQ movió la línea base.
2. **Se cumple.** Cada comprobador nuevo tiene un control negativo en
   `test/host`: `test_analisis.py` (R2), `test_sanitizadores.py` (R3),
   `test_arquitectura.py` (R4), `test_metricas.py` (R5), `test_mutar.py` (R6),
   `test_compare_baseline.py` (la regla de R0) y `test_revisar.py` (R7,
   diferido, pero con sus controles hechos).
3. **Se cumple.** Las listas de excepciones existen y cada entrada tiene su
   justificación: `fanalyzer` 6 entradas (7 hallazgos), `cppcheck` 3 y
   `arquitectura` 16 (`a2784ea`, `6384c05`). Un hallazgo nuevo hace fallar
   `ci.sh`, y una excepción sin hallazgo también.
4. **Se cumple en parte; el resto queda diferido por D-243.** Existen el
   primer `out/calidad/metricas.json` (`e8b5ed3`) y la puntuación de mutación
   (`ee14784`, mejorada en `c93a6db`). El informe de revisión de S10 con todos
   sus hallazgos respondidos no existe: la pasada `mecanica` dejó 8 hallazgos
   en `docs/revisiones/S10-pendientes.md`, sin verificar ni responder, y la
   pasada de fondo no se corrió (D-243, 4 y 5).

### Tiempo de `ci.sh` (R8)

Medida del 3 de noviembre de 2026, sin `--run`, con la carga ajena que había:
`VirtualBoxVM` cerca del 94 % de un núcleo y el servicio de `batchml`
activo. La carga media del minuto fue 8,51 en 49 muestras, con un máximo de
15,73.

| Paso | R0 | Cierre |
| --- | --- | --- |
| Pruebas del host | n/d | 102 s |
| Compilación de A | n/d | 147 s |
| Compilación de B | n/d | 300 s |
| Análisis estático | n/d | 174 s |
| Reglas de arquitectura | n/d | 1 s |
| Total | 366 s | 724 s |

El total de 724 s no supera los 732 s, el doble de los 366 s de R0, pero
queda a 8 s del límite y con carga alta. Con menos carga ajena, una medida
anterior del mismo pipeline dio 431 s (carga media 6,4). Por eso no hay
decisión pendiente sobre pasar el análisis a `--run`. No cuento con el
desglose por paso de R0, solo con su total. De los 102 s de las pruebas del host, 16 s son
las 40 pruebas de `test_revisar.py` (medido aparte en el contenedor); eso es
un costo de un código diferido que `ci.sh` sigue ejecutando.
La corrida con `--run` tardó 124 s en las pruebas del host, 201 s en A, 343 s
en B, 174 s en el análisis, 2 s en las reglas, 27 s en `run-A` y 147 s en
`run-B` (1.018 s en total, carga media 10,58 en 68 muestras).

### Segunda serie de N2 (sin umbrales; D-233, D-240)

`out/calidad/metricas.json` del cierre, contra el de R5: 37.908 líneas (antes
36.332), cobertura de 89,8 % de líneas y 79,4 % de ramas (88,9 % y 78,0 %),
75 hallazgos de estilo de `cppcheck` (73) y 0 avisos de la propia medición.
Mutación: 541 mutantes, 399 muertos, 114 sobrevivientes, 28 inválidos y 166
sin cobertura; puntuación 77,8 % (74,1 % en R5). `servers/memory` pasa de
73,9 % a 79,5 %. Estos números y la lista de sobrevivientes son la línea de
partida para SM, donde se fijan los umbrales.

### Queda abierto

- **A1:** la excepción de `servers/memory/presupuesto.c` (`lib/os2exec/internas.h`)
  se corrige en otra spec: `memory` debe recibir por configuración las
  páginas internas por hilo (D-239).
- **Mutantes equivalentes:** `mapeo.c:203`, `:587` (dos), `:622` y `memory.c:335`
  (nota de R6).
- **N3:** revisión independiente diferida (D-243); 8 hallazgos de S10 sin
  verificar en `docs/revisiones/S10-pendientes.md`.
