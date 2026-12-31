# test/h10ds: the contrast of H10d with ArcaOS (d3)

Spec H10, H10d, section 6, and «Closing of stage d2»; d3, steps 2 and 3.
B only (the monitor needs VT-x). Built by `scripts/build.sh B h10ds`, run by
`scripts/test-h10ds.sh B`. `scripts/ci.sh` does not run it.

## The image

The servers of h10c: time, memory, objects, proc, console (COM1 and the
PS/2 keyboard), files, pipes, the monitor and os2. console, pipes, time, os2
and `kal42_srvloop` are built with `OS2_PRUEBA_SENAL` only for the counters
of deferred replies and marks (section 5, level 3). The monitor is the
production one. The stop points of os2 need a value that no program of the
image passes.

The bootfs holds DOSCALLS.DLL, NLS.DLL, the launcher H10DS.EXE
(`h10ds.c`, built by `scripts/s0-build.sh` into `out/s0/h10ds/`) and four
binaries that ran in ArcaOS, unchanged. The checker requires their SHA-256
in the CPIO:

| Binary | Source | SHA-256 |
| --- | --- | --- |
| H10SIG2.EXE | `test/h10pc/h10sig2.c` | `8404d57a…24678` |
| H10SIG3.EXE | `test/h10pc2/h10sig3.c` | `9c631e05…0f0c7` |
| H10KID.EXE | `test/h10/h10kid.c` | `3ff90202…8a793` |
| H10SH.EXE | `guest/h10sh/h10sh.c` | version 0.2, `H10SH_SHA` of `scripts/h10t.py` |

## The launcher

H10DS.EXE starts each case with `EXEC_SYNC`, one case per run, as `CMD.EXE`
did in ArcaOS, and then H10SH.EXE from the root of `D:`, where H10KID.EXE
is. It never takes the signal focus: H10SH.EXE takes it, so in that place it
would change the target of f4. Around each program it links one handler,
with the record on its stack, that continues only `XCPT_SIGNAL` of type 3
(rule 3) and lets any other exception go on with the search, as H10C.EXE
does around H10LEE.EXE.

Cases: `auto`, m0 to m2, f1 to f4, n1 to n3, b1 and b2 of H10SIG2; a3 to a5,
m4, f5, f6 and r1 to r3 of H10SIG3. a1 and a2 are left out because of the
defect of the probe (`test/h10pc/h10sig2.c:131`); m3 because it did not
repeat in ArcaOS (report of the second session, 4.4).

## Keys

`scripts/h10ds.py teclas` follows COM1 and answers each instruction of the
probes once, after it appears and never by a fixed time: Ctrl+C at
«WAITING», at «once more NOW» and at «the child has ended»; `z` and Enter
at «now type z». These are the instructions that the operator followed in
ArcaOS. Then it plays the session of H10SH.EXE: Ctrl+C at the prompt,
`VER`, `H10KID sig sh.leer leer nada` with Ctrl+C at «ESPERANDO»,
`H10KID sig sh.bucle bucle nada` with Ctrl+C at «ESPERANDO», `VER` again
and `EXIT`.

## Checks

`scripts/h10ds.py comprobar`:

- the SHA-256 of the four binaries in the CPIO;
- every case against `SIG2.TXT` and `SIG3.TXT`: the values and their order,
  for the parent and for the child separately. Times, the number of sleeps
  of 100 ms, the header (version, CPU) and the path of the module are not
  compared. `kid_t_timer` becomes `kid_timer_asked` (0 or 1). m1 ran twice
  in ArcaOS; the run of os2sel4 is compared with both;
- the order that the times of the run give: in m0 to m2, f2, f6 and r1, the
  signal of the parent comes after the end of the child and before the
  record of the return of `DosExecPgm`; in a3 the second signal comes before
  the first handler ends; in a4 after it ends; in a5 after the
  acknowledgement starts and before the handler ends; in m4, f5 and r3 the
  signal of the parent comes before the end of the child;
- in m0, m1, m2, f2, f6 and r1 the three times of that rule can be equal, by
  the resolution of the clock (in the runs the times advance in steps of
  about 31 ms), so the times do not tell the order
  apart (Spec H10, «Difference found in d3»). The checker also requires the
  order of the events of COM2: `os2: fin pid=<child>` before
  `os2: senal entregar pid=<parent> tipo=1`. The children of the launcher
  come in the order of the cases;
- in m4, f5 and r3 of H10SIG3, `sleeps_interrupted` is not compared with
  ArcaOS (Spec H10, «sleeps_interrupted in the contrast of d3»): the probe
  does not control whether the key comes during a sleep or between two.
  h10de forces both orders, `p1.sleep` (322) and `p3.sleep` (0). The checker
  requires 0 or 1 and writes the value of os2sel4 and that of ArcaOS. The
  other fields of these cases are compared, `parent_signals` included;
- the session of H10SH.EXE (criterion 7);
- at the end: as many ends as starts in COM2, and the counters of console,
  pipes, time and os2 with deferred = answered + dropped, none pending and
  no mark.

It writes `comprobacion.txt` and `contraste.txt` (the differences, as a
unified diff per case and process) in the folder of the run.
