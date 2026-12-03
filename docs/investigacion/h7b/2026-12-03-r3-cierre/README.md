# H7b R3: cierre

**Necesito que revises el cierre de R3. No hay decisiones pendientes para
cerrarla, y no empecé R4.**

**Resumen.**
- `scripts/ci.sh --run` terminó en verde en el primer intento completo, con la VM de ArcaOS en pausa antes y después.
- Las 30 variantes de `EXCEPCIONES` que corre la imagen `h7b` coinciden con ArcaOS, con el mismo binario. `test-s13` pasa sin cambiar sus expectativas.
- La línea `time: irq temprana descartada us=<n>` no apareció.

Spec H7b, fila R3 y «Decisiones de implementación de R3». Punto de detención:
`docs/investigacion/h7b/2026-12-03-r3/README.md`.

## 1. Qué se implementó

| Pieza | Dónde | Marca |
| --- | --- | --- |
| Aviso y desenrollado en toda salida del hilo que sale | `guest/doscalls/xcpt.c` (`xcpt_salida_c`), `xcptasm.asm` (`dos_exit_envoltorio`) | [OBS], siete casos |
| Retorno de la entrada del EXE y de la función de un hilo, por el envoltorio | `guest/doscalls/trampolin.asm` | [OBS] |
| Reentrada en una salida normal: acción y código de la primera causa, con la cota de dos avisos y dos desenrollados | `xcpt.c` (`fin`, `xcpt_dosexit_reentrada`) | [PROV] |
| Estado limpio al empezar cada hilo, porque los TID se reutilizan | `xcpt.c` (`xcpt_inicio_hilo`) | [PROPIA] |
| `fs:[0]` en `END_OF_CHAIN` al reiniciar el hilo 1 | `trampolin.asm` (`DOS_TERM_ENTRY`) | [OBS] para `DosExitList`, [INF] para `TERMINSTANCE` |
| `DosUnwindException` hacia un registro ausente termina el proceso con 0x26 | `xcpt.c` (`xcpt_unwind_c`) | El fin es [OBS]; `TC_EXCEPTION`, [INF]; no llamar al manejador, [PROV] |
| EIP de INT 3 y de INTO (`488e91d`) | `monitor/salidas.c` | INT 3, [OBS]; INTO, [INF] |

La IDL, la lógica de `os2` y las tres fases de S13 no cambiaron. Con la
cadena vacía, `DosExit` salta al stub como antes.

**Registros:** D-303 (2) y (5), D-106 con la desviación, D-250 (1), la spec
H7b, `reglas.txt` y los README. `HIJO_DESENR_AUSENTE` queda como pendiente
en la spec.

## 2. Comparación con ArcaOS

`EXCEPCIONES.EXE` tiene el SHA-256
`9318775d0bf3514acce8c7ea221dc5eed43f5adef582c1fab008d39e8a3fa6d6` en
ArcaOS y en os2sel4.

| Variante | Líneas iguales | Observación |
| --- | --- | --- |
| Las 23 de R2 | Las mismas cantidades que en R2 | Sin cambios |
| `DIRECTO` | 1 | `TC_EXCEPTION`, 5 |
| `PADRE` | 137 | Completa, con `HIJO_DOSEXIT` |
| `INT3` | 11 | — |
| `DOSEXIT` | 22 | — |
| `DOSEXIT_HILO` | 210 | Excluidas 74 líneas de los avisos asíncronos |
| `RETORNO` | 27 | — |
| `DESENR_AUSENTE` | 0 | Ver abajo |

- **`DESENR_AUSENTE` no tiene líneas que comparar.** En los dos sistemas el
  proceso termina antes de escribir. Lo que se comprueba son los
  `RESULTCODES` en os2sel4 (4 y 0x26), frente al código 0026 que mostró
  ArcaOS.
- **`DOSEXIT_HILO`:** `reglas.txt` excluye solo los tres casos aprobados y
  solo en esa variante. `h7b_comprobar.py` verifica que os2sel4 no escribe
  ninguna de esas llamadas.
- **`LISTA`** no corre en os2sel4: es solo evidencia de ArcaOS.

