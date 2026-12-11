# H9a R3: ATA PIO backend, image h9a and integrated test in two boots

- Spec H9, section «H9a», round R3. Decisions: D-319, D-320, D-322, D-323,
  D-324, D-329, D-330 and D-331, with its precisions of 11 December 2026
  (`8e4d2e1`, source of ATA `3409187`) and the precision of «Prueba
  integrada» (`efa6a5f`).
- Date: 11 December 2026. Code: `9f66a1e` (requirements 1 to 4) and
  `6280d48` (requirements 5 to 9).
- Status: **implemented, `ci.sh --run` green; not closed.** The precision of
  D-331 of 11 December 2026 says R3 does not close until every ATA entry of
  `docs/fuentes.md` cites ATA/ATAPI-6, and the standard is not in the corpus
  yet (section 7).
- Labels: **[OBS]** is observed, with the path of the evidence; **[INF]** is
  inferred; **[DESC]** is what I do not know.

**Summary.** `files` reads and writes sectors through the ATA PIO backend
and finds the partition through the MBR. In A and B, the integrated test
wrote 64 authorized sectors on the first boot and verified them on the
second, and the host found track 0 and every other sector unchanged. The
controlled command gave ERR and ABRT in both configurations. The latencies
of B are not reliable: the guest TSC of Fusion repeats values (section 6).

## 1. What was asked and where it is

| Item of the instruction | Where |
| --- | --- |
| 1. Backend, primary channel, master, LBA28, four commands, polling with nIEN = 1, port access separated from the logic, at most 255 sectors per command | `servers/files/arch/x86_64/ata_pio.c` and `.h` (logic), `ata_puertos.c` and `.h` (seL4) |
| 2. Polling limit per stage, three distinct results with their record | `ata_pio.h`, «Phases of a command and their polling limits» |
| 3. Durability | `ata_pio.c`, `vaciar_cache` |
| 4. Host tests over a simulated ATA device | `test/ata/` (608 checks; `test-ata.txt`) |
| 5. Image h9a | `test/h9a/servers.toml`, `test/h9a/CMakeLists.txt`, `servers/files/servidor.c` (`OS2_FILES_H9A`) |
| 6. Integrated test, two boots | `test/h9a/h9a.c` |
| 7. `scripts/test-h9a.sh` | `scripts/test-h9a.sh` and `scripts/h9a.py` |
| 8. Measurements (D-324) | Lines `H9A medida`, section 6 |
| 9. h9a in `ci.sh --run` | `scripts/ci.sh` (build-A, build-B, run-A, run-B) |
| 10. Baseline, green run, evidence | `out/baseline-H9a-R3/`, section 5, this directory |

## 2. Backend

- **Structure.** The logic is plain C without seL4 or the C library; the
  four port accesses are behind `struct ata_puertos`. On seL4,
  `ata_puertos.c` takes the caps of the two port ranges of `servers.toml`; a
  refused access reads as 0xFF or 0xFFFF and is counted, so the stage ends
  by its limit. The autonomy test shows that `ata_pio.c` needs only
  `blq_rango` and `blq_diagnosticar`.
- **Commands.** `ata_iniciar` writes nIEN = 1 on 0x3F6, selects the master
  (0xA0) and runs IDENTIFY. `leer` and `escribir` check the range, split the
  request into commands of at most 255 sectors and select the master with
  0xE0 and LBA bits 24 to 27. The count register never gets 0.
- **Stages and limits** (D-331, 2), in reads of the alternate status:

  | Stage | Waits for | Limit | Approximate, at 4 to 5 µs per read (R1) |
  | --- | --- | --- | --- |
  | LISTO | BSY = 0 and DRDY = 1 after selecting the device | 100 000 | 0.4 to 0.5 s |
  | DATOS | BSY = 0 and DRQ = 1 before every sector; ERR or DF end the command | 1 000 000 | 4 to 5 s |
  | FIN | BSY = 0 and DRQ = 0 after the data, or after a command without data; ERR or DF end it | 1 000 000 | 4 to 5 s |

  LISTO does not check ERR or DF: the status keeps the ERR of the previous
  command, for example the abort of the controlled test. The four reads of
  the 400 ns pause come before the polling and are not counted. These are
  provisional limits, not a real-time guarantee.
