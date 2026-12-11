# H9a R2: contrato de bloques y partición, con pruebas de host

- Spec H9, sección «H9a», ronda R2. Decisiones: D-320, D-321, D-322,
  D-331 (5).
- Fecha: 10 de diciembre de 2026; cierre el 11 de diciembre. Código:
  `53f7697` y `6130351`.
- Estado: **R2 completa, para revisión.** Quedan dos preguntas para el
  promotor (sección 7).
- Rótulos: **[OBS]** es lo observado, con la ruta de la evidencia;
  **[INF]** es lo que infiero; **[DESC]** es lo que no sé.

**Resumen.** `lib/bloques` tiene el contrato de bloques y la partición, en C
autónomo y sin seL4. `test/bloques` (794 comprobaciones con ASan y UBSan)
acepta el MBR de la plantilla y rechaza cada mutación con el motivo de su
regla; la vista nunca llega a la pista 0. La mutación de SQ da 94,7 % con
un sobreviviente equivalente, y `ci.sh --run` está en verde (sección 6).

## 1. Lo pedido y dónde está

| Pedido | Dónde |
| --- | --- |
| Contrato de bloques | `lib/bloques/bloques.h`, `bloques.c` |
| MBR y vista de la partición | `lib/bloques/particion.h`, `particion.c` |
| Pruebas de host | `test/bloques/test_bloques.c` y `Makefile`, en `scripts/test-host.sh` |
| Mutación de SQ | `lib/bloques` en `scripts/mutar.py` |
| Campos en `docs/fuentes.md` | 19 filas al final del archivo |
| Sin backend ATA, imagen h9a ni prueba integrada | Nada de eso cambió; `lib/bloques` no se enlaza todavía a ningún binario |

## 2. Contrato de bloques

- `struct blq_dispositivo`, en el estilo de `lib/files/pfs.h`: `ctx`,
  `info` (número de sectores y 512 bytes por sector), `leer(lba, n, buf)`,
  `escribir(lba, n, buf)` y `vaciar()`.
- Resultado propio, `enum blq_resultado`: `BLQ_OK`,
  `BLQ_ERROR_DISPOSITIVO`, `BLQ_LIMITE` y `BLQ_FUERA_DE_RANGO`. No usa
  `os_status` ni toca la IDL.
- Registro de diagnóstico, `struct blq_diagnostico`: resultado, operación,
  LBA, n, fase, último estado, registro de error y si ese registro tiene un
  valor. Cada operación recibe un puntero al registro y lo llena con todo
  resultado distinto de `BLQ_OK`. Elegí el parámetro de salida, y no un
  registro guardado en el dispositivo, para que una capa intermedia, como la
  vista de la partición, lo pase sin copiarlo ni traducirlo.
- Fases: `BLQ_FASE_RANGO` (1) para el rechazo del propio contrato; desde
  `BLQ_FASE_DISPOSITIVO` (0x100), las del backend, que se definen en R3.
- `blq_rango(sectores, op, lba, n, diag)`: `BLQ_FUERA_DE_RANGO` si `n` es
  0, si `lba` no es menor que el número de sectores o si `n` es mayor que
  `sectores - lba`. Nunca calcula `lba + n`, así que no desborda. No limita
  `n`.

## 3. Partición

- `blq_particion_abrir` lee el sector 0 a través del contrato, una sola
  vez, y aplica las reglas de D-331 (5) en este orden, con un motivo por
  caso:

  | Regla | Motivo |
  | --- | --- |
  | Lectura del sector 0 | `BLQ_MBR_ERROR_DISPOSITIVO`, con el registro del dispositivo intacto |
  | 1. Firma 0x55AA | `BLQ_MBR_FIRMA_INVALIDA` |
  | 2. Entrada 0 no vacía | `BLQ_MBR_ENTRADA0_VACIA` |
  | 2. Tipo 0x06 | `BLQ_MBR_TIPO` |
  | 2. Entradas 1 a 3 en cero | `BLQ_MBR_ENTRADAS_EXTRA` |
  | 3. Inicio mayor que 62 | `BLQ_MBR_PISTA0` |
  | 4. Número de sectores mayor que 0 | `BLQ_MBR_SIN_SECTORES` |
  | 4. Fin dentro del disco | `BLQ_MBR_FIN_FUERA` |

