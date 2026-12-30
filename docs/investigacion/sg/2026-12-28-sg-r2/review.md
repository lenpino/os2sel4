# Spec SG, R2: independent review

I report findings; no code was changed. Reviewed: `0321f60` and `b222f41`. The
`docs/specs/SG.md` of the branch is identical to the approved one.

**Scope.** (1) The differences accepted against ArcaOS. (2) The delete under
failures. Nothing else was reviewed.

**Summary.** I found no defect in the code of R2 within this scope. The delete
kept its guarantee in every failure that I injected. The contrast with ArcaOS
proves less than its number says: three equal data prove nothing, and one
accepted difference has a wrong explanation.

**How it was checked.** I read the code, the rules, the manifest and the outputs of
ArcaOS. I ran `sg_contrastar.py` again over the stored manifest, and its output is
identical to `contraste.txt`. I ran `test_remove` (217 checks, 0 failures) and
`delete_faults.c`, my own host program. I did not boot the image `sg`: it needs
the iMac.

## 1. Accepted differences

### 1.1 The hidden and system files were never hidden or system (fix in R3)

`b.hidden` and `b.system` delete `HID.TXT` and `SYS.TXT`, give 0, and count as equal to
ArcaOS. The probe gives those attributes with `DosSetPathInfo`, which returns 1 in R2, and
`scripts/sg.py` puts only `RO.TXT` on the disk. So os2sel4 deleted two normal files. The
sign, `set_failed=1`, is accepted by the rule `prep` / `*`, which admits any value.

The behaviour is right: my host program removes a file with both attributes. Only the
evidence of the contrast is missing.

### 1.2 The write after a refused open has another cause (fix the reason and the image)

The rule says that handle 0 «is not the same in both» systems. The code shows a simpler
cause, in the probe:

1. A failed `DosOpen` leaves 0 in the handle, in both systems. The probe then writes on
   handle 0 and closes it.
2. In ArcaOS each group is a process (`RUN.CMD`). `ro_write` is the first failed open of
   group i, so it writes on the open standard input (0) and closes it. The later cases
   give 6. This answers what the rule calls «not known».
3. In os2sel4 the groups a, b, f and i share one process. `f.device` fails to open `CON`
   and closes handle 0 before group i starts. So `ro_write` already gives 6.

[INF] With one process per group, os2sel4 should give 0 as well, because its console
handle admits writing (`lib/os2exec/servicios.c`, `objects_install`). It needs one run in B.
The read-only file did not change in either system, so no data was at risk.

### 1.3 The standard input case proves nothing (same fix)

`SGR3.stdin` gives 6 in both, and the report uses it as the check of a device by handle. The
case runs in a child, which inherits the handles of the parent (`lib/os2exec/proceso.c`), and
the parent had closed handle 0. A closed handle gives 6 too. The behaviour itself has other
evidence: `stdout_file` in this image, and the console in `sgn`.

### 1.4 Some cases «without oracle» have one (classification)

The class `sin_oraculo` says that ArcaOS ended before those lines. The second session
(`sgr2/K.TXT`) has several of them, and the contrast does not read it. I compared them:

- Equal: levels 6 and 99 by path, level 0 by handle, and level 1 by handle except its known
  differences (date, ARCHIVE, 24 bytes written).
- Different: level 5 by path, the full name (0 in ArcaOS, 124 in os2sel4; 111 and 124 with a
  short buffer), and level 2 by handle (0 and 124). Both are out of the scope of the approved
  spec (section 3), so they are declared differences and not defects.

### 1.5 What the 874 equal data contain

| Data | Number |
| --- | --- |
| Headers and preparation | 166 |
| State of files after rename, move and set, which are not implemented and do nothing | 216 |
| The rest: results of R2, opens and state | 492 |

The 492 include the three data of 1.1 and 1.3.

### 1.6 Minor

- The rule `prep` / `*` accepts any value, and `sin_oraculo` too. In this run I read all the
  values, and none hides a defect. Fixed values would avoid a later one.
- Two reasons cite «Spec SG, 4.9», which does not exist; it is section 5.
- The rule of `f.root` states as a fact that ArcaOS repeats an earlier date. It is an inference.
  The difference is not listed in the spec by name.
- The rule of `action` is called a difference declared in SG. It comes from H9b.

The remaining rules agree with the spec: clock, later rounds, bytes written, growing file, `CON`
and `NUL` (F7 of H9).

## 2. Delete under failures

### 2.1 The order is safe

The code checks everything first, then writes the entry, FAT1 and FAT2, as section 4.6 says.

`delete_faults.c` deletes a file of 300 clusters in three forms: its entry is the last of the
directory; another entry follows it; and its chain alternates between two FAT sectors. For
each write it tries two failures: the disk did not write, and the disk wrote but reported an
error. It also fails each read. Then it goes on with and without a new mount, creates a file,
and, where there is one, deletes a neighbour.

- 1120 cases: 0 violations. No entry reaches a free cluster and no cluster is shared. Only
  lost clusters and copies of the FAT that differ remain.
- A file of 5000 clusters, where reads also fail after the entry is freed: 113 more cases, 0
  violations.

### 2.2 The repository test covers less than that

`failure_in_each_write` uses only a contiguous file whose entry is the last one, and only a
write that was not done. It lacks the entry marked 0xE5, the write done with an error, and the
failure of a read. They pass today; adding them would protect the later rounds.

### 2.3 After a failure between FAT1 and FAT2, new data may be refused

If the delete stops after FAT1 changes and before FAT2 is complete, the copies differ. A file
that then needs a cluster gets `CORRUPT` (26 in `DosWrite`) when the search reaches one of those
clusters. In my cases it was the first one, and a new mount did not help. Reading and deleting
other files still work.

It is safe, and D-334 (15) already accepts copies that differ, without automatic recovery
(D-323). What is new is the exposure: before R2 this needed a replacement or a failed creation,
and now any interrupted delete can cause it. The volume needs an external repair.

### 2.4 The cost of section 6 is low for fragmented files

The spec expects 1 + 2 `s` writes, where `s` is the number of FAT sectors of the chain. A chain
that alternates between two sectors wrote 261 times, not 5, because the code writes a sector each
time that the chain leaves it. It is the worst case and not a typical one. The measurement of R5
should include a fragmented file.

## 3. Recommendation

R2 can be approved for its code, once `ci.sh` ends green. Before R3 closes:

1. Run each group of `SG.EXE` in its own process, and correct the reasons of 1.2 and 1.3.
2. Put `HID.TXT` and `SYS.TXT` to a real test, which R3 makes possible.
3. Read `K.TXT` in the contrast, and fix the values of the rule `prep`.
4. Add the cases of 2.2 to `test_remove.c`.