- **Diagnostic record.** The phase carries the command in bits 16 to 23 and
  the stage in the low bits (`ATA_FASE`); for example 0x300101 is DATOS of
  WRITE SECTORS. With ERR or DF the record holds the status and the error
  register (`hay_error` 1); with the limit, the last status read
  (`hay_error` 0).
- **Durability** (D-323, D-331). After the last WRITE SECTORS, `escribir`
  sends FLUSH CACHE. If word 85 announces the write cache, any failure of
  that FLUSH CACHE is returned. If not, the command is sent all the same,
  and an abort (ERR with ABRT, without DF) is accepted, counted in
  `abrt_aceptados` and kept in `ultimo_abrt`; any other failure is returned.
  `vaciar` applies the same rule. A failed WRITE SECTORS ends the request
  without FLUSH CACHE.
- **[OBS] Host tests** (`test-ata.txt`): 10 tests and 608 checks, with ASan
  and UBSan. The simulated device answers the port accesses, keeps BSY for
  three reads after every command and sector, and injects one fault per
  case. They cover IDENTIFY, including words 60 and 61 beyond LBA28 and a
  floating bus; requests of 1, 255, 256 and 600 sectors, and of 256 sectors
  at LBA 0x0FFFF000 (bits 24 to 27); ERR and DF in DATOS and FIN of READ
  SECTORS and WRITE SECTORS, in the first and in the second command of a
  request; ERR and DF ignored in LISTO; the limit of every stage, which
  ends after exactly the limit reads; FLUSH CACHE with and without the
  cache announced, including the accepted abort and the refused cases
  (abort with DF, ERR without ABRT); `escribir` never `BLQ_OK` when the
  FLUSH CACHE it needs fails; and the controlled command.

## 3. Image h9a and integrated test

- **Image** (D-331, 3). `test/h9a/servers.toml` is `idl/servers.toml` with
  two changes: `files` has `ioports = [[0x1F0, 0x1F7], [0x3F6, 0x3F6]]`
  and no `irq`, and the personality is `h9aper`, which only reports that it
  is ready. **[INF]** The personality of production needs the monitor, and
  the monitor needs VT-x, which A lacks; this is a constraint of A, not a
  design choice. The code of the test is built into `files` only in h9a
  (`OS2_FILES_H9A`); in every other image `files` compiles as before.
- **Raw device.** `files` uses it only in `blq_particion_abrir`; from there
  on, the test has only the view of the partition. The controlled command
  uses the ports of the backend, not the block device.
- **Precision of 11 December 2026 (`efa6a5f`).** The guest compares only
  the boot sector of the partition, through the view; it never reads track
  0. The host compares track 0. No new interface was added.
- **Controlled command** (D-331, precision of 11 December 2026). Opcode
  0x01, without data, provisional: chosen as neither a command, nor vendor
  specific, nor CFA, to be confirmed as reserved in the command table of
  ATA/ATAPI-6 (section 7).
- **Run identifier.** The first boot takes it from the TSC (bit 0 set) and
  writes it in every authorized sector, in the pattern of `scripts/h9a.py`;
  the second boot reads it from the first sector and verifies the 64.

## 4. Results in A and B

Runs of the close, inside `ci.sh --run` on `6280d48`: `A/`
(`2026-12-11T143226-A`, QEMU 9.2.3 with hvf) and `B/`
(`2026-12-11T144507-B`, vmrun 1.17.0). Both end with `rc=0`.

| Check | A | B |
| --- | --- | --- |
| IDENTIFY: sectors, word 83, word 85, cache | 257 040, 0x7400, 0x4021, 1 | 257 040, 0x4008, 0x4008, 0 |
| Controlled command: status and error before | 0x50, 0x00 | 0x50, 0x00 |
| Controlled command: result, status and error after | device error, 0x41, 0x04 | device error, 0x41, 0x04 |
| MBR: reason, start, sectors, type, active mark | 0, 63, 256 977, 0x06, 0x80 | the same |
| Boot sector of the partition equal to the template | yes, both boots | yes, both boots |
| Boot 1: authorized sectors zero, pattern written, flushed and read back equal | yes | yes |
| Boot 2: the pattern of boot 1 verified, nothing written | yes, same identifier | yes, same identifier |
| Accepted aborts of FLUSH CACHE; refused port accesses | 0; 0 | 0; 0 |
| Host (a): track 0 identical to the template, after each boot | yes | yes |
| Host (b): no sector outside 4686 to 4749 changed, after each boot | yes | yes |
| Host: pattern of the run identifier in the 64 authorized sectors | yes, after each boot | yes, after each boot |
| Host (c): image after boot 2 identical to the image after boot 1 | yes | yes |