- **Precisión:** la regla 4 tiene dos condiciones. Les di dos motivos
  distintos, `SIN_SECTORES` y `FIN_FUERA`, para que cada caso tenga el suyo
  (pregunta 2 de la sección 7).
- Regla 5: `struct blq_mbr_entrada` guarda el estado (marca activa), los
  CHS de inicio y de fin en bruto, el tipo, el LBA de inicio y el número de
  sectores. Se llena siempre que el sector 0 se leyó, se acepte o no, para
  que R3 lo escriba por COM2. No se valida ni la marca ni los CHS.
- El fin se compara con el número de sectores que da `info` del
  dispositivo, que en R3 sale de `IDENTIFY`. La suma de dos enteros de 32
  bits cabe en 64.
- La vista (`p->vista`) cumple el mismo contrato: `info` da el tamaño de la
  partición, y `leer` y `escribir` comprueban el rango con el LBA relativo
  antes de sumar el inicio. Un acceso fuera de la partición nunca llega al
  disco, y como el inicio es mayor que 62, ningún acceso llega a la pista 0.
  `vaciar` pasa al disco tal cual.
- `particion.c` no escribe nada y no sabe de FAT.

## 4. Pruebas de host

`test/bloques/test_bloques.c` corre con ASan y UBSan, y el `Makefile`
comprueba la autonomía: `bloques.c` no tiene símbolos externos y
`particion.c` solo usa `blq_rango`.

El disco en RAM tiene los 257 040 sectores de la plantilla reconstruida
desde `test/fixtures/h9/plantilla/`. Cuenta lecturas, escrituras, vaciados
y consultas de `info`; cuenta toda petición de escritura que empiece en la
pista 0; y puede inyectar `BLQ_ERROR_DISPOSITIVO` o `BLQ_LIMITE` en una
operación, con un registro de diagnóstico de valores reconocibles.

- **[OBS]** 16 pruebas y 794 comprobaciones, sin fallas (`ci-run-cierre.txt`,
  `out/ci/test-host.log`):
  - **contrato:** rango con n = 0, primer y último sector, uno de más,
    `lba` en `UINT64_MAX` y desbordamiento de `lba + n`; `n` de
    `UINT32_MAX` aceptado; el registro de un rechazo;
  - **MBR de la plantilla:** aceptado, con una sola lectura, ninguna
    escritura, la entrada registrada y la vista de 256 977 sectores;
  - **una mutación por regla:** firma (cuatro bytes distintos y los dos
    bytes invertidos); entrada 0 en cero, y que un solo byte distinto de
    cero la hace no vacía; doce tipos distintos de 0x06; cada uno de los 16
    bytes de las entradas 1 a 3, y una copia de la entrada 0 en cada una;
    inicio en 0, 1, 61 y 62 (rechazado) y en 63 y 64 (aceptado); cero
    sectores; fin uno más allá del disco, inicio en el último sector, fin de
    33 bits y un disco un sector más chico;
  - **regla 5:** cuatro valores de la marca activa, CHS arbitrarios y el
    área de código del sector 0 llena de 0xCC se aceptan;
  - **error al leer el MBR:** `BLQ_ERROR_DISPOSITIVO` y `BLQ_LIMITE`
    inyectados dan `BLQ_MBR_ERROR_DISPOSITIVO` con el registro intacto, sin
    escrituras ni consultas de `info`; un disco sin sectores da el mismo
    motivo con el rechazo de rango del disco;
  - **límites de la vista,** en lectura y escritura: primer y último sector,
    4096 sectores en cada extremo, uno de más, n = 0, más que la partición,
    `UINT64_MAX`, desbordamiento y un LBA cuya suma con el inicio daría la
    vuelta hasta la pista 0; los rechazos no llegan al disco y dejan el
    registro con el LBA relativo;
  - **datos:** lo escrito en los sectores relativos 0 y 256 976 aparece en
    los absolutos 63 y 257 039 y se lee igual; la pista 0 no cambia;
  - **pista 0:** hasta 108 combinaciones de 12 LBA y 9 valores de n
    (se saltan las que caben en la partición con n mayor que 4096, que
    leerían más allá del búfer), incluidas las de desbordamiento, y ninguna
    petición de escritura empieza en los sectores 0 a 62;
  - **propagación:** los dos errores inyectados en leer, escribir y vaciar
    llegan a través de la vista con el mismo resultado y el mismo registro,
    con el LBA absoluto que vio el disco; el rechazo de rango del propio
    disco también llega intacto.
