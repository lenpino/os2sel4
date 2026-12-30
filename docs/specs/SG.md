# Spec SG: file management calls

- Status: **closed** on 29 December 2026. Approved by the promoter on 28 December 2026, with D-352. R1 and
  R2 are closed (`docs/investigacion/sg/2026-12-28-sg-r2/README.md`). R3 is closed,
  approved on 29 December 2026 (`docs/investigacion/sg/2026-12-29-sg-r3/README.md`). R4 is
  closed, approved on the same day (`docs/investigacion/sg/2026-12-29-sg-r4/README.md`). R5
  is closed, and the spec with it, approved on the same day
  (`docs/investigacion/sg/2026-12-29-sg-r5/README.md`). R3b is
  deferred and needs its own approval.
- Depends on: Spec SC closed (`9b9d7cc`).
- Applicable decisions: D-04, D-96, D-101, D-162, D-186, D-201, D-255, D-288,
  D-289, D-293, D-318, D-323, D-324, D-325, D-330, D-333, D-334, D-339, D-344,
  D-351, D-353.
- Decision: D-352, with the text of section 10 (`docs/decisiones.md`).
- Evidence of R1: `docs/investigacion/sg/2026-12-28-sg-r1/README.md`, called «R1»
  below.

**Summary.** The spec adds nine calls to delete, rename, query and set files and
directories. A file in use is refused with 32, because the OS/2 personality asks for that
protection; it is not a fixed property of the neutral service. The move of a file between
directories is deferred: no recovery without a journal can be proved right (4.6).

**Marks.** [DOC] IBM or format documentation; [OBS] observed in ArcaOS or read in
the code; [INF] inferred; [UNK] not known.

## 1. The first review and its results

| Precision of the review | Where | Result |
| --- | --- | --- |
| 1. Files in use and the PFS documentation | 4.3 | Each user asks for the protection; the neutral service only applies it |
| 2. Integrity of the move between directories | 4.6 | Deferred: a safe recovery needs a journal |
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

### 2.4 What the last sessions of R1 added [OBS]

- The query by handle gives the results of the query by path.
- A device, a pipe, a closed handle and a wrong one give 6. A device by path gives 12.
- While a file grows, the query by handle gives the new size, and the query by path the old
  one until the close. os2sel4 gives the new size in both: D-323 makes every change visible.
  It is a declared difference.
- The smallest accepted buffer of level 1 has 22 bytes, and not 23.

## 3. Objective and scope

**Objective.** An OS/2 program manages files and directories on `E:` with the
results of ArcaOS, and a native client does the same without the personality.

**In scope.** The nine calls on FAT16; information level 1 (`FILESTATUS3`); the
effect of the read-only attribute; ARCHIVE; the growth of a full subdirectory; and
on `C:`, which is memory, only delete, rename and query. `DosMove` renames inside one
directory.

**Deferred.** Move of a file to another directory (4.6), move of a directory to another
parent (ArcaOS does it), directories on `C:`, extended attributes (levels 2 and 3 and
`peaop2`), the clock and `DosSetFileSize`.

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
| `files.stat` | path | attributes, size, allocated, three times and their validity |
| `files.set_stat` | path, mode, mask, attributes, three times | — |
| `io.stat` | handle | the same as `files.stat` |
| `io.set_stat` | handle, mask, attributes, three times | — |
| `files.hold` (exists) | also accepts a directory, protected or for a search (4.4, 4.5) | hold |
| `files.release` (new) | process, hold | — |
| `files.list` (exists) | also accepts a hold for a search in place of a path | the same entry |

- **Sizes.** Size and allocated space have 64 bits. DOSCALLS builds the 32-bit
  fields of level 1. A 64-bit API would use the same operations.
