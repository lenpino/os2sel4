# Spec H10SH, round R2: 82 for a new file without space for its directory (I-20)

30 December 2026. Base: `0fd14ae`. Spec: `docs/specs/H10SH.md`, section 5; D-355 (8).

**Summary.** A new file in a full subdirectory gives 82, as in ArcaOS, when no cluster is free.
The other cases keep 112. `H10SH.EXE` does not change. The host tests pass, and `h10t`
passed in B at the first attempt, with a full volume. Approved by the promoter on 30 December 2026.

## 1. The change

- `crear`, in `lib/files/fat16.c`, answers `DIRECTORY_FULL` instead of `NO_MEMORY` if the full
  subdirectory needs a cluster and the free count is 0. `DosOpen` already gives 82 for that status.
- No interface, error table or server changes. Nothing is written in any of the refused cases.

| Case | Result | Evidence |
| --- | --- | --- |
| New empty file, full subdirectory, no free cluster | 82 | Observed in ArcaOS, H10 R1 (`j2.crear`) |
| New file with a size, some free clusters but not enough | 112, as before | None in ArcaOS |
| Free clusters, but promised to other writers | 112, as before | Own rule (D-255) |
| `DosCreateDir` in a full subdirectory without space | 112, as before | None in ArcaOS |

**A case that the spec does not name.** A new file with a size (`cbFile` other than 0), in a full
subdirectory and with no free cluster, also stays at 112. `files` refuses the size before it asks the
FAT code for the entry. ArcaOS was observed only with size 0. The interpreter always asks for size 0. The promoter kept 112 as provisional, and the
ArcaOS session of R3 asks for it with `H10CB.EXE`.

## 2. Host tests

- `full_subdirectory_without_space`, in `test/files/test_dirs.c`: the rows of the table, with the count
  of free clusters known or not, and that nothing is written. It fails with the code before the change
  and passes with the new one.
- The last free cluster promised to a write gives 112. When the write has taken it, the answer is 82.
- With the entry of a deleted file, the new file is made without a cluster.
- `scripts/test-host.sh` passes whole. 71 images of A and B compile, and `check-arquitectura.sh` finds nothing new.

## 3. The full volume in `h10t`

The image has a third boot, on a disk that the host prepares full, with the names that `H10VOL.EXE`
leaves in ArcaOS. `S5.TXT` tries a new file by `ECHO` and by `TYPE`, `MD`, output without space, an append
inside the last cluster, and a deleted entry used again. The same script is for the ArcaOS session of
R3. `esperado/SH5.TXT` was written before any run. After the boot, the host checks the volume:
the directory did not grow, no refused name is there, and the file that fills the disk is the same.

**Run in B** (iMac, VMware Fusion, 30 December 2026, commit `2b8c639` without local changes):
`out/corridas/h10t/2026-12-30T094557-B` in `~/os2sel4/out/h10sh-r1/os2sel4`. The three boots ended, without
a `FALLA` line. `SH.TXT` and `SH2.TXT` to `SH5.TXT` equal what is expected. In boot 3 the volume had 1 free cluster
before and 0 after, and the host checker found nothing. The logs stay on the iMac.

## 4. Size of `ULONG`

The promoter asked for a check in the build, because C does not promise that `unsigned int` has 32 bits.
`h10sh.c` now stops the build if `ULONG` has another size. With `unsigned long` on a 64-bit
host, the build stops. `H10SH.EXE` keeps its SHA-256, `4734bb2f…d8b3db`, so its evidence of R1 stays valid.

## 5. Not verified

- `scripts/ci.sh` as a whole.
- In ArcaOS: `MD` in a full subdirectory without space (R3).
- By keyboard: Ctrl+C during `TYPE` and at the question of `DEL`. It is required before H10SH closes.

**PPC (D-186).** No new difference. **Extension.** The rule is in the FAT code. HPFS or JFS would answer the
same neutral status for their own directories.
