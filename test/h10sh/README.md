# Host tests of the command interpreter

Spec H10SH, section 7; D-355. `test_h10sh.c` includes the real
`guest/h10sh/h10sh.c` and runs it over a small simulated OS/2: handles, files,
one search, programs and pipes. `make -C test/h10sh run` builds it with ASan and
UBSan; `scripts/test-host.sh` runs it.

- **Signals.** The simulated system delivers Ctrl+C at each point, one per
  session: before and after every call, and inside `DosRead` of the script and
  `DosExecPgm`. A read of the script with a signal gives its data, 95, or 0 bytes.
- **Writes.** Each `DosWrite` of a redirected command fails with an error, with 0
  bytes, with a part, or with 95.
- **A partial write and a signal together.** No write of a command starts after
  a signal; the prompt, the echo and the diagnostics are finished.
- **Refused commands** with redirections make no file and empty none.
- **After every session** no program is alive, no handle or search is open, and
  no program was awaited after a signal without being ended.

The simulated search keeps a position in the directory, as os2sel4 does. What
ArcaOS does with a delete during a search is for R3 of the spec.

To see which tests an older version fails, give its source:

```
git show d54e256:guest/h10sh/h10sh.c |
    sed 's/^typedef unsigned long ULONG;/typedef unsigned int ULONG;/' > out/h10sh01.c
make -k -C test/h10sh OUT=$PWD/out/test-h10sh01 H10SH_C=$PWD/out/h10sh01.c run
```

The `sed` gives `ULONG` its 32 bits on a 64-bit host; the version 0.2 has it so.
