# H8 R6: cierre de H8

**Necesito que revises el cierre de H8. No hay nada que decidir.**

**Resumen.**
- `scripts/ci.sh --run --limpio` terminó en verde en el primer intento,
  sobre el commit limpio `2aabb26`, con la VM de ArcaOS en pausa.
- Los seis criterios de aceptación están cumplidos, cuatro de ellos con
  salvedades (sección 1).
- Quedan 18 pendientes listados (sección 4) y las incidencias I-1 a I-4
  abiertas, fuera de H8 (sección 5).

Fecha: 8 de diciembre de 2026. Rótulos: **[OBS]** es lo observado, con la
ruta de la evidencia; **[INF]** es lo que infiero.

## 1. Criterios de aceptación

| Criterio | Estado |
| --- | --- |
| 1. Imágenes existentes sin cambios en COM1 y `ci.sh --run` en verde | Cumplido con salvedad |
| 2. En A, memoria VGA y cursor leídos desde QEMU contra la pantalla esperada | Cumplido |
| 3. En A, cada tecla de la lista por QMP con el `KBDKEYINFO` de ArcaOS | Cumplido con salvedades |
| 4. Pruebas de host del requisito 2, con la convivencia de COM1 y PS/2 | Cumplido |
| 5. En B, teclas por VNC comprobadas por COM2, captura y demostración manual | Cumplido con salvedad |
| 6. La imagen interactiva no dibuja por COM1; COM2 y los contadores responden | Cumplido con salvedad |

1. **Criterio 1.** En cada ronda, `ci.sh --run` terminó en verde y la
   comparación de COM1 con la línea de base de la ronda anterior solo dio
   diferencias de tiempo.
   - En el cierre, contra `out/baseline-H8-R5`: 80 archivos, 3 con
     diferencias (`compare-baseline-resumen.txt`).
     - `B-h6s.com1`: la línea de base es prefijo exacto del nuevo, con más
       redibujos del caso 15. Es la variación aceptada en R2.
     - `B-h6b.com2`: solo los ns de `ldt cerrojo`.
     - `B-h6bk.com2`: solo los bytes 6 a 9 (`time`) de `S0 VIOKBD.car_*`.
       Lo comprobé campo por campo.
   - Los otros 39 COM1, incluidos los de `h8v` y `h8t`, son idénticos.
   - **Salvedades:** el COM1 de `h6s` no es idéntico en ninguna ronda (R2,
     decisión de la revisión). R4 se comparó contra R2, porque una corrida
     de `ci.sh` sin `--run` borró las salidas de R3.
2. **Criterio 2.** `scripts/test-h8v.sh A`. En los 8 casos de R3, la
   memoria leída desde 0xB8000 tuvo 0 bytes distintos de la esperada, en
   caracteres y atributos, y el cursor del CRTC coincidió
   (`../2026-12-08-r3/A/resultados.txt`). Desde R4 forma parte de `run-A`,
   y pasó en el cierre (`os2sel4/A-h8v.com2.log`).
3. **Criterio 3.** `scripts/test-h8t.sh A`. 39 teclas dieron el
   `KBDKEYINFO` esperado y 3 no dieron evento, como debían. Entre ellas
   están las 21 lecturas de ArcaOS, campo por campo y en su orden, Ctrl+c
   según D-316 y las teclas de H6 (`../2026-12-08-r4/A/resultados.txt`).
   Desde R4 forma parte de `run-A`, y pasó en el cierre
   (`os2sel4/A-h8t.com2.log`). Salvedades:
   - En A no hay VT-x y no corren programas OS/2. El conductor arma el
     `KBDKEYINFO` a partir de la salida de `text.key_read` con las reglas
     del mapa de `TEXT32`: `fbStatus` sale de la marca extendida y `VKey`
     de la tabla de `api/text32.toml`. El código generado de esa tabla se
     prueba aparte (`test_vkey_d317`, D-317 b y c). La ruta completa, con
     `TEXT32` real, se comprobó en B con `ECO.EXE` (criterio 5).
   - Ctrl+c es [PROV], porque es una extrapolación (D-316).
4. **Criterio 4.** `tecla_poner` en `test/textses` (inserción, orden,
   lectura y `peek`, cola llena con teclas perdidas, y un evento en medio de
   una secuencia cortada del terminal), las pruebas de entrada y de sesión
   activa de `test/consola`, y `chscan_serie` (D-317 a). Todas pasaron en
   el cierre: 27 de 27 conjuntos de pruebas del host con ASan y UBSan.