- **Times.** Creation, last access and last write. Each one is a 64-bit count of
  nanoseconds.
  - **Meaning.** The count starts at 1 January 1970, 00:00:00, in the civil time of the
    volume: the date and time that a clock on the wall would show. It has no time zone, no
    summer time and no leap seconds. It is not UTC. FAT stores exactly that, and so do
    the OS/2 structures. A volume that keeps UTC, as JFS, will need a rule of the clock
    service, and a new flag that says it.
  - **Validity.** A separate field has one flag for each time. The value of a time
    without its flag means nothing. The value 0 is a normal date, 1 January 1970.
  - **Query.** A time that the volume does not keep, or a date on the disk that does not
    exist in the calendar, has no flag. The personality then gives 0 in the date and in
    the time of OS/2.
  - **Set.** The mask says which fields change: attributes, and each of the three times.
    A value outside the range of the volume is `INVALID_ARGUMENT`: FAT16 covers 1980 to
    2107, and rounds down to 2 s.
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
- **Size of the messages** [OBS]. `stubgen` accepts `rename` with two paths of 264
  bytes, and each segment holds 440 (R1, section 4). It also accepts `stat`, `set_stat`
  and `list` with the validity field; the answers of `stat` and `list` use the 8 words of
  the limit. No fragmentation is needed.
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
| Remove | `BUSY`: the identity is the place of the entry | Can be done, if its identities survive it |

  The limit is a capability of the PFS, declared in its table of capabilities. It is
  not a rule of the contract.
- **Set by path.** The request says what sharing it needs, with the flags that an
  open uses. The personality asks for write access and deny all, so any user of the
  file gives `BUSY`, which becomes 32. A native client may ask for less.
- **Query.** By path or by handle, never refused because of other users [OBS].

### 4.4 Directories in use

- **Two kinds of reference.** A *protected reference* is an open object or a hold with
  the flag of 4.3: the object cannot go while it exists. A *search reference* protects
  nothing, and the system can end it (4.5). They are different in the contract, and one
  is never changed into the other.
- **Neutral protection.** A protected hold on a directory protects the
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
  this use cannot fill it: 193 holds of directories (R4).

### 4.5 A search and its directory

The search of D-344 (4) keeps a path. After a rename it would stop, and if another
directory took the name, it would list the wrong files. **Rule: a search belongs to the
directory object, and never passes to another one.**

- The search takes a **search reference** to its directory. It does not refuse any
  operation, and `files.list` uses it in place of the path.
- A rename does not disturb it: the search goes on with the same directory.
- **A removal ends it.** `files` serves one request at a time. In the request that
  removes the directory, it ends every search reference to it before the answer, and
  before the identity or the cluster can be given to another object. If the removal fails
  with an error of the device in the middle, the references end too.
- **An ended reference has no identity.** `files` deletes the identity of the reference and
  leaves only its state, «ended». Each use looks at the state before anything else. So it
  cannot reach a new directory with the same name, in the same entry or in the same
  cluster. The path is not used again.
- **An old number of reference.** Each number has a generation, as the holds have today.
  After `DosFindClose`, the old number is refused, also if the place in the table has a
  new owner. `os2` forgets the number at the close.
- The next step on an ended reference gives the end of the list, and `os2` returns 18.
  `DosFindClose` works, and the end of the process releases the reference.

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

**Move of a file to another directory: deferred.** Two sectors change, and an
interruption can leave two names for one chain. A later delete of one name would free the
clusters of the other. The mechanism of the second revision, a mark and a comparison of
the two entries, is withdrawn. The evaluation gives these reasons:

| Need | Why it cannot be met without a journal |
| --- | --- |
| Know that the state comes from a move | The mark of `FAT[1]` only says that the volume was not closed well, by any system and for any reason |
| Know which entry is the new one | Equal entries, or a value written in one of them, are signs and not a proof: another program or a copy of the disk can produce them |
| Free one entry safely | If the write that frees the old entry fails, the disk may have done it. To free the new entry could then lose the file |
| Keep both FAT coherent | The mark needs one write in each copy. A cut between them leaves two answers, and a rule to choose one |
| Live with ArcaOS | ArcaOS can use the disk before the next mount, and change one of the two entries |

A proof needs a durable record of the operation: the two entries, their previous content
and the state of the move. FAT16 has no place for it that other systems respect. A file in
the root would be visible to ArcaOS, and could be changed or deleted. That record is a
journal, which the promoter excluded. So the cost is out of proportion, and R3b is
deferred. It needs its own approval to come back.

**Result.** `files.rename` between directories answers `NOT_SUPPORTED`, checks nothing else
and writes nothing. `DosMove` returns 1, provisional, as the move of a directory. ArcaOS
gives 0, so it is a declared difference. A program can copy the file and delete the old
one. A rename in the same directory is one write of one sector, and does not have this
problem.

**What «writes nothing» means.** An operation that is refused by a check is refused before
the first write, and leaves the volume as it was. That is the only case of the guarantee. An
error of the device in the middle of a change is different: some writes were done, and the
last one may have been done or not. The order of the table keeps the rule of D-334 (15), the
program receives the error, and the operation may be complete, partial or not started.

**Other rules.**

