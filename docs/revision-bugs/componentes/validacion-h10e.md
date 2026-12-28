# Validación de H10e

Pasada del 28 de diciembre de 2026 sobre `a8f3eda64a045d8c7662d2f93f7a741f666d0da9`.

## BUG-027 · P3 · La demostración manual acepta una terminación distinta de EXIT

- **Ubicación.** [`scripts/test-h10.sh`](../../../scripts/test-h10.sh#L275),
  introducido en `8e6e34e`. El [resumen](../../../scripts/test-h10.sh#L240)
  ejecuta el verificador de COM2 y descarta su código de salida.
- **Contrato local.** En H10e e2, la demostración manual termina al ejecutar
  `EXIT` y pulsar Intro en la terminal. El resultado esperado es una salida
  normal de H10SH con código 0.
- **Reproducción.** [`h10_manual.py`](../../../test/review/h10_manual.py)
  ejecuta el bucle de decisión y el predicado final del script, con la
  función real `log_contiene` y registros COM2 sintéticos. El control usa
  `motivo=exit codigo=0`; los casos dirigidos usan `motivo=kill` y
  `motivo=exit codigo=7`.
- **Observación.** Los tres casos obtienen `estado=completa` y código 0.
  Basta el prefijo `os2: fin pid=1 `. El contraste de COM2 del resumen puede
  imprimir un fallo mientras la demostración queda marcada como completa.
- **Impacto.** La evidencia de cierre de una corrida manual puede contar
  como realizado el paso de `EXIT` aunque el intérprete haya terminado por
  otra causa. El caso observado corresponde al modo manual.

Afecta a las precisiones de H10e e2 sobre el fin de la demostración y a la
sección 9 de H10e. Se reprodujo la decisión en host, sin una nueva VM.

**Cierre, 28 de diciembre de 2026.** Corregido en `f37cd36`: el script exige
`motivo=exit codigo=0` para anotar `completa`. En otro caso avisa y pide
confirmar el estado `incompleta`. La reproducción devuelve 0, con el control y
los dos casos dirigidos en el resultado esperado. Las cuatro demostraciones
archivadas como completas tienen ese final en COM2. No se arrancó una nueva
VM ni se ejecutó `scripts/ci.sh`.
