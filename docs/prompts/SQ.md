# Prompt de arranque para Claude Code: Spec SQ

Copie este texto en Claude Code, abierto en la raíz de `~/os2sel4`.
Requiere S10 cerrada.

> **Borrador del 28 de octubre de 2026, completado el 2 de noviembre de
> 2026 al cerrar S10:** el commit de cierre de S10 es `138c975`, y los
> archivos de la secuencia de cierre de hilos salen de los commits de R8
> (`c804a16`) y R9 (`e4fce8d`).
>
> SQ se implementa una sola vez: instala el pipeline de calidad. Desde SM, el
> pipeline se aplica a todas las specs: N1 en cada commit, y N2 y la revisión
> independiente (N3) al cerrar cada spec. S10 aparece en este prompt solo
> porque es la última spec cerrada sin el pipeline: su cierre es la línea
> base de SQ y su diff es la primera revisión de prueba.

---

Implementa la Spec SQ de este repositorio (pipeline de calidad del código).

Lee primero, en este orden: `CLAUDE.md`, `docs/specs/SQ.md`,
`docs/decisiones.md` (capítulo 9, D-230 a D-236, y D-04, D-143 a D-146,
D-183, D-185, D-214), `docs/arquitectura.md`, `scripts/ci.sh`,
`scripts/check_portability.py` y `scripts/check_kal42.py` (los dos
comprobadores con trinquete que ya existen), `docs/prompts/revision-codigo.md`
y `docs/revisiones/esquema-hallazgos.json`.

SQ no cambia el comportamiento del sistema. Las únicas modificaciones de
código permitidas son correcciones de defectos que encuentren las
herramientas, cada una aprobada antes de aplicarse si cambia algo
observable (D-235).

Trabaja por requisitos, con un commit por requisito y su ID en el mensaje:

1. R0: primero la línea base `out/baseline-SQ/` con `scripts/ci.sh --run`
   sobre `138c975`, el commit de cierre de S10. Después ejecuta, sin
   hacerlas bloqueantes y sin cambiar código, las herramientas de N1:
   compilación con `-Wall -Wextra -Werror` (solo para contar), `gcc
   -fanalyzer`, `cppcheck` y las pruebas del host con ASan y UBSan. Deja el
   detalle en `out/calidad-r0/` y muéstrame el inventario: hallazgos por
   herramienta y por componente, con tu clasificación propuesta (defecto
   real, falso positivo, mejora). Si una herramienta supera los 100
   hallazgos, propón cómo acotarla antes de clasificar. Detente.
2. R1 (advertencias) y R2 (análisis estático). En R2 muéstrame la
   clasificación antes de corregir nada.
3. R3 (sanitizadores). Si una corrección cambia el comportamiento
   observable, detente.
4. R4 (reglas de arquitectura). Las reglas aprobadas están en la tabla
   «Reglas de arquitectura iniciales» de la spec (A1 a A7, A8.1 y A8.2) y en
   D-232. Para A8.1 y A8.2, propón cómo comprobarlas estáticamente antes de
   implementarlas.
5. R5 (métricas y cobertura).
6. R6 (mutación). Muéstrame la lista de mutantes sobrevivientes antes de
   agregar pruebas.
7. R7 (revisión independiente). Implementa `scripts/revisar.sh` según
   «Diseño de `scripts/revisar.sh`», más abajo. La primera aplicación es
   sobre el diff de S10, de `dda989d` a `138c975`. Además, una pasada de fondo única y sin diff sobre los archivos
   críticos completos, para cubrir el código anterior a S10, que nunca pasó
   por el revisor (modo `completo` de `revisar.sh`). Yo ejecuto Codex en el
   Mac; tú preparas el script y lo pruebas con el control negativo. Muéstrame los informes y la comparación de
   modelos. Detente.
8. R8 (cierre).

Reglas:
- Cada comprobador nuevo imprime una sola línea en `ci.sh` (por ejemplo,
  «cppcheck: ok, 0 nuevos, 42 excepciones»); el detalle va a
  `out/calidad/<comprobador>.txt`.
- Cada lista de excepciones tiene una justificación por entrada. Un hallazgo
  nuevo hace fallar `ci.sh`, y las listas solo pueden disminuir (D-230).
- Cada comprobador nuevo tiene un control negativo en las pruebas del host.
- Ejecuta `scripts/ci.sh --run` una vez por punto de detención o cierre; entre
  puntos basta `scripts/ci.sh`.
