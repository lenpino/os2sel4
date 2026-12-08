# H8 — R4: backend i8042 y traductor de set 1

Necesito que revises R4. No hay decisiones pendientes. Hay dos límites de la
evidencia que dejo a tu juicio: la interrupción sin dato no apareció en A, y
el puerto auxiliar no se puede ejercitar en A (sección 4).

**Resumen.** `console` lee el teclado PS/2 por la IRQ 1, con un traductor
puro de set 1, y pone las teclas en la cola de la sesión con
`textses_tecla_poner`. En A, las 39 teclas enviadas por QMP dan exactamente
el `KBDKEYINFO` esperado: las 21 lecturas de ArcaOS de R1 campo por campo,
Ctrl+c por D-316 y las teclas de H6. Las 3 teclas que no deben dar evento
no lo dan. `ci.sh --run --limpio` terminó en verde.

- Fecha: 8 de diciembre de 2026. Spec: `docs/specs/H8.md`, ronda R4, con
  «Lo que fija R1 para R3 y R4» y «Lo que fija R3 para R4 a R6».
  Decisiones: D-309, D-311, D-312 (1), D-316 y D-317.
- Commits: `c0449b7` (prerrequisitos) y `c04d7bb` (código de R4).
  Rótulos: **[OBS]** es lo observado, con la ruta de la evidencia;
  **[INF]** es lo que infiero.

## 1. Prerrequisitos (antes del primer commit de código)

- **Mutante sin cobertura de `celdas.c`** (`c0449b7`):
  - `mutar.py` ahora informa cada mutante sin cobertura con su línea y su
    motivo.
  - Es `celdas.c:36`, el `return 0` de `consola_celdas_cursor`, y su motivo
    es «sin registro de gcov». La cobertura se compila con `-O1`, que
    fusiona esa línea con la comparación, y gcov no la registra. La línea sí
    se ejecuta.
  - **[OBS]** Apliqué el mutante a mano (`return 1`) y lo matan 2
    comprobaciones de `celdas_cursor`. Sin el mutante, las 86 pasan. No es
    equivalente ni hacía falta una prueba nueva.
- **`h8v` en CI:** entró en `build-A` y `run-A`. `test-h8v.sh` deja sus
  logs en `out/A-h8v/`, y `compare-baseline.py` descarta sus líneas de
  medición («consola med vga», «H8V med»), como las de `h6s`. Las imágenes
  existentes no cambian.

## 2. Qué se construyó

| Archivo | Contenido |
| --- | --- |
| `lib/consola/arch/x86_64/set1.{h,c}` | Traductor puro de set 1, distribución US: eventos de la lista cerrada, `fsState` calculado, descarte contado y puerto auxiliar (`set1_leido`). |
| `servers/console/arch/x86_64/i8042.c`, `i8042.h` | Backend i8042: lee el estado (0x64) y el dato (0x60) mientras el bit 0 está en 1, como máximo 32 bytes por llamada, y entrega los eventos con `consola_entrada_tecla`. Cuenta la interrupción sin dato. |
| `servers/console/console.c` | Con `CONSOLA_PS2`, la IRQ de `servers.toml` es la del teclado: drena, confirma, vuelve a drenar y responde a los hilos que esperan. Al arrancar drena una vez. `text.key_stats` usa los contadores del backend y escribe «consola ps2 …» en COM2. |
| `api/text32.toml` | Las 15 filas de `VKey` de D-317, en el orden `[VKey, chScan]`. |
| `docs/fuentes.md` | Fila «`KBDKEYINFO` de las teclas nuevas de H8 en ArcaOS»: los valores de R1, que hasta ahora solo estaban en el informe. |
| `test/h8t/`, `scripts/test-h8t.sh`, `scripts/h8t_qemu.py` | Imagen `h8t` (A): VGA y PS/2 con la IRQ 1, sin entrada serie. Entró también en `build-A` y `run-A`. |

No se tocaron VIO, KBD, la IDL ni las imágenes existentes. `TEXT32` solo
cambia en los datos de la tabla de `VKey`, por D-317. No se envía ningún
comando al controlador ni al teclado.

### Decisiones de implementación

1. **Entrada por imagen.** La imagen que se compila con `CONSOLA_PS2` y le
   da a `console` la IRQ 1 lee el teclado PS/2 y no activa la recepción de
   COM1. Es una sola entrada por imagen, porque `servers.toml` admite hoy
   una sola IRQ por servidor. Si R5 quiere PS/2 y serie a la vez, hará falta
   admitir dos.
