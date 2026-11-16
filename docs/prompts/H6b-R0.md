# Prompt de arranque para Claude Code: H6b, R0 (evidencia y alcance)

Copie este texto en Claude Code, abierto en la raíz de `~/os2sel4`.
Requiere la etapa 1 de H6 cerrada (`3466734`) y el esbozo de
`docs/specs/H6b.md`.

---

Ejecuta R0 de `docs/specs/H6b.md`. R0 reúne evidencia y propone alcance:
no escribe código de producción, no cambia la IDL, el mapa ni las imágenes,
y no corre sondas en ArcaOS.

Lee primero, en este orden: `CLAUDE.md` (en especial «Investigación de
OS/2», el bloque E7 y «Redacción de informes y preguntas»),
`docs/specs/H6b.md`, `docs/specs/H6.md` («Lo observado en R1», decisiones
de la spec, «Decisiones de implementación aceptadas» y «Resultado»),
`docs/decisiones.md` (D-02, D-03, D-04 y su enmienda, D-15, D-16, D-21,
D-32, D-69, D-76, D-102, D-131, D-143, D-261, D-262, D-267, D-269, D-271 y
D-272), `docs/revisiones/hito6-utilidad.md`, `test/s0/lib/thunk16.asm`,
`test/s0/gdt/README.md` y las filas de `docs/fuentes.md` de la transición a
16 bits.

Antes de investigar, pide el plan de E7 en macOS (`cd ~/os2corpus && python3
-m context_e7 plan … --mcp --json`). Si sale degradado (`mcp_version` nulo),
dilo y consulta `os2-library` directamente.

Trabaja los puntos 1 a 8 de R0 de la spec. Entrega en
`docs/investigacion/h6b/<fecha>/README.md`, con un commit «H6b R0» y
pathspec explícito:
1. Las decisiones que hacen falta, primero, con opciones y recomendación
   (al menos: modificación de D-69, llenado de la LDT, descriptores de
   código para `16:16_ALIAS`, generación de los shims USE16).
2. La evidencia de cada punto, con fuente y localizador.
3. El diseño de la sonda de descriptores (punto 3), solo el diseño.
4. Lo que no se sabe.

Reglas:
- Todo dato de formato, offset, tipo de descriptor o convención de llamada
  lleva fuente y localizador; si no la encuentras, márcalo «sin fuente» y
  no lo deduzcas. La especificación LX y la documentación de IBM son
  fuente; el runtime de Open Watcom y EMX son evidencia secundaria de
  comportamiento (D-04): se leen, nunca se copian.
- No leas ni desensambles código de OS/2 (`DOSCALLS.DLL`, `VIOCALLS.DLL`,
  `os2char2.dll`); leer tablas de exportación se pregunta antes (D-04,
  D-270).
- Si encuentras una discrepancia con una decisión vigente, detente y
  pregunta (D-186).
- Antes de cualquier prueba en B, pide al usuario que pause la VM de
  ArcaOS y compruébalo con `VBoxManage list runningvms`.

Detente con el informe según «Redacción de informes y preguntas».
