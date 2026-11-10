# Afirmaciones documentales del diseño de S12 (E7)

Fecha: 10 de noviembre de 2026. Chat de diseño, antes de S12 R0 (D-254).

`claims-e7.json` contiene diez afirmaciones en el formato
`e7.verification-input.v1` de la ampliación de E7
(`~/os2corpus/context-e7/expansion/SPEC.md`). Cada una cita un fragmento de
`cp1.inf` recuperado con el MCP `os2-library`, con su `evidence_ref`, su
localizador y la generación del índice. Corresponden a la tabla «Evidencia
documental de partida» de `docs/specs/S12.md`, salvo `addendum.inf`
(`toc:35` y `toc:66`), que se consultó después y todavía no tiene afirmación.

Estado de la verificación:

- `python3 -m context_e7.research verify --file ... --mcp` no pudo arrancar
  el MCP en la VM del chat (`db_unavailable`). Sin `--mcp`, las diez
  afirmaciones validaron su estructura y quedaron en `NOT_RUN`.
- Cada cita se comparó a mano con el texto devuelto por el MCP directo. Eso
  no es una verificación del predicado por la herramienta ni una revisión
  semántica.
- La procedencia es `unknown` y la calidad del texto, `suspect`, como
  informa el corpus.

Para verificarlas en el Mac, desde `~/os2corpus`:

```sh
python3 -m context_e7.research verify --file ../os2sel4/docs/investigacion/s12/2026-11-10/claims-e7.json --mcp
```