2. **Lo que el traductor descarta.** Descarta y cuenta lo que no tiene
   valor observado en ArcaOS, según D-309 (2):
   - el teclado numérico, Bloq Num y Bloq Despl;
   - Alt y AltGr con cualquier tecla, y Ctrl con algo que no es una letra;
   - Mayús o Ctrl con las teclas de función, de edición, Esc, Intro,
     Retroceso o Tab.

   Mayús con una tecla imprimible y Ctrl con una letra sí entran.
3. **Repetición de tecla.** Una tecla de conmutación mantenida (Bloq Mayús,
   Insert) conmuta una sola vez. Insert mantenido sigue dando un evento por
   repetición. No está observado en ArcaOS.
4. **Bloq Mayús** invierte la mayúscula solo de las letras, como en las
   lecturas de ArcaOS, que solo usaron letras. Su efecto sobre las demás
   teclas no está observado.

## 3. Pruebas de host

- **`test/consola/test_set1.c`**, 6 pruebas con 470 comprobaciones:
  - **`arcaos`:** los bytes de las 21 lecturas de R1, en su orden y desde un
    estado nuevo, dan exactamente el `chChar`, el `chScan`, la marca
    extendida y el `fsState` observados. Ctrl+c da 0x03, 0x2E, 0x40 y
    `fsState` 0x0184 con Insert activo, o 0x0104 sin él.
  - **`imprimibles`:** los 95 caracteres dan el mismo carácter y `chScan`
    que el traductor del terminal de `lib/textses`, que contiene la tabla de
    ArcaOS de H6.
  - **`decision7`:** las 11 teclas de la decisión 7 de H6 dan el mismo
    evento que por el terminal.
  - **`estados`:** la repetición de Bloq Mayús e Insert, las liberaciones,
    los Mayús falsos alrededor de Inicio, Mayús y Ctrl derechos, y Pausa.
  - **`fuera_de_lista`:** 15 pulsaciones descartadas y contadas, sin cambiar
    el estado.
  - **`auxiliar`:** los bytes con el bit 5 del estado se descartan y se
    cuentan, sin cortar un E0 52 del teclado que estaba en curso.
- **D-317 (a)**, `chscan_serie` en `test/textses`: recorre cada byte desde
  las cinco fases del traductor del terminal y todos los pares de bytes
  desde el inicio. Ningún `chScan` producido está entre los 15 nuevos, y
  todos están en el conjunto esperado: el ASCII imprimible (0x02 a 0x39),
  las flechas y F1 a F4.
- **D-317 (b) y (c)**, `test_vkey_d317` en `tools/stubgen/tests`: lee el
  `switch` generado de `KbdCharIn` y de `KbdPeek`. Las 15 teclas nuevas
  dan el `VKey` observado en ArcaOS, las 11 filas de H6 dan el mismo `VKey`
  que antes, cualquier otro `chScan` da 0, y ninguna fila repite un
  `chScan`.

## 4. Comprobación en A (criterio 3; D-312, 1)

`scripts/test-h8t.sh A` (evidencia en `A/`, sobre `c04d7bb`, con el árbol
limpio salvo `docs/conocimiento/`). `h8t_qemu.py` envía cada tecla con
`send-key` y lee la salida de `key_read` en COM2. Con esa salida arma el
`KBDKEYINFO` como lo hace el mapa de `TEXT32`: `fbStatus` sale de la marca
extendida y `VKey` de la tabla de `api/text32.toml`. Después lo compara con
el valor esperado (`A/resultados.txt`).

- **[OBS]** Las 21 lecturas de ArcaOS (Esc, F5 a F12, las seis de edición,
  Mayús+a, Ctrl+a, Ctrl+z y las tres con Bloq Mayús), enviadas en el mismo
  orden, dan `ucUniChar`, `chChar`, `chScan`, `fbStatus`, `fsState` y
  `VKey` idénticos a los de ArcaOS:
  - F11 y F12 dan `chScan` 0x85 y 0x86, con `VKey` 0x2A y 0x2B.
  - Insert da `fsState` 0x80, y Ctrl+a da 0x184.
- **[OBS]** Ctrl+c da 0x03, 0x2E, `fbStatus` 0x40, `fsState` 0x184 y
  `VKey` 0, según D-316.
- **[OBS]** Las 12 teclas de la decisión 7 de H6 y 4 imprimibles (`!`, `/`,
  `?` y `;`) dan los valores de H6. Mayús da `fsState` 0x02, el bit de Mayús
  izquierdo, porque `fsState` se calcula (D-316).
- **[OBS]** Bloq Mayús, que se pulsa dos veces, y el 7 del teclado numérico
  no dieron evento, y la tecla siguiente llegó con el número esperado.
- **[OBS]** Los contadores del backend (`A/contadores.txt`) fueron 117
  bytes, 1 tecla descartada (el 7 del teclado numérico), 0 interrupciones
  sin dato, 0 bytes del puerto auxiliar, 0 fallas y 0 teclas perdidas.
