# Prompt de arranque para Claude Code: Spec ST

Copie este texto en Claude Code, abierto en la raíz de `~/os2sel4`.
Requiere SP y S9 implementadas.

---

Implementa la Spec ST de este repositorio (servicio de tiempo del núcleo y
hora mapeada).

Lee primero, en este orden: `CLAUDE.md`, `docs/specs/ST.md`,
`docs/specs/S9.md` (respuesta diferida y `proclife`), `docs/specs/SP.md`
(interfaz de arquitectura), `docs/decisiones.md` (D-25, D-106, D-127 a
D-129 y D-186 a D-192) y la sección 8 del *seL4 Reference Manual* 16.0.0
(`l4/seL4-manual-latest.pdf` en el corpus).

Trabaja por requisitos, con un commit por requisito y su ID en el mensaje:

1. R0: primero la línea base `out/baseline-ST/` con `scripts/ci.sh --run`;
   después, la sonda `TIEMPO`. Avísame cuando esté en la carpeta compartida
   para correrla en ArcaOS.
2. R1 (página de hora y `lib/clock`) con sus pruebas del host.
3. R2 (servidor `time`). Muéstrame la línea de calibración de COM2 en A y
   en B y el pin del IOAPIC observado antes de seguir.
4. R3 (plazos) y R4 (cliente nativo e imagen ST).
5. R5 (fachada OS/2).
6. R6 (cierre).

Reglas:
- Ejecuta `scripts/ci.sh` antes de cada commit que cierre un requisito y
  `scripts/ci.sh --run` al cerrar la spec.
- Todo lo que dependa de x86 (TSC, PIT, IOAPIC, `rdtsc`) va en
  `arch/x86_64/`; la regla estática no admite excepciones nuevas.
- El ordinal y la firma de `DosSleep` necesitan su fila en
  `docs/fuentes.md` antes de entrar al mapa; si no la encuentras en el
  corpus, pregunta.
- No implementes temporizadores de la API ni hora civil.
- Si la respuesta diferida, `proclife` o `callers` de S9 no alcanzan para
  ST, detente y pregúntame.
- COM1 no cambia en ninguna prueba; en COM2 solo se aceptan las máscaras
  que anticipa la spec. Ante otra diferencia, detente y pregúntame.
- Comentarios del código en inglés; `docs/` y README en español neutro.
