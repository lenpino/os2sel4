# H10e, round e1: bounds check of FAT16, missing tests and the image h10t

Spec H10, H10e (sections 3, 4, 6 and 10); D-350. Round e1 only, authorized by
the promoter on 25 December 2026 (`3bd5985`). e2 has not started.

**Summary.** The four steps of e1 are done and `scripts/ci.sh --run` is green
at the first attempt. S1 differs from `SH.TXT` of R1 only in three lines, all
covered by E1 and E3. S2 and S3 equal their expected transcripts byte for
byte. No condition to stop was met. Six decisions of interpretation are listed
in section 7 for the review.

Labels: [OBS] observed in this round, with its file; [DOC] read in a document
of the project; [INF] inferred; [UNK] not known.

## 1. Commits

| Commit | Content |
| --- | --- |
| `0fc42e9` | Step 1: bounds check of FAT16 without `pos + n`, and its tests |
| `079bd1a` | Step 2: the comment of `unit_same_file` and the two missing cases |
| `6a7a92b` | Step 3: scripts and expected transcripts of S2 and S3, before the first run |
| `ab803c8` | Step 3: the image `h10t`, its launcher, scripts and host test |
| `3a08827` | Step 4: `h10t` in `run-B` and `build-B` of `scripts/ci.sh` |

## 2. Step 0: baseline and disk

- [OBS] `out/baseline-H10-e1/` is a copy of `out/ci` of the green closing run
  of I-8 on `8c14480`. How it was checked is in `evidencia/baseline-commit.txt`:
  its `resumen.txt` is equal to `ci-resumen.txt` of the closing of I-8; the
  162 SHA-256 of `cierre-sha256.txt` of I-8 verify with `shasum -c`; no file of
  `out/ci` is newer than `resumen.txt`; and `git diff --stat 8c14480 3bd5985`
  outside `docs/` is empty.
- [OBS] Free disk before the round: 42 GB. Before the closing run: 41 GB.
  Nothing was deleted. ArcaOS and the other VMs of VirtualBox were in
  `poweroff`, and `vmrun list` showed no VM running.

## 3. Step 1: FAT16 (section 6, 1)

**Change.** In `escribir` and `leer` of `lib/files/fat16.c`, a range is valid
if `pos <= size` and `n <= size - pos`. `pos + n` is computed only after the
check. A length of 0 keeps its result: a write of 0 bytes is OK from 0 to the
size and `INTERNAL` past it; a read of 0 bytes is OK at any position.

**Tests.** `pfs_bounds` in `test/files/test_fat16_escritura.c` calls the PFS
itself. The cases on a file of more than one cluster and on an empty file
follow the table of section 6. After every refused or empty write, the test
checks that `ram.escrituras` did not change and that the whole image is equal
to its copy. After every refused read, it checks that the buffer keeps its
filler `0xA5`. Each case runs under a limit of 10 s, by `SIGALRM`.

| Case | Before the change | After the change |
| --- | --- | --- |
| Valid limits: 0 and the size; `size - 1` and 1; 20 bytes over the border of two clusters | OK, exact bytes | OK, exact bytes |
| Past the end: `size` and 1; `size - 1` and 2; 0 and `size + 1` | `INTERNAL` | `INTERNAL` |
| Overflow, read: 2^64 - 1 and 1; 2^64 - 100 and 200 | OK (status 0), one read of the device each, buffer unchanged | `INTERNAL`, no read of the device |
| Overflow, write: the same two ranges | Did not end in 10 s; 185 597 044 reads of the device in the first case | `INTERNAL`, no access to the device, image unchanged |
| Length 0, write: `pos` from 0 to the size; `size + 1` | OK; `INTERNAL` | OK; `INTERNAL` |
| Length 0, read: 0, 1, the cluster size, the size, `size + 1`, `size + 10^6`, 2^64 - 100, 2^64 - 1 | OK, nothing copied | OK, nothing copied |
| Empty file: 0 and 0; 0 and 1, read and write | OK; `INTERNAL` | OK; `INTERNAL` |

- [OBS] Before: 157 606 checks, 8 failures, exit code 1
  (`evidencia/paso1/fat16-antes.txt`). The 8 failures are the four cases of
  overflow, two checks each. After: 157 606 checks, 0 failures, 2.7 s
  (`fat16-despues.txt`).
