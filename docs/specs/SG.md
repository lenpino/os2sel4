# Spec SG: file management calls

- Status: **second revision, for approval** (28 December 2026). The promoter
  answered the four questions, with conditions (section 9). Only R1 is authorized.
  No product code exists, and D-352 is not recorded.
- Depends on: Spec SC closed (`9b9d7cc`).
- Applicable decisions: D-04, D-96, D-101, D-162, D-186, D-201, D-255, D-288,
  D-289, D-293, D-318, D-323, D-324, D-325, D-330, D-333, D-334, D-339, D-344,
  D-351, D-353.
- Proposed decision: D-352, with the text of section 10. It is not recorded.
- Evidence of R1: `docs/investigacion/sg/2026-12-28-sg-r1/README.md`, called «R1»
  below.

**Summary.** The spec adds nine calls to delete, rename, query and set files and
directories. R1 confirmed the main rule: a file in use is refused with 32. In this
revision that rule is a request of the OS/2 personality, not a fixed property of
the neutral service. This second revision applies the conditions of the promoter. The
move of a file between directories stays in the spec only if a test in ArcaOS allows it.

**Marks.** [DOC] IBM or format documentation; [OBS] observed in ArcaOS or read in
the code; [INF] inferred; [UNK] not known.

## 1. What changed in this revision

| Precision of the review | Where | Result |
| --- | --- | --- |
| 1. Files in use and the PFS documentation | 4.3 | Each user asks for the protection; the neutral service only applies it |
| 2. Integrity of the move between directories | 4.6 | A mark on the volume and a deterministic recovery, with a gate in ArcaOS |
| 3. Current directories and native clients | 4.4 | A neutral hold on the directory, which `files` applies to every client |
| 4. Attributes, sizes and dates | 4.2 | 64-bit sizes and times, and attributes with their own values |
| 5. Long-name entries | 4.7 | The operations that would leave them alone are refused |
| 6. Cases added to R1 | 2.2, 4.5, 4.8 | Observed; two change the design: ARCHIVE and the search |
| 7. Message of `rename`; criterion 4 | 4.2, 8 | Two paths fit, checked with the generator; the criterion is corrected |
| 8. Delete of large files | 8, R5 | The wait of the other requests is measured |

## 2. Evidence

### 2.1 What IBM documents [DOC]

| Call | Ordinal | Nodes of `cp1.inf` |
| --- | --- | --- |
| `DosDelete` | 259 | `toc:307`–`311` |
| `DosForceDelete` | 110 | `toc:536`, `538` |
| `DosMove` | 271 | `toc:748`, `750` |
| `DosCreateDir` | 270 | `toc:209`–`211` |
| `DosDeleteDir` | 226 | `toc:318`–`320` |
| `DosQueryPathInfo` | 223 | `toc:1320`–`1322` |
| `DosSetPathInfo` | 219 | `toc:1707`–`1709` |
| `DosQueryFileInfo` | 279 | `toc:1171`–`1173` |
| `DosSetFileInfo` | 218 | `toc:1606`–`1608` |

The text of the nodes is not verified in the corpus. The interface of the physical
file systems of OS/2 PPC (`PHYFSREF.INF`) adds these facts, with the same caveat:

- An open can carry the flag `FS_DENYREMOVE`, apart from the flags that deny
  reading and writing. Not every PFS supports every flag (`toc:40`).
- `vn_remove`, `vn_rmdir` and `vn_rename` refuse an object while someone denies its
  removal (`toc:54`, `75`, `88`).
- So the protection belongs to each open. The nodes read do not say which opens the
  OS/2 personality marks.

### 2.2 What ArcaOS showed [OBS]

R1 has every case. These results decide the design:

- **File in use.** Delete, rename, move and set by path give 32 with any access and
  any sharing mode. The query by path always works.
- **Directories.** The current directory of any process is refused with 16 in a
  remove. It and its ancestors are refused with 251 in a rename. A directory with an
  open file inside is refused with 5.
