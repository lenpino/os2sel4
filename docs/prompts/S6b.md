# Prompt de arranque para Claude Code: Spec S6b

Copie este texto en Claude Code, abierto en la raíz de `~/os2sel4`.

---

Implementa la Spec S6b de este repositorio (hito 4: `hello.exe` imprime y
termina en B).

Lee primero, en este orden: `CLAUDE.md`, `docs/specs/S6b.md`,
`docs/specs/S8.md` (en especial «Secuencias de la personalidad» y las
decisiones de implementación de `s4test`), `docs/specs/S6a.md`,
`docs/contratos/ejecucion-os2.md` y `docs/decisiones.md` (D-37, D-38, D-40,
D-41, D-46, D-70, D-80, D-121, D-133 y D-143 a D-157).

Trabaja por requisitos, con un commit por requisito y su ID en el mensaje:

1. R0 (regla de portabilidad). Muéstrame la lista de excepciones que produce
   la primera ejecución antes de fijarla; si aparece un archivo fuera de los
   que nombra la spec, detente y pregúntame.
2. R1 (`stubgen` e IDL) con `scripts/test-host.sh`.
3. R2 (`lib/os2mem/`, límite global).
4. R3 (registro y carga). Muéstrame la prueba de invariancia de fixups
   fallando y pasando antes de seguir.
5. R4 (bloque de arranque, TIB y secuencias).
6. R5 (DOSCALLS y NLS reales, invitados de prueba). Muéstrame la salida de
   `lxdump` de DOSCALLS.DLL y NLS.DLL con sus indicadores de módulo y de
   objeto.
7. R6 (servidor OS/2) y R8: `test-s6b.sh B`, primero solo con los casos 1 a
   3, luego con 4 a 6.
8. R7 (`s4test` sobre `lib/os2exec/`) con `test-s4.sh B`.
9. R9 (regresión completa y documentación).

Reglas:
- Si `hello.exe` o el runtime de Open Watcom necesitan algo fuera de D-37,
  D-40 y de las 11 APIs de D-47 (por ejemplo, `DosGetInfoBlocks` o campos del
  PIB), detente y pregúntame. No agregues APIs, campos ni valores sin
  decisión.
- Todo valor de compatibilidad sale de `docs/fuentes.md` o está marcado
  como provisional en la spec. No inventes valores; si falta uno, pregunta.
- El bloque de arranque es memoria no confiable: el servidor nunca deduce
  estado leyéndolo; `start_fail` se valida con la copia del servidor.
- No escribas marshalling a mano (D-32). Los archivos nuevos de
  `servers/os2/` y `lib/os2exec/` no incluyen cabeceras de x86, VMX ni EPT.
- Los comentarios del código van en inglés; `docs/` y los README, en español
  neutro.
- Al terminar cada paso, muéstrame la salida que demuestra el criterio de
  aceptación correspondiente.