## 3. Pruebas propias

- **`fs:[0]` al reiniciar el hilo 1:** `XCTERMD.DLL` lo lee en su rutina
  `TERMINSTANCE` después de un `DosExit`, de una falla sin resolver y de un
  `DosExit` de otro hilo. En los tres casos hay un manejador registrado en el
  hilo 1, y la rutina ve el fin de la cadena y el TID 1.
- **Reutilización de un TID:** `SALIDA_RANURA` comprueba que un hilo nuevo en
  la misma ranura recibe un primer aviso, no un segundo.
- **Reentrada en una salida normal:** `SALIDA_REENT` y `SALIDA_FALLA`
  terminan con `TC_EXIT` y el código original.
- **Control de las pruebas:** sin las dos llamadas a `xcpt_inicio_hilo`,
  fallan la de `fs:[0]` y `SALIDA_RANURA`
  (`os2sel4/mutacion-comparacion.txt`).
- **S13:** seis programas con sus rutinas de terminación y 147 líneas en COM1,
  igual que en R2. No se modificaron `test/s13/`, `scripts/test-s13.sh` ni
  `scripts/s13_comprobar.py`.

## 4. Corridas fallidas e interrumpidas

- **`test-h7b`, 08:29:01: falló.** `SEL_LIMITE` y `SEL_SOLOLECTURA`
  terminaron con `TC_EXCEPTION` y 5 en lugar de `TC_EXIT` y 99. La causa era
  un defecto de la primera versión del aviso. La captura del contexto escribía
  con `REP STOSD`, que usa ES, y esos manejadores corren con el ES de la falla.
  Ahora escribe por SS. Las líneas de las sondas eran iguales a las de ArcaOS:
  el defecto solo se vio en los `RESULTCODES`
  (`os2sel4/fallida-es-*`).
- **`ci.sh --run`, primer lanzamiento: lo detuve** a los pocos segundos, en
  `test-host`, para corregir una cita en `api/doscalls.toml`. No llegó a
  ningún resultado.
- **`ci.sh --run`, primer intento completo: verde.** Duró de las 08:32 a las
  08:58 (`os2sel4/ci-resumen.txt`).

## 5. Temporizador

La línea `time: irq temprana descartada us=<n>` **no apareció** en ningún
registro de `ci.sh --run` ni en las corridas de `h7b` de hoy. Las líneas de
la sonda en esos registros son todas `time: irq pin=2 observada`. La causa
del fallo intermitente sigue siendo una hipótesis abierta: una corrida en
verde no la descarta.

## 6. Inferido, provisional y desconocido

- **[INF]:** `TERMINSTANCE` después de `DosExitList`; `fs:[0]` vacío en
  `TERMINSTANCE`; `TC_EXCEPTION` en `DESENR_AUSENTE`; el EIP de INTO.
- **[PROV]:** la reentrada en una salida normal. Con `EXIT_THREAD` como
  primera causa, un `DosExit(EXIT_PROCESS)` dentro del aviso termina solo ese
  hilo, porque se conserva la primera acción. También es provisional no llamar
  al manejador en `DESENR_AUSENTE`.
- **[DESC]:** por qué el aviso asíncrono al hilo 2 llega con
  `EH_NESTED_CALL`; si el manejador recibe alguna llamada en
  `DESENR_AUSENTE`.

## 7. Evidencia (`os2sel4/`)

| Archivo | Contenido |
| --- | --- |
| `ci-resumen.txt` | Resumen de `ci.sh --run` |
| `h7b-*` | `test-h7b` dentro de esa corrida: COM1, COM2, comparación, SHA-256 de los binarios y árbol |
| `s13-*` | COM1 y COM2 de `test-s13` en esa corrida |
| `fallida-es-*` | Corrida fallida de la sección 4 |
| `mutacion-*` | Control de las pruebas de la sección 3 |

El árbol corrido es `488e91d` más los cambios que lista `h7b-commit.txt`.
El `git diff` y los dos archivos nuevos tenían el mismo SHA-256 antes y
después de la corrida. El commit del código contiene ese árbol, sin más
cambios.
