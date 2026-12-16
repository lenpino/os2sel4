# BUG-015 · H8 R5 · P2 · Abierto

- **Ubicación.** [`esperar_linea`](../../../scripts/test-h8i.sh#L77)
  y la [comprobación de salida](../../../scripts/test-h8i.sh#L112).
  Introducido en `f1fab46`. El mantenimiento `a215062` incorporó
  la fase automática a `run-B` con las mismas comprobaciones.
- **Contrato.** El guion debe detectar los marcadores de arranque y fin de
  ECO.EXE en COM2 aunque el log contenga más líneas.
- **Reproducción.** Desde Bash, ejecutar la misma tubería del guion sobre
  un log sintético con el marcador al comienzo y más texto detrás.

  ```bash
  python3 -c 'print("os2: exec ECO.EXE "); print("x" * 1048576)' > /tmp/h8i-revision.log
  bash -o pipefail -c 'tr -d "\r" < "$1" | grep -aqE "^os2: exec ECO\\.EXE "; printf "tubería=%s etapas=%s\n" "$?" "${PIPESTATUS[*]}"' bash /tmp/h8i-revision.log
  grep -aqE '^os2: exec ECO\.EXE ' /tmp/h8i-revision.log
  echo "$?"
  ```

- **Observación.** Las etapas salen con 141 y 0. `grep -q` encuentra
  la línea y cierra su entrada antes de que `tr` termine. Con `pipefail`,
  la tubería devuelve 141. La búsqueda directa en el mismo log devuelve 0.
- **Impacto.** El guion puede agotar el plazo de arranque pese a tener el
  marcador, o volver a enviar Esc tras una salida registrada. Se reprodujo
  la condición de la tubería en host. El efecto sobre una corrida completa
  se deduce por inspección.
- **Seguimiento.** Afecta a la validación de H8 R5 y del pendiente 16 de
  mantenimiento. La decisión sobre dónde corregirlo queda abierta.
