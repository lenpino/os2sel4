# H7b R3: punto de detención antes de cambiar `DosExit`

**Necesito que decidas cuatro puntos antes de cambiar `DosExit` (sección 1):
el alcance del aviso, cómo comparar los avisos a otros hilos, qué hacer con
`LISTA` y el resultado de un desenrollado hacia un registro ausente.**

**Resumen.**
- En ArcaOS, toda salida de un hilo da el aviso y el desenrollado al hilo que sale, y las rutinas de `DosExitList` corren después.
- El binario nuevo no cambió ninguna variante anterior en ArcaOS. En os2sel4 coinciden las 23 variantes de R2 y también `DIRECTO`, `INT3` y `PADRE`, esta sin las llamadas de `HIJO_DOSEXIT`.
- `INT3` mostró una diferencia de os2sel4, ya corregida. `DosExit` no cambió.

Spec H7b, fila R3 de «Rondas»; D-303 (5). Sondas: `da95bc6`. La ronda sigue
abierta: falta `scripts/ci.sh --run` (D-293).

## 1. Decisiones

### 1.1 Alcance del aviso en la salida normal

- **Opción A (recomendada): el aviso y el desenrollado en toda salida del
  hilo que sale.** Cubre `EXIT_PROCESS`, `EXIT_THREAD`, el retorno de la
  función de un hilo y el retorno de la entrada del EXE. La razón es que los
  cuatro casos dieron en ArcaOS las mismas llamadas (sección 3.1).
- **Opción B: solo `EXIT_PROCESS`,** el texto literal de D-303 (2). Dejaría
  tres diferencias conocidas con ArcaOS.

La opción A se haría así:

1. Todo ocurre en DOSCALLS, antes de llamar al stub de `DosExit`. La IDL,
   `os2` y las tres fases de S13 no cambian.
2. `DOS_EXIT_STUB` y `DOS_THREAD_EXIT` (`guest/doscalls/trampolin.asm`)
   pasan por el envoltorio de 234. Hoy llaman directamente al stub.
3. El estado de terminación guarda también la causa `TC_EXIT` y su código.
   Un `DosExit` dentro del aviso conserva los códigos de la primera causa y
   usa la misma cota de dos avisos y dos desenrollados. Esto es [PROV] para
   la salida normal: solo se observó cuando la causa es una excepción.
4. El estado está indexado por TID, y os2sel4 reutiliza los TID. Se limpia
   al empezar cada hilo, para que un hilo nuevo no herede una terminación.
5. Las rutinas de S13 empiezan con `fs:[0]` en `END_OF_CHAIN` y sin
   terminación en curso. Hoy el reinicio del hilo 1
   (`os2exec_reiniciar_uno`, `lib/os2exec/proceso.c`) no restablece la
   cadena. En ArcaOS, la rutina de `DosExitList` la vio vacía [OBS `LISTA`].
   Para `TERMINSTANCE` es [INF].
6. `DosUnwindException(0)` no cambia: `UNWIND0` sigue sin recibir el aviso.

### 1.2 Avisos a los demás hilos, en `DOSEXIT_HILO`

Cuando el proceso termina con otro hilo vivo, ArcaOS avisa a ese hilo con
`XCPT_ASYNC_PROCESS_TERMINATE` (sección 3.2). Esa entrega está fuera de H7b.

- **Opción A (recomendada): comparar `DOSEXIT_HILO` sin esas llamadas.**
  `reglas.txt` excluiría, solo en esa variante, los casos
  `hijo_hproceso_h1_*`, `hijo_hproc1_h2_*` y `hijo_huno_vivo_h2_*`, con la
  cita de D-106 y D-303 (6). La referencia conserva las líneas. Se
  compararían todas las demás.
- **Opción B: implementar la entrega asíncrona.** Amplía H7b.

### 1.3 `LISTA`

La spec la llama dual, pero os2sel4 no exporta `DosExitList` (296) y S13 la
dejó para una spec posterior.

- **Opción A (recomendada): usarla solo como evidencia de ArcaOS.** Fija el
  orden que R3 necesita, y la comparación queda para la spec de
  `DosExitList`. La spec H7b se corrige en ese punto.
- **Opción B: implementar `DosExitList` en H7b.** Amplía H7b.

### 1.4 `DosUnwindException` hacia un registro ausente

