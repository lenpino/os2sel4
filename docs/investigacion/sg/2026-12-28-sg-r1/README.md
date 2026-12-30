# Spec SG, R1: file management calls in ArcaOS

I report the results of R1; the decisions that follow from them are in the
questions of `docs/specs/SG.md`, section 9.

**Summary.** Ten of the eleven groups finished. ArcaOS confirms that a file in
use is refused with 32. It contradicts the first draft of the spec in the query
by path, in several error codes, and in the search of a renamed directory.
Group f stopped in the middle. A second session gave a part of its cases, and stopped too;
a third one, with one run per case, gave the rest (sections 3.9 and 3.10).

**Marks.** [OBS] observed in this session; [INF] inferred; [UNK] not known.

## 1. Session

- 28 December 2026, run by the promoter with the instructions of `arcaos.md`.
- ArcaOS, `VER` 4.50, `DosQuerySysInfo` 20.45. Volume `E:`, FAT16, a fresh copy
  of the H9 template.
- `SGR1.EXE`, SHA-256 `6dee0bcd…0efea1` (`test/sg/SGR1.sha256`).
- The outputs are in `arcaos/`, and their hashes in section 6. The image stays in
  `out/discos-sg/r1/e.img`, not versioned; its SHA-256 is
  `c33d5da2bdaf8aeb5ef65edf924759f8a2703c86da4ff29f1c2decab9f771538`.
- **The volume at the end.** `CHKDSK` reports no error (`CHKDSK.TXT`). The host
  checker (`test/comprobador`) finds nothing: 111 files, 40 directories, 63 948
  free clusters. `FAT[1]` is 0xFFFF, as in the template.

## 2. Answers to the unknown points of the first draft

| Point | Result [OBS] |
| --- | --- |
| Delete, rename, move and set by path of a file in use | 32 in the nine combinations of access and sharing, by the same process and by another. Nothing changes |
| Query by path of a file in use | 0 in the same nine combinations, also with deny all |
| A process that ends without closing | 32 while it lives, 0 after its end |
| Delete of a directory; of a read-only file | 5; 5 |
| Remove a directory with entries; the root; a file | 5; 5; 5 |
| Remove the current directory, of the caller or of another process | 16. Its parent gives 5, because it is not empty |
| Move to a name that exists; to the same name; to another drive | 5; 0; 17 |
| Move of a directory into its descendant | 250 |
| Rename of a directory with an open file inside | 5 |
| Rename of a current directory, or of an ancestor of one | 251, for any process |
| Make a directory that exists, or with the name of a file | 5 |
| Search whose directory is removed | The remove gives 0; the next step gives 18; the close, 0 |
| Date set with `DosSetFileInfo`, and a write | The last action wins (section 3.5) |

## 3. Results by group

### 3.1 Delete (`B.TXT`)

`DosDelete` and `DosForceDelete` gave the same result in every case.

| Case | APIRET |
| --- | --- |
| Hidden or system file | 0 |
| Missing file; missing path, or a file used as a directory | 2; 3 |
| Directory; root; read-only file | 5 |
| Wildcard; empty name; final slash; drive that does not exist | 3 |
| Character not valid; name longer than 8.3 | 123; 206 |

### 3.2 Directories (`C.TXT`, `D.TXT`, `Z.TXT`)

- A new directory has the attribute 0x10, size 0 and the current date. Its first
  entries are `.` and `..`.
- `DosCreateDir`: 5 if the name exists, and for the root, `.` and `..`; 3 for a
  missing parent, a wildcard, a character not valid, an empty name, a final slash
  or a wrong drive; 206 for a long name; 82 with the root full.
- `DosDeleteDir`: 0 for an empty directory, also with the read-only attribute; 5
  with a file, a hidden file or a directory inside; 3 for a missing name, a
  wildcard, an empty name, a final slash or a wrong drive.
- With the root full, `DosMove` of a file into it gives 82 and keeps the source. A
  rename inside it gives 0.

### 3.3 Move (`E.TXT`)

- A file keeps its attributes and its date, in the same directory and in another
  one. ARCHIVE is not set. A read-only or hidden file is moved.
- A missing source gives 2 even if the target exists.
- 3 for a missing directory, a wildcard in either name, a character not valid in
  the target, an empty target, a final slash or a drive that does not exist. 206
  for a long target. 5 for the root.
- A directory can be renamed and moved to another parent. Its `..` then points to
  the new parent.

### 3.4 Query and set (`F.TXT`, `G.TXT`)

| Case | Query by path | Set by path |
| --- | --- | --- |
| Missing file; missing path | 2; 3 | 2; 3 |
| Wildcard | 253 | 253 |
| Final slash | 3 | — |
| Character not valid; long name | 123; 206 | — |
| Drive that does not exist | 15 | — |
| Root | 0 | 5 |
| Buffer of 0 bytes; of 23 bytes | 111; 0, and 24 bytes are written | 122; 0 |
| Level 0 | 124 | 124 |

