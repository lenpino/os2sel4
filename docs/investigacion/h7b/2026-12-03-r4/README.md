# H7b R4: 378 y 418

**Necesito que revises el cierre de R4 y sus tres decisiones de
implementación (sección 3). No empecé R5.**

**Resumen.**
- `DosSetSignalExceptionFocus` (378) y `DosAcknowledgeSignalException` (418) siguen la tabla de D-304. `SENALES`, `PNULO0` y `PNULO1` coinciden con ArcaOS, con los mismos binarios.
- `scripts/ci.sh --run` terminó en verde en el tercer intento, con `run-B` completo y S13 sin cambios en sus expectativas.
- Los dos intentos anteriores fallaron en la consola, en una imagen idéntica a la de antes de R4. Es la incidencia I-2, abierta y fuera de H7b.

Spec H7b, fila R4 y «Decisiones de implementación de R4»; D-301, D-304.

## 1. Qué se implementó

| Pieza | Dónde |
| --- | --- |
| Contador de foco por proceso y sus códigos | `lib/os2exec/proceso.c` (`os2exec_foco_senales`), `os2proc.signal_focus` |
| Validación del número de señal | `os2exec_confirmar_senal`, `os2proc.ack_signal` |
| 378, local | `guest/doscalls/senales.c`, sobre la operación privada `0xFFFA` |
| 418, remota | `api/doscalls.toml` |

| Comportamiento | Marca |
| --- | --- |
| 378 con 0, 1 y 2; 300, 1 y 650; el contador y cuándo se escribe | [OBS] |
| 378 con otro `flag`: 1 | [INF] |
| Máximo del contador, 65535 | [INF] |
| 418: 0 con 1, 3 y 4; 209 con 0, 2, 5 y 0xFFFFFFFF | [OBS] |
| 418 con otro valor: 209 | [INF] |
| El contador ya subió cuando falla la escritura de `pulTimes` | [PROV] |

No se implementa el 303, que es para aplicaciones PM. Desviación: ninguna
señal se produce ni se entrega (D-106).

## 2. Comparación con ArcaOS

Los binarios son los de `docs/investigacion/s0/2026-12-01b/binarios/`. Sus
SHA-256 empiezan con `7c28d36b` (`SENALES.EXE`) y `5721c98a` (`SENALESP.EXE`), y
están completos en `os2sel4/h7b-sha256.txt`.

| Variante | Líneas iguales | Observación |
| --- | --- | --- |
| `SENALES` | 49 | Incluye las 65536 llamadas hasta el 650 |
| `PNULO0` | 5 | 300 con `pulTimes` nulo, sin excepción |
| `PNULO1` | 4 | 0xC0000005, 2 y 0; excluido `pnulo.dir` |

- `PNULO0` termina con el contador en 1. Los procesos siguientes empiezan en 0,
  como comprueba `SENALES`.
- Las 30 variantes de `EXCEPCIONES` y `VIOKBDP` siguen iguales.

## 3. Decisiones de implementación, para tu revisión

1. **378 es local y su estado, remoto** [PROPIA]. ArcaOS valida el estado antes
   que el puntero, y el despacho generado hace lo contrario. La alternativa era
   extender `stubgen`; con esta no cambia.
2. **Contador y puntero no escribible** [PROV]. El contador sube antes de la
   falla. D-304 deja como desconocido qué hace ArcaOS.
3. **`ExceptionAddress` de esa falla no se compara.** En ArcaOS es la dirección
   de retorno de la llamada a 378 en `SENALESP.EXE`. En os2sel4 es la
   instrucción de DOSCALLS que escribe. `reglas.txt` la excluye solo en
   `PNULO1`, como `puntero.dir` en `VIOKBD`.

## 4. Pruebas

- **Host:** la tabla de D-304 y los límites del contador
  (`test/os2exec/test_os2exec.c`); el despacho de 418 y `0xFFFA`.
- **Inventarios:** los de exportaciones de DOSCALLS incluyen 378 y 418.
- **S13:** seis programas y 147 líneas en COM1. No se modificaron sus
  expectativas.
- `senales.o` no usa ES ni instrucciones de cadena, según `wdis`.

## 5. Intentos de `scripts/ci.sh --run`

| Intento | Resultado | Registro |
| --- | --- | --- |
| 1 (18:54 a 19:15) | `run-A` falló en `test-h6s`; `run-B` no corrió | `ci-intento1.txt` |
| 2 (19:15 a 19:37) | El mismo fallo; `run-B` no corrió | `ci-intento2.txt` |
| 3 (20:22 a 20:50) | Verde, con `run-A` y `run-B` completos | `ci-resumen.txt` |

Los tres corrieron con la VM de ArcaOS en pausa y con el mismo código de R4. El
tercero incluye además la medida en µs de la línea de error de la consola, que
va en su propio commit. La carga de cada intento está en los registros; la del
tercero, minuto a minuto, en `ci-intento3-carga.txt`.

## 6. Incidencias, las dos abiertas (`docs/incidencias.md`)

- **I-1, temporizador:** `time: irq temprana descartada us=<n>` no apareció en
  ninguno de los tres intentos.
- **I-2, consola:** la espera se agotó en los intentos 1 y 2, que todavía no
  medían el tiempo. En el tercero no se agotó, así que no hay ninguna medida en
  µs de un fallo real.

El tercer intento en verde no cierra ninguna. Tampoco demuestra que la carga
del Mac fuera la causa de I-2.

## 7. Evidencia (`os2sel4/`)

`h7b-*` y `s13-*` son del tercer intento, sobre `2694bfd` más los cambios que
lista `h7b-commit.txt`. `h6s-diagnostico.txt` compara la imagen de los intentos
fallidos con la de `2694bfd`.
