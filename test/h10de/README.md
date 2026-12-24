# test/h10de: the stop points of H10d (d2, part 2 e and f)

Spec H10, H10d, section 5, levels 2 and 3, and rule 9. B only (the monitor
needs VT-x). Built by `scripts/build.sh B h10de`, run by
`scripts/test-h10de.sh B`. `scripts/ci.sh --run` runs it in B, an explicit
exception of the maintenance before H10e (Spec H10, «Maintenance before H10e», section 2).

## The image

The servers of h10c: time, memory, objects, proc, console (COM1 and the PS/2
keyboard), files, pipes, the monitor and os2. The bootfs holds DOSCALLS.DLL,
NLS.DLL, TEXT32.DLL and H10DE.EXE (`test/h10de/h10de.c` and `fpu.asm`, built by
`scripts/s0-build.sh` into `out/s0/h10de/`). The startup list runs
H10DE.EXE, which is also its own child.

The build defines `OS2_PRUEBA_SENAL` for the monitor, os2, console, pipes,
time and `kal42_srvloop`. Production builds do not define it.

## Stop points

The guest arms a point with `DosAcknowledgeSignalException(0x5E5E0000 |
point)`. The test build takes that value and does not treat it as a signal
number. At the point, os2 attends one key of the session in the same turn
(`tecla_atender`), so nothing is synchronized by time.

| Point | Where | Who stops |
| --- | --- | --- |
| P1 (0x01) | the next VMCALL of the thread, after its exit and before the request is sent | monitor |
| P2 (0x02) | the next wait of thread 1 inside os2, right after its deferral | os2 |
| P3 (0x03) | the next VMCALL, after its reply and before the VM entry | monitor |
| P4 | thread 1 in a loop with no call; thread 2 asks for the key (0x10) | guest |
| P5 (0x05) | the next exit with reason 7, before `os2proc.signal_take` | monitor |
| P6 | the handler asks for the key before the acknowledgement, after it, or without it | guest |
| P7 (0x07, 0x17) | `DosWaitChild`: os2 ends the child at the deferral; the key before or after the reply | os2 |
| P7 (0x27, 0x37) | `DosExecPgm` (EXEC_SYNC): the key before or after the reply, at the end of the child | os2 |
| P8 (0x08, 0x18) | thread 2 calls `DosExit(EXIT_PROCESS)`; the key before or after the end is scheduled | os2 |
| P9 (0x09, 0x19) | the parent calls `DosKillProcess`; the key before or after the kill | os2 |

0x10 asks for one key now. 0x20 writes the state of the core for the process
on COM2 (`os2: prueba informe`).

## Output and checks

H10DE.EXE writes `S0 H10DE.<case> <field>=<value>` on COM1; the fields are
described at the top of `h10de.c`. Each server writes
`<server>: prueba diferidas= respondidas= descartadas= pendientes= marcas=`
on COM2 when a process ends. `scripts/h10c.py comprobar h10de` checks the
cases against `ESPERADO_E`, and the last line of each server against level 3:
deferred = answered + dropped, with none pending and no mark.

The real keys of the test go by the VNC of the VM on 127.0.0.1: a line for
`p3.con`, a Ctrl+C for `k1.loop`, `abc` and a Ctrl+C for `k2.read`, a line
for `k2b.read`, a Ctrl+C for `k3.kbd` (`KbdCharIn`, 95 [PROV]; Spec H10,
«Expectations that change in d2») and the key `k` for `k3b.kbd`. The bootfs
holds `TEXT32.DLL` for `KbdCharIn`.

`p1.write` and `p3.write` (d3, step 1) block `DosWrite` in a full pipe of
64 bytes. At P1 the pipe is full, so the write of 8 bytes gives 95 (rule 6)
and nothing enters. At P3 thread 2 takes 8 bytes one by one while thread 1
writes 72: the write waits in any order, and P3 comes after its reply, with
rc 0 and every byte once. After each case, a byte `z` written to the pipe
must come back alone. Neither case is observed in ArcaOS.

Every count of `DosRead` and `DosWrite` starts at `0xEEEEEEEE` before the
call (Spec H10, «Difference found in d3»): a count of 0 hid the difference
of d3. `DosRead` with 95 must write 0 (D-128, precision of 24 December 2026);
`p1.write` requires that `DosWrite` with 95 leaves it unwritten, which is the
current behaviour and is not observed in ArcaOS.

The checker also requires, on COM2, the access violation of the handler of
the child of `x1.nested` (`os2: excepcion ... numero=0xc0000005`) followed
by the end of that child with the first cause (`numero=0xc0010003`,
BUG-014).

## Known limits

- P2 with the neutral servers (console, pipes, time) has no stop point: a
  neutral server knows nothing of signals and has no test channel. The host
  walk of section 5, level 1, covers it; `k2.read` gives one real case for
  the console, but its order is not forced.
- P8 and P9 before the key: the child gets the signal while it starts to
  end; whether its handler runs is not observed, only its codes.
- `DosKillProcess` still ends a process at once (D-348, 9), so P9 does not
  test signal 3 sent by the kill.
