# Incidencias abiertas de infraestructura y robustez

Fallos intermitentes que no pertenecen a una spec en curso. Una corrida en
verde no cierra ninguna. Cada aparición se agrega aquí con su registro, y su
corrección es una tarea aparte. Ninguna tiene una causa demostrada.

## I-1. Sonda de la IRQ del temporizador (`time`)

- **Síntoma:** `time: irq pin=2 sin interrupción en 100 ms` durante el arranque.
- **Apariciones:** primer intento de `ci.sh --run` de H7b R1 (`test-h7`, en B)
  y tercero de H7b R2 (`test-s11n`, en B). Las rutas de los registros están en
  `servers/time/README.md`.
- **Estado:** abierta. Hay una hipótesis sin verificar y una corrección acotada
  de la sonda (`8413ce3`). No ha vuelto a aparecer desde entonces.
- **Qué mirar:** si aparece `time: irq temprana descartada us=<n>`, y el valor.

## I-2. Espera del transmisor agotada (`console`)

- **Síntoma:** `consola: espera del transmisor agotada en text.write_cells`. La
  consola esperó LSR.THRE más de 10 ms (`ESPERA_TX_MAX_NS`) y la operación
  respondió `IO_ERROR`.
- **Apariciones:** los intentos 1 y 2 de `ci.sh --run` de H7b R4, el 3 de
  diciembre de 2026, en `test-h6s` (QEMU, configuración A), en los dos después
  de «H6S carga linea listo»
  (`docs/investigacion/h7b/2026-12-03-r4/os2sel4/ci-intento1.txt` y
  `ci-intento2.txt`, con la carga del Mac).
- **Verificado:**
  - el kernel y la root task de esa imagen eran idénticos a los de `2694bfd`,
    que había pasado `ci.sh --run`. H7b R4 no es la causa;
  - la misma imagen pasó 6 de 6 repeticiones después
    (`h6s-diagnostico.txt`, en la misma carpeta);
  - en una corrida normal de `test-h6s` en A, THRE está listo en la primera
    lectura: con el límite reducido a 0 en una copia temporal, la prueba pasó.
    Agotar 10 ms no es una variación del tiempo habitual;
  - pausar 0,5 s repetidas veces el puente que lee COM1
    (`scripts/h6s_puente.py`) no lo reprodujo, en un solo ensayo.
- **Appearance of 13 December 2026** (maintenance after H9b, first attempt of
  `ci.sh --run` on `3d6865f`): `test-h6s` in A, after «H6S med carga humano»,
  15 lines `consola: espera del transmisor agotada en text.write_cells` with
  `us=` from 10 000 to 10 010, then `H6S FALLA text.write_cells 0xd`. The Mac
  had a high load (processes of the system at 60 to 70 % of CPU, 467 % in
  total). The image does not link any code of that maintenance (ATA, FAT16
  and host scripts). Logs: `docs/investigacion/h9/2026-12-13-mant-h9b/
  ci-intento1.txt` and `ci-intento1-A-h6s.com2.log`.
- **Appearance of 15 December 2026** (maintenance after H9, first attempt of
  `ci.sh --run` on `ad211d2`): `test-h6s` in **B** (Fusion), in the load case
  «linea», the wait of the COM1 transmitter ran out while the load average of
  the Mac was 23.8. In the same run h6s passed in A; run alone in B it passed;
  the second `ci.sh --run` passed whole. First appearance in B. Logs:
  `docs/investigacion/mant-h9/ci-run-fallida.txt`, `ci-run-fallida-h6s-B.txt`
  and `h6s-B-sola.txt`. The load of the host coincides again; it is still not
  shown to be the cause.
- **Appearance of 16 December 2026** (M0 of D-342, second
  `scripts/ci.sh --run --limpio` on `ffd9d28`, seL4 16.0.0): `test-h6s` in
  **A**, in the load case «linea», right after «H6S carga linea listo»:
  5 lines `consola: espera del transmisor agotada en text.write_cells`
  with `us=` from 10 000 to 10 004, then `H6S FALLA text.write_cells 0xd`.
  run-B did not run. The load average of the Mac was 3.38 (1 minute) at the
  start of the run and 7.54, 12.93 and 11.90 (1, 5 and 15 minutes) at its
  end, while `ci.sh` built in the container; it was not measured at the
  moment of `test-h6s`. Logs (not versioned):
  `out/baseline-sel4-17-M0-intento2/` (`run-A.log`, `A-h6s-dir/`).
- **Appearance of 23 December 2026, second in B** (closing of d2 of H10d,
  attempt 1 of `scripts/ci.sh --run` on `0f136b1`): `test-h6s` in **B**
  (VMware Fusion), right after «H6S carga linea listo»: one line
  `consola: espera del transmisor agotada en text.write_cells us=10001`,
  then `H6S FALLA text.write_cells 0xd`; the rest of run-B did not run. The
  image is native and links no code of d2. `puente-tiempos.txt`: the
  `sendall` of «linea» (2001 bytes) took 10 µs, and the gaps between two
  reads of COM1 longer than 20 ms are 5 s later (105 145 µs at most), so
  there is no gap around that `sendall`. By the criterion of the diagnosis
  of the bridge, this failure goes against the hypothesis. [UNK] I do not
  know whether the bridge of B behaves as the one of A. Load average of the
  Mac after the run: 5.68, 6.90 and 7.98. Logs (not versioned):
  `out/ci-d2-intento1/` (`run-B.log`, `serial/B-h6s.*`).
- **Estado:** abierta, sin causa conocida. Los dos fallos coincidieron con una
  carga alta del Mac, pero eso no demuestra que la carga sea la causa.
- **Qué mirar:** desde el 3 de diciembre de 2026, la línea termina con
  `us=<n>`, los µs entre la primera y la última lectura del reloj de esa espera.
  El límite y el mecanismo no cambiaron; su revisión es una tarea posterior.
- **Hypothesis** (17 December 2026, maintenance after D-342; not shown):
  every appearance comes right after «H6S carga linea listo». At that point
  `scripts/h6s_puente.py` sends 2001 bytes with one blocking `sendall` and
  does not read COM1 meanwhile. If the socket buffer fills, the emulator
  cannot drain the transmit register, LSR.THRE stays 0 and the wait of the
  console runs out. Against it: the single trial of 3 December that paused
  the bridge 0.5 s did not reproduce it.
