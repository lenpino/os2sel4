# Spec H10SH, round R1: the interpreter 0.2

30 December 2026. Base: `c012d98`. Spec: `docs/specs/H10SH.md`, section 4; D-355.

**Summary.** `H10SH.EXE` 0.2 has `DEL`, `REN`, `MD` and `RD`, and the five defects are
corrected. The promoter reviewed the round and asked for two corrections, which are done
(section 5) and give a new binary. With it, all the host tests pass, and so do `h10t`, `h10` and
`h10ds` in B. The keyboard tests during `TYPE` and at the question of
`DEL`, the ArcaOS session (R3) and the closing runs (R4) are pending.

## 1. Binary

| | 0.1 | 0.2 |
| --- | --- | --- |
| SHA-256 | `1d8a36c5bc235995b15035f2f2ae2216fee265e084334a2d7688bade29817c17` | `4734bb2f781521afb34067964ca00b44c559dbc84938ea269c3a91d892d8b3db` |
| Imports | 28 | 32: also 226, 259, 270 and 271 |

- The Open Watcom of `toolchain.lock`, installed in the cloud, gives the registered SHA-256
  for the source of 0.1. So the environment builds the same bytes as the container of the iMac.
- The first binary of this round, `07459e44…a631641`, is replaced by this one (section 5).
- The inventory of D-328 is in `inventario/`. No import is absent or provisional in `api/`.
- The SHA-256 is now written once, as `H10SH_SHA` of `scripts/h10t.py`. The three images use it.

## 2. Host tests

`test/h10sh/` runs the real `h10sh.c` over a simulated OS/2, with ASan and UBSan, and it is
part of `scripts/test-host.sh`. Its README explains the simulation.

- **Defects.** The tests of BUG-025, BUG-026, S1, S2, S3 and of the line that is too long
  fail with the source of 0.1 and pass with 0.2 (criterion 3).
- **Signals.** 10 575 sessions, with Ctrl+C at one point each, over 29 commands. No program
  stays alive, no handle stays open, and each line that was read is echoed. Only the line
  with the signal can stay undone, and then the interpreter says `interrupted` (criterion 4).
- **Writes.** Each write of six commands fails in four ways. A failure is always reported
  once, and nothing more is written (criterion 5).
- **`DEL`.** 0, 1, 64, 65 and 200 files; errors 1, 5, 21, 32 and 206 in the middle; every
  answer to the question.
- **Refused commands** make no call at all (criterion 6), and since the review they do not
  apply their redirections either (section 5).

## 3. Images

`h10t`, `h10` and `h10ds` compile for B with the new binary. `h10t` has one more session, S4:
`S4.TXT` has the four commands, a directory of 200 files, the question of `DEL` with `N` and
with `Y`, and the errors 2, 3, 5, 16, 18, 32, 87 and 251. Boot 2 lists what S4 left.
`esperado/SH4.TXT` was written from section 5 of Spec SG, before any run.

**Runs in B** (iMac, VMware Fusion, 30 December 2026, commit `c535028` without local changes;
binary with the SHA-256 of section 1). Each one passed in one run, without a `FALLA` line. The first
binary of the round had also passed the three, at commit `6c343c3`; its runs stay on the iMac.

| Test | Result | Run, in `~/os2sel4/out/h10sh-r1/os2sel4` of the iMac |
| --- | --- | --- |
| `test-h10t.sh B` | S1: 104 lines, equal to ArcaOS except `VER`, E1, E2 and E3; `SH2`, `SH3` and `SH4` (422 lines) equal to the expected bytes | `out/corridas/h10t/2026-12-30T085452-B` |
| `test-h10.sh B` | Passed | `out/corridas/h10/2026-12-30T085606-B` |
| `test-h10ds.sh B` | 111 of 111 checks | `out/corridas/h10ds/2026-12-30T085634-B` |

