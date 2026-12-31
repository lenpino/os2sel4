# Spec H10SH, round R3: contrast with ArcaOS, and Ctrl+C from the keyboard in B

30 December 2026. Spec: `docs/specs/H10SH.md`, section 7; D-355.

**Status:** approved by the promoter on 30 December 2026, from the report and without repeating the tests.

**Summary.** The interpreter behaves the same in ArcaOS and in os2sel4. One line differs, and it belongs to
File Services: `MD` in a full subdirectory without space gives 82 in ArcaOS and 112 in os2sel4. `DosOpen` with an
initial size has the same difference. The promoter approved the correction to 82 before R4; section 10 has it. Sections 5 and 6 describe os2sel4 before it.

## 1. Ctrl+C in os2sel4

`scripts/test-h10k.sh B` (`test/h10k/README.md`), with the same `H10SH.EXE` (`4734bb2f…d8b3db`). The run is in
`~/os2sel4/out/h10sh-r1/os2sel4/out/corridas/h10k/2026-12-30T101101-B`, commit `a20a305`; the logs stay on the
iMac.

| Case | Result |
| --- | --- |
| Ctrl+C at line 300 of `TYPE` | Stopped after line 384 of 65 536, with `H10SH: interrupted` |
| Ctrl+C at line 8000 of `TYPE` | Stopped after line 8064, with the same message |
| Ctrl+C at `(Y/N)?` of `DEL` | `H10SH: interrupted`; the five files keep their bytes |
| `Y` without Enter, and Ctrl+C | The same |
| Control: `Y` and Enter | The five files are deleted |
| After every case | The next command answers. `EXIT` ends with code 0. The host checker finds nothing |

**The first run failed because of the test** (`out/corridas/h10k/2026-12-30T100325-B`, commit `3fa9a04`). The behaviour was the same,
but the test expected no message, and section 4.5 of the spec asks for `H10SH: interrupted`. Only the test was
corrected. `H10SH.EXE` did not change.

`scripts/test-h10.sh B` also passed, with the new directory `E:\CTRLC` on its disk
(`out/corridas/h10/2026-12-30T101151-B`).

**What it does not show.** The key comes from the VNC server of the VM, and not from a physical keyboard. The
demonstration by hand of `h10` has the two cases, in steps 14 and 15; section 11 has its result.

## 2. `DosOpen` with an initial size

`H10CB.EXE` (`test/h10/h10cb.c`) asks for it in the same ArcaOS session, after `H10VOL.EXE`:

- `lleno`: a new file of 0, 1, 2048, 2049 and 65 536 bytes in the full subdirectory without space, and the same
  sizes in the root, as control.
- `resto`: the same sizes in the full subdirectory with one free cluster more, which is not enough for the file and the directory.

Before the session, 112 was provisional (D-355, 8). The probe runs only in ArcaOS: it imports `DosQueryFSInfo`, which
os2sel4 does not have.

## 3. What the 82 of H10 R1 covers

`j2.crear` created a file of size 0. `DosQueryFSInfo` still reported one free unit, which ArcaOS did not give to any
file: one unit was refused in the root with 112 just before. So the evidence covers a new file without an initial
size on a volume that gives no more units. D-355 (8) and section 5 of the spec now say only that.

## 4. The session

The promoter ran it on 30 December 2026 in ArcaOS (`VER`: 4.50; `DosQuerySysInfo`: 20.45). The outputs are in
`arcaos/salida/`, without edits; their SHA-256 are in `arcaos/salida-sha256.txt`. `arcaos/registro-promotor.md` has what
the screen showed, and `arcaos/disco.txt` the directories of the disk, read by the host.

**It is complete.** The 11 files are there, and the probes and transcripts have their end lines. The 18 files of the session,
with `H10SH.EXE` (`4734bb2f…d8b3db`) among them, still had their SHA-256 after it.

**The disk is consistent.** The host checker finds nothing (154 files, 6 directories), and the two FATs are equal.
`CHKDSK` lists no error before or after. As in H10 R1, it counts 1 available unit where the FAT has 16 free
clusters; the cause is still not known.

**An earlier text of `RUN2.CMD` on the screen changed nothing.** `CHK1.TXT`, the first output of the good `RUN2`, counts 13
files and 4 directories: exactly the template, what `RUN1` leaves and `CTRLC`. `H10VOL` then started with the same 63 570 units, and
created its files and directories with 0. If a part of `RUN2` had run before, they would have existed.

## 5. The contrast

The differences accepted before the session are in `arcaos.md`, section 6. No rule was added after it.

