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
  handle was compared with the standard input: 6 in both.
- **`i.ro_write write_rc` (1 datum).** The open of the read-only file fails with 5
  in both, and the file does not change in either. The probe then writes on the
  handle that the failed open left, and gets 0 in ArcaOS and 6 in os2sel4. Class
  `entorno`, by inference: that handle depends on the session.

## Not verified in R2

- `DosSetPathInfo` and `DosSetFileInfo` are of R3, so the files of the probe had
  ARCHIVE and the date of D-325. The rules check those values in full.
- `scripts/ci.sh --run`, with every earlier test of B, is of R5.