- **Existing target.** `rename` never replaces: `ALREADY_EXISTS`. The same name gives
  success without a write.
- **Extended attributes.** An entry whose word 0x14 is not 0 is not removed and not
  renamed (`ACCESS_DENIED`, which becomes 5). The word would stay in a rename, but that does
  not prove that `EA DATA. SF` stays coherent: it is not known whether its records depend on
  the name [UNK]. The refusal ends only with evidence, from a document or from a test in
  ArcaOS. It is a declared difference. A set of attributes or times is allowed: it changes
  neither the name nor the word, as the writes that D-334 (6) already allows.
- **`EA DATA. SF`** keeps its answer `BUSY` (D-330).
- **State of D-351.** The free count is not known from the first write of FAT1 until
  the request succeeds, as in the existing operations.

### 4.7 Long-name entries of other systems

OS/2 does not write them on FAT, but a disk from another system can have them. The
long name sits in the entries before the short one, with its checksum
(`docs/fuentes.md`, «Long-name entries»). The policy is to refuse, and to write
nothing:

- Remove and rename of an entry with a long name that belongs to it:
  `ACCESS_DENIED`, which becomes 5.
- Removal of a directory that has any active long-name entry: the same.
- Reading, writing, and the set of attributes and time are allowed. They do not touch
  the name.

An orphan that already existed does not block the file after it, because its
checksum does not agree. No operation makes a new orphan.

### 4.8 Date and ARCHIVE

- **ARCHIVE and the baselines** [OBS]. os2sel4 creates files with ARCHIVE set, and the
  files of every test image that os2sel4 writes have it: the H9 template (0x20, and 0x27 in
  `EA DATA. SF`), and the images of `h9c.py` and `h10b.py`. The host tests that write use
  0x20 too. So no existing baseline, image or count of writes changes because of ARCHIVE. A
  difference in them is a defect, and is not accepted as expected. The new cases, a file
  without ARCHIVE, have new tests with their own values.
- **ARCHIVE.** The first change of the data of a file sets it. When the entry is
  written anyway, it costs nothing. A write inside the size needs one more write of
  the entry, only if ARCHIVE is clear.
- **`DosSetFileInfo`** also sets ARCHIVE, as in ArcaOS. DOSCALLS adds it: it is a rule
  of OS/2. `DosSetPathInfo` sets exactly what it receives.
- **Attributes of an existing file.** A replacement or a truncation keeps read-only, hidden
  and system, and sets ARCHIVE. A read-only file is never replaced (4.2).
- **`ulAttribute` in a replacement** (approved on 29 December 2026). `DosOpen` returns 5
  for the replacement of a hidden or system file if the call does not give the same
  attribute, as ArcaOS [OBS]; the file keeps its data and its metadata. `objref.open`
  has a neutral condition for it, `refuse_attrs`: the attributes that refuse the
  replacement, chosen by the caller. `files` checks it and replaces in one request, so
  nothing comes in between. A file with both attributes needs both in the call [INF].
- **Limitation of `ulAttribute`.** A new file is created without the attributes of the
  call. It is a declared difference, and a later improvement of the compatibility of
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
| Drive does not exist | 3 | 3 | 3 | 3 | 15 | 15 |
| Wildcard | 3 | 3 | 3 | 3 | 253 | 253 |
| Final slash | 3 | 3 | 3 | 3 | 3 | 3 |
| Character not valid | 123 | 3, target | 3 | 3 | 123 | 123 |
| Name longer than 8.3 | 206 | 206 | 206 | 206 | 206 | 206 |
| Empty name | 3 | 3 | 3 | 3 | 2 | 2 |
| Name of a device | [UNK] | [UNK] | [UNK] | 3 | 12 | 12 |
| Root | 5 | 5 | 5 | 5 | 0 | 5 |

A device in the cases [UNK] gives 3, as `DosDeleteDir` [INF].