- The host checker found nothing on the three disks read after `h10t` (two boots) and `h10`.
- So the delete during a search and the errors of S4 are now observed in os2sel4. In ArcaOS they are not.
- `h10ds` tests Ctrl+C with the keyboard at the prompt and on a running program, and not during `TYPE`
  or at the question of `DEL`: that has only the host tests.
- The logs stay on the iMac and are not in the repository.

The full volume in `h10t` is not here. It is left for R2, because its expected error depends on I-20.

## 4. Precisions that the spec did not have

None changes a rule of the spec. The promoter approved the seven on 30 December 2026, and
asked to make the second one precise.

1. **The question of `DEL` comes before the redirections are opened.** So `DEL * > LOG` with
   `N` does not make or empty `LOG`, and the question and the echo of the answer stay on the console.
2. **`REN` also refuses, with 87, a first name that ends in `\`, `/` or `:`, and a name, the first or
   the new one, whose last component is exactly `.` or `..`.** The rule looks at the whole last
   component. `E:\SUB\..` is refused; `A.`, `..A` and `A..` are ordinary names and go to `DosMove`. The
   refused forms name no entry of the directory of the first name, where D-355 (3) keeps `REN`.
3. **A signal between the echo and `DosDelete` stops also a `DEL` of one name.** The spec says it
   only for a pattern. `MD`, `RD`, `REN` and `CD` finish their only call.
4. **A failed `DosRead` of the commands** gives `H10SH: read: error N` before the interpreter ends,
   and the part of a line that had arrived does not run. Version 0.1 ran it.
5. **A pipe whose redirection fails** says `H10SH: pipe: error N`. Version 0.1 said nothing.
6. **After Ctrl+C in a script, the next lines run,** as in 0.1. The spec asks that no line is lost.
7. **A line that is too long** is echoed up to its byte 512, before the message.

## 5. Corrections of the review

The review of the promoter, on 30 December 2026, found two faults in commit `6c343c3`.

1. **A refused command applied its redirections.** `REN A > KEEP` gave 87, but had already emptied
   `KEEP`, against criterion 6. Now `accepts()` looks at the arguments of an internal command before
   anything is opened. It covers the number of words of `DEL`, `REN`, `MD` and `RD`; the names of `REN`;
   `TYPE` without a name; `SET` without a name or without room; and `DIR` with a name that is too long.
2. **After a partial `DosWrite`, the rest was written without a look at the signal.** Now the output of
   a command looks at it before each next call, and says `H10SH: interrupted` if something was left. The
   exceptions are the prompt, the echo of a command and every text on handle 2, that is, the
   diagnostics and the question of `DEL`: they are always finished.

**Tests.** `refused_before_redirections` crosses 21 refused commands with five redirections over test
files. No file is made, and the existing one keeps its bytes. `parts_and_signals` makes each write
partial, with a signal at each point of the session, and checks that no write of the command starts
after the signal. It does the same with a console that takes half of each write, and checks that the
prompt, the echo and the diagnostics are whole. Both tests fail with the source of `6c343c3` and pass
with the corrected one. `test/h10sh/` now makes 2 648 098 checks, with 0 failures.

**What stays the same.** A command that is accepted and then fails, such as `TYPE` of a file that does
not exist or a program that is not found, has already opened its redirections, as in 0.1.

## 6. Not verified

- By keyboard: Ctrl+C during `TYPE` and at the question of `DEL`. They have only the host tests.
- The behaviour in ArcaOS of the new binary.
- `scripts/ci.sh` as a whole. The cloud ran `scripts/test-host.sh` and the builds of the three images.
- The closing run `scripts/ci.sh --run` asks for 30 GB free. The iMac had 11 GiB after these runs.
- What `DosWrite` leaves in the count with APIRET 95 stays [UNK]: the interpreter does not use it.

**PPC (D-186).** No new difference. **Extension.** Nothing is specific to x86. `ULONG` is now
`unsigned int` instead of `unsigned long`. It has 32 bits in the usual models of x86, x86-64 and ARM64,
but C does not promise it; since R2 the build stops if it has another size.
