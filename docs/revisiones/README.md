# Revisión independiente (N3, D-234)

Cada spec se cierra con una revisión hecha por un modelo de otra familia
(Codex) sobre los cambios de la spec. El agente que implementa no la hace ni
la edita. Este directorio guarda los informes (`<spec>.md`), el esquema fijo de
los hallazgos (`esquema-hallazgos.json`), la lista de archivos críticos
(`criticos.txt`) y la lista rotativa de lectura humana (más abajo).

## Cómo se ejecuta

Desde macOS, donde está Codex, con el árbol sin cambios sin commit (los
informes de este directorio no cuentan):

```
scripts/revisar.sh <spec> <commit-inicial> <commit-final> mecanica
scripts/revisar.sh <spec> <commit-inicial> <commit-final> fondo [--agregar archivo]...
scripts/revisar.sh <spec> <commit-inicial> <commit-final> completo
scripts/revisar.sh --sembrar <spec> <commit-inicial> <commit-final> fondo
```

- `mecanica`: el modelo barato (`gpt-6-luna`) revisa el diff sin `docs/` ni
  `CLAUDE.md` (D-242), incluido `test/`: cada requisito con código y prueba,
  citas de decisiones, reglas de arquitectura y pruebas que no pueden fallar.
  El script divide el diff por archivos en fragmentos de unos 100 KB (un
  archivo mayor se reparte entre fragmentos consecutivos) y hace una llamada a
  Codex por fragmento, con el fragmento y `docs/arquitectura.md` dentro del
  prompt; así la cobertura no depende de lo que el modelo decida leer. El
  informe reúne los hallazgos de todas las llamadas (ids `F<n>-H<nn>`) e indica
  por fragmento sus archivos, bytes, tokens y duración. Si un fragmento no
  devuelve una respuesta válida tras el reintento, se rechaza el informe
  completo. Si deja hallazgos `inferido` en archivos fuera
  de los críticos, el script lista esos archivos; se agregan a la pasada de
  fondo con `--agregar`.
- `fondo`: el modelo fuerte (`gpt-6.1-sol`) revisa los archivos críticos que
  el diff toca, más los agregados.
- `completo`: la pasada de fondo sobre todos los archivos críticos, sin diff.
  Se usó una vez para el código anterior a S10 (`base.md`); volver a usarla
  requiere una decisión.
- `--sembrar`: control negativo. Planta en la copia aislada (nunca en el
  repositorio) una liberación omitida en una ruta de error de
  `servers/memory/mapeo.c` y comprueba que el informe la ubica en esa función.
  El informe va a `out/revisiones/<spec>/control-negativo.md`, no a este
  directorio.

`toolchain.lock` (sección `[codex]`) fija la versión mínima de Codex CLI
(D-241) y los modelos; el script acepta esa versión o una posterior y registra
la usada en el informe. El prompt
(`docs/prompts/revision-codigo.md`) y el esquema solo cambian por decisión;
cada informe registra el SHA-256 de ambos.

## Aislamiento

El sandbox `read-only` de Codex impide escribir, no leer. Por eso el script
(1) falla si hay un `AGENTS.md` en el repositorio o en un directorio
ancestro; (2) ejecuta Codex con `HOME` en el directorio aislado, `CODEX_HOME`
en el directorio de Codex del usuario y `SHELL=/bin/sh`, para que la shell y
`git` no lean los archivos de inicio ni la configuración del usuario, y
rechaza el informe si algún comando usa `zsh` o `bash` como shell de inicio de
sesión; (3) copia el commit con `git archive` a un directorio temporal bajo
`/tmp` que no incluye `docs/sesiones/`, `out/`, `CLAUDE.md` ni los demás
prompts; (4) guarda el registro de comandos en
`out/revisiones/<spec>/<pasada>.jsonl` y rechaza el informe si algún comando
nombra una ruta absoluta fuera de esa copia, sube con `..` o usa `~` o
`$HOME`; y (5) valida el JSON contra el esquema y reintenta una vez. Una ruta
absoluta solo cuenta si su primer componente existe en la raíz del sistema,
para no confundirla con expresiones regulares. Falla cerrada (D-241): si el registro no se puede interpretar o no trae
comandos reconocibles, el informe se rechaza con un error; no se emite uno con
el aislamiento sin verificar. La primera corrida con una versión nueva de la
CLI sirve de verificación del formato real del registro.

## Respuesta a los hallazgos

La columna «Respuesta» queda vacía. Cada hallazgo se responde en el chat de
diseño: se corrige, se acepta con justificación o se descarta con su razón. La
spec no se cierra con hallazgos sin responder. Los informes se versionan con
sus respuestas.

## Lectura humana rotativa

Además del revisor, el usuario lee dos o tres archivos críticos por spec. Se
toman de esta lista en orden, y al leerlos se anota la spec en la columna
«Leído en». Al terminar la lista se vuelve al principio.

| Orden | Archivo | Leído en |
| --- | --- | --- |
| 1 | `servers/memory/mapeo.c` |  |
| 2 | `monitor/monitor.c` |  |
| 3 | `lib/os2exec/proceso.c` |  |
| 4 | `servers/memory/presupuesto.c` |  |
| 5 | `lib/os2exec/registro.c` |  |
| 6 | `roottask/tareas.c` |  |
| 7 | `servers/os2/os2.c` |  |
| 8 | `lib/guestmem/guestmem.c` |  |
| 9 | `servers/memory/memory.c` |  |
| 10 | `lib/epoch/epoch.c` y `lib/srvloop/defer.c` |  |