- **Search.** A search follows its directory. It goes on after a rename, and ends
  with 18 after a remove.
- **ARCHIVE.** Any write of data, and `DosSetFileInfo`, set it.
- **Read-only.** The file is not deleted, replaced or opened for writing (5), but it
  can be renamed and moved.
- **Differences from the IBM text.** The query by path does not need a deny-write
  sharing, and `DosSetFileInfo` does not need deny all. The spec follows ArcaOS.

### 2.3 What os2sel4 has today [OBS]

- Six of the nine calls are provisional entries that return 1. The other three have
  no entry.
- `files` knows the users of a file: open objects, and the holds of the loader
  (D-289). Only the end of the process frees a hold.
- The identity of a FAT file is the place of its entry: the first cluster of its
  directory and its index. A freed entry could give its identity to a new file.
- `os2` alone knows the current directories (D-344, 1).
- A search keeps a path and a position, and no state in `files` (D-344, 4).
- `files.list` gives the date in the format of FAT.
- No code checks the read-only attribute, sets ARCHIVE in an existing file, or
  looks at the long-name entries before a change.

### 2.4 Still not known [UNK]

One group of R1 stopped in the middle. The query by handle, level 5, and the
query of a device or a pipe were not observed. A probe of one minute, `SGR2.EXE`,
is ready (`arcaos2.md`). R2 needs its result; this review does not.

## 3. Objective and scope

**Objective.** An OS/2 program manages files and directories on `E:` with the
results of ArcaOS, and a native client does the same without the personality.

**In scope.** The nine calls on FAT16; information level 1 (`FILESTATUS3`); the
effect of the read-only attribute; ARCHIVE; the growth of a full subdirectory; and
on `C:`, which is memory, only delete, rename and query.

**Deferred, accepted in the review.** Move of a directory to another parent (ArcaOS
does it), directories on `C:`, extended attributes (levels 2 and 3 and `peaop2`),
the clock and `DosSetFileSize`.

**Also out.** Level 5, `DosCopy`, `DosQueryFSInfo`, `DELDIR`, `UNDELETE`, the
commands of H10SH, and `ulAttribute` of `DosOpen` (4.8). There is no general
change of the File Services.

## 4. Design

### 4.1 Who does what

An office is a useful picture. `os2` is the reception: it knows from which desk each
person asks. `files` is the archive: it knows who has each folder and what that
person asked for. The PFS is the shelf: it knows how folders are stored.

| Part | Its work |
| --- | --- |
| DOSCALLS (guest) | Levels, buffers, and the date and attributes of OS/2 |
| `os2` | Drive letters, relative paths, current directories, APIRET |
| `files` (LFS) | Walks the path, applies the protections, neutral status |
| PFS | The change on the volume, and its limits |

A call with a path goes to a new operation of `os2proc`, and `os2` calls `files`. A
call with a handle goes straight to the owner of the handle.

### 4.2 Contract

No operation has drive letters, OS/2 values or FAT formats.

| Operation | Input | Output |
| --- | --- | --- |
| `files.remove` | path of a file | — |
| `files.rename` | old path, new path | — |
| `files.make_dir`, `files.remove_dir` | path | — |
| `files.stat` | path | attributes, size, allocated, three times |
| `files.set_stat` | path, mode, mask, attributes, three times | — |
| `io.stat` | handle | the same as `files.stat` |
| `io.set_stat` | handle, mask, attributes, three times | — |
| `files.hold` (exists) | also accepts a directory | hold |
| `files.release` (new) | process, hold | — |
| `files.list` (exists) | also accepts a hold in place of a path | the same entry |

- **Sizes.** Size and allocated space have 64 bits. DOSCALLS builds the 32-bit
  fields of level 1. A 64-bit API would use the same operations.