- [OBS] Section 6 says that a read with overflow «returns OK without
  copying». The test saw that, and also one read of the device in each case
  (`ram.lecturas` grew by 1).
- [OBS] The lines «falla en la escritura N» in both outputs belong to the
  existing test of power cuts. There are 76 of them in each output, and they
  are not failures of the test.
- [OBS] `scripts/ci.sh` without `--run`: green (`evidencia/paso1/ci-salida.txt`).

**Bytes written by FAT16.** [OBS] `test-h9c` (template, W and X), `test-h9cn`
(A and B), `test-h10b` (B) and `test-h10bn` (A and B) were run with the
change. The 19 SHA-256 of their disks, before and after each boot, are
equal to those of the closing run of I-8 with the same inputs
(`evidencia/paso1/sha-discos-comparacion.txt`). For example, the disk of
`h10b` after its boot is `17d42ba8…e20ea176` in both runs, and that of
`h10bn` is `3e91a1c4…09dfdd87` in both.

## 4. Step 2: missing tests (section 6, 2)

- The comment of «Growths that overlap» in `unit_same_file` said that the
  write of 1 byte by `h2` is refused and that `h1` still holds a unit. The
  write is accepted, because the byte already exists, and `h1` has already
  used its unit. The write of BC bytes that is refused needs a new unit, and
  none is free. BC is the size of a cluster.
- New case in `unit_same_file`: the same growth asked by two handles while the
  first still holds a reserved unit. `h2` is refused whole and grows nothing.
  The second chunk of `h1` then takes its reserved unit.
- New case in `unit_overflow`: a later chunk whose end cannot be represented.
  It writes and grows nothing, and the reservation goes back.

Attempts:

1. [OBS] The first version expected status OK for the later chunk, as for a
   first chunk. The result was `NO_MEMORY` (status 1), and that was the only
   failure (`evidencia/paso2/prueba-intento1.txt`).
2. [DOC] `lib/files/files.c` returns `NO_MEMORY` for every lack of space in a
   later chunk, including an end that cannot be represented, and cites D-334
   (14), precision of 14 December 2026. The expectation was corrected to
   `NO_MEMORY`. Result: 157 644 checks, 0 failures
   (`prueba-intento2.txt`). `scripts/ci.sh`: green (`ci-salida.txt`).

## 5. Step 3: the image `h10t` (sections 3 and 4)

The image, the launcher and the disk are described in `test/h10t/README.md`.

Attempts:

1. [OBS] `out/corridas/h10t/2026-12-25T170021-B`: both boots stopped after
   «VTX unrestricted=1», with no line of a server
   (`evidencia/h10t/intento1-salida.txt`). Its `roottask.elf` had 229 504
   bytes, against 1 095 816 for `h10b`. The cause was my error:
   `roottask/CMakeLists.txt` did not list `h10t` among the images that boot
   like S3, so the root task had no servers. I added it there.
2. [OBS] `out/corridas/h10t/2026-12-25T172302-B`: exit code 0, no line
   «FALLA» (`intento2-salida.txt`). `scripts/ci.sh` before the commit:
   green (`evidencia/h10t/ci-salida.txt`).
3. [OBS] In the closing run, `out/corridas/h10t/2026-12-25T190746-B`: the
   same result. Its outputs are in `evidencia/cierre/h10t/`.

**Files on the disk.** [OBS] After each boot, `H10SH.EXE`, both
`H10KID.EXE`, `G1\H10DA.DLL` and `SESION.TXT`, read from the image, have the
SHA-256 of `SHA256.TXT` of R1. `SESION.TXT` is the file of ArcaOS
(`afca58b6…fc95bf0a`).

**Host checker.** [OBS] After boot 1: 0 findings, 83 files, 5 directories.
After boot 2: 0 findings, 84 files, 5 directories. FAT1 equals FAT2 after
both boots.

**S1 against `SH.TXT` of R1.** [OBS] 104 lines. Three lines differ
(`evidencia/cierre/h10t/s1-diferencias.txt`), the same in both green runs:

| Line | ArcaOS | os2sel4 | Rule |
| --- | --- | --- | --- |
| 22 | `2026-12-17 20:27          20 SAL.TXT` | `1980-01-01 00:00          20 SAL.TXT` | E1 |
| 71 | `reader_reads=2` | `reader_reads=3` | E3: at least 2 |
| 73 | `reader_max=3000` | `reader_max=2000` | E3: from 1 to 3000 |

[OBS] For E2, the lines of `sh.w` and `sh.r` came in the same order as in
ArcaOS. For E3, the total (3000), the last APIRET (0) and the last count (0)
are equal to ArcaOS. No rule was added.

**S2, expected and obtained (equal byte for byte, 36 lines, 1136 bytes).**

```
[C:\H10R1]E:
[E:\]H10AUNO uno dos
S0 H10A.uno dll=0x010A0D11
S0 H10A.uno modulo_rc=0
S0 H10A.uno modulo="E:\x5CH10AUNO.EXE"
[E:\]H10ADOS segundo programa
S0 H10A.dos modulo_rc=0
S0 H10A.dos modulo="E:\x5CH10ADOS.EXE"
S0 H10A.dos args="segundo programa"
[E:\]C:
[C:\H10R1]CD
C:\H10R1
[C:\H10R1]H10KID cd s2.cd \H10R1\F 5
S0 H10KID.s2.cd kid_cd_rc=0
S0 H10KID.s2.cd kid_disk_rc=0
S0 H10KID.s2.cd disk_rc=0
S0 H10KID.s2.cd disk=5
S0 H10KID.s2.cd dir_c="H10R1\x5CF"
S0 H10KID.s2.cd dir_c_rc=0
S0 H10KID.s2.cd dir_e=""
S0 H10KID.s2.cd dir_e_rc=0
[C:\H10R1]CD
C:\H10R1
[C:\H10R1]CD E:
E:\
[C:\H10R1]ECHO lleno> E:\H10R1\LLENO\NUEVO.TXT
H10SH: cannot open E:\H10R1\LLENO\NUEVO.TXT: error 82
[C:\H10R1]ECHO x | H10KID r s2.interno > E:\NOPIPE.TXT
H10SH: an internal command cannot be used in a pipe
[C:\H10R1]TYPE E:\NOPIPE.TXT
H10SH: TYPE E:\NOPIPE.TXT: error 110
[C:\H10R1]SET H10VAR=0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZabcdef
[C:\H10R1]H10KID env sh.eco H10VAR | PIPES H eco > E:\ECO.TXT
E:71[C:\H10R1]TYPE E:\ECO.TXT
O:S0 H10KID.sh.eco kid_env="0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZabcdef"
[C:\H10R1]EXIT
```

- [OBS] `E:\ECO.TXT` holds `O:` and the line of `H10KID` with its CR LF:
  73 bytes, equal to `test/h10t/esperado/ECO.TXT`. The line of `H10KID` has
  71 bytes with its CR LF, under the 78 that `PIPES.EXE` copies, and the
  count on handle 2 is `E:71`.
- [OBS] After boot 1, the host saw that `E:\NOPIPE.TXT` and
  `E:\H10R1\LLENO\NUEVO.TXT` do not exist, and that the cluster of
  `E:\H10R1\LLENO` is equal to the one before the boot.

**S3, expected and obtained (equal byte for byte, 24 lines, 758 bytes).**

```
[C:\H10R1]TYPE E:\SAL.TXT
line one
line two
[C:\H10R1]DIR E:\SAL.TXT
1980-01-01 00:00          20 SAL.TXT
1 file(s) 20 bytes, 0 dir(s)
[C:\H10R1]TYPE E:\KID.TXT
S0 H10KID.sh.salida kid_module_rc=0
S0 H10KID.sh.salida kid_module="C:\x5CH10R1\x5CH10KID.EXE"
S0 H10KID.sh.salida disk_rc=0
S0 H10KID.sh.salida disk=3
S0 H10KID.sh.salida dir_c="H10R1"
S0 H10KID.sh.salida dir_c_rc=0
S0 H10KID.sh.salida dir_e=""
S0 H10KID.sh.salida dir_e_rc=0
[C:\H10R1]DIR E:\KID.TXT
1980-01-01 00:00         285 KID.TXT
1 file(s) 285 bytes, 0 dir(s)
[C:\H10R1]TYPE E:\ECO.TXT
O:S0 H10KID.sh.eco kid_env="0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZabcdef"
[C:\H10R1]DIR E:\ECO.TXT
1980-01-01 00:00          73 ECO.TXT
1 file(s) 73 bytes, 0 dir(s)
[C:\H10R1]EXIT
```

