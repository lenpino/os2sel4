# H9c R1: H9COS2.EXE and the ArcaOS oracle of writing

Summary: the four ArcaOS sessions ran on 13 December 2026 and every output
came back. C1, C2 and C4 are closed, and C3 is closed only for what a read
returns. Four of the five unconfirmed choices of `lib/files/fat16.c` differ
from ArcaOS, and replacing a file with extended attributes changes
`EA DATA. SF`; both need decisions of the promoter (section 6).

- Spec H9, section «H9c», round R1. Decisions: D-318, D-325, D-330 and
  D-333 (4, 6 and 9). Uncertainties: C1 to C4 of the scope proposal
  (`docs/investigacion/h9/2026-12-13-h9c-alcance/README.md`, section 8).
- Date: 13 December 2026. Code: `0314787`.
- Status: **complete, for review.**
- Labels: **[OBS]** is observed, with the path of the evidence; **[OBS-P]**
  is what the promoter reported; **[INF]** is what I infer; **[UNK]** is
  what I do not know.

## 1. Evidence in this directory

| File | Content |
| --- | --- |
| `arcaos.md` | The instructions of the four sessions |
| `LVM-1.TXT` to `LVM-4.TXT` | `LVM /QUERY:ALL` of each session; the four files are byte-identical |
| `MD-1.TXT`, `H9C-AF.TXT` | Session 1: the subdirectory and the manifest of cases a to f |
| `CHKDSK-AF.TXT`, `H9C-V.TXT` | Session 2: `CHKDSK E:` and the read-back |
| `H9C-G.TXT` | Session 3: the full root directory |
| `CHKDSK-X.TXT`, `H9C-H.TXT` | Session 4: `CHKDSK E:` and the read of the crafted copy |
| `analisis-af-sesion1.txt`, `analisis-af.txt`, `analisis-g.txt`, `analisis-x.txt` | `scripts/h9c_r1.py analizar` of each returned image, with its manifest |

The images stay in `out/discos-h9c/r1/` and are not versioned.

## 2. The run

- **[OBS-P]** The promoter ran the four sessions with `CMD.EXE`. The
  screenshots of sessions 2, 3 and 4 show every command of the instructions
  and no error message. The screenshot of session 1 did not reach me.
- **[OBS]** `H9COS2.EXE` in the shared folder has the SHA-256 of the
  instructions, `4274248c…daf461b`.
- **[OBS-P]** SHA-256 of the images, pasted by the promoter:

| Moment | Copy AF | Copy G | Copy X |
| --- | --- | --- | --- |
| Before session 1 | `003e0f25…e4b91b` (template) | `003e0f25…e4b91b` (template) | `e71f47f6…5303d0` |
| After session 1 | `cf970648…0448fa` | | |
| After session 2 | `cf970648…0448fa` | | |
| After session 3 | | `0664a742…9024e4` | `e71f47f6…5303d0` |
| After session 4 | `cf970648…0448fa` | `0664a742…9024e4` | `e71f47f6…5303d0` |

- **[OBS]** `cmp` finds `h9c-af.img` and `h9c-af-sesion1.img` identical.
  Session 2 (`CHKDSK E:` without `/F`, then only reads) therefore wrote
  nothing on copy AF. Session 4 wrote nothing on copy X either.

## 3. The four uncertainties

**C1, case stored for a lower-case name. Closed.**
- **[OBS]** `E:\h9cb.txt` was created with APIRET 0. Its entry stores
  `H9CB    TXT` in upper case, and no long-name entry precedes it
  (`analisis-af.txt`, root entry 6). It opens under both cases, in session
  1 and after the reboot.

**C2, APIRET of a full root directory. Closed.**
- **[OBS]** On copy G, `H9COS2 g` created 508 empty files, `G0000.TXT` to
  `G0507.TXT`. The 509th, `G0508.TXT`, failed with APIRET 82
  (`ERROR_CANNOT_MAKE`), and the same name again gave 82
  (`H9C-G.TXT`). With the four entries of the template, the root holds 512
  of its 512 entries. Only root sectors changed (LBA 566 to 597); the FATs
  are equal to the template, because empty files have no cluster
  (`analisis-g.txt`).

**C3, content of the region created by `cbFile`. Closed for the read only.**
- **[OBS]** `E:\H9CD.TXT` was created with `cbFile` 5000 and never written.
  Its entry has size 5000 and a chain of three clusters, 25 to 27. Reading
  it returns 5000 bytes, all 0, in session 1 and after the reboot.
