# H7b R5: cierre de H7b

**Informo el cierre de H7b, aprobado en la revisión; no hay nada que decidir.**

**Resumen.**
- `scripts/ci.sh --run` terminó en verde en el primer intento, sobre el commit limpio `1963605`, con la VM de ArcaOS en pausa.
- Los nueve criterios de aceptación están cumplidos, tres de ellos con salvedades (sección 1).
- Quedan 18 pendientes listados (sección 4), tres de ellos deuda de las pruebas, y las incidencias I-1 e I-2 abiertas, fuera de H7b.

## 1. Criterios de aceptación

| Criterio | Estado |
| --- | --- |
| 1. Marcas con fuente o corrida | Cumplido |
| 2. Comparación dual con el mismo binario | Cumplido con salvedades |
| 3. Expectativas desde constantes | Cumplido con salvedad |
| 4. Pruebas negativas | Cumplido con salvedades |
| 5. `DosExit` sin cambios hasta R3; S13 en cada ronda | Cumplido |
| 6. `RESULTCODES` de la primera causa y reentrada | Cumplido |
| 7. Probado y generalizado de 378 y 418, separados | Cumplido |
| 8. 378 y 418 sin retornos incondicionales | Cumplido |
| 9. Cada ronda con `ci.sh --run` en verde y evidencia | Cumplido |

1. Las marcas están en los comentarios de `guest/doscalls/xcpt.c`,
   `guest/doscalls/senales.c`, `monitor/salidas.c`,
   `servers/os2/arch/x86_64/excepcion.c`, la IDL y el mapa.
2. Coinciden 30 variantes de `EXCEPCIONES`, 3 de `SENALES` y `VIOKBDP`
   (`os2sel4/h7b-comparacion.txt`). Salvedades:
   - `LISTA` no corre en os2sel4, que no exporta `DosExitList`;
   - `DOSEXIT_HILO` excluye las llamadas asíncronas a los demás hilos (D-106);
   - `DESENR_AUSENTE` no escribe ninguna línea en ninguno de los dos sistemas.
     Se comprueban sus `RESULTCODES` en os2sel4 frente al código 0026 de ArcaOS;
   - no se comparan `pnulo.dir`, `puntero.dir`, los `info1` crudos ni las
     distancias de `PILA` (`reglas.txt` de cada sonda).
3. `scripts/h7b_comprobar.py` usa constantes con nombre, con los valores de
   `bsexcpt.h`, `bsedos.h`, `bseerr.h` y la IDL. Salvedad: están copiadas en el
   script, no se leen de esos archivos, así que un cambio en la IDL no las
   actualiza.
4. En la imagen `h7b` fallan como se espera un marco no escribible
   (`MARCO_MEMORIA`, `PILA16_*`), un contexto con selector inválido
   (`RECHAZO_*`), `fs:[0]` corrupto (`FS0_CORRUPTO`) y un registro fuera de la
   pila (`REG_FUERA`). Salvedades:
   - la respuesta malformada se prueba en el host, en la función que la valida
     (`marco_respuestas`), no con un servidor que responda mal;
   - la ausencia de ciclos de IPC se comprobó leyendo `os2proc_exception`: la
     rama de entrega no hace ninguna llamada saliente. No hay una prueba
     automática;
   - el error de seL4 durante el informe de una falla no tiene prueba.
5. La ruta normal de `DosExit` cambió en R3 (`6ef79df`), después del punto de
   detención. `test-s13` pasó en cada ronda sin cambiar sus expectativas.
6. `NOCONT_HIJO`, `REENTRADA2`, `REENTRADA_HILO`, `SIN_BUCLE`, `REENT_*`,
   `SALIDA_REENT` y `SALIDA_FALLA`. La reentrada en una salida normal es
   [PROV].
7. y 8. `idl/os2/os2proc.toml`, `api/doscalls.toml` y la tabla de `SENALES`.
9. Sección 3.

## 2. Corrida de cierre

- **Commit:** `1963605`, sin cambios locales antes ni después
  (`os2sel4/ci-commit.txt`).
- **Resultado:** todos los pasos en verde, incluidos `run-A` y `run-B`
  (`os2sel4/ci-resumen.txt`). `test-s13`: seis programas y 147 líneas en COM1.
- **Binarios de las sondas:** `EXCEPCIONES.EXE` `9318775d…`, `SENALES.EXE`
  `7c28d36b…`, `SENALESP.EXE` `5721c98a…` y `VIOKBDP.EXE` `269a946e…`, los
  mismos que corrieron en ArcaOS. Los SHA-256 completos de todos los binarios
  están en `os2sel4/sha256-binarios.txt`.
- **Métricas frente a H7** (`metricas-frente-a-H7.txt`): la cobertura del host
  es de 85,0 % de líneas, igual que en H7, y de 74,8 % de ramas (74,7 % en H7).
  Los hallazgos de estilo pasan de 329 a 331, sin umbral. Los archivos de
  `monitor` que se prueban en el host bajan de 100,0 % a 98,8 % de líneas, con
  126 líneas más. El código de `guest/doscalls/` no tiene cobertura del host: lo
  prueban las imágenes. No se volvió a medir la mutación.

