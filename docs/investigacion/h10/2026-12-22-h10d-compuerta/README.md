# H10d, d1: step 0 and step 1 (the gate)

Summary: step 0 is done (38939f9). The gate of H10d (`docs/specs/H10.md`,
H10d, section 4) **fails** under its own criterion: in about 127 000
interruptions per run every general register, ESP, EIP, CS and every other
bit of EFLAGS equal the expected value, but the bit RF of EFLAGS is not a
function of the position. The agent stopped there, as section 4 says. On
review (22 December 2026) the user chose to treat the gate as failed until
the RF outside a `REP` is explained, and approved the exceptions of
`h10dctest` to the rules A2 and A3. After the diagnosis of RF, D-349 restated point
1 (RF checked apart, by rules from the Intel SDM); under it the gate passed
five runs in a row (section «The gate under D-349»).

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

## Diagnosis of RF (after the review of 22 December 2026)

Asked by the user: find the first anomalous transition, separating three
layers, before any change of the monitor. The sources are in
`docs/fuentes.md` (row «RF of RFLAGS at the VM exits and interruptions of
the gate of H10d»): Intel SDM vol. 3B §19.3.1.1 and vol. 3C §26.1.2 and
§28.3.3. Nothing of the gate or of the monitor was changed; the
instrumentation only prints. It is not committed (see the end).

### Instrumentation

`compuerta.c` keeps a ring of the last 48 events of thread 1 and prints it
the first 6 times that one of these happens: a NOTIF with RF = 1 outside a
`REP MOVSD` after an entry with RF = 0 (`rf_notif`); a window exit with
RF = 1 outside a `REP MOVSD` after an entry or NOTIF with RF = 0
(`rf_salida`); an entry whose RFLAGS in the VMCS differs from that of the
exit before (`rf_escrito`); a break of the RF rule (`rf_regla`).

- VMCS layer: each fault exit with its reason, EIP, RFLAGS and
  interruptibility from the fault message (the kernel fills
  `SEL4_VMENTER_FAULT_RFLAGS_MR` with `vmread(VMX_GUEST_RFLAGS)`,
  `kernel/seL4/src/arch/x86/object/vcpu.c:1282`); each NOTIF with EIP and
  with RFLAGS and interruptibility read from the VMCS.
- Monitor layer: each entry after a fault exit, with EIP and RFLAGS read
  from the VMCS just before `seL4_VMEnter`. A write of EIP or RFLAGS by the
  monitor or by `compuerta.c` shows as a change from the exit before. The
  only write of RFLAGS in `monitor/` outside the first VMCS values is
  `aplicar_estado` (`monitor/monitor.c:1025`), the context path; the kernel
  writes RFLAGS only by `seL4_X86_VCPU_WriteVMCS` (`vcpu.c`, grep of
  `VMX_GUEST_RFLAGS`).
- Capture layer: `compuerta.c` takes RF from the same fault message as the
  rest of EFLAGS and compares it with the rule `rf_valido`, written after
  attempt 5 (RF = 1 in the middle of a `REP MOVSD`; either value at the EIP
  of the last exception or EPT exit seen by the monitor; 0 elsewhere).
- In the dumps the last event of a dump made from inside an exit shows
  `por=monitor` because who handled it is filled in after the dump.

### Runs

Three runs in Fusion with the instrumentation (`diagnostico-rf/`):

| Run | Result | `rf_notif` (cases 1 / 2 / 3) | `rf_salida` | `rf_escrito` | `rf_regla` |
| --- | --- | ---: | ---: | ---: | ---: |
| diag1 | `H10DC OK B` | 3 / 0 / 1 | 0 | 0 | 0 |
| diag2 | `H10DC FALLA 3 RF fuera de su regla 0x6` | 1 / 0 / 3 | 0 | 0 | 6 |
| diag3 | `H10DC OK B` | 1 / 0 / 1 | 0 | 0 | 0 |

- [OBS] Two of the three runs pass the gate as written: the RF outside a
  `REP MOVSD` fell at positions outside the table of `esperado.c`. Whether a
  run passes depends on where the interruptions fall.
- [OBS] `rf_escrito` = 0 in every case: at every entry after a fault exit,
  RFLAGS in the VMCS equals the RFLAGS of that exit. Neither the monitor nor
  `compuerta.c` changes RF.
- [OBS] `rf_salida` = 0 in every case: no window exit brought RF = 1 that the
  NOTIF before it, or the entry before it, did not already show. The window
  does not set RF.
- [OBS] In the 417 distinct lines of the dumps, the 37 exits with reason 18
  (VMCALL) all have RF = 0, as §28.3.3 says for an instruction that causes
  VM exits unconditionally (§26.1.2).
- [OBS] In every `rf_notif` the first layer that shows RF = 1 is the VMCS at
  the NOTIF, and the event before it is an entry with RF = 0 and no fault
  exit between them.