- **Times.** Creation, last access and last write, each a 64-bit count of
  nanoseconds from 1 January 1970, without time zone. 0 means that the volume does
  not keep that time, or, in a set, that it does not change. The range and precision
  cover FAT (2 s), HPFS (1 s) and JFS. FAT16 rounds down and refuses a time outside
  1980 to 2107. A volume that keeps UTC will need a zone rule from the clock service.
- **Attributes.** Neutral flags with their own names and values in the IDL:
  read-only, hidden, system, archive and directory. A value not known is refused. A
  PFS answers `NOT_SUPPORTED` for one that it cannot store.
- **Read-only** means that the content is not changed and the file is not removed.
  It applies to every client. A client that wants to do it clears the attribute.
  `files` checks it in one place, before any open with write access and before any
  replacement or truncation in an open, whatever its access. No path of `DosOpen` avoids
  it. A handle that was open before the attribute was set can still write [OBS].
- **`files.list`** gives the time of the last write in the same form, and loses its FAT
  date and time. There is one internal representation of a date.
- **Conversion at the borders.** The personality converts to `FDATE` and `FTIME` where
  it builds a structure of OS/2, in the searches and in the queries. The FAT16 PFS
  converts where it reads or writes an entry. The personality has one conversion module
  for both uses, and no code between the two borders knows a historical format.
- **Rights.** `io.stat` needs `QUERY`, and `io.set_stat` needs `WRITE`, with any
  sharing mode. A device and a pipe answer `NOT_SUPPORTED`.
- **Message of `rename`** [OBS]. `stubgen` accepts the operation with two paths of
  264 bytes, and each segment holds 440 (R1, section 4). No fragmentation is needed.
- **New status:** `NOT_EMPTY`, for a directory with entries.

### 4.3 Files in use

- **The user asks.** A new flag of the open mode, `MODE_DENY_REMOVE`, says: while I
  use this object, nobody removes or renames it. It is the idea of `FS_DENYREMOVE`.
- **The personality asks always.** Every `DosOpen` and every hold of the loader
  carries the flag, whatever its sharing mode. That gives the 32 of R1 [OBS].
- **`files` applies it to all.** While one user has the flag, `remove` and `rename`
  answer `BUSY`, and nothing is written.
- **Without the flag, the PFS decides.** It is a native client that did not ask:

| Operation, no user with the flag | FAT16 and `ram` | A future PFS |
| --- | --- | --- |
| Rename in the same directory | Done: the identity stays | Done |
| Remove, or move to another directory | `BUSY`: the identity is the place of the entry | Can be done, if its identities survive it |

  The limit is a capability of the PFS, declared in its table of capabilities. It is
  not a rule of the contract.
- **Set by path.** The request says what sharing it needs, with the flags that an
  open uses. The personality asks for write access and deny all, so any user of the
  file gives `BUSY`, which becomes 32. A native client may ask for less.
- **Query.** By path or by handle, never refused because of other users [OBS].

### 4.4 Directories in use

- **Neutral protection.** A hold on a directory, with the flag of 4.3, protects the
  directory and its path. `files` refuses its removal, and the rename of it or of an
  ancestor, for any client. `files` does not know why the directory is held.
- **Current directories.** `DosSetCurrentDir` takes the hold of the new directory,
  changes the current directory, and releases the old hold. A new process takes its
  own holds for the directories that it inherits. The end of a process frees them,
  as today. The root needs none, because it is never removed.
- **Open files inside.** An open object or a hold with the flag also protects the
  directories above it.
- **How `files` finds the ancestors.** From each user of the volume, it follows
  the parents to the root. The PFS gives the parent of a directory. The walk is
  limited by the length of a path, so a damaged volume cannot make it endless.
- **APIRET.** `files` has one answer, `BUSY`. `os2` gives 16 or 251 if its own table
  has a current directory there, and 5 in the other cases. So `files` learns nothing
  about OS/2, and no dependency goes from `files` to `os2`.