| Output | Compared with | Result |
| --- | --- | --- |
| `SH.TXT`, 104 lines | `SH.TXT` of H10 R1 | Equal, except `VER` and the dates, accepted before |
| `SH4.TXT`, 422 lines | `test/h10t/esperado/SH4.TXT` | Equal, except the dates, accepted before |
| `SH5.TXT`, 27 lines | `test/h10t/esperado/SH5.TXT` | **One different line**, not accepted: `MD SUBF\SUB` |
| `VOL3.TXT` | `VOL.TXT` of H10 R1 | Every return code is equal; the free units and the sizes that follow from them vary with the content of the disk |
| Ctrl+C during `TYPE` | `test-h10k` in B | Equal: it stops, with `H10SH: interrupted` |
| Ctrl+C at the question of `DEL`, without and with `Y` | `test-h10k` in B | Equal. `K1.TXT` and `K2.TXT` are the same, with the five files |
| Ctrl+C on a running program | `test/h10/imagen/README.md`, step 12 | Equal: `codeTerminate=3 codeResult=0` |
| Ctrl+C at the empty prompt | `test/h10/imagen/README.md`, step 11 | Not observed in R3. Equal in the session of 31 December 2026, for R4 |

The comparison of `SH4.TXT` and `SH5.TXT` is with the expected files, which `h10t` gave in B. So `DEL` of 200 files of one directory during
its own search is the same in both systems, and so is the order of `DIR` after it.

## 6. A full directory on a volume without space

`s.0` repeats the 82 of H10 R1, so the state is the right one and the other cases count.

| Case | ArcaOS | os2sel4 | Result |
| --- | --- | --- | --- |
| `DosOpen`, new file of size 0, full subdirectory | 82 | 82 | Equal |
| `DosOpen`, new file of 1, 2048, 2049 and 65 536 bytes, full subdirectory | 82 | 112 | **Different** |
| `DosCreateDir`, full subdirectory | 82 | 112 | **Different** |
| `DosOpen`, new file of size 0, root with free entries | 0 | 0 | Equal |
| `DosOpen`, new file of 1 to 65 536 bytes, root with free entries | 112 | 112 | Equal |
| `DosCreateDir`, root with free entries | 112 | 112 | Equal |
| `DosOpen`, 65 536 bytes, full subdirectory, one usable cluster | 112 | 112 | Equal code; the disk differs, see below |
| `DosOpen`, one cluster of data, full subdirectory, one usable cluster | | 112 | **Not observed**: the case before had already extended the directory |

The column of os2sel4 comes from `SH5.TXT` of `h10t` in B for `MD` and for size 0, and from the code and the host tests of `lib/files` for the rest.
`H10CB.EXE` cannot run there, because it imports `DosQueryFSInfo`.

**What it means [INF].** ArcaOS first looks for the place of the name in the directory. If there is none, it answers 82, whatever
the size and whether it is a file or a directory. The space of the data comes after, with 112. os2sel4 checks the space of
the data first (`lib/files/files.c`), and `DosCreateDir` asks for all its clusters at once (`lib/files/fat16.c`).

**The effect on a program.** The file or the directory is not created in either system. Only the code differs: a program
that tells «the disk is full» from «it cannot be made» takes another path.

**The disk after the case with one usable cluster.** ArcaOS extended the directory, and then refused the file: the free units went from 2 to 1, and
`SUBF` kept two clusters. os2sel4 refuses without writing (D-255, 3). The code is the same. A program can see it only in the
free space, and in that the next new name in that directory fits. The promoter approved to keep the rule of os2sel4, as an observable difference (Spec H10SH, 5).

## 7. What the documentation says

Consulted on 30 December 2026 with the MCP `os2-library` 1.5.0, index generation `sha256:516e86b7…367e`, read only.
**No source was located that says which code belongs to a full directory on a full volume.** The observation of ArcaOS is
the only evidence.

| Source | What it gives |
| --- | --- |
| `cp1.inf`, `DosOpen` (`toc:764`, quality «suspect») | Lists 82 and 112 among its return codes, without saying when each one applies |
| `cp1.inf`, `DosOpen`, `cbFile` (`toc:766`, «suspect») | The size is a recommendation; the open can succeed if it cannot be allocated whole |
| `cp1.inf`, `DosCreateDir` (`toc:209`, «suspect») | Lists neither 82 nor 112, and refers to the full list of errors |
| `os2powerpc/APIREF.INF`, `DosCreateDir` (`toc:1020`, «unverified») | The same list, without 82 or 112 |
| `cp2.inf` (`toc:657`, `toc:658`, «unverified») | 82: the directory entry cannot be made. 112: not enough space on the disk |
| `misc/fatspec.pdf` | Nothing located about a subdirectory that cannot grow; the document was not read whole |
| Approved PPC cards | None of the 13 deals with it. The nearest are PPC-FS-001 (RE-C) and L1-T01 (RE-C) |

The general meaning of 82 in `cp2.inf` agrees with the observation: what fails is the entry in the directory [INF].

**A text to verify:** `cbFile` as a recommendation. In this session ArcaOS refused every size that did not fit, with 112, and
os2sel4 does the same.

## 8. Proposal, approved by the promoter on 30 December 2026

1. Correct both cases to 82, in File Services and not in the interpreter: a full directory that cannot be extended because no cluster is free
   answers 82 before the space of the data is checked, for a file of any size and for a directory. Free clusters that are only promised to other writers stay at 112 (D-255).
2. `test/h10t/esperado/SH5.TXT` changes with that correction, and not before. Until then it is what os2sel4 does today.

