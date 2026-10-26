# Prompt de arranque para Claude Code: Spec SK

Copie este texto en Claude Code, abierto en la raíz de `~/os2sel4`.
Requiere ST cerrada con su enmienda E1.

---

Implementa la Spec SK de este repositorio (nomenclatura `kal42`).

Lee primero, en este orden: `CLAUDE.md`, `docs/specs/SK.md`,
`docs/decisiones.md` (D-98, D-143, D-181 a D-185 y D-214) y
`tools/stubgen/README.md`.

Trabaja por requisitos, con un commit por requisito y su ID en el mensaje:

1. R0: línea base `out/baseline-SK/` con `scripts/ci.sh --run` e
   inventario. Muéstrame el inventario y espera mi visto bueno antes de
   renombrar.
2. R1 (`stubgen`), R2 (identificadores escritos a mano), R3 (CMake) y R4
   (regla estática).
3. R5 (cierre).

Reglas:
- Es un renombre: no cambies comportamiento, formatos de salida ni
  mensajes de COM1 o COM2. La comparación con la línea base debe dar 0
  diferencias sin máscaras nuevas; ante cualquier diferencia, detente y
  pregúntame.
- No edites `docs/decisiones.md`: las decisiones conservan los nombres
  históricos.
- Si un identificador no encaja claramente en la capa `kal42`, en la
  personalidad o en el build, detente y pregunta.
- Ejecuta `scripts/ci.sh` antes de cada commit que cierre un requisito y
  `scripts/ci.sh --run` al cerrar la spec.
- Comentarios del código en inglés; `docs/` y README en español neutro.