- **Capacity.** The table of holds has room for every process in every volume, so
  this use cannot fill it. R4 gives the number.

### 4.5 A search and its directory

The search of D-344 (4) keeps a path. After a rename it would stop, and if another
directory took the name, it would list the wrong files. **Rule: a search belongs to the
directory object, and never passes to another one.**

- The search takes a hold on its directory **without** the flag, so it protects
  nothing. `files.list` uses the hold in place of the path.
- A rename does not disturb it: the search goes on with the same directory.
- A removal ends it. In the same request that removes the directory, `files` marks every
  hold on it as «without directory». That state is final. The next step gives the end of
  the list, and `os2` returns 18.
- **A new directory with the same name, or in the same cluster,** is never reached. The
  ended hold has no identity to compare, and the walk by path is not used again.
- `DosFindClose` and the end of the process release the hold.

R1 confirms these results in ArcaOS [OBS] (`J.TXT`): after the removal, 18, also when a
new directory with the same name and files exists; after a rename with a new directory in
the old name, the search goes on with the original one.

This is the idea of a vnode, an object that its users hold, without that infrastructure.
It replaces a part of D-344 (4).

### 4.6 Changes on the FAT volume

The rule of D-334 (15) stays: a failure can leave lost clusters, but never an entry
that reaches a free cluster.

| Operation | Order of the durable writes |
| --- | --- |
| Remove a file or directory | Entry free, then its chain in FAT1, then in FAT2 |
| Rename in the same directory | One write: the 11 bytes of the name |
| Make a directory | Cluster with `.`, `..` and zeros; FAT1; FAT2; entry in the parent |
| Grow a directory | Cluster with zeros; FAT1, its end before its link; FAT2 |
| Set attributes or time | One write of the entry |

**Move of a file to another directory.** Two sectors change, and no order of two
writes is safe alone. If the old entry goes first, an interruption loses the file. If
the new entry goes first, two names reach one chain, and a later delete of one name
frees the clusters of the other. The approved solution is a mark on the volume and a
recovery in the mount. It is not a journal: it covers one move, and adds no structure to
the disk.

**The mark** is the bit 0x8000 of `FAT[1]`, which FAT16 defines for a volume that was not
closed well (`misc/fatspec.pdf`, p. 18) [DOC].

**Which entry is the new one.** The new entry is a copy of the old one, except for its
name and `DIR_CrtTimeTenth`. That byte is the fraction of the creation time, from 0 to 199
(p. 23) [DOC]. The new entry has the value of the old one plus 1, and 199 or more passes to 0. So,
in a pair, one entry is always the successor of the other, and never the reverse. The
recovery reads the order, and guesses nothing. The byte stays after the move: it changes
the creation time by 10 ms, and FAT volumes of OS/2 do not use that time [OBS].

| Step | Write, durable before the next one | An interruption after it leaves |
| --- | --- | --- |
| 1 | The mark, in FAT1 | A consistent volume, with the mark |
| 2 | The new entry | A pair, with the mark |
| 3 | The old entry, free | The move done, with the mark |
| 4 | The mark cleared, in FAT1 | The move done |

- **Persistence.** Each write is confirmed by the device before the next one starts, as
  D-323 already requires. Step 2 does not start if step 1 fails.
- **The mark is cleared** only when the three previous writes are confirmed. If step 4
  fails, the mark stays.
- **A failure of step 2 or 3 in the session.** A write that failed can still have reached
  the disk. So the PFS reads both entries again. With the pair, it frees the new one; with
  only one entry, it changes nothing. Then it clears the mark, and returns the result of
  what is on the disk. If one of these reads or writes fails, the mark stays, and the
  volume accepts no more writes in the session. Reading goes on.

**Recovery in the mount**, only if the volume has the mark:

1. The PFS walks every directory and every chain, and notes each cluster in a table of
   one bit per cluster (8 KiB). It writes nothing in this step.
