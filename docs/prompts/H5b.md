# Prompt de arranque para Claude Code: H5b (aceptación del hito 5)

Copie este texto en Claude Code, abierto en la raíz de `~/os2sel4`.
Requiere la corrección de bugs cerrada (`e085c1c`) y la spec de H5b
aprobada (`ce17d3f`). Orden vigente (D-230): S12 → corrección de bugs → H5b.

---

Implementa H5b según `docs/specs/H5.md`, sección «H5b: aceptación».

Lee primero, en este orden: `CLAUDE.md`, `docs/specs/H5.md` (H5a completa,
«Decisiones de implementación aceptadas» y «Resultado» de H5a, y H5b),
`docs/decisiones.md` (D-23, D-147, D-223, D-226 a D-228, D-236, D-245 con
su precisión, D-250, D-253, D-255, D-257 y D-258), `docs/specs/S12.md`
(«Modelo» y «Resultado»), `docs/specs/S13.md` (fase 3),
`scripts/h5-compare.py`, `scripts/test-s13.sh`, `scripts/s12_comprobar.py`
y `test/s12/servers.toml`.

Trabaja así, con un commit por requisito y «H5b R<n>» en el mensaje:

0. **R0. Línea base.** `scripts/ci.sh --run --limpio` sobre el último
   commit y copia de `out/ci/serial` en `out/baseline-H5b/`, con el commit
   en `commit.txt`. Si falla cualquier prueba, incluidas `test-s10w` y
   `test-s9` (fallas intermitentes conocidas), no reintentes en silencio:
   detente e informa el log.
1. **R1. Imagen y comprobadores.** `test/h5/` (solo B, tres `HITO5.EXE` en
   `startup`, `OS2_ESTADISTICAS` y `OS2_SEM_ESTADISTICAS`, límites de
   producción), `scripts/test-h5.sh`, `h5-compare.py --corridas N` y
   `scripts/h5_comprobar.py`, con pruebas del host y mutaciones. Ninguna
   expectativa escrita a mano que dependa de una constante: se deriva de
   `[limits]` de `idl/servers.toml`, y las cuentas de fugas se comparan
   entre la primera y la tercera corrida. Detente con COM1, COM2 y la
   salida de los dos comprobadores.
2. **R2. Cierre funcional.** `ci.sh --run --limpio`,
   `scripts/compare-baseline.py` contra `out/baseline-H5b` con 0
   diferencias en los archivos existentes, y `h5` igual en dos corridas. N1
   sin excepciones nuevas. Redacta «Decisiones de implementación aceptadas»
   y «Resultado» de H5b, incluido el criterio de C abierto (D-257), y
   detente con el informe.
3. **R3. N4 (D-258).** Propón dos o tres programas de terceros de consola,
   LX de 32 bits, con su origen y su licencia, y detente hasta que los
   apruebe. Después: volcado con `lxdump`, paquete para ArcaOS en la
   carpeta compartida (avísame y detente hasta recibir los resultados),
   imagen `n4` en B y `docs/revisiones/hito5-utilidad.md`. Ninguna
   importación fuera del mapa se implementa.

Reglas:
- H5b es una spec de aceptación. No cambies servidores, bibliotecas, la
  IDL, el mapa de `api/` ni las fuentes de `guest/hito5/`. Si una
  comprobación falla por un defecto de os2sel4, detente y propón opciones.
- Si el límite de 120 s de `test-h5.sh` no alcanza, informa la duración
  medida y detente.
- Si aparece una discrepancia con OS/2 PPC, detente y pregunta (D-186).
- `scripts/ci.sh` antes de cada commit. Commits con pathspec explícito. Hay
  otro agente de revisión en el mismo repositorio: si git informa un
  `.lock` que no dejaste tú, espera y reintenta; si persiste, avísame.
- Informes según «Redacción de informes y preguntas» de `CLAUDE.md`:
  separa lo verificado (con ruta de log o commit), lo inferido y lo que no
  sabes.
- Comentarios del código en inglés; `docs/` y README en español neutro.
