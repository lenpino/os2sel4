# Prompt de arranque para Claude Code: enmienda E1 de ST

Copie este texto en Claude Code, abierto en la raíz de `~/os2sel4`.
Requiere ST cerrada (65df140).

---

Implementa la enmienda E1 de la Spec ST (granularidad histórica del tiempo
OS/2, D-215).

Lee primero: `CLAUDE.md`, `docs/specs/ST.md` (en especial «Enmienda E1» y
las decisiones de implementación de ST), `docs/decisiones.md` (D-190,
D-191, D-215) y el README de `test/s0/tiempo/`.

Trabaja por requisitos, con un commit por requisito y su ID en el mensaje:

1. E1-R0: sonda `TIEMPO` ampliada y `S0.CMD F`. Avísame cuando esté en la
   carpeta compartida para correrla en ArcaOS y espera: el período medio
   fija T antes de seguir.
2. E1-R1 (fuente única del intervalo y cuadrícula) y E1-R2 (`DosSleep` y
   `QSV_MS_COUNT`).
3. E1-R3 (cierre).

Reglas:
- `time`, `lib/clock` y la imagen `st` no cambian: la granularidad es
  política de la personalidad OS/2.
- La traducción de `DosSleep` sigue siendo declarativa en el mapa (D-32);
  si el mapa no puede expresarla, detente y propón la ampliación de
  `stubgen`.
- Ninguna máscara nueva; las diferencias de COM1 se resuelven con la línea
  base encadenada y las reglas de la sonda, como en ST R5.
- Ejecuta `scripts/ci.sh` antes de cada commit que cierre un requisito y
  `scripts/ci.sh --run` al cerrar.
- Comentarios del código en inglés; `docs/` y README en español neutro.