- **[OBS]** Evidence: `A/serial-1.log`, `A/serial-2.log`,
  `A/resumen-1.txt`, `A/resumen-2.txt`, and the same in `B/`. The SHA-256
  of the images is in `sha256-imagenes.txt`: in A, the reconstructed
  template has the registered SHA-256 (`003e0f25…`), the image after boot 1
  has `9159fadf…`, and after boot 2 the same.
- **[OBS]** In B, the device does not announce the write cache and FLUSH
  CACHE succeeded on every call, as in R1: no abort was accepted.
- **[OBS]** COM1 of h9a has only `S7 consola`, after the messages of
  SeaBIOS and iPXE in A; the integrated test writes nothing there.
- **[DESC]** Whether a FLUSH CACHE aborted by a device without the cache
  announced behaves as the backend assumes: neither A nor B produced one,
  so only the host tests cover that path.
- **Acceptance criterion 3 of H9a.** **[OBS]** In A and B the integrated
  test passes both boots, and from the host only the authorized sectors
  changed.

## 5. Close

- **[OBS] Baseline:** `out/baseline-H9a-R3/`, the 83 outputs of
  `out/ci/serial/` of the green run of the maintenance (`092bbd6`), copied
  before any change of R3.
- **[OBS] `scripts/ci.sh`** green before each commit: on the state of
  `9f66a1e` (the integration set aside with `git stash`, and the old build
  directories of h9a moved away, because the analysis read their
  `compile_commands`) and on the state of `6280d48`.
- **[OBS] `scripts/ci.sh --run`** on `6280d48` started at 17:15:59Z and
  ended in `ci: OK` at 17:45:40Z (`ci-run-cierre.txt`): `test-host` with 29
  of 29 suites with ASan and UBSan, among them `test/ata`; builds of A and
  B; analysis and architecture without new findings; runs in A and B,
  including `test-h9a.sh`. The architecture rule raised no objection, and no
  exception of N1 was added. The ArcaOS VM of VirtualBox was powered off.
- **[OBS] Comparison with `out/baseline-H9a-R3/`**
  (`compare-baseline-resumen.txt`): of 82 files, 79 are equal under the
  rules of `scripts/compare-baseline.py`. The other 3 have only the
  variations of measurement and time accepted in R2 of H9a and in the
  maintenance:
  - `A-h6s.com1`: the new COM1 is an exact prefix, byte by byte, of the
    baseline one, with fewer redraws.
  - `B-h6b.com2`: 3 lines, the calibration `time: tsc hz` and the ns of
    `ldt cerrojo publicar` and `ldt cerrojo retirar`.
  - `B-h6bk.com2`: both have 12 378 lines. The calibration line differs, and
    in 104 lines `S0 VIOKBD.*` (95 `car_*` and 9 `tecla_*`) only bytes 6 and
    7 of the field `bytes`, the time stamp, change.
- **[OBS] COM1 of the existing images.** Equal under the rules in every
  file. Five files differ byte by byte, all in lines that the rules
  exclude: measurements of the S0 probes in `B-s11`, `B-s6b`, `B-sm` and
  `B-s12`; in `B-s12`, also the four lines `S0 S12ARCH.mismo_mitad_s2`,
  whose number depends on the order of the chunks of the two writers (rule
  of S12, R6); and the line `hito5: esperas` of `B-h5` (rule of H5b). This
  is acceptance criterion 5 of H9a.
- The new files `A-h9a.*` and `B-h9a.*` are not in the baseline. **[INF]**
  Their COM2 changes in every run (run identifier and cycles): a later
  comparison needs a rule for the lines `H9A medida` and the identifier.

## 6. Measurements (D-324)

The cycles are those of the TSC in the guest; the µs use only the line
`time: tsc hz` of the same log (`resumen-*.txt`). R1 values are medians per
sector of its section 10.

