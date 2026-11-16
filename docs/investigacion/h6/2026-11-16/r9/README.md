# R9: N4 y cierre de la etapa 1 (Spec H6)

Fecha: 16 de noviembre de 2026. Código del cierre de R8 (`765cc08`).

## Archivos

- `n4-com2.txt` y `n4-com1.log`: la corrida de la imagen `n4` en B
  (`docs/revisiones/hito6-utilidad.md`).
- `compare-baseline.txt`: `compare-baseline.py out/baseline-H6 out/ci/serial`
  después de `scripts/ci.sh --run --limpio`.
- `metricas-previous-H5b.txt`: `scripts/metricas.sh --previous` contra las
  métricas del cierre de H5b.
- `mutacion.txt`: `scripts/mutar.sh`.

## `ci.sh --run --limpio`

En verde: pruebas del host, builds de A y B, análisis (0 nuevos en
`fanalyzer`, `cppcheck` y la regla de arquitectura), run-A y run-B,
incluidas `test-h6s` en A y B y `test-h6` en B. La VM de ArcaOS estaba en
pausa.

## `compare-baseline.py` contra `out/baseline-H6`

60 archivos de la línea base; 1 con diferencias: COM1 de `B-s6b`,
`S0 TIEMPO.paso suma=10354` y `media_c=3235` en lugar de 9920 y 3100. Las
imágenes nuevas del hito (`h6s` en A y B, `h6` en B) no están en la línea
base y no se comparan.

- **Verificado:** con el código actual, tres corridas más de
  `test-s6b.sh B` dieron 10 354 las tres. `vmrun list` no mostraba ninguna
  VM en marcha.
- **Verificado:** con el código del cierre de R6 (`fe8b933`), compilado en
  un clon aparte (`out/r6clon/`), tres corridas dieron 10 354, 10 354 y
  9920. Ese mismo código había dado 9920 tres veces el 15 de noviembre.
- **Inferido:** la diferencia no viene de R7, R8 ni R9: el código de R6 la
  reproduce. Tampoco depende solo de que haya otra VM abierta, como dice la
  nota de R6 en la spec: aparece sin ninguna.
- **No sé** qué la causa. 434 de diferencia son 14 pasos de 31 de los 320:
  algunos `DosSleep(1)` despiertan un tic tarde.

## Métricas contra el cierre de H5b

No había métricas guardadas del cierre de H5b (`15bf6c1`): las más
recientes eran de `42e46bb` (S12 R5). Se compiló `15bf6c1` en un clon y se
corrió `metricas.sh` (`out/calidad/metricas-cierre-H5b.json`). En ese clon
el paso `analisis` de `ci.sh` falló por excepciones de `cppcheck` que ya no
hacen falta con las herramientas actuales del contenedor; el build y las
pruebas del host pasaron.

| Medida | Cierre de H5b | Cierre de H6 |
| --- | --- | --- |
| Líneas | 53 700 | 59 762 |
| Cobertura de líneas | 87,4 % | 87,0 % |
| Cobertura de ramas | 77,7 % | 76,7 % |
| `lib/textses`: líneas y ramas cubiertas | — | 99,0 % y 97,7 % |
| `lib/uart` (recepción): líneas y ramas cubiertas | — | 100 % y 95,5 % |
| Hallazgos de estilo | 0 (no válido) | 209 |

- **Estilo:** el 0 de H5b no es comparable: en ese clon falló `cppcheck`.
  Contra el cierre de S13 (95), el aumento está sobre todo en el código
  generado (`out`, de 37 a 128, por el despacho de `TEXT32`), y suma 4 en
  `test/textses` y 1 en `lib/textses`. Las comprobaciones más frecuentes son
  `variableScope` (88) y `knownConditionTrueFalse` (59).
- **Cobertura total:** baja 0,4 puntos de líneas y 1 de ramas porque crece
  el código generado, que tiene 62,8 % de líneas cubiertas.

## Mutación

Puntuación total 83,4 % (762 muertos, 152 sobrevivientes, 66 inválidos).
`lib/textses`, módulo nuevo de N2: 88,8 % (71 muertos, 9 sobrevivientes),
sobre la alerta de D-249 (80 %). Los demás módulos tienen la misma
puntuación que en el cierre de S13, salvo `servers/memory` (79,8 % → 81,2 %)
y el cierre de hilos (87,5 % → 90,0 %); `lib/files` (83,8 %) no estaba en
S13.

## Corrección: la VM de VirtualBox

La VM de ArcaOS corre en VirtualBox, y `vmrun list` no la muestra. Con
ella en pausa (`VBoxManage showvminfo "ArcaOS 5.0.8" --machinereadable`:
`VMState="paused"`), tres corridas de `test-s6b.sh B` dieron
`S0 TIEMPO.paso suma=9920`, y `compare-baseline.py --only B-s6b` no encontró
diferencias en ninguna. La diferencia de la CI y de las corridas anteriores
de esta sección venía de esa VM en marcha. La inferencia de arriba, que no
depende de otra VM, queda corregida: sí depende.
