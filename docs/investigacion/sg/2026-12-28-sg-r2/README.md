# Spec SG, R2: results

`DosDelete`, `DosForceDelete`, `DosQueryPathInfo` and `DosQueryFileInfo` of
level 1 work in B, and the neutral operations in A and B. The code is
`0321f60`; the runs are of 28 December 2026 in the iMac of the promoter, with
the same files not committed there over `6973856`.

| Test | Result |
| --- | --- |
| `test-sgn.sh A` and `B` | 52 lines, all expected; A = B; host checker, 0 findings |
| `test-sg.sh B` | 874 data equal to ArcaOS; first run with 5 differences without a rule, classified below |
| `test-h10b.sh B` | every difference classified, as before R2 |

The host checker finds 0 errors in the disk that the image `sg` left.

`manifiesto.txt` is the COM1 of the run of `sg`. `contraste.txt` is the output of
`scripts/sg_contrastar.py` over it with the rules of this commit: no difference
is without a rule. The rules were changed after the run, so the run itself ended
with `rc=1`.

## Differences without a rule in the first run

- **`CON` (4 data).** `DosOpen("CON")` gives 110, and 0 in ArcaOS. `DosOpen` opens
  no device by its name: it is the gap F7 of `docs/specs/H9.md`, older than SG.
  `NUL` has the same cause. Class `pendiente`. The query of a device by its
  handle is checked by `stdout_file` here and by the console in `sgn`; the case
  `stdin` proves nothing (`review.md`, 1.3).
- **`i.ro_write write_rc` (1 datum).** The open of the read-only file fails with 5
  in both, and the file does not change in either. The probe then writes on
  handle 0, which a failed open leaves, and gets 0 in ArcaOS and 6 in os2sel4.
  The cause is in the image, by inference: its groups share one process, and
  `f.device` closed handle 0 before group i (`review.md`, 1.2). The class
  `entorno` and its reason in `diferencias.toml` are corrected in R3.

## Independent review

`review.md` found no defect in the code. It found faults in the evidence:

- Of the 874 equal data, about 492 are evidence of R2. The others are headers,
  preparation, and calls that are not implemented.
- `b.hidden` and `b.system` deleted normal files, because `DosSetPathInfo` is of
  R3. The review checked the delete of a hidden and system file on the host.
- After a delete that stops between the two copies of the FAT, a file that needs
  a cluster may get 26 until an external repair. Existing files are not
  damaged. D-334 (15) and D-323 already accept it.

The promoter approved R2 on 28 December 2026, subject to `scripts/ci.sh`. Before
R3 closes, by the same approval:

1. `SG.EXE` runs each group in its own process, and the reasons of the rules are
   corrected.
2. `HID.TXT` and `SYS.TXT` have their attributes in the contrast.
3. The contrast reads `K.TXT` of the second session, and the rule `prep` has fixed
   values.
4. `test_remove.c` has the cases of section 2.2 of the review.

## `scripts/ci.sh`

The five steps pass in the iMac, but not in one run. The first run passed
`test-host`, `build-A` and `build-B`, and failed in `analisis` because of I-13
(`docs/incidencias.md`). After the old images were rebuilt, `check-analisis.sh` and
`check-arquitectura.sh` ended with 0: no new finding. No versioned file changed
between both. The logs are in `out/ci-sg-r2-intento1/`,
`out/ci-sg-r2-analisis.log` and `out/ci-sg-r2-arquitectura.log`.

## Not verified in R2

- `DosSetPathInfo` and `DosSetFileInfo` are of R3, so the files of the probe had
  ARCHIVE and the date of D-325. The rules check those values in full.
- `scripts/ci.sh --run`, with every earlier test of B, is of R5.