- **Set of the date.** Date and time in 0 change nothing. A date with
  time 0 is stored with that time; a time with date 0 gives the date 0x0021. Month 13, hour 25,
  minute 61 and second 62 give 87. Month 0 or day 0 are stored as 1. The 31st of
  February is stored as it is given.
- **Set of attributes.** 0x01, 0x02, 0x04 and 0x20 are accepted. 0x08, 0x40,
  0x80, 0x100, and 0x10 for a file, give 87, and nothing changes. In a directory,
  0x10 is accepted, and it is always kept.
- **`flOptions`.** 0 and 0x10 are accepted; 1, 0x20 and all bits give 87.
- **Set by handle.** A handle without write access gives 5. One with write access
  gives 0 with any sharing mode. The attribute 0x10 gives 87. A wrong handle
  gives 6.
- The first draft took from the IBM text that the query fails if another process
  denies reading, and that the set by handle needs deny all. ArcaOS enforces
  neither.

### 3.5 Date and ARCHIVE (`H.TXT`)

- An open, a read, a seek and a write of 0 bytes change nothing.
- A write inside the size, and an append, set the current date and ARCHIVE. They
  are seen in the directory only after the close.
- `DosSetFileInfo` also sets ARCHIVE. A date set after the write is kept. A date
  set before the write is replaced by the current one.
- A replacement gives the current date and the attribute 0x20. The attributes of
  the call are ignored when the file already exists.
- A rename does not set ARCHIVE. A change inside a directory does not change the
  date of the directory.

### 3.6 Group f stopped (`F.TXT`)

The last line is the result of level 2 with 27 bytes. The next case asked for
level 4. [INF] The program ended there because that level reads pointers from the
buffer, and the probe fills the buffer with 0xEE. [UNK] The cases after it:
levels 5, 6 and 99, the query by handle, the size of a file that grows, a device
and a pipe. In group g, the set on `CON` gave 6, but the probe did not record
whether the open had worked, so it proves nothing. Section 3.9 continues.

### 3.7 Opens (`I.TXT`)

- A read-only file: 0 to read; 5 to write or to replace.
- A hidden or system file: 0 to write. A replacement gives 5, unless the call
  gives the same attribute.

### 3.8 Search and changes of the directory (`J.TXT`)

- If the directory is renamed in the middle of a search, the search goes on with
  the remaining files, also when a new directory takes the old name.
- If it is removed, the next step gives 18, also when a new directory with the
  same name and files exists.
- [INF] The search follows the directory, not its path. The search of os2sel4
  keeps a path and a position (D-344, 4), so it would differ in both cases as soon
  as directories can be renamed.

### 3.9 Second session (`arcaos/sgr2/K.TXT`)

`SGR2.EXE`, SHA-256 `417b3bf7…b5151b3`, on a fresh copy of the template, on 28 December 2026.
The image at the end has the SHA-256
`1c86c30cfc20f369e3009cd5a44b66919c65c81df459a2ebecae2cca75996fc7`; the host checker and
`CHKDSK` find nothing in it.

| Case | Result [OBS] |
| --- | --- |
| Query by path, levels 6 and 99 | 124, also for a file that does not exist |
| Level 5 by path | 0 and the full name, also for a missing file, a missing path or a wildcard. The case of the letters stays as given. 111 with 4 bytes |
| Query by handle, level 1, 24 bytes | 0, the same data as by path |
| The same with 23 bytes | 0, and 24 bytes are written |
| The same with 0 bytes | 111, and 24 bytes are written |
| Query by handle, level 0; level 2 | 124; 0 with 28 bytes |

The next case was level 5 by handle. The program ended there, with `SYS1808` and the
exception code 0005. [INF] ArcaOS does not support that level by handle and uses the buffer
as input; the buffer had no valid pointers. The specification does not need it: level 5 is
out of the scope.

The third session asked the remaining cases (3.10).

### 3.10 Third session (`arcaos/sgr3/`)

`SGR3.EXE`, SHA-256 `a01c7f8e…591ba07`, with one run per case, on a fresh copy of the
template, on 28 December 2026. The image at the end has the SHA-256
`e32ae324249bd29b0bbe016a53a2a7ea32d33181ab2904a1b354d27d412a8d0f`; the host checker and
`CHKDSK` find nothing in it. Eleven of the thirteen cases ended. `level5` ended the program
again, as expected, and `level99` gave its result before a query of level 3 ended it.

| Case | Result [OBS] |
| --- | --- |
| Query by handle, level 99 | 124 |
| Closed handle; wrong handle | 6; 6 |
| Handle only for writing | 0, the same data |
| `CON`, `NUL`, standard input, each end of a pipe | 6 in the query; 6 in the set, where it was tried |
| `CON` by path: query; set | 12; 12 |
| Standard output directed to a file of `C:` | 0, the data of the file |
| Set by path: drive; final slash; character; long name; empty name | 15; 3; 123; 206; 2 |
| Remove a directory: character; long name; device | 3; 206; 3 |

**A file that grows.** While it is open, the query by handle gives the new size (20). The
query by path and the search give the old one (10). After the close, both give 20, the
current date and ARCHIVE.