### Each case outside a REP

- **0x000F:0x01F1** (`JMP 0x5B:0x101F9`, the far jump from the 16-bit loop
  back to the flat code). [OBS] diag2, case 3, events 32102 to 32112:
  `VMCALL` G_ROUND at 0x1018C saves RFLAGS 0xA13 (RF = 0); the entry at
  0x1018F has 0xA13; the guest ends phase C and runs the whole 16-bit loop
  with no exit; the NOTIF at 0x000F:0x01F1 has RFLAGS 0x10246 (RF = 1); then
  three times in a row the window exit at 0x01F1 has 0x10246, the entry
  keeps 0x10246 and the next NOTIF is again at 0x01F1 with RF = 1. The far
  jump does not complete between three interruptions; RF stays 1 because no
  instruction starts (§19.3.1.1: RF is cleared at the start of the next
  instruction). This is the same pattern as attempts 7 and 8 (`seguidas` 1
  to 5 at 0x01F1).
- **0x100E2** (`STOS DWORD PTR ES:[EDI]`, the fill of the source block of
  phase B, one write per dword over 256 KB). [OBS] diag1, events 305366 to
  305375: `VMCALL` G_ROUND at 0x10087 with RF = 0; entry at 0x1008A with
  0x246; NOTIF at 0x100E2 with 0x10207 (RF = 1), a second NOTIF at the same
  EIP, the window exit at 0x100E2 with 0x10207; after re-entry the next
  NOTIF is at 0x100E3 with RF = 0, and the one after that again at 0x100E2
  with RF = 1. It happens in every run. It was not seen before because
  0x100E2 is not a checked position.
- **0x10066** (`PUSH EBP`, attempt 6). Not caught in the diagnosis runs.
  [INF] The same kind: the first iteration after `VMCALL` G_BEGIN, the first
  write to the stack page in that process.
- **0x101B4** (`REPE CMPSD`, the check of phase C). [OBS] One NOTIF with
  RF = 1. This is a `REP` string instruction; the instrumentation counted it
  because it knows only the two `REP MOVSD`. §19.3.1.1 gives RF = 1 for an
  interrupt after an iteration that is not the last.

### What explains RF = 1, and what does not

- [OBS] The layers of os2sel4 do not set it: the monitor writes no RFLAGS
  (`rf_escrito` = 0), the window does not (`rf_salida` = 0), and the VMCALL
  exits save 0 as the SDM says.
- [INF from the code of the kernel] seL4 handles only the exits for external
  interrupts itself (`handleVmexit`, `vcpu.c:1330`) and does not write
  RFLAGS there; §28.3.3 makes such an exit save the RF the guest had.
- [INF] By §28.3.3 the value 1 is saved, outside the IDT cases, only by an
  EPT violation, an EPT misconfiguration, an APIC access, a page-modification
  log-full or an SPP event, and for a fault-class exception delivered
  through the IDT (§19.3.1.1). In every case outside a `REP`, the instruction
  at EIP accesses memory (a far jump that reads a GDT descriptor, a store, a
  push) and is interrupted before it completes, sometimes several times. The
  explanation consistent with the SDM is an exit of that kind below seL4:
  VMware Fusion runs seL4 with nested VT-x, so an EPT violation of its own
  page tables for the guest of seL4 is invisible to seL4; the hardware
  saves RF = 1 (§28.3.3); Fusion resumes the instruction with RF = 1, and the
  external interrupt of seL4 arrives before the instruction starts, so the
  exit that seL4 sees keeps RF = 1 («the value RFLAGS.RF had before the VM
  exit»).
- [UNK] This cannot be observed from seL4: the exit below it leaves no trace
  in the VMCS of seL4. It is not verified on a host without nesting.
- [INF] Without nesting the same RF = 1 appears whenever the monitor itself
  re-enters after an EPT or a fault exit and an interruption arrives before
  the instruction starts; then the monitor sees the exit (the clause
  `rf_libre_eip` of `rf_valido`).

### Is the gate compatible with RF?

[INF] No. Point 1 asks that EFLAGS be a function of the position. RF is not:
by §19.3.1.1 and §28.3.3 it depends on the events since the last
instruction started (an iteration of a `REP`, a fault-like exit), and some
of those events are invisible to seL4 under nesting. The other bits of
EFLAGS, every register, ESP, EIP and CS were exact in every capture of the
eight runs that reached case 1 (attempts 4 to 8 and diag1 to diag3).

## State of the working tree

The instrumentation of the diagnosis (`compuerta.c`, `h10dc.h`,
`h10dctest.c`), the row of `docs/fuentes.md`, `diagnostico-rf/` and this
section are not committed: the user asked for the report before going on.

## The gate under D-349

