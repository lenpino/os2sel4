# H8 — R2: contratos de salida y entrada, enrutador y `textses_tecla_poner`

Necesito que revises R2 y aceptes una diferencia en la línea de base de
COM1: el COM1 de `h6s` no es idéntico, por la misma variación de tiempo que
se aceptó al cerrar H6b.

**Resumen.** `console` dibuja y recibe la entrada a través de dos contratos
neutrales y un enrutador mínimo (`lib/consola`), con el backend serie de
siempre detrás (`servers/console/serie.c`). `textses_tecla_poner` pone
eventos neutros en la misma cola que la entrada del terminal. `ci.sh --run
--limpio` terminó en verde. De los 38 archivos de COM1, 36 son idénticos a
la línea de base, y los dos de `h6s` difieren solo en la cantidad de
redibujos de una prueba de carga, que depende del tiempo.

- Fecha: 8 de diciembre de 2026. Spec: `docs/specs/H8.md`, ronda R2.
  Decisiones: D-306, D-307, D-309 (3, 4 y 6) y D-316.
- Rótulos: **[OBS]** es lo observado, con la ruta de la evidencia;
  **[INF]** es lo que infiero.

## 1. Qué se construyó

| Archivo | Contenido |
| --- | --- |
| `lib/textses/textses.{h,c}` | `textses_tecla_poner(s, evento)`: llama a la misma función interna de encolado (`encolar`) que la entrada del terminal. No cambia ninguna API ni el estado del traductor. |
| `lib/consola/` (`kal42_consola`) | Contrato de salida (`directo` y `dibujar`, cada uno con los bytes enviados y si falló), las dos entradas (`consola_entrada_terminal` y `consola_entrada_tecla`) y el enrutador (`struct consola`: sesiones, sesión activa y backends de salida). Código neutro, sin seL4 ni OS/2. |
| `servers/console/serie.{h,c}` | El backend serie: el código del UART que estaba en `console.c`, movido sin cambios (espera acotada de LSR.THRE, drenaje único, líneas de error en COM2), detrás del contrato de salida. Sus bytes de recepción van a `consola_entrada_terminal`. |
| `servers/console/console.c` | Llama a `consola_directo` en el saludo, en `console.write` y en `io.write` en modo flujo, y a `consola_dibujar` al final de cada petición. Las peticiones de `text` trabajan sobre la sesión del llamador, que con una sola sesión es la activa. |
| `test/textses/` | Prueba `tecla_poner` (D-309, pruebas de R2). |
| `test/consola/` | Pruebas del enrutador, nuevas, en `scripts/test-host.sh` y en `scripts/mutar.py`. |

No se tocaron VIO, KBD, `TEXT32`, las API existentes de `lib/textses`, la
IDL ni `servers.toml`. No hay servidores nuevos. La selección de backends
por imagen (D-311) y los backends VGA y PS/2 quedan para R3 a R5.

### Decisiones de implementación dentro de D-307

Ninguna cambia una decisión aprobada. Las anoto para la revisión:

1. **La lógica sigue en `lib/textses`.** R0 había propuesto sacar el dibujo
   ANSI y el traductor de `lib/textses` (P2). La spec aprobada dice
   «`lib/textses` sin cambios, salvo `textses_tecla_poner`», y su diagrama
   deja al backend serie sobre `textses_dibujar` y `textses_entrada`. Seguí
   la spec.
2. **`textses_dibujar` tiene un solo usuario.** Esa función consume las
   regiones cambiadas de la sesión, así que solo un backend puede dibujar
   con ella. El backend VGA llevará su propia sombra (D-308). Está escrito
   en `consola.h`.
3. **El enrutador llama a todos los backends.** `consola_directo` y
   `consola_dibujar` llaman a cada backend en orden, también después de un
   fallo. Devuelven la menor cuenta de bytes y marcan el fallo si alguno
   falló. Con un solo backend, el resultado es el de ese backend, como
   antes.