- **Diagnosis of the bridge** (17 December 2026): `scripts/h6s_puente.py`
  writes `puente-tiempos.txt` in the folder of the image, with the
  monotonic clock: start, end and bytes of every `sendall`, the gaps longer
  than 20 ms between two reads of COM1, and a summary. It does not change
  what is sent, when, nor how COM1 is read. `scripts/ci.sh` copies it to
  `out/ci/serial/<config>-<suite>.puente-tiempos.txt`, also when the test
  fails. A gap of more than 10 ms around the `sendall` of «linea» in a run
  that fails supports the hypothesis; a failure without such a gap rules it
  out.
- **Options** (decided by the user on 17 December 2026):
  - a bridge that keeps reading while it sends: decided if the hypothesis
    is confirmed;
  - raise `ESPERA_TX_MAX_NS`, or answer `OK` when the wait runs out: set
    aside for now, because they hide the symptom;
  - transmission driven by the interrupt, with a queue (D-271, 7): pending
    design; it needs a spec.

- **Appearances of 20 December 2026 (maintenance after H10b):** two of the
  seven runs of `scripts/ci.sh --run` of that day failed in `test-h6s` with
  the same message, once in A (first attempt of the baseline) and once in B
  (second attempt of the closing), with a load average of about 6 and a
  process outside the project at 98 % of a CPU. No cause attributed; the
  next attempts passed (`docs/investigacion/h10/2026-12-20-mant-h10b/`).
- **Appearance of 22 December 2026** (maintenance after H10c, first attempt of
  the baseline, `ci.sh --run --limpio` on `c4e4792`): `test-h6s` in A, the
  same message with `us=10000`, with a load average of about 12 to 13. The
  second attempt passed on the same builds. No cause attributed
  (`docs/investigacion/h10/2026-12-22-mant-h10c/evidencia/baseline-intento1-ci-resumen.txt`).

## I-3. `knowledge/query/context.py` con Python y git antiguos

- **Síntoma:** en la VM de Cowork (Python 3.10.12, git 2.34.1),
  `context.py` falla con `ModuleNotFoundError: No module named 'tomllib'`
  (`scripts/revisar.py` importa `tomllib`, de Python 3.11) y, con eso
  resuelto, con «referencia de publicación ilegible», porque
  `knowledge/publication/publication_store.py` usa `git show-ref --exists`,
  que git 2.34 no tiene.
- **Aparición:** 3 de diciembre de 2026, al preparar H8 R0.
- **Rodeo usado:** un shim fuera del repositorio (`tomli` como `tomllib` y
  un envoltorio de `git` que traduce `--exists` a `--verify -q`), sin tocar
  el conocimiento publicado ni sus fuentes.
- **Estado:** cerrada el 9 de diciembre de 2026, en el mantenimiento
  posterior a H8 (`0ca02df`; informe en
  `docs/investigacion/h8/2026-12-09-mantenimiento/README.md`, sección 2).
  `tomllib` cae a `tomli` en los módulos que usa `context.py`
  (`scripts/revisar.py`, `knowledge/extraction/extract.py`,
  `knowledge/pilot/acceptance.py` y `knowledge/query/evaluate.py`), y
  `git show-ref --exists` se reemplazó por `Sources.ref_exists`, que usa
  `git show-ref --verify -q` y conserva la distinción entre «no existe» (2) y
  «error». El conocimiento publicado y sus fuentes no cambiaron.
- **Prueba:**
  - Con git 2.50, las seis operaciones de `context.py` sobre D-275 dan el
    mismo resultado byte a byte antes y después del cambio, con Python 3.15
    y con Python 3.10.22.
  - Con git 2.34.1 y Python 3.10.12, en la VM de Cowork y sin el rodeo
    (`i3/git234.txt` del informe), cinco de las seis operaciones dan salidas
    idénticas byte a byte a las de git 2.50. `show-ref --verify -q` da 0, 1 y
    128 para «existe», «no existe» y «error». `knowledge/tests/test_i3.py`
    pasa, con la comparación frente a `--exists` omitida.
  - **Salvedad aceptada en la revisión:** `preparar` no se comparó byte a
    byte, porque no quedó registrado el `--objetivo` de las corridas con
    git 2.50. Con git 2.34.1 se ejecuta bien: termina con código 0 y sin
    error estándar.

## I-4. Estadísticas de `os2` en `h7` (B) con dos objetos de más

- **Síntoma:** en `B-h7.com2`, la línea `os2: estadisticas` después del fin
  de `EXE2BIN.EXE` (pid 30) dio `objetos=6,1` en lugar de `4,1`; la línea
  siguiente volvió a `4,1`.
- **Aparición:** `ci.sh --run --limpio` de H8 R3, el 8 de diciembre de 2026
  (`docs/investigacion/h8/2026-12-08-r3/compare-baseline-resumen.txt`).
  Una repetición con el mismo binario dio la línea de base
  (`h7-repeticion.txt`). R3 no cambió `objects`, `proc` ni `os2`.
- **Hipótesis sin verificar:** `objects` suelta los handles del hijo
  durante `proclife.exit`; si la línea de estadísticas llega antes, cuenta
  dos más. Sería un orden variable en una línea de diagnóstico, no un
  error del producto.
- **Estado:** abierta.
- **Qué mirar:** si vuelve a aparecer, en qué caso y con qué valor.

## I-5. Pruebas de `knowledge/` que fallan desde antes de I-3

Pendiente de `knowledge/`, fuera de H9. No es un fallo intermitente: falla
en cada corrida. Ninguna de las dos pruebas forma parte de `scripts/ci.sh`.

- **Síntoma:**
  - `knowledge/tests/test_context.py` da 1 fallo y 2 errores, de 8 pruebas.
    Los errores son `storage.Invalid: vigencia ausente o errónea` para
    `D-277/serializacion@655ec24 cerrojo current` y para
    `D-205/ept-tablas@e5db0d2 tablas-hilo provisional`. El fallo es que
    `test_missing_partial_replacement_and_outdated_obligation_are_detected`
    espera «alcance de modificación» y recibe ese mismo error de vigencia.
  - `knowledge/tests/test_t1_r3.py`, corrida desde la raíz del repositorio,
    no se importa: `ModuleNotFoundError: No module named 'test_t1_r1'`.