- **[INF]** La comprobación «ninguna escritura llega a la pista 0» cuenta
  las peticiones que **empiezan** en los sectores 0 a 62. Toda petición que
  toque alguno de esos sectores empieza en uno de ellos, así que el conteo
  las cubre a todas.

## 5. Mutación (política de SQ)

- **[OBS]** `scripts/mutar.sh --solo lib/bloques` (`mutacion-bloques.txt`):
  19 mutantes en líneas cubiertas, 18 muertos, 1 sobreviviente y 0
  inválidos; puntuación 94,7 %. Dos mutantes quedaron en líneas sin registro
  de gcov.
- **Sobreviviente, equivalente:** `bloques.c:27`, `lba >= sectores` →
  `lba > sectores`. Con `lba == sectores`, `sectores - lba` es 0 y `n > 0`
  ya rechaza la petición, así que el resultado no cambia. La primera
  comparación solo evita el desbordamiento de la resta cuando `lba` es
  mayor.
- **Sin cobertura:** `particion.c:17` y `:20`, los `return` de `vacia()`.
  El compilador los fundió en otra línea («sin registro de gcov»); las
  pruebas de la entrada 0 vacía y de las entradas extra los ejecutan.
- Antes de la corrida moví la cobertura anterior a
  `out/cobertura-antes-h9a-r2/`, porque `mutar.py` solo la regenera si no
  hay ninguna.

## 6. Cierre

- **[OBS]** Línea de base: `out/baseline-H9a-R2/`, las 83 salidas de la
  corrida del cierre de H9a R1 (`e38bbac`), guardadas antes de esta ronda.
- `ci.sh --run` sobre `6130351`: `ci-run-cierre.txt`; comparación con la
  línea de base: `compare-baseline-resumen.txt`. Resultado en la sección
  6.1. `6130351` solo cambia `test/bloques/test_bloques.c`: da un valor
  por omisión a `PLANTILLA` en lugar de `#error`, porque cppcheck trataba
  el `#error` como hallazgo. `lib/bloques` es el mismo de `53f7697`, así que
  la mutación de la sección 5 vale para este código.
- La regla de arquitectura no objetó `lib/bloques`: no se agregó ninguna
  excepción de N1.

### 6.1 Resultado de la corrida

- **[OBS] Corrida fallida.** La primera corrida del cierre, sobre
  `6130351`, empezó a las 03:04:45Z del 11 de diciembre y terminó a las
  03:26:11Z con código de salida 1. Se interrumpió en run-B, en
  `scripts/test-s12.sh`, porque el disco del Mac se llenó («No space left
  on device»). Su log completo se perdió: estaba en el scratchpad de una
  sesión que se borró, y la repetición sobrescribió `out/ci/`. Los
  fragmentos que quedaron están, tal cual y con su procedencia, en
  `ci-run-fallida-fragmentos.txt`, que es una reconstrucción parcial y no
  el log original.
- **[OBS] Repetición.** Con espacio libre repetí la corrida completa sobre
  el mismo código. **El cierre de R2 se apoya solo en esta repetición**;
  la corrida fallida queda como registro y no como evidencia del cierre.
- **[OBS]** `scripts/ci.sh --run` sobre `6130351` terminó en `ci: OK`
  (`ci-run-cierre.txt`): `test-host` con 28 de 28 conjuntos con ASan y
  UBSan, entre ellos `test/bloques` con 794 comprobaciones sin fallas
  (`test-bloques.txt`); builds de A y B; análisis y arquitectura sin
  hallazgos nuevos; corridas en A (QEMU) y en B (Fusion). La VM de ArcaOS
  estaba apagada (`VMState="poweroff"`).
