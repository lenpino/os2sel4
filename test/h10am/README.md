# h10am: measurements of the load through files

Spec H10, H10a; D-343 (9) and its precision of 17 December 2026. Measurement
image, B only, built by `scripts/build.sh B h10am`, like `h7m`
(`test/h7m/README.md`). It is not part of `scripts/ci.sh`: it measures
performance and depends on the machine.

- **Content:** the servers of `h10a` (`test/h10a/servers.toml`) without the
  injected read failure, with `OS2_MEDIDAS` and `OS2_MEDIDAS_DIFERIDAS` in
  `os2` and in the monitor. `startup = ["CARGAH10.EXE"]` from the bootfs,
  with `PATH=E:\`. `CARGAH10.EXE` is `CARGALAT.EXE` built with
  `CARGALAT_H10A` (`test/h7m/cargalat.c`): the child of every load is
  `H10AX.EXE`, which ends at once. In `CARGALAT.EXE` the child is the same
  EXE as the process «Q», which lives during the loads, so its bytes stay
  in the reserve and no load reads them; with another EXE every load reads
  it through `files`. The current directory is `C:\`, so «Q»
  (`CARGALAT.EXE Q`) and `H10AX.EXE` are found through `PATH` and loaded
  from the FAT16 volume E: (`scripts/h10a.py` writes both there).
- **Measures:** those of `h7m` (`scripts/latencia_h7.py`): the load and its
  parts, among them `hold` (`files.hold`) and `lectura` (`files.read`); the
  rest of the load is the LX processing of `os2`; the wait of a
  `DosExecPgm` in the queue; the delay of the other process `Q`. Since
  H10a, one line `os2: medida reserva` per load gives the use and the peak
  of the reserve of modules, the entries of the registry and the calls and
  bytes of `files.read` (`scripts/reserva_h10a.py`).
- **Test:** `scripts/test-h10am.sh B [runs]` rebuilds the disk for every
  boot and checks that it does not change; the runs go to
  `out/corridas/h10am/<date and time>/`.