[OBS] `E:\SAL.TXT`, `E:\KID.TXT` and `E:\ECO.TXT`, read from the image after
boot 2, have the expected bytes and are equal to those after boot 1.

**Test of the checks.** [OBS] `test/host/test_h10t_contraste.py`, 6 tests,
passes in `test-host`: a changed line, a missing line, an extra line, a CR LF
changed to LF, and a changed byte of `ECO.TXT` (first, middle and last byte)
fail; each of E1, E2 and E3 rejects a value outside its rule. `test-host`
ran 475 Python tests instead of the 469 of the baseline.

## 6. Steps 4 and 5: `scripts/ci.sh` and the closing

- [OBS] `scripts/ci.sh --run` on `ab803c8` plus the change of step 4, which
  was committed after the run as `3a08827`: green at the first attempt, from
  18:06:46 to 19:08:33 of 25 December 2026 (`evidencia/cierre/ci-salida.txt`,
  `ci-resumen.txt`). The diff of `scripts/ci.sh` that ran has the same
  SHA-256 as the committed one (`7ed65425…21eaa0ff`).
- [OBS] Late waits: six warnings, all of class `irq_tardia`: `B-h10cn`
  (`edad_ms` 12 371), `B-h10dc` (12 396), `B-h7` (13 200), twice `B-s12n`
  (11 446) and `B-s6b` (12 231). The closing run of I-8 had five, in
  `B-h10cn`, `B-h10dc`, `B-h7` and twice `B-s12n`. `B-s6b` is new here. None
  was in `h10t`. I-8 was not reopened, and nothing was changed for it.
- [OBS] `scripts/compare-baseline.py out/baseline-H10-e1/serial
  out/ci/serial`: 120 files, 113 equal after the rules and 7 differ
  (`evidencia/cierre/baseline-veredictos.txt`, one verdict per file). The
  SHA-256 of the whole output (`out/h10e-e1/cierre-baseline.txt`, not
  versioned) is `9194ac368d19373b8fae333df0c7d066a26ddcd94f5ac35682bd3cabdc1cb30d`.
  The excerpts of the differences are in `evidencia/cierre/baseline-dif.txt`.
  All seven are categories known from the closing of I-8:
  - `A-h6s.com1.log`: line 8, the dump of the screen, with another length
    (2 773 654 and 2 892 950 characters; not copied).
  - `A-h9a.com2.log` and `B-h9a.com2.log`: cycles of `H9A medida` and the
    `id` of the boot.
  - `B-h6b.com2.log`: the `ns=` of `monitor: ldt cerrojo`.
  - `B-h6bk.com2.log`: the time stamp bytes of `VIOKBD.car_*`. The output of
    `compare-baseline.py` shows only the first lines of this difference.
  - `B-h10c.com1.log`: the last bytes of `info` of `a2.key` and `a3.key`, and
    the `ms=` values of `H10LEE`.
  - `B-h10de.com1.log`: the last bytes of `info` of the key `k3b`.
- [OBS] `B-h6s.com1.log` differed in the closing of I-8 and is equal now.
- [OBS] The three files of `h10t` (`B-h10t.com1.log`, `com2.log` and
  `vmware.log`) are new and have no counterpart in the baseline;
  `compare-baseline.py` does not list files that exist only in the new run.
  Every file of the baseline has its counterpart.
- [OBS] SHA-256 of the binaries: `evidencia/cierre-sha256.txt`. It holds 36
  values for the 18 images of A, 138 values for the 46 images of B
  (`kernel.elf32`, `roottask.elf` and `os2sel4.iso`), and 10 binaries of the
  guest used by `h10t`. The binaries of the images were modified between
  18:20:08 and 18:27:48, within the run (`cierre-sha256-tiempos.txt`).
