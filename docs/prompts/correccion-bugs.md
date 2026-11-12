# Prompt de arranque para Claude Code: corrección de bugs antes de H5b

Copie este texto en Claude Code, abierto en la raíz de `~/os2sel4`.
Requiere S12 cerrada (`7a8e37c`). Orden vigente (D-230, precisión del 10 de
noviembre de 2026): S12 → corrección de bugs → H5b.

---

Corrige BUG-001, BUG-002 y BUG-003 de la revisión de bugs, antes de H5b
(D-230, precisión del 10 de noviembre de 2026). No hay spec nueva: el
contrato de cada corrección está en su ficha y en las decisiones que cita.

Lee primero, en este orden: `CLAUDE.md`, `docs/revision-bugs/README.md`, las
fichas `docs/revision-bugs/componentes/os2exec.md` (BUG-001), `objects.md`
(BUG-002) y `objclient.md` (BUG-003), `test/review/README.md`,
`docs/decisiones.md` (D-92, D-125, D-126, D-198, D-201, D-208, D-230 con su
precisión, D-251, D-252 y D-256), `docs/specs/S13.md` (fase 3 de la
terminación) y `docs/specs/S12.md` («Modelo» y D-256: `objects` ya llama a
`files` en `objref.add`, `objref.open`, `objref.drop` y `objref.drop_all`).

Trabaja así, con un commit por paso y «Corrección de bugs, BUG-00n» en el
mensaje:

0. Línea base y estado de los reproductores.
   - `scripts/ci.sh --run --limpio` sobre el último commit y copia de
     `out/ci/serial` en `out/baseline-bugs/`, con el commit en
     `commit.txt`.
   - Compila y corre los reproductores de `test/review/` (instrucciones en
     su README). Las fichas citan líneas del commit `560c8f7`; S12 cambió
     `servers/objects/objects.c`. Confirma que los cuatro casos siguen
     fallando por la causa de la ficha. Si alguno ya no falla o falla por
     otra causa, detente e infórmalo.
1. BUG-003 (P3). Sincroniza el incremento y la lectura de `consultas` en
   `lib/objclient/objclient.c`, sin mantener el cerrojo durante la llamada
   al servicio. Usa el mecanismo más simple que ya use el módulo.
2. BUG-002 (P2), cierre y salida.
   - `objects.close` libera la entrada solo después de que el dueño acepte
     la baja, como exige el encabezado de `objects.c`. Si `objref.drop`
     falla, la entrada se conserva y el cierre puede repetirse.
   - `proclife.exit` de `objects` conserva los dueños cuya baja falló y
     devuelve el estado que deja el proceso en `CLEANUP_PENDING` (D-198),
     para que `proc` lo reintente. Un reintento sin tabla no convierte en
     `OK` una limpieza pendiente.
   - Revisa además `objects.open` (D-256): una falla después de reservar el
     índice no deja reserva, referencia ni objeto en el dueño.
   - Si conservar la entrada cambia lo que ve el invitado (por ejemplo, el
     APIRET de `DosClose` cuando el dueño falla), detente y propón opciones
     antes de decidir.
3. BUG-001 (P2), terminación pendiente.
   - Antes de escribir código, determina qué dispara hoy en la personalidad
     el reintento de una terminación que `proc.terminate` deja en
     `CLEANUP_PENDING` (D-198). La personalidad libera su estado cuando
     `proc.terminate` responde; con un error, `os2exec_terminar` descarga el
     registro igual (`lib/os2exec/proceso.c`) y `servers/os2/os2.c` descarta
     su estado de terminación y sus fichas.
   - Si existe un disparador de reintento, corrige para conservar el
     registro local y el estado del llamador hasta que la destrucción se
     confirme.
   - Si no existe, detente y propón opciones (cada una en una o dos
     oraciones, con tu recomendación). Toca la fase 3 de S13 y D-198, así
     que es una decisión de diseño.
4. Cierre. `scripts/ci.sh --run --limpio`; `scripts/compare-baseline.py`
   contra `out/baseline-bugs/`, con cada diferencia explicada; los
   reproductores de `test/review/` terminan con código 0. Detente con el
   informe; el agente de revisión verifica el cierre en sus fichas.

Reglas:
- Cada corrección agrega su prueba de regresión a la suite normal (pruebas
  del host del componente). No modifiques `test/review/` ni
  `docs/revision-bugs/`: son del agente de revisión, y sus reproductores
  deben pasar sin cambios.
- Cambios mínimos. Si una corrección exige cambiar una decisión, la IDL o
  el comportamiento observable de una API, detente y pregunta.
- `scripts/ci.sh` antes de cada commit; N1 sin excepciones nuevas. Si un
  cambio toca un módulo de `mutar.sh` (por ejemplo `lib/os2term` o el cierre
  de hilos), corre `mutar.sh` y revisa la alerta 6 de D-249.
- Si aparece una discrepancia con OS/2 PPC, detente y pregunta (D-186).
- Commits con pathspec explícito. Hay otro agente que revisa bugs en el
  mismo repositorio: si git informa un `.lock` que no dejaste tú, espera y
  reintenta; si persiste, avísame.
- Comentarios del código en inglés; `docs/` y README en español neutro.