4. **`textses_desalinear` pasó al backend serie.** Ahora la llama `directo`
   del backend serie, y no `console.c` después de `console.write`. En modo
   flujo no hace nada, así que el saludo y `io.write` en flujo no cambian.
   Que el terminal deje de coincidir con el búfer es algo propio del
   dispositivo serie.
5. **Contrato de entrada con dos puntos de entrada.** El backend serie
   entrega bytes de un terminal, que decodifica el traductor de
   `lib/textses`. El de PS/2 entregará eventos ya decodificados. Las dos
   entradas van a la misma cola (D-309, 3).

## 2. Pruebas de D-309 (requisito 2 de la spec)

En `test/textses/test_textses.c`, la prueba `tecla_poner` pasó
(`out/ci/test-host.log`). Comprueba lo siguiente:

- **Inserción:** el evento sale de la cola con sus cinco campos tal como
  entró, también con un tiempo de 64 bits. Usa los eventos de Insert
  (0xE0, 0x52, `fsState` 0x0080), de F11 (0x00, 0x85) y de Ctrl+c (0x03,
  0x2E, D-316).
- **Orden:** los eventos y los bytes del terminal salen en el orden en que
  llegaron.
- **Lectura y `peek`:** `peek` devuelve el primer evento sin retirarlo; el
  vaciado elimina también los eventos.
- **Cola llena:** la tecla nueva se pierde y se cuenta, venga de una
  entrada o de la otra. La cola conserva las primeras 32 en orden, y con
  lugar otra vez las dos entradas vuelven a encolar.
- **Convivencia de COM1 y PS/2:** un evento que llega entre los bytes de
  una secuencia cortada del terminal (`ESC [`, `ESC O` o Esc sola) entra en
  la cola en ese momento, sin romper la secuencia, que termina con su byte
  siguiente. No se descarta ni se pierde nada.

En `test/consola/test_consola.c` pasaron las 5 pruebas, con 54
comprobaciones:

- un solo backend, cuya respuesta pasa sin cambios;
- varios backends, en orden, todos llamados aunque uno falle, con la menor
  cuenta y cualquier fallo;
- un backend que dibuja con `textses_dibujar`, que en modo flujo no emite
  nada, emite el redibujo completo la primera vez y después no emite nada
  si no hay cambios;
- las entradas a la cola de la sesión activa;
- dos sesiones, con el enrutador siguiendo a la activa y sin tocar la otra.

`autonomía (consola.c)` enlaza `consola.c` con `textses.c` y comprueba que
`nm -u` queda vacío.

## 3. Calidad (requisito 6 de la spec)

- **N1:** `scripts/ci.sh --run --limpio` terminó con «ci: OK»
  (`ci-resumen.txt`). Hubo 27 de 27 conjuntos de pruebas del host con ASan
  y UBSan. `fanalyzer` y `cppcheck` dieron 0 hallazgos nuevos. Las reglas
  de arquitectura dieron 0 hallazgos nuevos, con las 18 excepciones de
  antes.
- **Mutación** (`scripts/mutar.sh --solo`, con la cobertura regenerada):
  - `lib/consola` (`mutacion-h8r2-consola.txt`): 5 mutantes, 4 muertos y 1
    sobreviviente. El sobreviviente cambia `<` por `<=` en el mínimo de
    bytes enviados, y es equivalente: con dos cuentas iguales, el mínimo es
    el mismo.
  - `lib/textses` (`mutacion-h8r2-textses.txt`): 116 mutantes, 95 muertos,
    12 sobrevivientes, 6 inválidos y 3 sin cobertura. Los 12
    sobrevivientes están en código anterior a R2: límites de recorte, de
    parámetros ANSI y de saturación del tiempo ocupado. Ninguno está en
    `textses_tecla_poner`.

## 4. Línea de base de COM1 (requisito 1 de la spec)

**Línea de base.** Es la corrida de `scripts/ci.sh --run` del cierre de R1,
de esta mañana. Copié sus 77 archivos de `out/ci/serial/` a
`out/baseline-H8-R2/`. Esa corrida usó el código de `e527bad`, y entre ese
commit y la base de R2 (`4594363`) solo cambiaron documentos. No usó
`--limpio`; la corrida nueva sí.