os2sel4 devuelve 1 sin llamar a nadie [PROV, decisión 2 de R1]. ArcaOS
terminó el proceso: errorlevel 99 y SYS1808 con código 0026, que son los 16
bits bajos de `XCPT_UNWIND` (0xC0000026).

- **Opción A (recomendada): terminar el proceso con `TC_EXCEPTION` y 0x26.**
  La razón es D-178: lo observado prevalece. `TC_EXCEPTION` es [INF], porque
  el caso no corrió como hijo. No se sabe si ArcaOS llamó antes al
  manejador, porque la sonda escribe sus llamadas después y no llegó a
  hacerlo. os2sel4 no lo llamaría [PROV].
- **Opción B: conservar el 1** y registrar la diferencia.

## 2. Qué se corrió

- **ArcaOS 20.45:** `S0 EXCEPCIONES`, 30 salidas, en
  `docs/investigacion/s0/2026-12-03/`. El binario, con SHA-256
  `9318775d0bf3514acce8c7ea221dc5eed43f5adef582c1fab008d39e8a3fa6d6`, está en
  su carpeta `binarios/` y es idéntico al compilado.
- **Frente a la corrida del 1 de diciembre de 2026 (`2026-12-01c`):** de las
  25 variantes anteriores, 24 salidas son idénticas byte a byte. `PADRE`
  solo agrega las tres líneas de `SINMAN_INT3`. No hubo que cambiar
  `reglas.txt`.
- **Referencias:** regeneradas con esta corrida. La evidencia de R2 no se
  tocó.
- **os2sel4:** imagen `h7b` en VMware Fusion con el mismo binario y la VM de
  ArcaOS en pausa. `test-h7b` terminó en verde
  (`os2sel4/h7b-comparacion.txt`).

| Variante | Líneas iguales | Observación |
| --- | --- | --- |
| Las 23 de R2 | Las mismas cantidades que en R2 | Sin cambios |
| `DIRECTO` | 1 | `TC_EXCEPTION`, 5 |
| `PADRE` | 116 | Sin las 21 líneas del manejador de `HIJO_DOSEXIT` |
| `INT3` | 11 | Después de la corrección de la sección 4 |

- `PADRE` incluye `SINMAN_ACC` (4 y 5), `SINMAN_DIV` (4 y 155),
  `HIJO_BUSCAR` (4 y 5) y `SINMAN_INT3` (4 y 159). Con esto quedan probadas
  contra ArcaOS la decisión 1 de R2 (cadena vacía) y el fin sin manejador.
- `test-h7b.sh` quita de la referencia las llamadas de `HIJO_DOSEXIT`
  mientras falte el aviso. Si os2sel4 las escribiera, la prueba fallaría.
- `DOSEXIT_HILO`, `RETORNO` y `DESENR_AUSENTE` corrieron en os2sel4 solo como
  diagnóstico, con una compilación anterior del EXE (`3c4e41c3…`;
  `os2sel4/diag-com1.log`). Los `RESULTCODES` de los siete hijos de
  `DOSEXIT_HILO` y `RETORNO` son iguales a los de ArcaOS. Faltan las llamadas
  al manejador.

## 3. Lo observado en ArcaOS

### 3.1 El hilo que sale

En todos estos casos el manejador del hilo recibió dos llamadas:
`XCPT_PROCESS_TERMINATE` con banderas 1 y sin parámetros, y `XCPT_UNWIND` con
banderas 0x16 y el aviso como registro anidado. En las dos,
`ExceptionAddress` es distinto del EIP del contexto.

| Caso | Hijo | `RESULTCODES` |
| --- | --- | --- |
| Hilo 2, `EXIT_THREAD`; después, hilo 1, `EXIT_PROCESS` | `HIJO_HSALE` | 0 y 44 |
| Hilo 2 vuelve de su función; después, hilo 1, `EXIT_PROCESS` | `HIJO_HRETORNA` | 0 y 44 |
| Hilo 2, `EXIT_PROCESS`, con el hilo 1 dormido | `HIJO_HPROCESO` | 0 y 43 |
| Hilo 1, `EXIT_PROCESS`, con el hilo 2 dormido | `HIJO_HPROC1` | 0 y 47 |
| Único hilo, `EXIT_THREAD` | `HIJO_HUNO` | 0 y 45 |
| Hilo 1, `EXIT_THREAD`, con el hilo 2 dormido | `HIJO_HUNO_VIVO` | 0 y 46 |
| Retorno de la entrada del EXE | `HIJO_RETORNO` | 0 y 49 |

