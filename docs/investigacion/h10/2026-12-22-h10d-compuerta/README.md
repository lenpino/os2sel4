# H10d, d1: step 0 and step 1 (the gate)

Summary: step 0 is done (38939f9). The gate of H10d (`docs/specs/H10.md`,
H10d, section 4) **fails** under its own criterion: in about 127 000
interruptions per run every general register, ESP, EIP, CS and every other
bit of EFLAGS equal the expected value, but the bit RF of EFLAGS is not a
function of the position. The agent stopped there, as section 4 says. On
review (22 December 2026) the user chose to treat the gate as failed until
the RF outside a `REP` is explained, and approved the exceptions of
`h10dctest` to the rules A2 and A3.

Labels: [OBS] observed in the logs of this directory; [INF] inferred;
[UNK] not known.

## Step 0

- [OBS] `test/os2exec/test_arranque.c`, `fallas_d203`, has the case of a file
  of one byte that is not M (`"a"`, APIRET 193). With the current code the
  suite passes (`paso0/p0-actual.txt`: `fallas_d203 ok`, 0 failures).
- [OBS] In a temporary copy where `firma_ajena` has `n >= 1` instead of
  `n >= 2`, the suite fails 2 checks, both from the new case
  (`paso0/p0-mutante.txt`: `test_arranque.c:1706` class 8 instead of 2,
  `test_arranque.c:1900` APIRET 191 instead of 193). The same copy without
  the new case passes (`paso0/p0-mutante-sin-caso.txt`). The copy was removed.
- [OBS] `scripts/test-host.sh` passed (`paso0/p0-test-host.txt`).
- [OBS] `out/baseline-H10-d1/` is a copy of `out/ci-mant-h10c-cierre/` (the
  green `ci.sh --run` on 49a13ed). Its `commit.txt` says that 49a13ed..38939f9
  change only documentation and the host test; the run was not repeated.

## Step 1: what was built

Test image `h10dc`, only in B (`scripts/build.sh B h10dc`,
`scripts/test-h10dc.sh B`); see `test/h10dc/README.md`. kernel/ is not
changed. The monitor gets the hooks only with `OS2_PRUEBA_COMPUERTA`
(`monitor/monitor.c`). The mechanism is the one of section 4: at each NOTIF
the monitor sets bit 2 of the primary controls in the PPC of the next
`seL4_VMEnter`; the exit with reason 7 gives every register; the monitor
clears the bit.

- Thread 2 of the monitor (priority 101, above the 100 of thread 1) waits
  50 to 300 µs and signals the notification of thread 1. This is how the
  interruptions come, not by a timer of the guest.
- Case 1 interrupts the guest; case 2 runs the same rounds without thread 2;
  case 3 is the negative control.
- The expected context is in `test/h10dc/arch/x86_64/esperado.c`; its host
  test (`test/h10dc/test_esperado.c`, added to `scripts/test-host.sh`)
  checks values by hand and that a change in each field, at each position,
  gives exactly that field.
- The x87 state is not visible to the monitor ([INF]: seL4 keeps the FPU of
  the guest itself, `vcpu_fpu_to_guest`, `kernel/seL4/src/arch/x86/object/vcpu.c`).
  It is checked through the result of phase A (FISTP, FNSTSW, FNSTCW,
  FSTP TBYTE), compared byte by byte between cases 1 and 2.

## Step 1: results of the last two attempts (7 and 8)

Logs: `intentos/intento7-serial.log` and `intentos/intento8-serial.log`. The
numbers are the lines `H10DC caso n`. Attempt 8 is the binary of the code
as it stands; attempt 7 differs only in that `compuerta.c` called
`seL4_Signal` instead of `transport_signal`, which does the same.