5. **Criterio 5.** Corrida de `scripts/test-h8i.sh B` de R5
   (`../2026-12-08-r5/B/`):
   - el VNC escuchó solo en `127.0.0.1:5971`;
   - las 41 teclas por VNC, comprobadas por COM2, coincidieron con lo
     esperado;
   - hay tres capturas;
   - la demostración manual con el teclado del Mac dio 17 teclas con sus
     valores, y `ECO.EXE` terminó con Esc y código 0.

   Los binarios de esa corrida (el kernel, la root task y `ECO.EXE`) son
   idénticos a los del cierre (`sha256-binarios.txt`, comparado con
   `../2026-12-08-r5/B/sha256.txt`).
   **Salvedad:** al mover el ratón, el contador de bytes auxiliares quedó
   en 0. La condición se cerró con lo observado: no apareció ninguna tecla
   falsa, y el descarte está probado en el host (decisión 1 de la revisión
   de R5).
6. **Criterio 6.** En la corrida de B de R5, COM1 quedó en 0 bytes. COM2
   tuvo los marcadores de los servidores y de `ECO.EXE`, cada tecla
   («consola tecla …») y los contadores del backend PS/2, de VGA y de
   `console.write`, sin líneas de fallo.
   **Salvedad:** en la configuración VGA, `console.write` se cuenta pero no
   tiene un destino visible (decisión 2 de la revisión de R5; pendiente 2).

## 2. Corrida de cierre

- **Commit:** `2aabb26`. El árbol solo tenía los cambios ajenos de
  `docs/conocimiento/`, antes y después (`ci-commit.txt`). La línea de base
  de R5 se guardó antes en `out/baseline-H8-R5/`, y la del cierre en
  `out/baseline-H8-R6/`.
- **Resultado:** todos los pasos en verde, incluidos `run-A` (con `h8v` y
  `h8t`) y `run-B` (`ci-resumen.txt`):
  - `fanalyzer`, `cppcheck` y las reglas de arquitectura con 0 hallazgos
    nuevos;
  - las 18 excepciones de arquitectura de antes, incluidas las dos de la
    sonda de R1 (D-314).
- **Binarios:** los SHA-256 de los kernels, las root tasks, las ISO de B y
  los ejecutables y DLL del invitado están en `sha256-binarios.txt` (142
  archivos). `h8i` no está en `run-B` porque su prueba tiene una fase
  manual. Se compila en `build-B`, y su evidencia es la de R5, con los
  mismos binarios.
- **Salidas de las pruebas nuevas:** `os2sel4/A-h8v.*` y `os2sel4/A-h8t.*`.
- **Métricas frente a H7b** (`metricas-frente-a-H7b.txt` y
  `metricas-cierre-H8.json`), sin avisos:
  - la cobertura del host queda en 85,0 % de líneas, igual que en H7b, y
    sube a 74,9 % de ramas (74,8 % en H7b);
  - `lib/consola` tiene 100 % de líneas y de ramas;
  - `lib/textses` sube de 99,3 % a 99,5 % de líneas;
  - los hallazgos de estilo pasan de 331 a 332, uno de `constVariable` en
    `test/textses`, sin umbral.

  La mutación se midió en cada ronda (R2 a R4) y no se repitió en el
  cierre.
- **VNC:** ningún `.vmx` versionado habilita VNC. El único es
  `scripts/fusion/os2sel4.vmx.in`, y no tiene `RemoteDisplay`.
  `test-h8.sh` y `test-h8i.sh` escriben siempre `RemoteDisplay.vnc.ip =
  "127.0.0.1"` junto con `RemoteDisplay.vnc.enabled`. Antes de enviar
  teclas comprueban con `vnc_solo_local` (`scripts/common.sh`) que el
  puerto solo escucha en 127.0.0.1; si no, apagan la VM y fallan.
  **[OBS]** Validé los dos scripts en Fusion con `2aabb26`: los dos vieron
  solo `127.0.0.1.5971`.

## 3. Intentos de `scripts/ci.sh --run` de toda la spec

| Ronda | Intentos fallidos | Causa | Registros en `docs/investigacion/h8/` |
| --- | --- | --- | --- |
| R0 | Ninguno registrado | — | `2026-12-03-r0/` |
| R1 | Ninguno con `--run` | Antes, `ci.sh` sin `--run` falló por la regla kal42 y por A3 y A4 de la sonda (D-314) | `2026-12-07-r1/` |
| R2 | Ninguno | — | `2026-12-08-r2/` |
| R3 | Ninguno | — | `2026-12-08-r3/` |
| R4 | Ninguno | — | `2026-12-08-r4/` |
| R5 | 1 | Carrera en `h8t_qemu.py`, que leía una línea de COM2 a medio escribir; corregida en la ronda | `2026-12-08-r5/` |
| R6 | Ninguno | — | `2026-12-08-r6/` |

## 4. Pendientes, fuera de H8

**Decisiones de la revisión con trabajo futuro:**

1. **Puerto auxiliar con tráfico real** (spec de MOU): probar el descarte
   del bit 5 con datos reales del ratón. Sin el comando de habilitar, el
   ratón no envía nada ([INF], sin fuente en el corpus).
2. **`console.write` en la configuración VGA:** se cuenta pero no tiene un
   destino visible (`servers/console/README.md`).