`HIJO_HSALE` muestra además que el aviso de un hilo no llega al otro: cuando
el hilo 2 terminó, el manejador del hilo 1 no había recibido ninguna llamada.

### 3.2 Los demás hilos del proceso

Después de las dos llamadas del hilo que sale, el otro hilo recibió
`XCPT_ASYNC_PROCESS_TERMINATE` (0xC0010002) con un parámetro, y después
`XCPT_UNWIND`. El parámetro coincide con el TID del hilo que sale.

| Hijo | Hilo avisado | Parámetro | Banderas del aviso | Banderas del desenrollado |
| --- | --- | --- | --- | --- |
| `HIJO_HPROCESO` | 1 | 2 | 0 | 0x16 |
| `HIJO_HPROC1` | 2 | 1 | 0x10 | 6 |
| `HIJO_HUNO_VIVO` | 2 | 1 | 0x10 | 6 |

En los dos casos del hilo 2, el aviso trae como registro anidado otro
`XCPT_ASYNC_PROCESS_TERMINATE`. No sé por qué difiere del caso del hilo 1.

### 3.3 `DosExitList`

El orden fue el mismo en los dos hijos: primero todas las llamadas al
manejador, incluido el desenrollado, y después la rutina. La rutina corrió en
el hilo 1 con `fs:[0]` en el fin de la cadena. Recibió `TC_EXIT` (0) en
`HIJO_LISTA` y `TC_EXCEPTION` (4) en `HIJO_LISTA_FALLA`.

D-250 (1) ya fijó que `DosExitList` va antes de `TERMINSTANCE`. Infiero el
orden completo: aviso, desenrollado, `DosExitList`, `TERMINSTANCE`. Ninguna
corrida muestra las cuatro etapas juntas.

### 3.4 INT 3

`XCPT_BREAKPOINT` es 0xC000009F, el valor de `bsexcpt.h`, con banderas 0 y
sin parámetros. Eso confirma la decisión 5 de R2. `ExceptionAddress` y el EIP
del contexto están un byte después del comienzo de la instrucción. Al
continuar sin cambios, la ejecución sigue en ese punto, con una sola llamada
al manejador. Sin manejador, el padre recibe `TC_EXCEPTION` y 159 (0x9F).

## 4. Corrección de INT 3 en os2sel4

Antes, os2sel4 informaba la dirección de la propia instrucción y, al
continuar, la ejecutaba otra vez (`os2sel4/diag-com1.log`). La causa es que
una salida de VT-x por INT 3 deja el EIP en la instrucción.

`salida_clasificar` (`monitor/salidas.c`) da ahora el avance para las
excepciones de software, que son INT3 e INTO, y el monitor lo aplica antes de
informar la falla. INT3 es [OBS]. INTO es [INF]: es el mismo tipo de evento
del procesador y ninguna variante lo ejecuta. `test_monitor.c` comprueba
además que una excepción de hardware no avanza.

## 5. Temporizador

La línea `time: irq temprana descartada us=<n>` no apareció en ninguna de las
corridas de `h7b` de hoy. En todas apareció `time: irq pin=2 observada`. La
causa del fallo intermitente sigue siendo una hipótesis abierta.

## 6. Desconocido

- Si ArcaOS llama al manejador antes de terminar en `DESENR_AUSENTE`.
- Por qué el aviso asíncrono del hilo 2 llega con `EH_NESTED_CALL`.
- Qué pasa con un `DosExit` o una falla dentro del aviso de una salida normal.

## 7. Evidencia (`os2sel4/`)

`h7b-*` es la corrida en verde sobre `da95bc6` más los cambios de este
commit (`h7b-commit.txt`). `diag-*` es la corrida de diagnóstico con la
compilación anterior, que terminó con una falla esperada: el conteo de fines
de COM2 todavía no incluía las variantes nuevas.

**Después de tu respuesta:** implemento lo aprobado, comparo `PADRE` completa,
`DOSEXIT`, `DOSEXIT_HILO`, `RETORNO` y `DESENR_AUSENTE`, y cierro R3 con
`scripts/ci.sh --run`.