- **Aparición:** mantenimiento posterior a H8, 9 de diciembre de 2026. Con
  `git stash` se comprobó que fallan igual en `3450821`, antes de los
  cambios de I-3.
- **Estado:** abierta. No se investigó la causa.
- **Qué mirar:** si los registros de vigencia de D-277 y D-205 quedaron
  atrasados respecto de la prueba, y si `test_t1_r3.py` pasa cuando se
  corre desde `knowledge/tests/`. Esa corrida no se completó.

## I-6. Node identifiers `toc:` of the corpus change between index generations

Outside H9; it does not block H9b. Not an intermittent failure.

- **Symptom:** the return list of `DosRead` in `cp1.inf` is `toc:1419` in
  the current index generation; `docs/fuentes.md` («DosRead, ordinal 281»)
  and the `source` of `DosRead` in `api/doscalls.toml` cite `toc:1420`, read
  under an earlier generation. The text is the same.
- **Appearance:** H9b R1, 11 December 2026
  (`docs/investigacion/h9/2026-12-11-h9b-r1/README.md`, section 5.2).
- **Status:** open. Not investigated: it is unknown which citations moved
  and why.
- **What to look at:** whether `toc:` numbers depend on the index generation,
  and whether citations should carry a stable locator (for example the
  heading path or a hash of the passage).

## I-7. The link of `os2` depends on `OS2_ESTADISTICAS`

Outside the functional scope of H9; nothing is broken today.

- **Symptom:** the image `h9b` did not link `os2` until it defined
  `OS2_ESTADISTICAS` (H9b R3, `docs/investigacion/h9/2026-12-12-h9b-r3/README.md`).
  Every image that builds `os2` defines that macro today, so none fails;
  a future image without it would not link.
- **Appearance:** H9b R3, 12 December 2026.
- **Status:** closed on 14 December 2026, in the maintenance after H9
  (commit «Maintenance after H9, I-7: os2sel4_clients depends on
  kal42_objclient»). `lib/CMakeLists.txt` makes `os2sel4_clients` depend
  on `kal42_objclient`, as proposed. `scripts/check-os2-link.sh` builds
  only `os2` of the image `h9b` in B, in a build directory of its own,
  with `KAL42_NO_STATS_CHECK=ON`, which removes `OS2_ESTADISTICAS` from
  `os2`. Before the fix it failed with «undefined reference to
  `objclient_forget`» (from `gen_objects_client.c`); after it, `os2`
  links. `scripts/ci.sh` runs that check at the end of the step build-B.
  Report: `docs/investigacion/mant-h9/README.md`.


## I-8. `DosSleep(50)` 13 ticks late in `test-s6b` (B)

- **Symptom:** in `B-s6b`, case 19 (`TIEMPOS.EXE`), `DosSleep(50)` gave
  `S0 TIEMPO.sleep50 antes=12431`, `despues=12927`, `dif=496` (ms of
  `QSV_MS_COUNT`). `scripts/s6b_comprobar.py` expects a multiple of 31 in
  (50, 112]; the usual value is 93. The excess is 403 ms, 13 ticks of 31 ms.
- **Appearance:** 16 December 2026, M0 of D-342, first
  `scripts/ci.sh --run --limpio` on `ffd9d28` with seL4 16.0.0. One boot:
  the `*.intento1` files are a re-read of the same boot (I-9). Logs (not
  versioned): `out/baseline-sel4-17-M0-intento1/`.
- **Afterwards:** ten boots of `scripts/test-s6b.sh B` with the same image
  (SHA-256 checked before each one) had 0 failures, with `dif=93` in all
  of them (`out/s6b-medicion-sel4-16/`). The baseline of `d9f04d2`
  (`out/baseline-mant2b-H9/`) also has `dif=93`.
- **Verified:**
  - after `S1 OK`, COM2 of the failed boot differs from the baseline of
    `d9f04d2` only in the calibration line (`time: tsc hz=3312015391`
    against `3312042411`); `scripts/compare-baseline.py --only B-s6b`
    finds no difference. There is no `time: irq temprana` line. The server
    `time` writes nothing at run time about rearms or interrupts
    (`servers/time/time.c`), so COM2 cannot show a lost interrupt;
  - in the same boot `TIEMPO.EXE` was normal: `sleep1` to `sleep9` gave 31,
    `sleep100` gave 124 and `TIEMPO.paso suma` gave 9920;
  - no VM of VirtualBox was running (ArcaOS in `poweroff`) and `vmrun list`
    gave 0. A VM of the Apple Virtualization framework, inferred to be the
    one of Docker Desktop, was running: its process started on
    15 December 2026 at 18:40 and was still running on 17 December. It
    was also running during the 20 boots without failure
    (`docs/investigacion/sel4-17/`, section 3).
- **Not I-1 nor «Temporizador en B»:** I-1 is the boot probe of `time`
  without an interrupt in 100 ms; here the probe gave
  `time: irq pin=2 observada`. The pending item «Temporizador en B» of H6
  (`docs/specs/H6.md`, «Pendientes, fuera de H6») is several `DosSleep(1)`
  one tick late with another VM running; here a single `DosSleep(50)` was
  13 ticks late, no other VM of VirtualBox or Fusion was running and the
  sum of the 320 steps was the usual one.
- **Review of the timer path** (16 December 2026, reading only, no change):
  - verified: in seL4 16.0.0 and 17.0.0, `handleInterrupt`
    (`src/object/interrupt.c`) masks the line after `sendSignal` (lines 224
    and 233) and `invokeIRQHandler_AckIRQ` unmasks it (line 162);
    `receiveIPC` (`src/object/endpoint.c`) completes an active bound
    notification before any message. `srv_loop` delivers it on the next
    `seL4_Recv` (`lib/srvloop/srvloop.c:90-95`). `srv_notify` acks the IRQ
    and then calls `despertar` (`servers/time/time.c:364-368`), which
    answers every deadline already reached and calls `programar`
    (`:210-220`). `wait_for` and `wait_until` (`esperar`, `:250`),
    `cancel` (`:283`), `drop` (`:303`), `alarm` (`:323`) and
    `proclife.exit` (`:360`) reprogram the PIT through `programar`
    without regard to a pending interrupt. The armed count is at least
    1 tick of the PIT (about 838 ns) and at most 54 ms
    (`servers/time/arch/x86_64/pit.c:146-148`). D-190 says that waits wake
    at the deadline or later, without an upper bound; Spec ST defines
    nothing for a lost interrupt, and there is no fallback timer;
  - inferred: an edge lost while the line is masked does not delay a wait
    by itself. The line is masked only while a notification is pending,
    and its ack is followed by `despertar`, which answers what is due and
    arms the PIT again. A long delay needs an interrupt that is not
    delivered outside that window, for example by the virtual hardware;
    the wait would then be answered at the next request that calls
    `programar`. That is compatible with 13 ticks but not shown;
  - unknown: whether an interrupt was lost, and what ended the wait.
