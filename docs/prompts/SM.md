# Prompt de arranque para Claude Code: Spec SM

Copie este texto en Claude Code, abierto en la raíz de `~/os2sel4`.
Requiere SK y S10 cerradas.

---

Implementa la Spec SM de este repositorio (semáforo mutex del hito 5).

Lee primero, en este orden: `CLAUDE.md`, `docs/specs/SM.md`,
`docs/decisiones.md` (sección «Semáforo mutex del hito 5», D-216 a D-219, y
D-92, D-113, D-124, D-198, D-200, D-201, D-207 a D-210, D-214, D-215),
`docs/specs/S10.md` (registro de hilos, `DosWaitThread`, `stop_thread`),
`docs/specs/ST.md` (`time`, «Enmienda E1» y la conversión
`monitor.tick_deadline`) y `docs/specs/S9.md` (respuesta diferida y
`callers`).

Trabaja por requisitos, con un commit por requisito y su ID en el mensaje:

1. R0: primero la línea base `out/baseline-SM/` con `scripts/ci.sh --run`;
   después, las filas de `docs/fuentes.md` y la sonda `SEMMTX` (grupo H).
   Avísame cuando esté en la carpeta compartida para correrla en ArcaOS.
2. R1 (`time.alarm`) y R2 (tabla, `Create`, `Close`, `Query`).
3. R3 a R5, después de revisar conmigo los resultados de `SEMMTX`.
4. R6 (cierre).

Reglas:
- Para investigar OS/2, utiliza el conector MCP `os2-library` y sigue la guía
  E7 del proyecto (`docs/guias/E7-revision-independiente.md`). Busca
  documentación y recupera los fragmentos originales antes de afirmar firmas,
  ordinales, tamaños, offsets o comportamientos; cita las fuentes y sus
  localizadores; distingue documentación, observaciones e incertidumbres. Si
  no tienes acceso al conector o falta evidencia, indícalo claramente; no
  inventes resultados ni des por aprobadas las conclusiones.
- `time.alarm` es de la capa `kal42` (D-214): stub `kal42_ipc_time_alarm`;
  `os2sem` es de la fachada OS/2 y conserva su nombre.
- El servidor OS/2 sigue siendo un bucle único (D-201): ninguna espera ni
  plazo bloquea el bucle; las esperas son respuestas diferidas y los plazos
  se atienden con la alarma.
- Una espera se resuelve exactamente una vez: sale de la cola y de los
  plazos antes de responder. La alarma se recalcula siempre después de
  procesar los vencimientos (D-218).
- Dueño y esperas se guardan por valor con TID y generación del registro
  del hilo; nunca punteros a registros de hilos (D-219).
- FIFO es solo el orden provisional (D-217); no lo documentes como garantía.
- El 50 de nombres y `DC_SEM_SHARED` es una desviación temporal de os2sel4;
  coméntalo así en `api/doscalls.toml`, no como semántica IBM (D-219).
- Ordinales, firmas, constantes y códigos nuevos necesitan su fila en
  `docs/fuentes.md` antes de entrar al mapa; si no los encuentras en el
  corpus, pregunta.
- No implementes `DosOpenMutexSem`, semáforos de evento ni *muxwait*,
  nombres, semáforos compartidos, `DosStartTimer`, `DosAsyncTimer` ni una vía
  rápida en DOSCALLS.
- Ejecuta `scripts/ci.sh` antes de cada commit que cierre un requisito y
  `scripts/ci.sh --run` al cerrar la spec.
- COM1 no cambia salvo lo que anticipa la spec; en COM2 solo se aceptan las
  máscaras que anticipa. Ante otra diferencia, detente y pregúntame.
- Si una discrepancia con OS/2 PPC aparece al implementar, detente y
  pregunta (D-186).
- Comentarios del código en inglés; `docs/` y README en español neutro.
