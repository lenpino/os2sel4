# H10SH 0.1

**Actualización del 30 de diciembre de 2026:** BUG-025 y BUG-026 están
corregidos en H10SH 0.2 (R1 de `docs/specs/H10SH.md`; D-355). Las pruebas
`bug_025_append_that_fails` y `bug_026_set_without_room` de `test/h10sh/`
fallan con 0.1 y pasan con 0.2. Falta la verificación en B y en ArcaOS (R3 y
R4). El resto de este documento describe 0.1; `test/review/h10sh.c` necesita
el código de esa versión (`git show d54e256:guest/h10sh/h10sh.c`).

Pasada del 28 de diciembre de 2026 sobre `a8f3eda64a045d8c7662d2f93f7a741f666d0da9`.
Los dos hallazgos están abiertos y se reprodujeron en host con la lógica C
del intérprete y sustitutos de DOSCALLS. El binario LX del contraste queda
fuera de la reproducción.

## BUG-025 · P2 · Una redirección de añadido fallida deja abierto el archivo

- **Ubicación.** [`open_out` y `apply`](../../../guest/h10sh/h10sh.c#L416),
  introducidos en `07136b0`.
- **Contrato local.** La redirección `>>` de D-337 (2) abre el archivo y mueve
  su posición al final antes de instalarlo como salida estándar. Si ese paso
  falla, el comando se rechaza y el archivo temporal de la redirección debe
  cerrarse.
- **Reproducción.** [`h10sh.c`](../../../test/review/h10sh.c) analiza
  `ECHO hola >> E:\SAL.TXT` y llama a `apply`. El control completa la
  redirección y restaura la salida. En el segundo caso, `DosOpen` entrega el
  handle 9 y `DosSetFilePtr` devuelve 25.
- **Observación.** `apply` devuelve −1 e imprime `cannot open ...: error 25`.
  El sustituto contó una apertura y cero cierres en la ruta de error.
  `open_out` propaga el error de posicionamiento y `apply` solo llama a
  `DosClose` si `open_out` devuelve éxito.
- **Impacto.** El proceso conserva el handle con el modo de compartición
  `DENYWRITE`. Si el fallo se repite, pueden acumularse handles y pueden
  quedar bloqueadas otras aperturas de escritura mientras viva H10SH.

## BUG-026 · P2 · Un SET rechazado elimina el valor anterior

- **Ubicación.** [`env_set`](../../../guest/h10sh/h10sh.c#L218), introducido
  en `07136b0`.
- **Contrato local.** `SET PATH=valor` cambia el valor que usa el intérprete
  para buscar programas y que reciben los hijos, según D-337 (3) y el criterio
  3 de H10. Un valor vacío solicita el borrado. Una asignación rechazada por
  falta de espacio debe conservar el valor previo.
- **Reproducción.** [`h10sh.c`](../../../test/review/h10sh.c) inicializa el
  bloque con `PATH=E:\` y una segunda variable que deja el bloque casi lleno.
  Verifica que un valor del mismo tamaño reemplaza `PATH` por `C:\`. Luego
  llama a `cmd_set` con `PATH=D:\;E:\`.
- **Observación.** `SET` informa el error 8 y `env_get("PATH")` devuelve
  nulo. `env_set` quita el valor almacenado antes de comprobar si cabe el
  reemplazo.
- **Impacto.** Un comando posterior puede dejar de encontrar ejecutables
  que antes estaban en `PATH`. El entorno que reciben los hijos también
  pierde la variable.

Los dos hallazgos afectan a H10 R1 y al intérprete reutilizado en H10e. H10
está cerrado. D-350 (1) conserva el binario usado en el contraste. Queda
pendiente decidir en qué versión de H10SH se corregirán. Los tres defectos
previos de I-15 se conservan como antecedentes independientes.