- [OBS] `H10T.EXE` is `2a3de8af…4e1e02d6`; `H10SH.EXE` is `1d8a36c5…29817c17`,
  the binary of D-350 (1).
- [OBS] The disk of `h10t` has the same SHA-256 in both green runs: before
  `cda496e9…edf13f29`, after boot 1 `28c27b97…d1013c3a`, after boot 2
  `4d321ab5…4b322937`. `kernel.elf32` and `roottask.elf` of `B-h10t` are
  also equal in both builds, but `os2sel4.iso` is not (`35c10721…` and
  `92bc3482…`). [INF] The ISO holds a date of the build. [UNK] I did not
  compare the ISOs byte by byte.

## 7. Decisions of interpretation, for the review

1. **Programs of S2.** [INF] Section 4 asks for «two different LX programs run
   from `E:`, one of them with a DLL of its own directory, with arguments». I
   used `H10AUNO.EXE`, with `H10ADLL.DLL` in its own directory, and
   `H10ADOS.EXE` with arguments, from H10a, all at the root of `E:`. The
   session runs them with `E:\` as the current directory, because `LIBPATH`
   starts with `.`, which is the current directory of the child (D-344, 6).
2. **`build-B`.** [INF] Step 4 says to add only `h10t` to `run-B`. `run-B`
   needs the image of `h10t`, so `h10t` also entered `VARIANTS_B`, as the
   earlier exceptions did with their builds. The comment of the exception
   names both.
3. **Step 2, status of the later chunk.** [DOC] The test expects `NO_MEMORY`,
   from the code and D-334 (14). Section 6 asks for the case «with status and
   release», but it does not name the status.
4. **The boot of `h10t`** is chosen by whether `C:\H10R1\SH.TXT` exists, as
   `H9CR3.EXE` does, because the startup list carries no arguments.
5. **`PIPES.EXE`** is in `C:\H10R1`, the current directory of the session,
   because the image has no `PATH`.
6. **Listing of the disk.** [OBS] The lines of `disco.txt` of each run start
   with `h10b:`, because `scripts/h10t.py` reuses the class `Disco` of
   `scripts/h10b.py`. Only the prefix is affected.

## 8. Was `h10ds` needed?

No. [DOC] Section 10 of H10e asks for `h10ds` at the closing of e2, and after
H10 when `console`, `pipes`, `time`, `objects`, `proc`, `os2`, `lib/srvloop`,
the monitor, `DOSCALLS.DLL`, the generated code, seL4, the compilers or
`H10SH.EXE` change. [OBS] e1 changed `lib/files/fat16.c`, which belongs to
`files`, tests, scripts, the build of the new image and its launcher. None of
those is in the list, and `H10SH.EXE` keeps its SHA-256. `h10ds` was not run.

## 9. What was not checked

- [UNK] No new session of ArcaOS was made, by D-350 (3). ArcaOS has not
  checked a volume written by `H10SH.EXE` in os2sel4. The host checker is of
  the project and can share a wrong reading of the format with `fat16.c`.
- [UNK] The bytes that FAT16 writes were compared only on the disks of
  `h9c`, `h9cn`, `h10b` and `h10bn`.
- [UNK] Ctrl+C is not in `h10t`, because its handle 0 is a file (section 5).
- [UNK] `h10t` has no baseline of its own yet. Its first closing run is this
  one.
- [UNK] I did not check whether the step `analisis` covers `h10t.c`. It is
  code of the guest, compiled with Open Watcom.
- The three defects of `H10SH.EXE` of I-15 were neither reproduced nor
  corrected, as step 3 says.

## 10. Evidence

`evidencia/` holds `baseline-commit.txt`; `paso1/` (the test before and after
the change, the comparison of the disks, `ci.sh`); `paso2/` (both attempts,
`ci.sh`); `h10t/` (both attempts, `ci.sh`); `cierre/` (the output and summary
of `ci.sh --run`, the verdicts and excerpts of the comparison with the
baseline, and in `cierre/h10t/` the transcripts, summaries and SHA-256 of the
run of `h10t`); `cierre-sha256.txt` and `cierre-sha256-tiempos.txt`.
