# Image sgn: the native client of file management

Spec SG; D-352; D-101. `scripts/build.sh A|B sgn` builds it from
`servers.toml`: the servers of `h10bn`, with `files` mounting the FAT16 volume
of the disk as `disk`, read/write. The personality is `test/h9cn/h9cnper.c`
built with the names of sgn. Production and the other images do not change.

| File | Content |
| --- | --- |
| `sgnc.c` | The client: neutral paths and statuses, without the facade |
| `servers.toml`, `CMakeLists.txt` | The image |

## Cases (R2)

- **Metadata.** `files.stat` of the root, a directory, files with attributes and
  dates, an entry with an impossible date, missing names, a file of `bootfs` and
  a volume that does not exist; `io.stat` of an open file, the console, a pipe
  and a closed handle.
- **A read-only file.** The 15 combinations of access and action. **A normal file**
  opened to read: a replacement is refused (I-16).
- **Refused removals.** The root, a directory, a read-only file, a file with
  extended attributes, one with a long name, missing names, `bootfs`.
- **A file in use**, in `disk` and in `ram`: with `MODE_DENY_REMOVE`, without it,
  and after the last close.
- **A file of 300 clusters**, whose chain uses two sectors of the FAT.

## Cases (R3)

- **Rename.** The root, a directory there and back, extended attributes, a long name, missing
  names, an existing target, another directory, another volume, a name that is
  not valid, `bootfs`, the same name in another case, and a read-only file there
  and back.
- **Set.** The root, `bootfs`, a volume that does not exist, missing names, the
  attributes, masks, modes and dates that are not valid, and a directory.
- **A file in use**, in `disk` and in `ram`: renamed and changed with
  `MODE_DENY_REMOVE`, without it, and after the last close; a write inside the
  size, which sets ARCHIVE and keeps the date; the set through a handle with
  and without write access, the console, a pipe and a closed handle.

## Cases (R4)

The personality holds two directories for the client, as `os2` does for an OS/2 process
(`NATIVE_HOLD` and `NATIVE_SEARCH` of `test/h9cn/h9cnper.c`).

- **Make and remove.** Names that exist, are missing or are not valid, in `disk`, `ram` and
  `bootfs`; a directory with another one inside.
- **A protected directory** of another process: the client cannot remove it, rename it or
  rename the directory above it.
- **Rename** into itself, to another directory, and in place.
- **Holds.** `hold`, `release` and `list` with a hold are refused to the client.
- **A search** of a directory that the client removes and makes again, with the same name
  and a directory inside: at the end, the personality sees that its search found nothing.
  Then it releases the protected directory and removes it.

`scripts/test-sgn.sh A|B` builds the disk with `scripts/sgn.py`, boots once,
compares every line with the values that the script derives, checks that the
rest of the directory did not change, and runs the host checker. In B it also
compares the manifest with that of A. `scripts/ci.sh` does not include it before
the close of the spec (R5).