3. **Escritura por celda:** no se pasa a palabras de 16 bits. Costo medido:
   en A, 14 µs por celda; en B, de 4 a 5 µs.

**Implementación:**

4. **Una sola IRQ por servidor** en `servers.toml`: una imagen no puede
   tener a la vez entrada PS/2 y entrada serie.
5. **Rangos de `ioports` por posición:** `vga.c` e `i8042.c` encuentran sus
   puertos por el índice del rango (`CONSOLA_RANGO_CRTC` y
   `CONSOLA_RANGO_8042`), no por nombre. Propuesta: que `stubgen` genere un
   nombre por rango.
6. **Tabla de `VKey` dependiente solo de `chScan`** (D-317, 3): el teclado
   numérico repetirá los `chScan` 0x47 a 0x53.
7. **Fuera de la lista cerrada** (D-309, 2): el teclado numérico, Alt y
   AltGr, Bloq Num y Bloq Despl, los LED, y Mayús o Ctrl con las teclas de
   función, de edición, Esc, Intro, Retroceso y Tab. Se descartan y se
   cuentan.
8. **Selección del backend por recurso:** VGA se elige porque `servers.toml`
   le da `device_memory` a `console`, y PS/2 con `CONSOLA_PS2` en el CMake
   de la imagen. El requisito 5 queda cubierto así; no hay una clave única
   de selección.
9. **Contadores de `text.stats` en la imagen VGA:** `com1` y `rafaga_max`
   cuentan bytes del backend VGA. La IDL no cambió.
10. **Configuración C** (D-257): no se corrió. Lo que depende del hardware
    físico está en el informe de R1, sección 7 (texto VGA y CSM, i8042 o
    USB, pin de la IRQ 1). El framebuffer queda sujeto a U8.

**Sin observar o sin fuente:**

11. Ctrl+c como tecla, [PROV] (D-316). Su valor se observará en modo
    binario cuando exista la entrega asíncrona de señales (D-106).
12. Repetición de Insert, y Bloq Mayús sobre teclas que no son letras: no
    observados en ArcaOS.
13. [INF] La respuesta 0x41 a 0xF0 0x00 (el manual no trae la tabla de
    traducción del 8042) y la fórmula fila × 80 + columna del cursor.
14. **Interrupción sin dato:** se tolera y se cuenta, pero no apareció ni en
    A ni en B con `console`, que drena el controlador al arrancar. R1 la vio
    con la sonda. Ese camino no tiene una prueba de integración.
15. U7: textos de PPC y sDDF sin verificar.

**Deuda de las pruebas y de la documentación:**

16. **`test-h8i.sh`** no está en `run-B` porque necesita la fase manual.
    Una regresión de la parte por VNC solo se vería al correrlo a mano.
17. **Mutantes que gcov no registra:** `mutar.py` los informa como «sin
    registro de gcov», porque el compilador fusiona esas líneas con `-O1`.
    Los dos de H8 (`celdas.c:36` y `set1.c:72`) se mataron aplicándolos a
    mano.
18. **Fe de erratas de R1:** el informe dice «20 teclas»; son 21 lecturas
    más Ctrl+c. Vale la fila de `docs/fuentes.md`.

## 5. Incidencias abiertas (`docs/incidencias.md`)

Ninguna apareció en las corridas de H8, salvo I-4, que se registró en R3.

- **I-1.** Sonda de la IRQ del temporizador (`time`): «sin interrupción en
  100 ms» al arrancar. Abierta, sin repetirse desde `8413ce3`.
- **I-2.** Espera del transmisor agotada en `console` (`test-h6s`, A).
  Abierta, sin causa conocida, fuera de H8 por D-313. H8 no cambió la
  espera del transmisor: el código pasó sin cambios a `serie.c` en R2.
- **I-3.** `knowledge/query/context.py` con Python 3.10 y git 2.34.
  Abierta, fuera de H8.
- **I-4.** `objetos=6,1` en lugar de `4,1` en una línea de estadísticas de
  `os2` en `h7` (B), una vez en R3. Abierta. No volvió a aparecer en R4, R5
  ni en el cierre.

## 6. Evidencia versionada

| Archivo | Contenido |
| --- | --- |
| `ci-resumen.txt`, `ci-commit.txt` | Resumen de `ci.sh --run --limpio` de cierre y estado del árbol |
| `compare-baseline-resumen.txt` | Comparación con `out/baseline-H8-R5` |
| `sha256-binarios.txt` | SHA-256 de los binarios del cierre |
| `os2sel4/` | COM1 y COM2 de `test-h8v` y `test-h8t` en el cierre |
| `metricas-cierre-H8.json`, `metricas-frente-a-H7b.txt` | Métricas de N2 y sus diferencias con el cierre de H7b |

La evidencia de cada ronda está en su carpeta: `2026-12-03-r0/`,
`2026-12-07-r1/`, `2026-12-08-r2/`, `2026-12-08-r3/`, `2026-12-08-r4/` y
`2026-12-08-r5/`.