| Operation | A, boot 1 | A, boot 2 | A per sector | R1 in A per sector |
| --- | --- | --- | --- | --- |
| `leer` 1 sector | 1 410.5 µs | 1 431.7 µs | 1 410.5 µs | 1 375.0 µs (read by polling) |
| `leer` 64 sectors | 90 154.9 µs | 93 011.6 µs | 1 408.7 µs | 1 375.0 µs |
| `escribir` 64 sectors, FLUSH CACHE included | 85 870.9 µs | — | 1 341.7 µs | 1 293.2 µs (write by polling, no flush) |
| `vaciar` | 234.2 µs | — | — | 218.5 µs (FLUSH CACHE) |
| `leer` 64 sectors, reread | 94 095.3 µs | — | 1 470.2 µs | 1 375.0 µs |

- **[OBS]** In A the TSC frequency comes from the line `time: tsc hz` of
  each log (3 312 137 151 Hz and 3 312 068 431 Hz). That same line says
  `invariante=0`.
- **[INF]** In A, the latency per sector is 2.5 % to 6.9 % above R1. Most
  of it is still the transfer by the data port, one seL4 call per word
  (R1, section 10).
- **[INF]** The TSC of A is not invariant according to the CPU; the time
  server calibrated it at boot, and the values above assume it did not
  change during the test.
- **[OBS] B:** the cycles repeat across different operations. In the run of
  the close, `leer` and `escribir` of 64 sectors both took 224 964 670
  cycles, and `leer` of 1 sector and `vaciar` both took 103 480. In the
  previous runs of `test-h9a.sh B` (`out/corridas/h9a/`) `leer` of 1 sector
  and `vaciar` repeated 103 499.
- **[INF]** The guest TSC of Fusion advances in steps that are coarse for
  these intervals. Then 31.2 µs for reading one sector, against 1 161.7 µs
  in R1, is an artifact, not a latency.
- **[DESC]** The latency of B. The values of 64 sectors (65.9 to 69.9 ms,
  about 1.0 ms per sector) are of the order of R1 (1 161.7 µs per sector),
  but I cannot tell how much of them is the step of the counter. Comparing
  B with R1 needs another time source; I did not add one, because it is
  outside the scope.
- No optimization was made (D-324, D-331).

## 7. What R3 still needs

I need the promoter to add ATA/ATAPI-6 (T13/1410D revision 3b) to the
corpus. The precision of D-331 of 11 December 2026 says that R3 does not
close until every ATA entry of `docs/fuentes.md` cites the normative
section, and that I stop and ask if the standard does not arrive before the
close.

- **[OBS]** On 11 December 2026 the corpus (index generation
  `sha256:558c5104…`) has no document with «1410» in its title, and a
  search of «FLUSH CACHE» finds only `alpref.inf` (a processor
  instruction). The ATA entries of `docs/fuentes.md` are therefore marked
  provisional: each one separates what R1 and R3 observed from what only
  the standard supports.
- When the standard is there: I cite its section, with the E7 locator, in
  each entry; I check in its command table that 0x01 is reserved (and
  change the opcode before the close if not); and I check DF, ERR, ABRT,
  nIEN, the words 60, 61, 83 and 85 and the 400 ns pause against the
  observation of R1 and R3.
- **Not provoked:** DF (D-331, precision of 11 December 2026). It is backed
  only by the standard, and so marked.

## 8. Decisions taken during R3 and recorded here

- Track 0 is compared by the host only (promoter, `efa6a5f`); the guest
  reads only the boot sector of the partition.
- The opcode of the controlled command is reserved and provisional
  (architect, D-331, precision of 11 December 2026).
- Source of the ATA values: ATA/ATAPI-6 with the R1 and R3 observation
  (D-331, `3409187`).
- Implementation choices that are not design: the minimal personality
  `h9aper` (A has no VT-x); the CMake variable `H9A_FILES_ARCH` without the
  project prefix, so as not to extend `scripts/kal42-exceptions.txt`.

## 9. Evidence

| File | Content |
| --- | --- |
| `ci-run-cierre.txt` | `scripts/ci.sh --run` on `6280d48` |
| `compare-baseline-resumen.txt` | Comparison with `out/baseline-H9a-R3/` |
| `test-ata.txt` | Output of `test/ata` inside `test-host` |
| `A/`, `B/` | Run of `scripts/test-h9a.sh` inside the close: COM2 and COM1 of each boot, summaries, SHA-256 of the images and of the binaries, commit, machine; in B, the `.vmx` and the VMDK descriptor |