**Sizes of the buffer, level 1.** By handle and by path the result is the same:

| Size | Query | Set |
| --- | --- | --- |
| 1, 12, 20, 21 | 111 | 122 |
| 22, 23, 24 | 0 | 0 |

ArcaOS writes 24 bytes in the query in all these cases, with 111 too. The limit is 22, and not
23 as the spec supposed.

## 4. Capacity of the message of `rename`

[OBS] With the operation added to a copy of `idl/core/files.toml` at `4a41791`,
`stubgen` accepts two input fields of 264 bytes and generates the client and the
server. A message has two segments of up to 440 bytes (`MAX_BYTES` in
`tools/stubgen/modelo.py`), so each path has its own segment.

## 5. What was not done

- `scripts/ci.sh`: this round adds no product code. The two binaries were built
  with the compiler of `build/Dockerfile`, outside the container.

## 6. SHA-256 of the outputs

```
df82c37e08c48d13820415e44ed59573fbdced1df41a66dc060336172ca8e947  A.TXT
03d88ae05c8f0b22c62fcc261dfd68881f3cf9ab352a6fbbcc93070f5778d79b  B.TXT
b8c0b5c7d5c3bf5c5e94b972c2a9b9fe57afdf4b9f1316f7f575e4e48ed43e40  C.TXT
8dd690354f7f3fffd312b1ee148b3ffa1b81132fda75007e2059008745e9df1d  CHKDSK.TXT
b91b931a2928265f8bfe270f793f2a14eba5548697ce977b5f01e625b1a7e80a  D.TXT
a41bd5c22ac1ca4cd862cc3d6ba01713ce9a6be4a3f94a9c186125f101a61613  E.TXT
eecd4c16858cfabf5dc855c4ac7cfc17bc678eab1a82b4b87749889481a97d47  F.TXT
45da7a84e9ddc9219c073623306a61148703cbf47ac2e34734b3a1da5469a9ea  G.TXT
261845b64bf475539b195f76eecf3cff8bf1b4252d6cd1001465da929989b3f1  H.TXT
412d61b7713032337242c9084fb8988d15eb1aeaa6da9e33735d7cf5c5b745f3  I.TXT
2c44a7625fc633e43b4d9397f9691a183d4085cdcd32277e0b549e80b4f04b9a  J.TXT
d8e5eaa48f31dd5f6b1298fe8edc94654f17e09a1fea2ed261fa7faccd15826d  VER.TXT
b5d47561045bdd24f558c8ea0ae6f084e5133083efd53fe57d43630cfb72477a  Z.TXT
0c238a2d13506dbb5959a5994c7dda92547d150dda950849b5c5712699c6423e  sgr2/CHKDSK.TXT
f83f1957942b560d7bca86072d347b407ce7c74995fbcf534977077e06dbea63  sgr2/K.TXT
d8e5eaa48f31dd5f6b1298fe8edc94654f17e09a1fea2ed261fa7faccd15826d  sgr2/VER.TXT
a9e6525fa902ddadbdad42e6a755e39d5f3ee82c7fb3fc2c62d8462004011f75  sgr3/CHKDSK.TXT
d8e5eaa48f31dd5f6b1298fe8edc94654f17e09a1fea2ed261fa7faccd15826d  sgr3/VER.TXT
e67b3d21ca7e8b276b4f252b11ef4af63f6d25dd1ace96b5a873d6999c88288a  sgr3/closed.TXT
36fd257a83d0250286564ede59e8de8d29c97bc55dbc298a3768a981ed549570  sgr3/devcon.TXT
8c8d4e25c6df36e3486c818c6ca161b8419272873d35bb8d927c1ba9f1bf875e  sgr3/devnul.TXT
10d7643a5d55eaa5ddccfd6d8465aa84be5dad1120327db088d922781c92f591  sgr3/grown.TXT
ec9fa632aa1c97efc40cc14f5af233830896809e586f802bc52f0f5df48e845f  sgr3/level5.TXT
68b293c4f9adcd0f775d586ca50e45e05e3ede41a9dc03b06f80d2835739880a  sgr3/level99.TXT
84550857176c49676923b11772d379a2fad05f7daaa5d14fb5369e95eec64a32  sgr3/names.TXT
acea95552da21c9cbc20ce60a42caf4e4cb2a6f508387c5a8e17a31cbfd01281  sgr3/piper.TXT
45bc1bce61b57ac2465d57355f3dbab3072b16ccc9f545323283506d1c3b24b1  sgr3/pipew.TXT
98bb54f10021785d7636135efc9801003124d1c4de0862743e1b5a4a1b6fb339  sgr3/sizes.TXT
79b4562d31d55270162f460ed37a6e098ab7ec424f2ecd05a4a178ac803cf99f  sgr3/stdin.TXT
7fa6f2e21ebffe03b5842bc4c62f71680416389242800820091496e9f640c4fe  sgr3/stdout.TXT
d234ef3f02e861ed8383f37e5e2c7982f73cbe6269ce7b2b3470365051b04a5e  sgr3/wronly.TXT
```