- **[OBS] Comparación con `out/baseline-H9a-R2/`**
  (`compare-baseline-resumen.txt`): de 82 archivos, 78 son iguales con las
  reglas de `scripts/compare-baseline.py`. Los otros 4 tienen solo
  variaciones de medición y de tiempo, ya aceptadas en H8 (informe de H8,
  R6) y en R1 de H9 y de H9a. Lo comprobé archivo por archivo:
  - `A-h6s.com1` y `B-h6s.com1`: en los dos, el COM1 nuevo es prefijo
    exacto, byte a byte, del de la línea de base; solo tiene menos
    redibujos. En R1 de H9a la misma variación apareció solo en
    `A-h6s.com1`;
  - `B-h6b.com2`: 3 líneas, la calibración `time: tsc hz` y los ns de
    `ldt cerrojo publicar` y `ldt cerrojo retirar`;
  - `B-h6bk.com2`: las dos versiones tienen 14 289 líneas. Difieren la
    calibración `time: tsc hz` y 104 líneas `S0 VIOKBD.*` (95 `car_*` y 9
    `tecla_*`), y en esas 104 líneas solo cambian los bytes 6 y 7 del
    campo `bytes`, que son la marca de tiempo.
- **[OBS]** El COM1 de las demás imágenes no cambió.

### 6.2 Después de la revisión

- El promotor aprobó R2 con la precisión de D-331 del 11 de diciembre de
  2026 (`8e4d2e1`): `escribir` devuelve `BLQ_OK` solo con los datos en el
  medio (D-323), y `vaciar` sigue siendo explícita.
- `lib/bloques/bloques.h` y `lib/bloques/README.md` dicen ahora esa
  semántica. El código de `lib/bloques` no cambió.
- `test/bloques` agrega la prueba `escribir_durable`. Comprueba que, a
  través de la vista, un fallo de `escribir` nunca llega como `BLQ_OK`,
  llega con el registro del disco intacto y no provoca ni un reintento ni
  un `vaciar` de la vista. Cubre los dos casos del disco: falla sin copiar
  nada, y falla después de copiar los datos, como un backend cuyo vaciado
  previo a la respuesta falla. Una escritura exitosa tampoco provoca un
  `vaciar`. Los fallos de `vaciar` ya los cubría
  `propagacion_de_resultados`.
- **[OBS]** `scripts/test-host.sh` está en verde: `test/bloques` tiene 17
  pruebas y 831 comprobaciones sin fallas, y los 28 conjuntos pasan con
  ASan y UBSan. Las cifras de la sección 4 son las de la corrida del
  cierre.

## 7. Preguntas para el promotor

1. **El registro de diagnóstico como parámetro de salida.** Cada operación
   recibe `struct blq_diagnostico *` y lo llena si el resultado no es
   `BLQ_OK` (sección 2). La alternativa era guardar el último registro en el
   dispositivo y leerlo con una quinta operación. Recomiendo el parámetro:
   la vista lo pasa intacto sin estado propio, y R3 puede escribirlo por
   COM2 en el punto de la llamada.
2. **Dos motivos para la regla 4.** `BLQ_MBR_SIN_SECTORES` y
   `BLQ_MBR_FIN_FUERA` (sección 3). Si prefieres uno solo, se unen sin
   cambiar nada más.

## 8. Evidencia

| Archivo | Contenido |
| --- | --- |
| `ci-run-cierre.txt` | `scripts/ci.sh --run` del cierre, la repetición en verde |
| `ci-run-fallida-fragmentos.txt` | Reconstrucción parcial de la primera corrida, que falló por disco lleno |
| `compare-baseline-resumen.txt` | Comparación con `out/baseline-H9a-R2/` |
| `test-bloques.txt` | Salida de `test/bloques` dentro de `test-host` |
| `mutacion-bloques.txt` | Resultado de `scripts/mutar.sh --solo lib/bloques` |
