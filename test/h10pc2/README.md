# Probes of the second ArcaOS session before H10c

Spec H10, «ArcaOS session before H10c (consolidated list)»; the report of
the first session, `docs/investigacion/h10/2026-12-20-pre-h10c/README.md`,
sections 4 to 8 and 11; D-327 (2), D-334 (16); I-10.

The first session left questions that its probes could not answer without
the operator's notes. These probes answer them from their own records. They
run only in ArcaOS, in the session of
`docs/investigacion/h10/2026-12-21-pre-h10c-2/arcaos.md`, and write lines in
the format of the S0 probes, `S0 <PROBE>.<case> <field>=<value>`.

No binary of `out/s0/h10/` or `out/s0/h10pc/` changes. These probes include
`test/h10pc/h10pc.h` and link the unchanged objects `h10pc.o`, `h10x.o` and
`test/h10/h10.o`.

| File | Binary | Question of the first session | Content |
| --- | --- | --- | --- |
| `h10sig3.c` | `H10SIG3.EXE` | 4.2, 5.1, 5.2, 5.4 | A second Ctrl+C during a handler, with an acknowledgement at once, never, or after 5 s (a3 to a5). The key time while a second thread of the parent is in the synchronous `DosExecPgm` (m4, f5, r3). f2 again (f6). m3 again, with a timer that asks for the line (r1), and a console read of a child with the focus (r2) |
| `h10exe3.c` | `H10EXE3.EXE`, `H10XK`, `H10XT`, `H10XV`, `H10XW` | 8 | 191 or 193 for other signatures, in an EXE and in a DLL; a directory, a truncated file and an empty file as the DLL; `cbObjname` of 1, 2, 5, 6 and 7; other forms of a missing EXE; drive `A:` without a diskette, with hard-error popups off and on |
| `h10lib2.c` | `H10LIB2.EXE` | 6 | The drift of the free count far from full and after refused writes; writes and `DosSetFileSize` inside and beyond the last cluster on a full volume; the count after a reboot and after a delete. It fills `E:` |
| `h10pc2.h`, `h10pc2.lnk` | — | — | `DosError` and `DosSetFileSize` (row «Pre-H10c session, second round» of `docs/fuentes.md`) |

`H10XK`, `H10XT`, `H10XV` and `H10XW` are `test/h10pc/h10x.c` linked with
the imports `H10MK.1`, `H10MT.1`, `H10MV.1` and `H10MW.1`. `H10EXE3` writes
those modules itself: a directory, the first 200 bytes of `H10MA.DLL`, an
empty file, and files of a given signature.

## Build

`scripts/s0-build.sh` builds them into `out/s0/h10pc2/`.
`scripts/h10_prec2.sh`, on macOS, copies them, with `H10XD.EXE` and
`MA/H10MA.DLL` of the first round, `H10KID.EXE` and `H10SH.EXE`, to
`$S0_SHARED/H10PC2` (`Y:\H10PC2` in the VM), and writes a fresh copy of the
H9 template to `out/discos-h10/prec2/e.img`.