- **Result of the review** (17 December 2026): the window between the mask
  of the kernel and the ack of `time` exists, but it does not explain the
  13 ticks. The decisions on the timer are D-189 (PIT one-shot, chained
  shots of up to about 55 ms) and D-190 (no upper bound); D-193 is about
  thread-local memory and does not apply.
- **Open hypotheses:** (1) an interrupt of the PIT not delivered by the
  virtual hardware, outside that window; (2) the host stopped the VM for
  about 400 ms, and the interrupt arrived late. Neither is shown.
- **Afterwards (M2 of D-342):** ten boots of `test-s6b` with 17.0.0 had
  0 failures, with `dif=93` in all of them
  (`docs/investigacion/sel4-17/`, section 3).
- **Status:** open; the cause is not shown. Current state: «Bounded diagnosis,
  round 1», at the end of this entry.
- **What to look at:** the value of `dif` and which case; whether another
  request reached `time` near the end of the wait.
- **Diagnosis** (17 December 2026, maintenance outside D-342): `time`
  writes `time: medida tarde …` when it answers a wait more than 62 ms late,
  with the class `perdida`, `irq_tardia` or `a_tiempo`; `scripts/ci.sh`
  repeats it as a warning. What each class allows to conclude is in
  «Late waits» of `servers/time/README.md`. The behaviour of `time` does
  not change.
- **First events of the diagnosis** (17 December 2026, `scripts/ci.sh --run`
  on `3e4b631` with the diagnosis not yet committed, green; logs, not
  versioned: `out/diag-I8-ci/serial/`). Three lines, from two late
  interrupts, all of class `irq_tardia` with `vencida_sin_irq_us=0`:
  - `B-h7.com2.log`, after `os2: exec PIPES.EXE pid=26`: `retraso_us=249212`,
    `armado=irq`, `cuenta_us=53999`, `desde_carga_us=505043`;
  - `B-s12n.com2.log`, after `S12N nativo a_niega_todo_tras_cierre OK`, two
    waits answered by the same interrupt: `retraso_us=500102` and `499914`,
    `armado=wait`, `cuenta_us=799`, `desde_carga_us=500901`.

  Verified: in both, `time` handled the interrupt between 451 ms and 500 ms
  after the end of the count, and no request reloaded the PIT in between.
  No test failed: `h7` and `s12n` do not check the duration of their waits.
  Inferred: the delay is not unique to `test-s6b`; it happened twice in
  one run of B. From inside the VM the class `irq_tardia` does not separate
  three causes: the host stopped the VM, the virtual hardware delivered the
  interrupt late, or `time` (priority 200) did not get the processor
  because the root task, which keeps the maximum priority of the initial
  thread (`kernel/seL4/src/kernel/boot.c:536`), or the kernel used it.
  Unknown: which of the three it was.
- **About 500 ms:** in both events the time from the load to the handling
  is about 500 ms (505 043 µs and 500 901 µs), compatible with the 496 ms of
  `dif` in M0. This hints at a fixed period somewhere; it is not a shown
  cause.
- **Proposals 2 and 3 of the review** are set aside with the current
  evidence: (2) after every request, check with the TSC for deadlines
  already reached and answer them (hook `srv_after_reply` of `srvloop`);
  (3) a backup independent of requests, for example a periodic beat, which
  would change D-189 and D-190. Both cover a lost interrupt, and no event
  of class `perdida` has appeared. They are reconsidered if one appears.
- **Review of the host logs** (17 December 2026, reading only; the
  configuration of Fusion did not change):
  - verified: the `vmware.log` files of `B-h7` and `B-s12n` of that run no
    longer exist. `scripts/build.sh:244` deletes `out/B-<suite>`, and with it
    `vm/vmware.log`, on every build, and the `scripts/ci.sh` run to compare
    the ELF files before the commit rebuilt both images. The logs of the
    `vmrun` client (`~/Library/Logs/VMware/vmware-vix-*.log`) keep only the
    last 30 calls, all of `h9c` and `h9cn`;
  - verified: the `vmware.log` of the failure of M0 is kept
    (`out/baseline-sel4-17-M0-intento1/B-s6b-dir/vm/vmware.log`). It has no
    line between the BIOS (03:16:35.307 UTC) and the power-off requested by
    the test (03:16:54.289 UTC): no pause, warning of the timer or delay is
    logged. The silence does not show that none happened. The only timing
    setting it logs is `timeTracker.globalProgressMaxAllowanceMS: 2000`;
  - verified: no mechanism of 500 ms is in `scripts/fusion/os2sel4.vmx.in`
    (it sets no timer) nor in `test-h7.sh`, `test-s12n.sh` or `test-s6b.sh`,
    which poll the logs every 1 or 2 s and call `vmrun` only to start and
    stop the VM;
  - unknown: the host time of the events. COM2 has no host clock, and
    without the `vmware.log` of those runs there is nothing to correlate.
  - to keep them: `scripts/ci.sh` copies `out/B-<suite>/vm/vmware.log` to
    `out/ci/serial/B-<suite>.vmware.log` after every test of B, passed or
    failed (`copiar_vmware`). Until 25 December 2026 this record said that it
    was a proposal, not applied. That was no longer true.