**Resultado** de `scripts/compare-baseline.py out/baseline-H8-R2
out/ci/serial` (`compare-baseline-resumen.txt`): 76 archivos comparados,
4 con diferencias.

- **[OBS]** 36 de los 38 archivos de COM1 son idénticos.
- **[OBS]** En `A-h6s.com1` y `B-h6s.com1`, el COM1 de la línea de base es
  un prefijo exacto del nuevo: lo nuevo agrega redibujos al final. Todo lo
  anterior es igual byte a byte. La diferencia está en el caso 15,
  «carga línea», que envía 2001 bytes de golpe. La cantidad de redibujos
  depende de cuántas teclas encuentra la consola entre un dibujo y otro.
  - En A, la línea de base tuvo 73 redibujos y la corrida nueva 79.
  - En B, la línea de base tuvo 87 redibujos y la corrida nueva 89.
  - En las dos configuraciones, el contador `com1` de la línea `H6S med
    total` de COM2 coincide con los bytes capturados en COM1, así que no se
    perdió nada.
- **[OBS] Repetición en A con el código de R2** (`h6s-A-repeticiones.txt`):
  corrí `scripts/test-h6s.sh A` dos veces más.
  - La primera dio 73 redibujos y un COM1 idéntico byte a byte al de la
    línea de base (SHA-256 `60795e65…91d4`).
  - La segunda dio 78 redibujos, y la línea de base es un prefijo exacto de
    su COM1.
  - Con el mismo código, el resultado varía de una corrida a otra.
- **[OBS]** También con el mismo código, B ya había variado antes de R2:
  90 redibujos en `out/baseline-H6b` y 87 en la línea de base de R2.
- **Precedente:** el cierre de H6b aceptó la misma diferencia en
  `A-h6s.com1` y `B-h6s.com1` por la misma causa (`docs/specs/H6b.md`,
  tabla de `compare-baseline.py` de R8).
- **[OBS] COM2:**
  - En `B-h6b.com2`, solo cambian los ns de las dos líneas `monitor: ldt
    cerrojo`, que son una medición de tiempo.
  - En `B-h6bk.com2`, las 106 líneas distintas son `S0 VIOKBD.car_*` y
    difieren solo en los bytes 6 a 9 del `KBDKEYINFO` de 16 bits. Esos
    bytes son el campo `time`, que `test/s0/viokbd/reglas.txt` describe
    como variable. Lo comprobé con un script que compara las líneas campo
    por campo.
  - COM2 no forma parte de la condición de detención de R2.

**[INF]** Ninguna diferencia viene de un cambio de comportamiento de la
consola. Todas son tiempos medidos o cantidades que dependen del tiempo.

## 5. Evidencia versionada

| Archivo | Contenido |
| --- | --- |
| `ci-resumen.txt` | Resumen de `scripts/ci.sh --run --limpio` sobre el árbol de R2 |
| `compare-baseline-resumen.txt` | Una línea por archivo comparado y los nombres de los 4 con diferencias (el diff completo pesa 11 MB y queda en `out/`) |
| `h6s-A-repeticiones.txt` | SHA-256 y tamaño del COM1 de `h6s` en A: línea de base, corrida de CI y las dos repeticiones |
| `mutacion-h8r2-consola.txt`, `mutacion-h8r2-textses.txt` | Resumen de la mutación |

## 6. Fuentes de hardware para R3 y R4

Van en un commit aparte (`4594363`), como pediste. Son tres filas nuevas
de `docs/fuentes.md`, para el i8042, los scancodes del set 1 y los
registros VGA. Salen de los manuales de hardware del PS/2 de 1988 y de
1992, y cada valor está verificado contra la imagen de su página. Lo
observado en R1 en A y en B coincide con los manuales, sin discrepancias.
Quedan como [INF] el valor 0x41 de la respuesta a 0xF0 0x00 y la fórmula
de la posición del cursor (ver la spec, «Lo que fija R1 para R3 y R4»).