## 3. Intentos de `scripts/ci.sh --run` de toda la spec

| Ronda | Intentos fallidos | Causa registrada | Registros en `docs/investigacion/h7b/` |
| --- | --- | --- | --- |
| R0 | Ninguno registrado | — | `2026-12-01/` |
| R1 | 1 | I-1, temporizador (`test-h7`) | `2026-12-01-r1/` |
| R2 | 3 | COM2 de S13 (inferida), error de compilación e I-1 (`test-s11n`) | `2026-12-02-r2/` |
| R3 | Ninguno; un lanzamiento detenido a mano | — | `2026-12-03-r3-cierre/` |
| Revisión de ES | Ninguno | — | `2026-12-03-es/` |
| R4 | 2 | I-2, consola (`test-h6s`) | `2026-12-03-r4/` |
| R5 | Ninguno | — | `2026-12-03-r5/` |

Además, una corrida de `test-h7b` falló en R3 por un defecto de la primera
versión del aviso, corregido en la misma ronda (`2026-12-03-r3-cierre/`).

## 4. Pendientes, fuera de H7b

**Variantes de sondas, para cuando su binario cambie por otra razón:**

1. `HIJO_DESENR_AUSENTE` (`EXCEPCIONES`): `RESULTCODES` y llamadas al manejador
   en un desenrollado hacia un registro ausente.
2. `SALIDA_ESCALA` (`EXCEPCIONES`): `DosExit(EXIT_PROCESS)` dentro del aviso de
   un `EXIT_THREAD`.
3. `PNULO1_CONTADOR` (`SENALES`): si el contador sube aunque falle la escritura
   de `pulTimes`.

**Implementación:**

4. La continuación con selectores de la LDT y en código de 16 bits, pendiente
   obligatorio de R2; la forma prevista es `descriptor_ldt`.
5. La entrega a un manejador del `#SS` de un marco de 16 bits de una API.
6. La traducción de #MF a `XCPT_FLOAT_*`, y las causas sin número (#XM y #AC).
7. La parte de punto flotante del `CONTEXTRECORD`, que no se carga.
8. La entrega asíncrona: `XCPT_ASYNC_PROCESS_TERMINATE` a los demás hilos y
   `XCPT_SIGNAL` (D-106).
9. `DosSendSignalException` (379).
10. Las páginas de guarda y el crecimiento de la pila.
11. `DosExitList` (296) y la comparación de `LISTA`.

**Sin observar o sin explicar en ArcaOS:**

12. `ExceptionAddress` de un puntero inválido de API: desviación registrada en
    `docs/fuentes.md`, con evidencia solo en `PNULO1` y `VIOKBDP`. En `VIOKBDP`
    no se sabe a qué módulo pertenece la dirección de ArcaOS.
13. Los comportamientos [PROV] de la spec: registro inaccesible o fuera de la
    pila, contexto con selector inválido, marco no escribible y reentrada en una
    salida normal.
14. Los comportamientos [INF]: los 16 bits bajos de `codeResult`, el EIP de
    INTO, `fs:[0]` en `TERMINSTANCE` y las generalizaciones de 378 y 418.
15. Lo marcado [DESC] en la spec: `pDespachador`, la causa de `DESORDEN`,
    `EH_STACK_INVALID`, el `EH_NESTED_CALL` del aviso asíncrono, 418 con una
    señal pendiente y el selector 0x5C de `VIOKBDP`.

**Deuda explícita de las pruebas (salvedades de los criterios 3 y 4):**

16. **Constantes copiadas en `scripts/h7b_comprobar.py`.** Los valores de
    `bsexcpt.h`, `bsedos.h`, `bseerr.h` y la IDL están escritos en el script, y
    un cambio en la IDL no los actualiza. Propuesta: que `stubgen` genere un
    módulo de constantes para los comprobadores.
17. **Ausencia de ciclos de IPC en `os2proc_exception`,** sin prueba automática.
    Se verificó por revisión manual el 3 de diciembre de 2026 sobre `1963605`:
    la rama de entrega no hace ninguna llamada saliente, y la de terminación usa
    la ruta de fin vigente. Ninguna de las dos puede llamar al monitor, que no es
    un servidor y no está en la lista `calls` de ningún `servers.toml` revisado
    (`idl/` y `test/h7b/`). La revisión vale para ese commit.
18. **Error de seL4 durante el informe de una falla** (D-92; sección 7 de la
    spec: se registra y el hilo no vuelve, sin un segundo informe). No tiene
    prueba. Queda pendiente de inyección de fallas en una compilación de prueba
    del monitor.

## 5. Incidencias, las dos abiertas (`docs/incidencias.md`)

- **I-1, temporizador:** `time: irq temprana descartada us=<n>` **no apareció**
  en la corrida de cierre.
- **I-2, consola:** la espera del transmisor **no se agotó**, así que no hay una
  medida en µs.

La carga del Mac en el último minuto estuvo entre 4,2 y 21,4 durante la corrida
(`os2sel4/ci-carga.txt`). Que haya terminado en verde no cierra ninguna de las
dos ni les atribuye una causa.