On 22 December 2026 the user approved option (A), recorded as D-349, and
recorded the RF outside a `REP` as I-14 (to be verified in configuration C;
not a criterion for closing H10d). The diagnosis is committed in `5921ba0`.

### What changed in the test

- The comparison with `esperado.c` covers every register, ESP, EIP, CS and
  EFLAGS except RF, in the loop captures and at the hard positions
  (D-349 (1)). The rule `rf_valido` of attempt 5 is gone.
- RF is checked apart in every capture (D-349 (2)): `rf_ventana` counts
  window exits whose RF differs from the RF of the VMCS at the last NOTIF
  (2a); `rf_escrito` counts entries whose RF differs from that of the exit
  before (2b); `rf_vmcall` counts exits for `VMCALL` or `CPUID` with RF = 1
  (2c). Any of them above 0 fails cases 1 and 2.
- `rf_dentro` and `rf_fuera` count the captures with RF = 1 at one of the
  four `REP` string instructions of the program (`invitado_rep`: the two
  `REP MOVSD` and the two `REPE CMPSD`) and elsewhere. `rf_notif` counts the
  NOTIFs of I-14.
- The negative control (case 3) makes four alterations: one bit of ESI and
  RF in the 2 500th checked capture of phase A, RF as read at the next entry,
  and RF as seen at the next `VMCALL` exit. It passes only with exactly one
  difference (ESI) and exactly one count in each rule of RF.
- The trace of the diagnosis stays, printed only when a rule of RF breaks.

### Five runs in a row (`d349/`)

Every run ended `H10DC OK B`. Case 1:

| Run | Interruptions | Checked A / B / C / D | Differences | `rf_ventana` / `rf_escrito` / `rf_vmcall` | `rf_dentro` | `rf_fuera` |
| --- | ---: | --- | ---: | --- | ---: | ---: |
| ref1 | 127 491 | 100 023 / 3 000 / 3 000 / 2 000 | 0 | 0 / 0 / 0 | 5 995 | 3 |
| ref2 | 127 950 | 100 021 / 3 000 / 3 000 / 2 000 | 0 | 0 / 0 / 0 | 5 995 | 6 |
| ref3 | 127 395 | 100 026 / 3 000 / 3 000 / 2 000 | 0 | 0 / 0 / 0 | 5 997 | 5 |
| ref4 | 128 504 | 100 013 / 3 000 / 3 000 / 2 000 | 0 | 0 / 0 / 0 | 5 995 | 7 |
| ref5 | 128 105 | 100 026 / 3 000 / 3 000 / 2 000 | 0 | 0 / 0 / 0 | 5 998 | 5 |

- [OBS] In every run of case 1: 0 exits with reason 7 without a request, 0
  with the window still on, 0 EIP different from the NOTIF, and 141 captures
  at the hard positions with no difference.
- [OBS] Case 2 (no interruptions) gave the same result block as case 1 in
  every run, with the three rules of RF at 0.
- [OBS] Case 3 found, in every run, exactly the alteration of ESI and one
  count in each rule of RF (`alteradas=4`, `diferencias=1`, `campos=16`,
  `rf_ventana=1`, `rf_escrito=1`, `rf_vmcall=1`).
- [OBS] In ref4 one capture at a checked position of phase D had RF = 1
  (`rf_d=1`), the case that failed attempts 7 and 8; it passes now, so the
  result no longer depends on where the interruptions fall.

### The kernel warning of ref2 (added on 23 December 2026)

- [OBS] `d349/ref2-serial.log`, line 243, after `monitor: compuerta fin
  modo=2` and before `proc: fin pid=3`: `[decodeInvocation/643 … "child of:
  'rootserver'" @407fd6]: Attempted to invoke a null cap #3072.` The other
  five runs (ref1, ref3 to ref5 and the run of `ci.sh` integration on 22
  December 2026) do not have it. The gate passed in ref2.
- [OBS] Slot 3072 is `GEN_SLOT_DEFERRED(0)`
  (`out/gen-h10dc/include/gen_cspace.h`), the first slot of the deferred
  replies of a server. In the ELF of `time` of the current build of h10dc
  (`out/build-B-h10dc/servers/time/time`, the same source as ref2; the ELF
  of the run of ref2 itself was not kept), 0x407fd6 is in `x64_sys_send`.
- [INF] It is the known limit of D-252 (4): a deadline of `time` expires
  between `stop_thread` and `drop` at the end of the process of case 3, and
  `time` answers a thread already suspended. It has no other effect.
- Correction: the message of commit 7655dfc attributes the address to
  `seL4_CNode_CancelBadgedSends` of the root task. That was resolved in
  `roottask.elf`, but «child of: 'rootserver'» names a child thread, here
  the time server; the attribution of the commit message is wrong.
- `scripts/compare-baseline.py` has no mask for it: a run that has the
  warning differs from one that does not.