| Point | Measure | Case 1, att. 7 | Case 1, att. 8 | Case 3, att. 7 | Case 3, att. 8 |
| --- | --- | ---: | ---: | ---: | ---: |
| — | interruptions (NOTIF) | 127 063 | 126 934 | 7 184 | 7 222 |
| — | exits with reason 7 | 127 063 | 126 934 | 7 184 | 7 222 |
| 1 | checked captures, phase A | 100 042 | 100 019 | 5 036 | 5 034 |
| 1 | checked captures, phase B | 3 000 | 3 000 | 200 | 200 |
| 1 | checked captures, phase C | 3 000 | 3 000 | 200 | 200 |
| 1 | checked captures, phase D | 2 000 | 2 000 | 200 | 200 |
| 1 | captures at a position outside the table | 18 880 | 18 774 | 1 407 | 1 447 |
| 1 | captures with a difference outside RF | 0 | 0 | 1 | 1 |
| 1 | captures with a difference in any bit (`estrictas`) | 6 004 | 5 990 | 401 | 405 |
| 1 | captures whose RF breaks the rule below (`rf_regla`) | 5 | 0 | 0 | 5 |
| 2 | exits with an EIP different from the NOTIF | 0 | 0 | 0 | 0 |
| 3 | exits with reason 7 without a request | 0 | 0 | 0 | 0 |
| 3 | exits with the window control still on | 0 | 0 | 0 | 0 |
| 4 | captures at the hard positions | 141 | 141 | 141 | 141 |
| 4 | of them with a difference | 0 | 0 | 0 | 0 |

In case 3 the one difference outside RF is the capture altered on purpose.

- [OBS] Point 1 outside RF: in case 1 of both attempts no capture differs in
  EAX, EBX, ECX, EDX, ESI, EDI, EBP, ESP, EIP, CS or in a bit of EFLAGS
  other than RF. The field mask of the strict differences is `0x100`
  (EFLAGS only), and removing RF from the captured value leaves no
  difference other than those counted in `rf_regla`.
- [OBS] In attempt 8, case 1 passed every check (`H10DC caso 1 OK`) and the
  5 breaks of the RF rule came in case 3, so the run stopped there with
  `H10DC FALLA 3 RF fuera de su regla 0x5`. Case 2 passed.
- [OBS] Point 2: in 127 063 exits the EIP at the exit equals the EIP at the
  NOTIF. After `MOV SS` and after `POP SS` the EIP advances 3 bytes, the
  length of the `LEA ECX, [ECX+1]` that follows (`movss_delta=3`,
  `popss_delta=3`).
- [OBS] Point 3: case 2 had 0 interruptions, and the result block (256 bytes,
  x87 results included) is byte for byte the same as in case 1
  (`H10DC resultado igual`). The #DB of the TF loop (403), the CPUID (1)
  and the planned fault (1) are the same in both cases.
- [OBS] Point 4: the window came in the middle of `REP MOVSD` 2 999 times
  forward and 3 000 times backward with DF set; 2 001 times in 16-bit code
  (CS 0x000F); 134 times with TF set; 87 times right after `DosAllocMem`
  returned, with its APIRET in EAX; at the `VMCALL`, the `CPUID` and the
  faulting `MOV`, with no difference.
- [OBS] Negative control: in case 3 one bit of ESI of the 2 500th checked
  capture of phase A was flipped. The check found exactly 1 difference, in
  ESI only (`campos=16`, which is `CG_ESI`).

### The failure: RF of EFLAGS

- [OBS] In every capture in the middle of a `REP MOVSD` (phases B and C) the
  captured EFLAGS has RF (bit 16) set: 2 999 of 2 999 and 3 000 of 3 000.
  The expected EFLAGS of `esperado.c` has RF clear, so these are the 6 004
  strict differences minus the 5 below.
- [OBS] RF was also set outside a `REP`: in attempt 7, 5 captures of phase D
  in case 1, and in attempt 8, 5 captures of phase D in case 3. All of them are at
  CS:EIP 0x000F:0x01F1, in consecutive windows with no other exit between
  them (`seguidas=1` to `5` in the lines `compuerta diferencia`). In attempt
  8 the window just before the first of them was in the middle of the
  backward `REP MOVSD` (EIP 0x1017C, RF set), and the last exit that was not
  a window was the `VMCALL` G_ROUND at 0x1018C. In attempt 6 the same
  happened 3 times in phase A, at EIP 0x10066, the first iteration after
  the `VMCALL` G_BEGIN.
- [INF] RF stays set across consecutive windows because no instruction
  completes between them. Why it was set before the first window at
  0x000F:0x01F1 or at 0x10066 is [UNK].