- **[OBS]** COM1 no recibió nada de la imagen después del firmware.

**Límites de la evidencia de A:**

- **Interrupción sin dato:** R1 la vio en A y en B, y esta corrida no la
  vio. El código la tolera y la cuenta, pero no quedó ejercitada en una
  integración. **[INF]** En R1, la sonda leía el puerto por sondeo antes de
  habilitar la IRQ, y eso pudo dejar un flanco sin dato. Aquí, `console`
  drena una vez al arrancar.
- **Puerto auxiliar:** en A, el byte de comando lo deshabilita (0x61), así
  que QEMU no entrega datos del ratón. El descarte se prueba en el host
  (`auxiliar`). En B el auxiliar está habilitado (0x47), y esto quedará
  ejercitado en la demostración de R5.

## 5. Calidad y línea de base

- **N1:** `scripts/ci.sh --run --limpio` terminó con «ci: OK»
  (`ci-resumen.txt`). Ya incluye `h8v` y `h8t` en A. Hubo 27 de 27
  conjuntos de pruebas del host con ASan y UBSan; `fanalyzer`, `cppcheck` y
  las reglas de arquitectura dieron 0 hallazgos nuevos, con 18 excepciones.
- **Mutación de `lib/consola`** (`mutacion-h8r4-consola.txt`): 53
  mutantes, 46 muertos, 3 sobrevivientes, 2 inválidos y 2 sin cobertura.
  - `consola.c:26`, `<` por `<=` en el mínimo de bytes enviados: es
    equivalente, como en R2.
  - `set1.c:140`, `t->e1 > 0` por `t->e1 > 1`: es equivalente. Con ese
    cambio, el último byte de Pausa (C5) no se consume como parte de Pausa
    y pasa al traductor. C5 es la liberación de 0x45 (Bloq Num), que no da
    evento ni cuenta, y `e1` queda en 1 sin efecto hasta la próxima Pausa.
  - `set1.c:205`, `sc <` por `sc <=` en el límite de la tabla US: es
    equivalente. El único valor que cambia la comparación es 0x3A, y 0x3A
    sin prefijo es Bloq Mayús, que vuelve antes. Con prefijo vuelve por la
    rama de E0.
  - Sin cobertura: `celdas.c:36` (sección 1) y `set1.c:72`, el `return 1`
    de `edicion`. Las dos tienen el motivo «sin registro de gcov».
    **[OBS]** Apliqué a mano el mutante de `set1.c:72` (`return 0`) y lo
    matan 30 comprobaciones.
- **Línea de base de COM1** (`compare-baseline-resumen.txt`):
  - La corrida de `ci.sh` sin `--run` que validó los prerrequisitos borró
    `out/ci/serial`, que tenía las salidas del cierre de R3. Por eso comparé
    contra `out/baseline-H8-R3`, que son las salidas de R2. Las diferencias
    de R3 entran en esa comparación.
  - De 76 archivos, 4 tienen diferencias.
  - **[OBS]** `A-h6s.com1` y `B-h6s.com1`: uno es prefijo exacto del otro,
    con 79 contra 76 redibujos en A y 89 contra 93 en B, en el caso 15. Es
    la diferencia de tiempo aceptada en R2.
  - **[OBS]** `B-h6b.com2` cambia solo los ns de `ldt cerrojo`.
    `B-h6bk.com2` cambia solo los bytes 6 a 9 (`time`) de las líneas
    `S0 VIOKBD.car_*`, además de las líneas de arranque que el comparador
    enmascara. Los otros 36 COM1 son idénticos.

## 6. Evidencia versionada

| Archivo | Contenido |
| --- | --- |
| `A/` | Corrida de `scripts/test-h8t.sh A` sobre `c04d7bb`: `resultados.txt`, `contadores.txt`, `serial.log`, `com1.log`, `conductor.txt`, `commit.txt` y `sha256.txt` |
| `ci-resumen.txt`, `compare-baseline-resumen.txt` | `ci.sh --run --limpio` del árbol de R4 (el mismo código que `c04d7bb`) y la comparación con la línea de base |
| `mutacion-h8r4-consola.txt` | Mutación de `lib/consola`, con los sobrevivientes y los sin cobertura |

## 7. Nota sobre R1

El informe de R1 habla de «20 teclas» observadas en ArcaOS. Son 21
lecturas: Esc, ocho teclas de función, seis de edición, tres combinaciones
con Mayús o Ctrl y tres con Bloq Mayús. A eso se suma Ctrl+c, que llegó
como señal. La fila nueva de `docs/fuentes.md` dice 21. El informe de R1 no
lo cambié, porque está cerrado.