- **An event of class `perdida`** (closing run of H10a, 18 December 2026;
  `docs/investigacion/h10/2026-12-18-h10a/evidencia/ci-run-resumen.txt`),
  found on 25 December 2026. Two waits of `B-s12n`: `retraso_us=500129` and
  `499144`, `armado=wait`, both with `vencida_sin_irq_us=500069`. The run was
  green. The statement above that no event of this class has appeared is no
  longer true, so proposals 2 and 3 were reconsidered (review of 25 December
  2026, below).
- **An event of class `a_tiempo`** (closing run of d3 of H10d, 24 December 2026;
  `docs/investigacion/h10/2026-12-24-h10d-d3/evidencia/cierre-ci-resumen.txt`):
  `B-h10dc`, `retraso_us=499904`, `armado=wait`, `cuenta=1`,
  `desde_carga_us=81`, `vencida_sin_irq_us=0`. By the table of
  `servers/time/README.md`, the delay is in what was armed or in a jump of the
  TSC, not in a late interrupt. [UNK] which. It goes with the same review.
- **The diagnosis can cut a line of a probe.** COM2 is written one character at
  a time (`kal42_puts`), and `time` can write its line in the middle of another
  one. Two cases, both in A, both after two characters of the line, both of
  class `irq_tardia`, and both turned a `scripts/ci.sh --run` red:
  - 18 December 2026, first run of H10a on `36d66ed`, `test-h8t`: `H8`, the line
    of `time` (`retraso_us=122007`), `T tecla n=2 …`. The driver waited 10 s for
    a line that starts with `H8T tecla n=2`. The report of H10a gives the cause
    as not known (section 3.1); the log shows this one
    (`out/corridas/h8r4/2026-12-18T002625-A/serial.log`, not versioned);
  - 24 December 2026, first attempt of the closing of the maintenance before
    H10e, `test-h9cn`: `H9`, the line of `time` (`retraso_us=72639`),
    `CN e.reemplazo_varios …`
    (`docs/investigacion/h10/2026-12-24-mant-h10d/README.md`, section 5.1).

  In both, the program did what was expected. `scripts/ci.sh` gives no warning
  for them, because it looks for `time:` at the start of a line; earlier counts
  of late waits can miss events of this kind.
  See the review of 25 December 2026, below, for the decision.
- **Review of 25 December 2026** (reading only: the logs kept in `out/`, not
  versioned, and the code).
  - *Observed:*
    - the logs hold 65 different lines of late waits in B and 2 in A. In B they
      come from four tests only, `h7`, `s12n`, `h10cn` and `h10dc`, and almost
      always at the same point of each test;
    - in B, from the last load of the timer to the answer there are 450 to 506
      ms in every line of class `irq_tardia`. The smallest delay is 194 ms. The
      delays of A are 72 and 122 ms;
    - in the closing run of the maintenance before H10e, the VMs of those four
      tests lasted 34 to 77 s, from the BIOS to the stop. No VM that lasted less
      than 34 s shows a line. Seven that lasted 35 to 266 s show none either
      (`h8i`, `h6bk`, `s12`, `h6s`, `sm`, `s11`, `h10c`);
    - the failure of M0 was at 12.4 s of `QSV_MS_COUNT`. The passing runs of
      `test-s6b` kept there end between 12.5 and 13.4 s;
    - in `h10dc`, the counter `en_ventana` grows by about 500 near the event in
      every run. It counts notifications that came before the guest could go
      on: the guest advanced very little then. It does not show that the guest
      kept running;
    - the logs of Fusion of the last run have no line at those moments.
  - *Hypothesis:* the whole guest stops once per boot, for about 500 ms, at a
    similar age of the VM. One stop would give the three classes: `irq_tardia`,
    with the timer armed; `perdida`, if a request reaches `time` before the
    pending interrupt; `a_tiempo`, if the stop comes while `time` serves the
    request. The last one is hard to explain by a lost interrupt. It would also
    explain why `test-s6b` fails rarely: it would end just before the stop.
  - *Not known:* the age of the VM at each event; whether the age or the work of
    the test decides it; and what stops: the VM from outside, the guest kernel,
    the server `time` or the delivery of its interrupt, or only the clock, by a
    jump of the TSC. A same age alone does not show that the cause is outside
    the guest. Nothing here is attributed to Fusion nor to macOS.
  - *Decided by the promoter* (25 December 2026): one bounded diagnosis, with the
    age in the line, ten boots of each of the four tests and one simple test of
    long duration that does not depend on `time` alone. Proposals 2 and 3 are not
    implemented; D-189, D-190 and the behaviour of `time` do not change. If a
    general stop is shown but not its origin, that is the conclusion. I-8 does
    not block H10e.
  - *Cut lines, decided the same day:* the threshold of the warning goes from 62
    to 155 ms (five ticks of 31 ms), provisionally. It changes only when the
    line is written. It would have avoided the two cuts without losing any line
    of B seen until now. **It makes the problem less frequent and does not
    correct its cause:** a line of `time` can still cut another one. The checkers
    do not change now.