- [INF] RF set in an interrupted `REP` is what the Intel manual describes for
  an instruction that will be resumed. This was not checked against the
  manual in this work; it has no entry in `docs/fuentes.md`.
- [OBS] Section 4 asks that EFLAGS be "a known function of the position".
  With RF included, the captured EFLAGS is not. So the gate fails.
- The rule for RF in `compuerta.c` (`rf_valido`: RF set in the middle of a
  `REP`, either value where the last fault exit came, clear elsewhere) was
  written by the agent after attempt 5, to separate the cases; it is not in
  the spec. The run reports both counts. Under the spec the gate fails with
  or without this rule.

## All attempts

| # | Change before the attempt | Result |
| --- | --- | --- |
| 1 | — | The boot stopped after `VTX unrestricted=1`: `h10dc` was missing from the S3 list of `roottask/CMakeLists.txt`. A bug of the test. |
| 2 | S3 list fixed | No line of the guest. Stopped by hand after 3 min. |
| 3 | Progress lines in the monitor | Same as 2, and no `compuerta inicio`. [INF] Thread 2 of the monitor, created at once with priority 101, spins with `seL4_Yield` waiting for sel4runtime (D-93, `lib/boot/boot.c`), which never yields to thread 1 at 100. A bug of the test. |
| 4 | Thread 2 created once thread 1 is running | Case 1 ran (127 351 interruptions). 6 004 differences; the first ones printed are only RF. |
| 5 | More counters and context of each difference | 5 994 differences; field mask 0x100; all in B and C, all with RF. |
| 6 | The RF rule and the strict count | 0 differences outside RF; 3 breaks of the rule in phase A. Case 1 stopped there. |
| 7 | A break of the RF rule in case 1 no longer stops cases 2 and 3; the window before each difference is printed | Cases 2 and 3 OK; 5 breaks of the rule in phase D; the run fails at the end with `H10DC FALLA 1 RF fuera de su regla 0x5`. |
| 8 | `transport_signal` instead of `seL4_Signal` in `compuerta.c` (rule A3) | Cases 1 and 2 OK; 5 breaks of the rule in phase D of case 3; `H10DC FALLA 3 RF fuera de su regla 0x5`. |

- Before attempt 3 the host test found a bug in `esperado.c` (EDI at the
  position after `POPFD` of phase A); it was fixed before any comparison in
  Fusion.
- The logs of every attempt are in `intentos/` (`intentoN-serial.log`, the
  serial port; `intentoN-test.txt`, the output of `scripts/test-h10dc.sh`).

## Checks

- [OBS] `scripts/ci.sh` without `--run`, second run, before the change of
  attempt 8: test-host, build-A, build-B and the static analysis pass
  (32 of 32 host test sets with ASan and UBSan). The architecture step fails
  with 7 problems. After attempt 8, `scripts/check-arquitectura.sh` gives 6:
  `h10dctest` links `os2sel4_lx`, `os2sel4_os2exec`, `os2sel4_os2exec_sel4`
  and `os2sel4_os2mem` (rule A2), and `h10dctest.c` calls `seL4_Recv` and
  `seL4_Reply` (rule A3). The test personality `s10ptest` has exceptions
  for the same six in `docs/reglas-arquitectura.toml`. The user approved
  the same exceptions for `h10dctest`, only for the test image in B; with
  them, `scripts/ci.sh` without `--run` passed every step
  (test-host, build-A, build-B, analysis and architecture; `out/ci/`).
- [OBS] The first run of `scripts/ci.sh` failed in the static analysis, from
  the host test of this step: the guest was assembled in the same line as
  the C files, and cppcheck reported a false positive in `test_esperado.c`.
  Both were fixed before the second run.
- api/ and idl/ are not changed, so I-13 asks for no rebuild.
- The run used VMware Fusion only; no ArcaOS session was open (VirtualBox:
  0 running VMs before each run).

## What is not known

- [UNK] Whether RF matters for d2. If the monitor saves the context with RF set
  and resumes it later, RF only suppresses an instruction breakpoint of the
  next instruction; os2sel4 sets no debug registers. This is not checked.
- [UNK] Whether the RF outside `REP` comes from VMware Fusion (nested VT-x) or
  from the processor; it was not run on another host.