2. **No cluster is shared and every chain is valid:** it clears the mark.
3. **There is exactly one pair of file entries,** with the same first cluster, size,
   attributes and times, and one is the successor of the other: it frees the new entry,
   and then clears the mark. The result is always the state before the move. The program
   never had an answer to that request.
4. **Any other state, or a failure of the device:** it keeps the mark and mounts the
   volume read-only. The log says why.

An interruption of the recovery leaves the mark, and the next mount does the same work
with the same result.

**What this does not cover.** If ArcaOS uses the disk between the interruption and the
next mount in os2sel4, it finds the pair. If it changes one of the two entries, the pair
is no longer equal, and the recovery ends in read-only. It does not repair by itself.

**Gate of interoperability.** R3b does not start until a session in ArcaOS with a disk in
that state (`arcaos3.md` of R1) shows the following:

- ArcaOS gives access to a volume with the mark, or it asks for `CHKDSK` and gives access
  after it.
- A file whose move ended is a normal file for ArcaOS and for its `CHKDSK`.
- Nothing that ArcaOS does to that disk makes the recovery free a wrong entry.

**Exit.** The move leaves the spec if the gate fails, or if R3b needs a new structure on
the disk, a service outside `fat16.c`, or changes in the LFS contract. Then `DosMove` to
another directory returns 1, a declared difference, and the rest of the spec does not
change.

**Other rules.**

- **Existing target.** `rename` never replaces: `ALREADY_EXISTS`. The same name gives
  success without a write.
- **Extended attributes.** An entry whose word 0x14 is not 0 is neither removed nor
  moved to another directory (`ACCESS_DENIED`), as D-334 (6) does. It is a declared
  difference. A rename in place and a set are allowed, because the word stays.
- **`EA DATA. SF`** keeps its answer `BUSY` (D-330).
- **State of D-351.** The free count is not known from the first write of FAT1 until
  the request succeeds, as in the existing operations.

### 4.7 Long-name entries of other systems

OS/2 does not write them on FAT, but a disk from another system can have them. The
long name sits in the entries before the short one, with its checksum
(`docs/fuentes.md`, «Long-name entries»). The policy is to refuse, and to write
nothing:

- Remove, rename and move of an entry with a long name that belongs to it:
  `ACCESS_DENIED`, which becomes 5.
- Removal of a directory that has any active long-name entry: the same.
- Reading, writing, and the set of attributes and time are allowed. They do not touch
  the name.

An orphan that already existed does not block the file after it, because its
checksum does not agree. No operation makes a new orphan.

### 4.8 Date and ARCHIVE

- **ARCHIVE.** The first change of the data of a file sets it. When the entry is
  written anyway, it costs nothing. A write inside the size needs one more write of
  the entry, only if ARCHIVE is clear.
- **`DosSetFileInfo`** also sets ARCHIVE, as in ArcaOS. DOSCALLS adds it: it is a rule
  of OS/2. `DosSetPathInfo` sets exactly what it receives.
- **Attributes of an existing file.** A replacement or a truncation keeps read-only, hidden
  and system, and sets ARCHIVE. A read-only file is never replaced (4.2).
- **Limitation of `ulAttribute`.** `DosOpen` still ignores it. A new file is created
  without the attributes of the call. The replacement of a hidden or system file works
  and keeps its attributes, while ArcaOS returns 5 if the call does not give the same
  attribute [OBS]. It is a declared difference. R2 writes the limitation in the row of
  `DosOpen` in the documentation, and it is a later improvement of the compatibility of
  `DosOpen`.
- **Date.** There is no clock yet. A file that is created, truncated or grows gets the
  fixed date of D-325. A write inside the size does not change the date.
- **Declared differences.** (1) The date is the fixed one, and not the current one.
  (2) os2sel4 shows the change at once, and ArcaOS shows it after the close; D-323
  makes every answer durable. (3) ArcaOS keeps the 31st of February as it is given,
  and os2sel4 gives the 3rd of March, or the 2nd in a leap year, because the neutral
  time is a count.