- **Bounded diagnosis, round 1** (25 December 2026; report
  `docs/investigacion/i8/2026-12-25-diagnostico/`; commits `6e88e1e`,
  `12a783c`, `8c14480` and `667ced5`). **Closed, approved by the promoter on 25
  December 2026, without a second experiment.** The line of `time` is written
  over 155 ms and carries `edad_ms`, `menores` and `menores_max_us`; the class
  still uses 62 ms. Three points marked «review» come from the review of the
  architect over the same evidence and correct or complete the report.
  - *Observed:*
    - the stop appears in B in 40 of 40 boots of `h7`, `s12n`, `h10cn` and
      `h10dc`, once per boot, and in every run of the native test `i8` in B;
      never in A;
    - in `i8`, a process that waits on `time` and a process that only reads the
      clock have a gap of about 505 ms that starts at the same age, within 9 ms.
      With the processor idle (mode reposo) the stop also happens, with the same
      length;
    - over the whole test, about 120 s, the guest measures 74 to 176 ms more than
      the Mac;
    - (review) those two clocks do not agree inside the test. From the start line
      to the line of the late wait, as they become visible in COM2, the guest
      counts 0.63 to 0.95 s less than the Mac; from there to the end, 0.72 to
      1.07 s more;
    - under load, `vmware-vmx` uses about one CPU before, during and after the
      stop. (review) In reposo it uses at most 40 ms of CPU in any window of
      520 ms, from 3 s before the line to 1 s after it, in the three runs;
    - (review) by the clock of the Mac, the line becomes visible 15.35 to 15.38 s
      after the first byte of COM2 in the eight runs of `i8` in B, with load and
      without it;
    - the `vmware.log` files have no line during the runs.
  - *Inferred:*
    - it is a general stop of what the guest runs, not only a late interrupt;
    - (review) a kernel or a server busy for 500 ms would have used about 500 ms
      of CPU, so the low use in reposo weakens that hypothesis. It does not
      discard a problem of the idle state, of the interrupts or of the wake-up of
      the processor. The report says that reposo does not separate the
      candidates; this replaces it;
    - (review) in `i8` the load does not seem to decide the moment.
  - *Not shown:*
    - (review) a jump of the clock. It is not discarded either: the comparison of
      the totals would not see a jump that is compensated inside the test. The
      difference inside the test may be a delay in the writing of COM2, or a
      virtual clock that falls behind and recovers;
    - the origin of the stop. Nothing here is attributed to Fusion nor to macOS;
    - whether the age of the VM or the work decides the moment between different
      images: not decided by the rules fixed beforehand.
  - *Conclusion:* a general stop of the guest, of origin not identified. No defect
    of os2sel4 was found, which does not show that there is none.
  - *Status:* **open; it does not block H10e.** The investigation can be resumed if
    relevant new evidence appears, if the phenomenon is reproduced in another
    environment, if its frequency or its length changes, or if it has functional
    consequences.
  - *Not authorized:* no backup mechanism is added to `time` as a consequence of
    this diagnosis. D-189 and D-190 do not change.
- **Observation after the diagnosis** (closing run of round e1 of H10e, 25 December
  2026; `docs/investigacion/h10/2026-12-25-h10e-e1/evidencia/cierre/ci-resumen.txt`).
  One late wait in `B-s6b`, the test where this entry began: `irq_tardia`,
  `retraso_us=451409`, `edad_ms=12231`, while `TIEMPO.EXE` ran. `DosSleep(50)` gave
  `dif=93`, the usual value, and the test passed. It is one event, without functional
  consequence. It is recorded only as an observation: it does not reopen the
  investigation.
- **A second event in `B-s6b`** (closing run of round e2 of H10e, 25 December 2026;
  `docs/investigacion/h10/2026-12-25-h10e-e2/evidencia/cierre/ci-resumen.txt`):
  `irq_tardia`, `retraso_us=450846`, `edad_ms=12726`. `DosSleep(50)` gave `dif=62`,
  which the checker admits, and the test passed. No other log of `B-s6b` that is kept
  has such a line; those from before 17 December 2026 could not have it. Two events do
  not show a change of frequency. The next closing looks at it; the investigation is
  not reopened.

## I-9. `conservar_intento` keeps a re-read, named as an attempt

Pending maintenance, outside D-342; nothing is changed.

- **Finding:** `conservar_intento` (`scripts/common.sh:46`) copies the logs
  as `*.intento1`, and the checker then runs again over the same logs. In
  `scripts/test-s6b.sh` (`esperar`) there is no new boot: on 16 December
  2026 `serial.log` and `serial.log.intento1`, and `com1.log` and
  `com1.log.intento1`, were identical byte for byte (I-8). The name and the
  message «primer intento fallido» suggest a new run.
- **Pending:** review the other 13 scripts that call it; rename the files or
  the message so they say «re-read»; and look for earlier reports that may
  have counted re-reads as attempts.

## I-10. `pObjname` stays empty when `DosExecPgm` fails with 32

A defect of fidelity, outside the scope of H10b.

- **Symptom:** when the EXE is open for writing by another process,
  `DosExecPgm` returns 32 (`ERROR_SHARING_VIOLATION`) in ArcaOS and in
  os2sel4, but os2sel4 leaves `pObjname` empty; ArcaOS writes the full path
  of the EXE (R1, cases `f.ex_abierto_*` of `H10EXEC`). os2sel4 already
  fills `pObjname` on errors 2 and 193 (D-203).
- **Appearance:** the contrast of H10b, 20 December 2026
  (`docs/investigacion/h10/2026-12-20-h10b/README.md`, section 5.1;
  `test/h10b/diferencias.toml`). The expectation of the test of H10a was
  never contrasted with ArcaOS.
- **Status:** fixed for error 32 on an EXE in the maintenance after H10b
  (`71be75e`; report `docs/investigacion/h10/2026-12-20-mant-h10b/README.md`):
  `pObjname` holds the full path of the EXE, as in ArcaOS. Still open for
  error 32 on a DLL and for the other errors of a load, which the ArcaOS
  session before H10c observes (Spec H10).
- **Closed on 21 December 2026.** The ArcaOS sessions before H10c observed
  the other errors (`docs/investigacion/h10/2026-12-21-pre-h10c-2/README.md`); the rules are recorded in D-203
  (precision of 21 December 2026), with 21 provisional for a device
  failure. Their implementation goes with the maintenance that implements
  D-334 (16) or before H10e at the latest.
- **Implemented on 22 December 2026** in the maintenance after H10c
  (`49a13ed`), and contrasted in B with the two sessions. **The uncertainty of
  21 stays:** ArcaOS was observed only on a drive without a diskette. [UNK]
  what it gives for a device failure in the middle of a load, for one in an
  entry of `PATH`, and for a corrupt volume. In os2sel4 the 21 of those
  cases is provisional (D-203, precision of 22 December 2026), and the
  implementation does not make it observed.

## I-11. The detector of `scripts/test-s10p.sh` reads a line before it ends

A defect of the test script, not of os2sel4.

- **Symptom:** the first attempt of the closing run of the maintenance
  after H10b failed in `test-s10p`: the detector read the line
  `monitor: p` before the console had written the whole line.
- **Appearance:** 20 December 2026
  (`docs/investigacion/h10/2026-12-20-mant-h10b/README.md`). The next
  attempts passed with no change.
- **Closed on 22 December 2026** (`81ecaaa`): the detector judges only the
  lines that end in LF. A line cut on purpose is reported before the change
  and not after it, and a complete failure line is still reported
  (`docs/investigacion/h10/2026-12-22-mant-h10c/evidencia/p4-*`).

## I-12. The console does not declare that it accepts input