`H10SH.EXE` would not change, so its SHA-256 and this session stay valid.

## 9. Not verified

- Ctrl+C at the empty prompt in ArcaOS. Observed later, in R4, on 31 December 2026, and equal to os2sel4: `arcaos/registro-promotor.md`, third session.
- `scripts/ci.sh` as a whole, which belongs to R4.

## 10. The correction

**Order of the promoter:** update D-355 (8), the spec and the expected tests with the evidence of ArcaOS; keep D-255, the
separation of LFS and PFS, and the integrity of the volume; repeat the full volume on the iMac; and check that `H10SH.EXE` keeps its SHA-256.

| Requirement | How it is met |
| --- | --- |
| 82 for `DosCreateDir` | `make_dir` (`lib/files/fat16.c`) uses the same rule as `crear`: 82 only if the free count is 0 |
| 82 for a file with a size | When the space refuses the size of a new file, the LFS asks the PFS whether the directory can take the name (`entry_fits`, `lib/files/pfs.h`) |
| D-255 | The free space, the reservations and `keep` do not change. A cluster that is free but promised gives 112 |
| LFS and PFS | The LFS orders two checks and does not know clusters or entries. The query is internal: no IDL, no public interface. `ram` and `bootfs` leave it empty |
| Integrity | The query only reads. Every refusal is checked with no write to the disk and no identity left in use |

**Host tests** (`full_subdirectory_without_space`, `test/files/test_dirs.c`). They fail 15 times with the code before the correction, and pass now:

- sizes 1, 2048, 2049, 65 536 and 4 294 967 295, and a new directory, in the full subdirectory: 82;
- the same in the root, and in the subdirectory after a delete frees an entry: 112;
- one free cluster promised to a write: 112; when the write has taken it, 82;
- one free cluster that is not promised, not enough for the directory and the data: 112, and nothing is written;
- a failure of each read of the request: `IO_ERROR`, and never 82 or 112 by mistake.

Every suite of `scripts/test-host.sh` passes in the cloud. The container stopped before the end, so the last three groups
(`h10d`, `h10sh` and the count of sanitizers) ran apart, over the same tree. `check-arquitectura.sh` finds nothing new.

`test/h10t/esperado/SH5.TXT` changes in one line, and is now equal, byte by byte, to `SH5.TXT` of ArcaOS.

**The full volume, again in B** (iMac, VMware Fusion, 30 December 2026, commit `e100b93` without local changes; runs under
`~/os2sel4/out/h10sh-r1/os2sel4/out/corridas/`, logs on the iMac):

| Test | Run | Result |
| --- | --- | --- |
| `scripts/test-h10t.sh B` | `h10t/2026-12-30T192919-B` | Code 0, no `FALLA` line |
| `scripts/test-h10.sh B` | `h10/2026-12-30T193048-B` | Code 0, no `FALLA` line |

- The `SH5.TXT` read from the disk, the expected one and the one of ArcaOS have the same SHA-256, `cf09daaf…e17f179b`.
- The host checker finds nothing after any of the four boots, and the two FATs are equal.
- On the full volume, 1 cluster was free before and 0 after: the transcript takes it. `SUBF` keeps its single cluster, no refused name is there, and the file that fills the disk is the same.
- `H10SH.EXE` keeps its SHA-256, `4734bb2f…d8b3db`, in the build and on the disk after each boot.

**Not covered in B:** a file with an initial size. `H10CB.EXE` cannot run in os2sel4, and the interpreter always asks for size 0. The host tests
cover it down to the status `DIRECTORY_FULL`, which `DosOpen` turns into 82 by the same path that `h10t` runs with size 0. The promoter asked for the case in B before R4 closes.

**Not observed in ArcaOS, and not changed:** a new file with a size in a full root, on a volume without space. os2sel4 gives 112.

## 11. Ctrl+C with the physical keyboard in os2sel4

The promoter did steps 14, 15 and 16 of `test/h10/imagen/README.md` on 30 December 2026 (iMac, VMware Fusion, commit `e100b93`; run
`h10/2026-12-30T205034-B-manual`, with the state «completa»). The kernel, the root task and the ISO are those of the automatic run `2026-12-30T193048-B`.

| Step | Result |
| --- | --- |
| 14, Ctrl+C during `TYPE CTRLC\GRANDE.TXT` | Stopped after line 3904 of 65 536; `H10SH: interrupted` and the prompt |
| 15, `Y` without Enter and Ctrl+C at the question of `DEL CTRLC\UNO\*` | `H10SH: interrupted` and the prompt; `DIR` lists the five files, 35 bytes |
| 16, `EXIT` | The interpreter ends with code 0 |

- COM2 shows the two signals of the keyboard delivered to `H10SH.EXE`, and a normal end.
- The disk has the same SHA-256 before and after, so nothing was deleted or written. The host checker finds nothing, and the two FATs are equal.
- **Not repeated by hand with 0.2:** the other steps, among them Ctrl+C at the prompt (11) and on a running program (12). They were not asked for. The
  demonstrations by hand of 25 and 26 December did them with 0.1.