| Case | APIRET |
| --- | --- |
| File in use: delete, move, set by path | 32 |
| Delete of a directory or of a read-only file | 5 |
| Remove of a directory with entries, or of a file | 5 |
| Current directory of any process: remove; rename, also of an ancestor | 16; 251 |
| Rename of a directory with an open file inside | 5 |
| Target or new directory that exists | 5 |
| Move to another drive; of a directory into its descendant | 17; 250 |
| Move of a file or a directory to another directory | 1, provisional; ArcaOS gives 0 |
| Root full | 82 |
| Volume without space for a new directory | 112, as ArcaOS in the root; 82 if it goes in a full subdirectory and no cluster is free (Spec H10SH, 5) |
| New file of any size in a full subdirectory, without space to extend it | 82, as ArcaOS, if no cluster is free; 112 if the free ones are promised to other writers (I-20; Spec H10SH, 5) |
| Level not supported | 124 |
| Buffer too small for level 1 | See below |
| Attribute, date or `flOptions` not valid | 87 |
| Set by a handle without write access | 5 |
| Handle of a device or pipe, closed or wrong | 6 |
| Open for writing, or replacement, of a read-only file | 5 |
| Replacement of an existing file by an open with read-only access (I-16) | 5 |
| Replacement of a hidden or system file without the attribute in the call | 5 |
| Read-only volume (`D:`); entry with a long name or with extended attributes | 5 |
| Directory, attributes or time on `C:` | 1, provisional |
| Failure of the device or corrupt volume | 26, as in `DosOpen` |

**Buffers of level 1**, a structure of 24 bytes. The last field, the attributes, has 4 bytes,
and the last two are 0 in every valid value.

| Size given | Query | Set |
| --- | --- | --- |
| 24 or more | 0; writes 24 bytes | 0; reads 24 bytes |
| 22 or 23 | 0; writes the first 22 or 23 bytes and touches nothing after them | 0; reads 22 or 23 bytes and takes 0 for the missing ones |
| 0 to 21 | 111; writes nothing | 122; reads nothing and changes nothing |

- The APIRETs are observed in ArcaOS for 0, 1, 12, 20, 21, 22, 23 and 24 bytes, by path and by
  handle (R1, 3.10).
- **Declared difference.** ArcaOS writes 24 bytes in the query with any size, also when it
  returns 111. os2sel4 never reads or writes outside the size that the program gave. That
  would be a defect, and not a compatibility.
- The check of the pointer covers exactly the bytes of the table.

## 6. Expected cost

Durable sector writes on a volume with two FATs, by 4.6 [INF]. `s` is the number of
FAT sectors that hold the chain, if the chain visits each one once. A fragmented chain writes a
sector each time that it moves to another one (I-19). The end mark of a directory can add one write.

| Operation | Writes |
| --- | --- |
| Delete an empty file; a file with data | 1; 1 + 2 `s` |
| Rename in place; set attributes or time | 1 |
| Make a directory | Sectors of one cluster + 3 |
| First write inside the size, with ARCHIVE clear | 1 more |

Each round compares the counters with these numbers and explains any difference.

## 7. Evaluation with the criteria of D-353

- **Robustness.** Every interruption leaves, at worst, lost clusters. The one operation that
  could not promise it is deferred.
- **Security.** The protection does not depend on the good will of a client: `files`
  applies it. A native client can hold a file for as long as it lives; that is so
  today with the sharing modes.
- **Testability.** The rules live in `files` and in the PFS, which are tested in the
  host with a volume in memory and a failure in each write.
- **Diagnosis.** Each cause has its status inside os2sel4, and the personality gives
  the APIRET.
- **Risk.** These are the first calls that destroy data. Every test uses a copy of the
  image, and the host checker examines it at the end.
- **BUG-025.** A handle that a program forgot blocks the delete until the program ends.
  ArcaOS does the same [OBS].

## 8. Rounds, tests and acceptance

Each round ends with `scripts/ci.sh` green, and stops for review.

- **R1. Probe in ArcaOS.** Done, in three sessions.
- **R2. Delete and query.** `DosDelete`, `DosForceDelete`, `DosQueryPathInfo`,
  `DosQueryFileInfo`; the flag of 4.3; the read-only attribute; the neutral times.
- **R3. Rename in place and set.** `DosMove` in one directory, `DosSetPathInfo`,
  `DosSetFileInfo`, and ARCHIVE.
- **R3b. Move of a file to another directory.** Deferred (4.6). It is not part of the close
  of this spec.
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

- **Buffers.** Each size of the table of section 5, with a guard byte after the buffer and
  with the buffer at the end of a page.

**Acceptance criteria.**

1. The OS/2 program gives the same results in ArcaOS and in B, except the differences
   that this spec declares.
2. After any injected failure and a new mount, no two entries share a chain, and no
   entry reaches a free cluster.
3. The host checker finds no error after the tests without failures.
4. An operation refused by a check writes nothing (4.6 says what happens with an error of
   the device). No operation by path removes, renames or sets a
   file against a protection of one of its users. `DosSetFileInfo` is not an
   exception: it acts through an open handle with write access.