A defect of the neutral contract, not visible to OS/2 programs.

- **Finding:** `io.query` and `console.query` give the flags 0x3 (characters
  and output). Bit 2 means input (D-60, `idl/core/console.toml`), and since
  H10c the console reads with `io.read`. The flag was left out because the
  map of `DosQueryHType` turns only 0x3 into 0x8083
  (`servers/console/console.c`, `FLAG_ENTRADA`), so a table of the OS/2
  facade decides what a neutral server declares.
- **Appearance:** the review of H10c, 22 December 2026 (choice 3 of section 6
  of `docs/investigacion/h10/2026-12-21-h10c/README.md`).
- **Correction approved on 22 December 2026:** the console gives 0x7, and the
  map turns 7 into 0x8083 in place of 3. `DosQueryHType` gives the same
  values as before.
- **Other devices must not change.** The table keeps files (0 gives 0), the
  read end of a pipe (4 gives 3) and its write end (2 gives 5), and any value
  outside the table stays an internal error, 3 included. Tests: one case for
  each row through the generated map, 3 as an invalid value, and
  `DosQueryHType` in B on the console, a file and the two ends of a pipe.
- **Expectations that change, approved:** `test/s7/s7test.c`,
  `test/s8/s8native.c`, `test/host/test_doscalls.c`, which today expects 7 to
  be invalid, and `tools/stubgen/tests/test_contenido.py`, which copies the
  table of the map.
- **Closed on 22 December 2026** (`6d61df7`): the four expectations above
  changed and no other. In B, `DosQueryHType` gives the values of the
  baseline on the console, a file and the two ends of a pipe.

## I-13. The analysis of `ci.sh` reads old builds of images that it does not build

A defect of the tools: a false failure, not a defect of os2sel4.

- **Finding:** `scripts/check_analisis.py` analyses every `out/build-*`, but
  `scripts/ci.sh` rebuilds only the images of its lists. After a change of
  `api/` or `idl/`, the generated headers of the others are old and the
  sources do not compile against them.
- **Appearance:** 22 December 2026, first `ci.sh` before the commit of D-203
  (`docs/investigacion/h10/2026-12-22-mant-h10c/evidencia/p3-ci-intento1.txt`):
  `ERROR_NOT_READY` undeclared, from the builds of `h10am`, `h10amd` and
  `h10bi`. Once rebuilt, it passed.
- **Temporary mitigation:** after a change of `api/` or `idl/`, and before
  `ci.sh`, rebuild every image that has an `out/build-*` and is not in the
  lists of `ci.sh` (today `h10am`, `h10amd`, `h10bi` and `h10mx`, all in B;
  `h10dn` and `h10de` are in the lists since the maintenance before H10e,
  Spec H10, «Maintenance before H10e», section 2).
- **Second appearance:** 23 December 2026, stage d1 of H10d: also `h8` and
  `h9`, in A and in B. The list of the mitigation is not fixed: compare
  `out/build-*` with the lists of `ci.sh` each time.
- **Third appearance:** 28 December 2026, R2 of Spec SG: 9 false findings, for
  `gen_files_const.h` missing. The images rebuilt were `h8`, `h9`, `h9cm` and `i8`
  in A and in B, and `h10am`, `h10amd`, `h10bi`, `h10ds` and `h10mx` in B. The
  analysis then passed with no change in the code.
- **Fourth appearance:** 29 December 2026, R4 of Spec SG
  (`docs/investigacion/sg/2026-12-29-sg-r4/README.md`).
- **Detected before the run** (29 December 2026): `scripts/build.sh` keeps in every
  `out/build-*` the fingerprint of the sources of the generated code, and
  `scripts/ci.sh` does not start if a build that it does not redo has another one
  (`compilaciones-antiguas` of `scripts/preflight.toml`). It prints the builds to
  redo. The mitigation by hand is not needed any more.
- **Status:** open. The analysis itself still reads every `out/build-*`.

## I-14. RF = 1 outside a REP at the gate of H10d, attributed to nested VT-x

- **Finding:** at the gate of H10d, in B (VMware Fusion), some interruptions
  outside a `REP` string instruction show RF = 1 in the RFLAGS of the VMCS
  from the NOTIF on: at `STOS` 0x100E2 in every run, at the far jump
  0x000F:0x01F1 and at `PUSH EBP` 0x10066 in some runs. The entry before had
  RF = 0 and no VM exit reached seL4 in between; the monitor and the window
  do not change RF (`docs/investigacion/h10/2026-12-22-h10d-compuerta/`,
  section «Diagnosis of RF», `5921ba0`).
- **Attribution, by inference:** an exit of the nested VT-x below seL4 (for
  example an EPT violation of Fusion, which saves RF = 1 by Intel SDM vol.
  3C §28.3.3), invisible to seL4, before the instruction starts again.
- **Verification:** in configuration C (D-135), without nesting. It is not a
  criterion for closing H10d (D-349).
- **Status:** open.

## I-15. Three defects of `H10SH` 0.1, found by reading its code

- **Origin:** design of H10e, 25 December 2026, reading of
  `guest/h10sh/h10sh.c`. **None was reproduced, neither in ArcaOS nor in os2sel4.**
  The effects are inferred from the code.
  - S1: a signal with no child only sets `interrupted`, and `TYPE` and `DIR` do not
    look at it. Ctrl+C would not stop them, and `read_line` would then drop the
    next line.
  - S2: `put_n` ignores the APIRET and `pcbActual` of `DosWrite`. `ECHO`, `TYPE` and
    `DIR` with their output on a full disk would lose data without a message.
  - S3: `child_pid` is set after `DosExecPgm` returns. A Ctrl+C in that window would
    not end the program, and the next line could be lost.
- **Scope:** the application, not os2sel4. H10 closes with this binary because it
  is the one that ran in ArcaOS (D-350, 1). No ArcaOS test is asked for them.
- **Reproduced on the host** on 30 December 2026, with the C code of 0.1 and substitutes of
  DOSCALLS (`test/review/h10sh_i15.c`); not in ArcaOS nor in an image. S1 is worse than
  inferred: with redirected input it drops everything that one `DosRead` brought, up to 512
  bytes, and not one line. S2 also needs the count: a full FAT volume gives APIRET 0 with 0 bytes.
