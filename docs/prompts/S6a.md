# Prompt de arranque para Claude Code: Spec S6a-1

Copie este texto en Claude Code, abierto en la raíz de `~/os2sel4`.

---

Implementa la parte S6a-1 de la Spec S6a de este repositorio. S6a-2
(EXEPACK:2) no se implementa todavía.

Lee primero, en este orden: `CLAUDE.md`, `docs/specs/S6a.md`,
`docs/decisiones.md` (en especial D-02, D-19, D-42, D-52 y D-67 a D-74) y la
fila «Formato LX para S6a» de `docs/fuentes.md`.

Trabaja por requisitos, con un commit por requisito y su ID en el mensaje:

1. R1 (interfaz y validación), con las pruebas 4 y 6.
2. R2 (páginas), con la prueba 3.
3. R5 (nuevo enlace de DOSCALLS y `test/lx/reloc/`) y la regresión de S2.
4. R3 (fixups), con las pruebas 1 y 2.
5. R4 (entradas y nombres).
6. R6 (`lxdump`, comparación con `wdump` y prueba 5 de mutación).
7. R7 (documentación).

Reglas:
- `lib/lx` es C autónomo: solo `<stdint.h>` y `<stddef.h>`, sin asignar
  memoria ni estado global.
- Todo valor de formato LX sale de la fila de `fuentes.md`; si necesitas uno
  que no está ahí, detente y pregúntame.
- Si `wlink` no puede conservar los fixups internos de una DLL, detente y
  pregúntame.
- Al terminar cada paso, muéstrame la salida que demuestra el criterio de
  aceptación correspondiente.