- **Values** are checked by DOSCALLS with the results of R1. Date and time in 0 change
  nothing. A time with date 0 gives 1 January 1980. Month 0 and day 0 become 1. Month 13,
  hour 25, minute 61 and second 62 give 87; the values between those and the last valid
  one do the same [INF].

## 5. Errors

Observed in R1 unless marked. `api/errors.toml` lacks 16, 17, 122, 124, 250, 251 and
253; each one enters with its row in `docs/fuentes.md`.

| Case | Delete | Move | Make dir. | Remove dir. | Query | Set |
| --- | --- | --- | --- | --- | --- | --- |
| Name does not exist | 2 | 2 | — | 3 | 2 | 2 |
| Path does not exist | 3 | 3 | 3 | 3 | 3 | 3 |
| Drive does not exist | 3 | 3 | 3 | 3 | 15 | [UNK] |
| Wildcard | 3 | 3 | 3 | 3 | 253 | 253 |
| Final slash | 3 | 3 | 3 | 3 | 3 | [UNK] |
| Character not valid | 123 | 3, target | 3 | [UNK] | 123 | [UNK] |
| Name longer than 8.3 | 206 | 206 | 206 | [UNK] | 206 | [UNK] |
| Empty name | 3 | 3 | 3 | 3 | 2 | [UNK] |
| Root | 5 | 5 | 5 | 5 | 0 | 5 |

The cases [UNK] take the value of the nearest call: `DosDeleteDir` as `DosCreateDir`,
and the set as the query [INF]. The contrast of R5 includes them.

| Case | APIRET |
| --- | --- |
| File in use: delete, move, set by path | 32 |
| Delete of a directory or of a read-only file | 5 |
| Remove of a directory with entries, or of a file | 5 |
| Current directory of any process: remove; rename, also of an ancestor | 16; 251 |
| Rename of a directory with an open file inside | 5 |
| Target or new directory that exists | 5 |
| Move to another drive; of a directory into its descendant | 17; 250 |
| Move of a directory to another parent | 1, provisional; ArcaOS gives 0 |
| Root full | 82 |
| Volume without space for a new directory | 112 [INF] |
| Level not supported | 124 |
| Buffer of 0 bytes: query; set | 111; 122 |
| Buffer of 23 bytes, level 1 | 0, as ArcaOS |
| Attribute, date or `flOptions` not valid | 87 |
| Set by a handle without write access | 5 |
| Handle of a device or pipe | [UNK], `SGR2.EXE` |
| Open for writing, or replacement, of a read-only file | 5 |
| Read-only volume (`D:`); entry with a long name | 5; 5 |
| Directory, attributes or time on `C:` | 1, provisional |
| Failure of the device or corrupt volume | 26, as in `DosOpen` |

With a buffer of 23 bytes, ArcaOS writes 24 bytes. os2sel4 writes only the 23 that the
program gave: to write after the end of a buffer is a defect, not a compatibility.

## 6. Expected cost

Durable sector writes on a volume with two FATs, by 4.6 [INF]. `s` is the number of
FAT sectors that hold the chain. The end mark of a directory can add one write.

| Operation | Writes |
| --- | --- |
| Delete an empty file; a file with data | 1; 1 + 2 `s` |
| Rename in place; set attributes or time | 1 |
| Move a file to another directory | 4 |
| Make a directory | Sectors of one cluster + 3 |
| First write inside the size, with ARCHIVE clear | 1 more |

Each round compares the counters with these numbers and explains any difference.

## 7. Evaluation with the criteria of D-353

- **Robustness.** Every interruption leaves lost clusters or a state that the mount
  repairs. A state that is not understood makes the volume read-only.
- **Security.** The protection does not depend on the good will of a client: `files`
  applies it. A native client can hold a file for as long as it lives; that is so
  today with the sharing modes.