- **Corrected** in H10SH 0.2, R1 (`docs/specs/H10SH.md`, 4.5 and 4.6; D-355). The tests of
  `test/h10sh/` fail with 0.1 and pass with 0.2.
- **Status:** corrected on the host; it closes with R3 and R4, in ArcaOS and in B.

## I-16. `DosOpen` empties a file that it opens with read-only access

- **Finding:** `OPEN_ACTION_REPLACE_IF_EXISTS` with `OPEN_ACCESS_READONLY` and
  `cbFile` = 0, on a file that exists, gave 0 and left the file empty. ArcaOS gives 5
  and keeps the file (`SGR1.EXE`, `i.normal_replace_read`, 28 December 2026).
- **Appearance:** 28 December 2026, first run of the contrast of R3 of Spec SG
  (`docs/investigacion/sg/2026-12-29-sg-r3/README.md`, section 2).
- **Cause:** `lib/files/files.c` refused the open only if `cbFile` was not 0, which is
  what IBM documents (`cp1.inf`, `toc:759`). A test of `test_files.c` fixed the other
  case as valid, without an observation.
- **Correction:** the promoter chose on 29 December 2026 to correct it before R4 of SG.
  `files` gives `ACCESS_DENIED`, in every volume, after the check of the sharing.
  Tests: `test_remove.c` (`replace_needs_write`), `test_files.c`, `sgn` and `sg`.
- **Not known:** what ArcaOS gives if the file does not exist and the call creates it,
  and which error comes first if the file is also in use. os2sel4 creates the file, as
  before, and gives 32.
- **Status:** corrected.

## I-17. A write accepted after a failed change of the entry is lost

- **Finding:** two users have a file of the FAT volume open. The second one replaces it, the
  disk writes the entry but reports an error, and the replacement gives the error. The
  first one then writes: it got 0, but the bytes went to the old clusters, which the
  entry no longer has. The data were lost without an error.
- **Appearance:** 29 December 2026, while the promoter's question on the review of R3 of
  Spec SG was answered: which decisions use the copy of the metadata in memory. The
  defect is older than SG. It was reproduced on the host.
- **Cause:** `fat16.c` keeps the first cluster, the size and the attributes of a file in
  use. After a write of the entry with an uncertain result, that copy could differ from
  the disk. The loss of ARCHIVE that the review found has the same cause.
- **Correction:** a failed write of the entry marks the copy as in doubt, and the next
  operation on the file reads the entry again before it uses the copy (`settle`).
  Tests: `test_remove.c` (`entry_in_doubt`) and `test_change.c` (`archive_after_failure`).
- **Not affected:** the read-only attribute. Every check of it uses the attributes that
  the lookup by name reads, and a failed write empties the cache of sectors.
- **What stays:** a replacement whose result is uncertain can leave clusters marked as
  used that no file has. They take space and damage nothing; the host checker reports them.
- **Status:** corrected.

## I-18. Making a directory could write in the chain of another file

- **Finding:** `make_dir` of the FAT volume wrote the end mark of the parent in the wrong
  cluster. It needs a parent with two clusters or more, whose first free entry is the last
  one of a cluster from the second on, and a count of free clusters that is not known (after
  each boot, and after a failed write of the FAT). With a file in the last sector of the
  FAT, the request gave success and zeroed the first byte of a cluster of that file. The host
  checker finds nothing. Without such a file, it gave `CORRUPT` on a healthy volume.
- **Appearance:** 29 December 2026, in the independent review of R4 of Spec SG, before the
  round was approved. Reproduced on the host, not in an image.
- **Cause:** `find_free` leaves a sector of the FAT in `sector_fat` and notes its number.
  Then `know_free` reads the whole FAT1 through the same buffer, and `next_entry` trusted the
  note. It took the next cluster of the directory from the last sector of the FAT.
- **Correction:** `next_entry` does not trust the note, whoever calls it.
  Test: `test_dirs.c` (`last_entry_of_a_cluster`), with the count known and not, a third
  cluster and not, and a file and a directory; without the correction it fails.
- **The other operations** were read. The creation of a file reaches `next_entry` with the
  count untouched, or after `grow_dir`, which already cleared the note. A removal and a
  growth count the clusters before or after they use the buffer, and never in between. The
  other walks of a directory start and end inside one step.
- **Status:** corrected.

## I-19. The delete of a very fragmented file takes many writes

- **Finding:** the release of a chain writes a sector of the FAT each time that the chain moves to
  another one. A chain in order of 8 MB takes 33 writes. One that alternates between 16 sectors
  takes 8193, counted on the host. At the measured 4 ms for each write it would last about 33 s
  [INF], and every OS/2 program is stopped meanwhile (R5 of Spec SG, section 1).
- **Appearance:** 30 December 2026, in the independent review of R5 of Spec SG.
- **Effect:** only time. What is written on the disk is right.
- **Not known:** how fragmented real files are.
- **Possible improvement:** to group the writes by sector of the FAT. It changes their order, so it
  needs its own design against D-334.
- **Status:** open; a known limit.

## I-20. 112 and not 82 for a new file in a full subdirectory without space

- **Finding:** when a full subdirectory needs one more cluster and none is free, `DosOpen` gives 112
  (`ERROR_DISK_FULL`). ArcaOS gives 82 (`ERROR_CANNOT_MAKE`), observed in H10 R1
  (`docs/investigacion/h10/2026-12-17-r1/README.md`, section 8).
- **Appearance:** 30 December 2026, in the independent review of R5 of Spec SG. The report of R4 said
  that ArcaOS was not asked.
- **Effect:** the file is not created and nothing is written, as in ArcaOS. Only the code differs.
- **Status:** corrected in R2 of Spec H10SH (`docs/specs/H10SH.md`, section 5; D-355, 8). `h10t` shows it
  in B on a full volume (`docs/investigacion/h10sh/2026-12-30-r2/README.md`). Approved by the promoter on
  30 December 2026. The ArcaOS session of R3 gave 82 also for a new file with an initial size and for
  `DosCreateDir` (`docs/investigacion/h10sh/2026-12-30-r3/README.md`, section 6). The promoter approved
  the correction before R4, and section 10 of that report has its tests. It was declared with the close of Spec SG, approved by the
  promoter on 29 December 2026.