5. No operation leaves a long-name entry without its file.
6. The native client passes in A and B.
7. No search lists an entry of a directory that is not its own, and no open changes a
   read-only file.
8. The previous baselines are identical, except `mkdir_rc` of H10b, a difference that
   ends because `DosCreateDir` now works. ARCHIVE changes none of them (4.8).

## 9. Reviews of the promoter (28 December 2026)

**Second review: the four questions.**

| Question | Answer | Where |
| --- | --- | --- |
| 1. Move between directories | A mark and a check in the mount, or defer it if it is too complex | Deferred: 4.6 |
| 2. Search and directory | The search keeps the original directory, and never passes to another | 4.5 |
| 3. Date of `files.list` | One 64-bit form; conversion at the border with the ABI | 4.2 |
| 4. `ulAttribute` of `DosOpen` | Out of this spec for a new file, as a documented limitation; checked in a replacement (29 December 2026) | 4.2, 4.8 |

**Third review: precisions before D-352.**

| Precision | Result | Where |
| --- | --- | --- |
| 1. Recovery of R3b | Evaluated, and deferred | 4.6 |
| 2. Protected and search references | Two kinds; an ended search has no identity | 4.4, 4.5 |
| 3. Validity and meaning of the times | A separate validity field; civil time without zone | 4.2 |
| 4. Buffers of 23 bytes | One table for query and set | 5 |
| 5. Rename with extended attributes | Refused until there is evidence | 4.6 |
| 6. «Writes nothing» | Only for operations refused before a change | 4.6, 8 |
| 7. Baselines and ARCHIVE | Reviewed: none changes | 4.8 |

The other questions of the first draft are answered by the review: directories move
only in place, `C:` has no directories, a full subdirectory grows, files with extended
attributes are refused, and the clock and `DosSetFileSize` are left out.

## 10. Text of D-352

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
> ancestors without knowing the reason. (4) A search has a
> reference of another kind, which protects nothing. It belongs to the directory object,
> follows it after a rename, and ends if it is removed. An ended reference keeps no
> identity, so it never reaches another object. (5) The read-only attribute refuses the
> removal, and every open that writes, replaces or truncates. (6) A move of a file between
> directories is deferred and not supported: without a journal, an interrupted move cannot
> be recovered with certainty. (7) An entry with extended attributes, or with a long name, is
> not removed or renamed. (8) A directory is renamed only inside
> its parent; the move to another parent is provisional and not supported. (9) A full
> subdirectory grows by one cluster of zeros. (10) `ram` has no directories,
> attributes or times. (11) The times have one internal form, civil time without zone,
> with a separate validity, and the historical formats
> exist only at the border with the OS/2 ABI and in the PFS. (12) `ulAttribute` of
> `DosOpen` counts only for a replacement: a hidden or system file that the call does not
> name as such is not replaced, and keeps its data and metadata. `files` has it as a
> neutral condition of the open, a set of attributes that refuses the replacement, chosen
> by the caller and checked in the same request that replaces. A new file does not get the
> attributes of the call, a documented limitation; a replacement keeps the attributes
> of the file (changed on 29 December 2026). (13) «Writes nothing» is a guarantee of the operations refused by a check, and
> not of an error of the device during a change.

**Relation with OS/2 PPC (D-186)**, from the IBM documentation only:

| Subject | os2sel4, proposed | OS/2 PPC, documented | Result |
| --- | --- | --- | --- |
| Path and volume | The LFS walks the path; the PFS works on directory and name | The PFS receives a directory vnode and a name (`toc:15`, `48`, `79`) | Agrees |
| Denial of the removal | A flag of each open or hold | `FS_DENYREMOVE` and its count (`toc:40`, `54`) | Agrees |
| Who checks it | The LFS, for every PFS | The description of each PFS operation | Architectural; one place to test |
| Times and size | One 64-bit type, three times | An own type, four times (`toc:920`) | Agrees in the idea |
| Current directories | A hold of the process | Not located | Own policy, results of ArcaOS |

**Cost of extension (D-186).** *Other architectures:* nothing is specific to x86.
*64-bit API:* the contract already has 64-bit sizes and times; only DOSCALLS knows
`FILESTATUS3`. *One place:* the protection lives in `files`, the current directories in
`os2`, and the FAT format in `fat16.c`. HPFS or JFS would implement the same PFS
operations. Extended attributes would add operations and would not change these.