- **Testability.** The rules live in `files` and in the PFS, which are tested in the
  host with a volume in memory and a failure in each write.
- **Diagnosis.** Each cause has its status inside os2sel4. The recovery of a mount
  and a change to read-only write one line in the log.
- **Risk.** These are the first calls that destroy data. Every test uses a copy of the
  image, and the host checker examines it at the end.
- **BUG-025.** A handle that a program forgot blocks the delete until the program ends.
  ArcaOS does the same [OBS].

## 8. Rounds, tests and acceptance

Each round ends with `scripts/ci.sh` green, and stops for review.

- **R1. Probe in ArcaOS.** Done, except the cases of `SGR2.EXE`.
- **R2. Delete and query.** `DosDelete`, `DosForceDelete`, `DosQueryPathInfo`,
  `DosQueryFileInfo`; the flag of 4.3; the read-only attribute; the neutral times.
- **R3. Rename in place and set.** `DosMove` in one directory, `DosSetPathInfo`,
  `DosSetFileInfo`, and ARCHIVE.
- **R3b. Move of a file to another directory**, only after the gate of 4.6. It is apart,
  so that it can be left out without changes to the rest.
- **R4. Directories.** `DosCreateDir`, `DosDeleteDir`, rename of a directory, the holds
  of 4.4, the search of 4.5, and the growth of a subdirectory.
- **R5. Close.** The contrast with ArcaOS, the measurement, and `scripts/ci.sh --run`.

**Measurement of R5.** One process deletes a large file. Another one calls, without
stop, one operation that `os2` serves and one that `files` serves. The report gives
the time of the delete, and the longest wait of the other process with and without it,
for three sizes. The reason: `os2` and `files` serve one request at a time, so the
delete can stop both. If the wait is a problem, a delete in steps goes back to the
promoter as a proposal. It is not done inside this spec.

**Tests.**

- **Host.** Each case of 4.3 to 4.8, a failure injected in each write, and the host
  checker after each one.
- **Host, R3b.** An interruption after each write of the move and of the recovery, two
  mounts with the same result, and then a delete and a new file. Volumes that must end in
  read-only: two pairs, a pair without successor, a pair with a different size, a chain
  shared in the middle, and a failure of the device in the recovery.
- **Search.** The directory is removed and made again with the same name, and in the same
  cluster; it is renamed and another one takes its name. No entry of the new directory
  appears.
- **Read-only.** Every combination of access and of open action on a read-only file: none
  changes a byte.
- **A test PFS** that can remove an object in use proves that the limit of FAT16 is
  not in the LFS.
- **Native client**, in A and B, without the personality. It cannot remove a file or a
  current directory of an OS/2 process, and it can rename a file that it opened
  without the flag.
- **OS/2 program**, own and without H10SH: the same EXE in ArcaOS and in B, with its
  output compared as in H10b.

**Acceptance criteria.**

1. The OS/2 program gives the same results in ArcaOS and in B, except the differences
   that this spec declares.
2. After any injected failure and a new mount, no two entries share a chain, or the
   volume is read-only. No entry reaches a free cluster.
3. The host checker finds no error after the tests without failures.
4. A refused operation writes nothing. No operation by path removes, renames or sets a
   file against a protection of one of its users. `DosSetFileInfo` is not an
   exception: it acts through an open handle with write access.
5. No operation leaves a long-name entry without its file.
6. The native client passes in A and B.
7. No search lists an entry of a directory that is not its own, and no open changes a
   read-only file.
8. The previous baselines are identical, except `mkdir_rc` of H10b, a difference that
   ends because `DosCreateDir` now works.

## 9. Answers of the promoter (28 December 2026)

