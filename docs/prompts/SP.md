# Prompt de arranque para Claude Code: Spec SP

Copie este texto en Claude Code, abierto en la raíz de `~/os2sel4`.

---

Implementa la Spec SP de este repositorio (separación de arquitectura y
verificación de portabilidad). SP no cambia el comportamiento del sistema.

Lee primero, en este orden: `CLAUDE.md`, `docs/specs/SP.md`,
`docs/decisiones.md` (D-120, D-143 a D-146 y D-180 a D-185),
`scripts/check-portability.sh`, `scripts/portability-exceptions.txt` y los
README de `roottask/`, `lib/boot/`, `lib/uart/`, `servers/memory/` y
`servers/console/`.

Trabaja por requisitos, con un commit por requisito y su ID en el mensaje:

1. R0 (`scripts/ci.sh`). Antes de seguir, ejecuta `scripts/ci.sh --run` sobre
   el estado actual y guarda las salidas de COM1 y COM2 de cada prueba como
   línea base de la regresión (fuera del repositorio o en `out/`).
2. R1 (regla ampliada). Muéstrame las apariciones nuevas que detecta la
   primera ejecución antes de agregarlas a la lista; si aparece un archivo
   que la spec no anticipa, detente y pregúntame.
3. R2 (`lib/sel4arch/`), R3 (root task) y R4 (`lib/boot`).
4. R5 (`lib/uart` y consola).
5. R6 (memoria).
6. R7 (renombres).
7. R8 (cierre): lista vacía, `scripts/ci.sh --run` completo y comparación
   con la línea base.

Reglas:
- Desde R0, ejecuta `scripts/ci.sh` antes de cada commit que cierre un
  requisito.
- No cambies comportamiento, mensajes de COM1 o COM2, estados devueltos ni
  la IDL de producción. Si una separación lo exige, detente y pregúntame.
- No crees `arch/aarch64/` ni configuraciones de AArch64 (D-180).
- No toques `monitor/` ni `guest/`.
- Si la interfaz de `lib/sel4arch` o de un componente necesita una función
  que la spec no lista, propónla con su firma antes de agregarla.
- Los comentarios del código van en inglés; `docs/` y los README, en español
  neutro.
- Al terminar cada paso, muéstrame la salida que demuestra el criterio de
  aceptación correspondiente (`ci.sh`, la regla o la comparación con la
  línea base).