- **[OBS]** The sectors of clusters 25 to 27 are identical to the template,
  where they were already 0.
- **[UNK]** So the run cannot tell whether ArcaOS writes zeros into the
  region or allocates the clusters and leaves what they held. A cluster
  that held old data would decide it.
- **[OBS]** ArcaOS does not clear freed clusters: clusters 5 to 13, freed
  when `VARIOS.TXT` was cut to 100 bytes, still hold its old text. When
  ArcaOS writes a short file, it fills the rest of the last sector it
  writes with zeros, and the rest of the cluster keeps the old bytes
  (cluster 4, the new `NOMBRE-L.TXT`: 30 bytes, then 482 zeros, then old
  data of `VARIOS.TXT`).

**C4, `CHKDSK` without `/F` on a freshly booted ArcaOS. Closed for an
ArcaOS-written volume; R3 still runs it on images written by os2sel4.**
- **[OBS]** On copy AF after session 1, `CHKDSK E:` asked nothing and
  reported no error: 1 directory, 7 user files of 26 624 bytes in total,
  2048 bytes of extended attributes, and 64 095 free allocation units of
  64 110 (`CHKDSK-AF.TXT`). [INF] The 7 files are `H9A.TXT`,
  `VARIOS.TXT`, `NOMBRE-L.TXT`, `H9CA.TXT`, `H9CB.TXT`, `H9CD.TXT` and
  `VACIA`.
- **[OBS]** On copy X, `CHKDSK E:` printed «Errors found. The /F parameter
  was not specified.» and «SYS1342: E:\H9A.TXT allocation size error.»
  (`CHKDSK-X.TXT`), asked nothing, and left the image unchanged. So the
  criterion of acceptance 1 of H9c (no «Errors found») detects a chain
  longer than its file.

## 4. The write cases

- **[OBS]** Case a: `H9CA.TXT`, 11 265 bytes written in seven pieces, two
  overwrites across the cluster boundary at 4096, `DosResetBuffer` and
  close, all with APIRET 0. The hash read back equals the hash of the
  program's model, in session 1 and after the reboot. The chain is clusters
  18 to 23, six clusters for 11 265 bytes.
- **[OBS]** Case c: `NOMBRE-LARGO-H9C.TXT` gives 206, as in H9b.
- **[OBS]** Case e, `VARIOS.TXT` (22 400 bytes in clusters 3 to 13)
  replaced by 100 bytes: `pulAction` 3, the entry keeps cluster 3, and
  clusters 4 to 13 become free.
- **[OBS]** Case e, `NOMBRE-L.TXT` (42 bytes in cluster 14, word 0x14 = 1)
  replaced by 30 bytes: `pulAction` 3, and ArcaOS removed its extended
  attributes. Word 0x14 became 0, the file moved to cluster 4, cluster 14
  became free, and `EA DATA. SF` shrank from 4096 to 2048 bytes (cluster 16
  freed, and its first two sectors rewritten).
- **[INF]** Every allocation of the session is first fit from the start of
  the FAT. `H9CDIR` took cluster 17, the first free one when `MD` ran.
  `H9CA.TXT`, `H9CB.TXT` and `H9CD.TXT` followed at 18, 24 and 25. The new
  `NOMBRE-L.TXT` took cluster 4, freed a moment before by case e. This
  agrees with option (a) of Q2 of the scope proposal.
- **[OBS]** In every new or changed entry, ArcaOS wrote the write date and
  time and left the creation and access fields at 0. Attribute 0x20 and
  byte 0x0C = 0 in every new file (`analisis-af-sesion1.txt`).
- **[OBS]** After both sessions on copy AF, FAT1 equals FAT2, every chain
  matches its size, and no cluster is lost or reached twice.

## 5. The unconfirmed choices of `lib/files/fat16.c`

The choices are in the row «H9b R2: rules of lib/files/fat16.c» of
`docs/fuentes.md`. The os2sel4 APIRET comes from the `status_map` of
`DosOpen` in `api/doscalls.toml:215`.