| Question | Answer | Conditions, and where they are |
| --- | --- | --- |
| 1. Move between directories | The mark and the check in the mount | Persistent mark, cleared at the end, deterministic recovery, no writes if it is not safe, interoperability with ArcaOS; no journal, and defer it if it is too complex: 4.6 |
| 2. Search and directory | The search keeps the original directory | Identity and not name; never another directory: 4.5 |
| 3. Date of `files.list` | One 64-bit representation | Conversion at the border with the ABI, for searches and queries: 4.2 |
| 4. `ulAttribute` of `DosOpen` | Out of this spec | Limitation documented, existing attributes kept, read-only never avoided: 4.2 and 4.8 |

No question is open. Two things are missing: the approval of this text and of D-352, and
the two short sessions in ArcaOS (`arcaos2.md` before R2, `arcaos3.md` before R3b).

The other questions of the first draft are answered by the review: directories move
only in place, `C:` has no directories, a full subdirectory grows, files with extended
attributes are refused, and the clock and `DosSetFileSize` are left out.

## 10. Proposed text of D-352

> **D-352.** File management calls (Spec SG; precises D-289, D-334 and D-344;
> replaces D-339, 5, and its exclusion of `DosCreateDir` and `DosDeleteDir`).
> (1) `files` and `io` have neutral operations to remove, rename, make directories,
> and read and set attributes and times, with 64-bit sizes, 64-bit times and their own
> attribute values. The personality keeps drive letters, current directories, levels,
> formats and APIRET. (2) Protection against removal is asked by each user of an
> object, and `files` applies it to every client. The OS/2 personality asks for it in
> every open and in every hold of the loader. What happens without it is a capability
> of the PFS; FAT16 and `ram` cannot remove an object in use. (3) A directory can be
> held. A current directory is a hold of its process; `files` protects it and its
> ancestors without knowing the reason. (4) A search belongs to the
> directory object: it holds it without protection, follows it after a rename, ends if it
> is removed, and never passes to another directory. (5) The read-only attribute refuses
> the removal, and every open that writes, replaces or truncates. (6) A move of a file between directories is
> covered by the mark of `FAT[1]`, persistent before the first change and cleared after
> the last one. The mount returns an interrupted move to its previous state by a
> deterministic rule, or mounts read-only. It is not a journal. It depends on the test of
> interoperability with ArcaOS; without it, the move between directories is not
> supported. (7) An entry
> with extended attributes is not removed or moved to another directory; one with a
> long name is not removed, renamed or moved. (8) A directory is renamed only inside
> its parent; the move to another parent is provisional and not supported. (9) A full
> subdirectory grows by one cluster of zeros. (10) `ram` has no directories,
> attributes or times. (11) The times have one internal form, and the historical formats
> exist only at the border with the OS/2 ABI and in the PFS. (12) `ulAttribute` of
> `DosOpen` stays ignored, as a documented limitation; a replacement keeps the attributes
> of the file.

**Relation with OS/2 PPC (D-186)**, from the IBM documentation only:

| Subject | os2sel4, proposed | OS/2 PPC, documented | Result |
| --- | --- | --- | --- |
| Path and volume | The LFS walks the path; the PFS works on directory and name | The PFS receives a directory vnode and a name (`toc:15`, `48`, `79`) | Agrees |
| Denial of the removal | A flag of each open or hold | `FS_DENYREMOVE` and its count (`toc:40`, `54`) | Agrees |
| Who checks it | The LFS, for every PFS | The description of each PFS operation | Architectural; one place to test |
| Times and size | One 64-bit type, three times | An own type, four times (`toc:920`) | Agrees in the idea |
| Current directories | A hold of the process | Not located | Own policy, results of ArcaOS |
| Interrupted move | Mark and recovery | Not located | Own policy |

**Cost of extension (D-186).** *Other architectures:* nothing is specific to x86.
*64-bit API:* the contract already has 64-bit sizes and times; only DOSCALLS knows
`FILESTATUS3`. *One place:* the protection lives in `files`, the current directories in
`os2`, and the FAT format in `fat16.c`. HPFS or JFS would implement the same PFS
operations. Extended attributes would add operations and would not change these.
