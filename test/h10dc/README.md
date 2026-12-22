# h10dc: the gate of H10d

Image and host test of the gate of H10d (`docs/specs/H10.md`, H10d,
section 4): the monitor learns the registers of an interrupted guest by
entering again with interrupt-window exiting, so that the VM leaves before
the next instruction with reason 7 and every register. Only in B
(`scripts/build.sh B h10dc`, `scripts/test-h10dc.sh B`). Decisions: D-348,
D-349, D-106, D-223, D-310.

- `arch/x86_64/invitado.S`: the guest program. Phase A is a loop where every
  general register, ESP and EFLAGS are a function of EBP; B and C are
  `REP MOVSD` forward and backward (DF set); D is a 16-bit loop through the
  LDT selector 0x000F; E holds the hard positions (after a call with its
  APIRET in EAX, at a `VMCALL`, a `CPUID`, a fault, TF set, `MOV SS`,
  `POP SS`). The x87 state is checked through the result of A.
- `arch/x86_64/esperado.c`: the expected context at each position.
- `arch/x86_64/compuerta.c`: the instrumentation of the monitor, built only
  with `OS2_PRUEBA_COMPUERTA` (`monitor/monitor.c`). Thread 2 of the monitor
  signals the notification of thread 1 at pseudo-random times.
- `h10dctest.c`: the personality. Case 1 with interruptions, case 2 without
  (the result must be byte for byte the same), case 3 the negative control
  (one register of one captured context is altered on purpose and the
  check must find exactly that field; RF is altered for each rule of
  D-349).
- `test_esperado.c`: host test of `esperado.c` (`make -C test/h10dc run`).

RF of EFLAGS follows D-349: the comparison with `esperado.c` covers every
field and EFLAGS except RF, and RF is checked apart in every capture: the
window does not change it (`rf_ventana`), nothing changes it between an
exit and the next entry (`rf_escrito`), and every exit for `VMCALL` or
`CPUID` saves 0 (`rf_vmcall`). The counts of captures with RF = 1 at a
`REP` string instruction and elsewhere are `rf_dentro` and `rf_fuera`; I-14
records the RF outside a `REP`. Case 3 also alters RF on purpose, once for
each of the three rules. See `docs/investigacion/h10/2026-12-22-h10d-compuerta/`.