| Name or situation | ArcaOS, lookup | ArcaOS, creation | `fat16.c` today | os2sel4 APIRET | Agrees |
| --- | --- | --- | --- | --- | --- |
| `A.B.TXT`, two dots | 123 | 123 | `INVALID_ARGUMENT` | 12 | Rejected in both; APIRET differs |
| `.TXT`, empty main part | 123 | 123 | `INVALID_ARGUMENT` | 12 | Rejected in both; APIRET differs |
| `VACIA.`, empty extension | 110 | 0, stored as `VACIA` | `INVALID_ARGUMENT` | 12 | No |
| `ABCDEFG+H.TX`, illegal byte, 12 characters | 123 | 123 | illegal byte first | 12 | Order agrees; APIRET differs |
| `NOMBRE+LARGO.TXT`, illegal byte, 16 characters | 123 | 123 | illegal byte first | 12 | Order agrees; APIRET differs |
| `H9CDIR`, a directory opened as a file | 5 | 5 | `NOT_FOUND` | 110 | No |
| `H9A.TXT` with a chain of 3 clusters for 40 bytes | read gives 40 bytes | not applicable | tolerated on read | 0 | Yes |

- **[OBS]** After the reboot, `VACIA.` and `VACIA` both open the file of 0
  bytes (`H9C-V.TXT`). [INF] ArcaOS drops a final dot of the name before
  the lookup and before the creation. The analysis line «VACIA. no está en
  la imagen como archivo» only says that the tool looked the name up with
  its dot.
- **[OBS]** Read with pieces of 512 and of 65 536 bytes, the crafted
  `H9A.TXT` gives its 40 bytes and nothing of clusters 17 and 18
  (`H9C-H.TXT`).
- **[OBS]** None of these names is stopped by the monitor:
  `lib/os2name/os2name.c` rejects only control characters, «"», «<», «>»,
  «|», «:», wildcards, separators, «.» and «..». They all reach
  `fat16.c`.
- **[OBS]** `ERROR_INVALID_NAME` (123) is already in `api/errors.toml`,
  and the monitor uses it for a forbidden character.
  `ERROR_ACCESS_DENIED` (5) has a row in `docs/fuentes.md` (line 51).
  `ERROR_CANNOT_MAKE` (82), the answer for a full root directory, is
  neither in `api/errors.toml` nor in `docs/fuentes.md`; R2 needs a row
  for it if Q5 (a) of the scope proposal maps a full root to it.
- **[OBS]** When `DosOpen` fails, `pulAction` holds varying values
  (0x0000FFFF, 0x00009200, 0x0000927C, 0x00008B88). This agrees with the
  documentation, which gives it no meaning on failure.

## 6. Questions for the promoter

**Q-A. APIRET of an invalid name (two dots, empty main part, illegal byte).**
- (a) Map it to 123, as ArcaOS returns. It needs a status of the PFS
  distinct from `INVALID_ARGUMENT`, or a `status_map` entry that only the
  name check reaches. Recommended, because the contrast of R3 compares
  APIRETs.
- (b) Keep 12 and record the difference as expected.

**Q-B. A name ending in a dot (`VACIA.`).**
- (a) Drop the final dot, as ArcaOS does, before the lookup and the
  creation. Recommended, because it is the only choice that makes the
  oracle and os2sel4 agree.
- (b) Keep rejecting it and record the difference.

**Q-C. A directory opened as a file.**
- (a) Return a status that maps to 5, as ArcaOS. Recommended for the same
  reason as Q-A. Subdirectories stay out of scope (D-318); this only
  changes the answer for an entry that is a directory.
- (b) Keep `NOT_FOUND` (110).

**Q-D. Replacing a file that has extended attributes (`NOMBRE-L.TXT`).**
- ArcaOS removes the attributes: word 0x14 becomes 0 and `EA DATA. SF`
  shrinks. The model of D-333 says that `EA DATA. SF` is never modified.
- (a) On replace, set word 0x14 to 0 and leave `EA DATA. SF` untouched.
  The attributes stay as unreachable data inside `EA DATA. SF`. [UNK]
  Whether `CHKDSK` then reports an error is not known; R3 would show it.
- (b) Refuse to replace a file whose word 0x14 is not 0, with a status to
  be chosen. Recommended, because it keeps `EA DATA. SF` untouched and
  cannot leave the volume in a state that `CHKDSK` has not been seen to
  accept.
- (c) Keep word 0x14 as it is. This differs from ArcaOS and leaves the
  attributes attached to the new content.

**Q-E. C3 for a region over old data.**
- (a) `fat16.c` writes zeros into the clusters that `cbFile` allocates.
  Reading then returns zeros, as ArcaOS returns, whatever ArcaOS does on
  the disk. Recommended: it needs no further session.
- (b) A fifth session in ArcaOS, with a `cbFile` creation over clusters
  freed in the same session, to observe what ArcaOS leaves on the disk.

## 7. What this round changed

Nothing outside this directory: the report, the outputs and the analyses.
`scripts/ci.sh` was not run again, because no code changed after `0314787`.