- El kernel, sel4runtime y Open Watcom quedan fuera de N1; el código generado
  por `stubgen` queda dentro (D-231).
- Fija en `toolchain.lock` la versión de `cppcheck` y, en R7, la de Codex
  CLI (0.164.0) y los modelos (`gpt-6-luna` para la pasada mecánica,
  `gpt-6.1-sol` para la de fondo; D-234).
- No modifiques `docs/prompts/revision-codigo.md` ni
  `docs/revisiones/esquema-hallazgos.json`: cambiarlos requiere decisión.
- Haz cada commit con pathspec explícito de los archivos que cambiaste.
- Redacta tus informes según la sección «Redacción de informes y preguntas»
  de `CLAUDE.md`.
- Comentarios del código en inglés; `docs/` y README en español neutro.

## Archivos críticos para la pasada de fondo

`servers/memory/`, `monitor/paginacion.c`, `lib/os2mem/` y
los archivos de la secuencia de cierre de hilos de S10 (R8 y R9):
`lib/os2exec/proceso.c`, `servers/os2/os2.c`, `roottask/tareas.c`,
`monitor/monitor.c` y `lib/srvloop/defer.c`. Esta lista va también a `docs/revisiones/README.md`, junto con la
lista rotativa de archivos para la lectura humana.

## Diseño de `scripts/revisar.sh` (R7; D-234)

Uso: `scripts/revisar.sh <spec> <commit-inicial> <commit-final> <pasada>
[modelo]`, con `<pasada>` = `mecanica`, `fondo` o `completo`. El modo
`completo` es la pasada de fondo sobre los archivos críticos completos, sin
diff (`<commit-inicial>` se ignora y `revision/diff.patch` no se crea); se usa
una vez en R7 para el código anterior a S10 y, después, solo con una
decisión. Corre en macOS, porque
Codex está en el Mac, no en el contenedor.

1. **Comprobaciones previas.** Falla si existe un `AGENTS.md` en el
   repositorio o en un directorio ancestro, o si hay cambios sin commit.
2. **Directorio aislado.** Crea un directorio temporal fuera de `$HOME`
   (`mktemp -d` bajo `/tmp`). Copia con `git archive <commit-final>` el
   árbol, sin `docs/sesiones/`, `out/` ni `docs/prompts/` (salvo el prompt
   del revisor). Agrega `revision/diff.patch` (`git diff
   <inicial>..<final>`), `revision/spec.md`, `revision/archivos.txt` (todo
   el diff en la pasada `mecanica`; los archivos críticos en `fondo`),
   `revision/pasada.txt` y `revision/esquema.json`.
3. **Ejecución.** Opciones verificadas en `codex exec --help` (0.164.0):

   ```
   codex exec -m <modelo> -s read-only -C <dir> --skip-git-repo-check \
     --ephemeral --ignore-user-config --ignore-rules --json \
     --output-schema <dir>/revision/esquema.json \
     -o <salida>/hallazgos.json - < docs/prompts/revision-codigo.md
   ```

   El modelo por defecto depende de la pasada: `gpt-6-luna` en `mecanica` y
   `gpt-6.1-sol` en `fondo`. Fija el esfuerzo de razonamiento en medio con
   `-c`; verifica el nombre de la clave antes de usarla.
4. **Verificación del aislamiento.** Guarda el registro JSONL en
   `out/revisiones/<spec>/<pasada>.jsonl`. Rechaza el informe si algún
   comando de Codex usó una ruta absoluta fuera del directorio aislado o
   salió de él con `..`.
5. **Validación.** Valida el JSON contra el esquema; si no cumple, reintenta
   una vez y después falla.
6. **Informe.** Genera o completa `docs/revisiones/<spec>.md`: una cabecera
   (modelo, versión de Codex, SHA-256 del prompt y del esquema, commits
   revisados, fecha y tokens usados) y una tabla por pasada, con una columna
   «Respuesta» vacía para el chat de diseño.
7. **Escalada.** Lista los archivos fuera de los críticos con hallazgos
   `inferido` de la pasada mecánica, para agregarlos a la pasada de fondo.
8. **Limpieza.** Borra el directorio temporal. No hace commit.

Control negativo de R7: en una rama temporal, siembra un defecto en un
archivo crítico (por ejemplo, una liberación omitida en una ruta de error) y
comprueba que la pasada de fondo lo informa. La rama no se integra.
