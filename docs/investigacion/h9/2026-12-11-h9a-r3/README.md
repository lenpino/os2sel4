# H9a R3: ATA PIO backend, image h9a and integrated test in two boots

- Spec H9, section «H9a», round R3. Decisions: D-319, D-320, D-322, D-323,
  D-324, D-329, D-330 and D-331, with its precisions of 11 December 2026
  (`8e4d2e1`; source of ATA, `3409187`) and the precision of «Prueba
  integrada» (`efa6a5f`).
- Date: 11 December 2026. Code: `9f66a1e` (requirements 1 to 4), `6280d48`
  (requirements 5 to 9) and `92b7aea` (contrast with ATA/ATAPI-6).
- Status: **complete, for review: the close of H9a.** `ci.sh --run` is
  green on `92b7aea`, and every ATA entry of `docs/fuentes.md` cites its
  section of the standard.
- Labels: **[OBS]** is observed, with the path of the evidence; **[INF]** is
  inferred; **[DESC]** is what I do not know.

**Summary.** `files` reads and writes sectors through the ATA PIO backend
and finds the partition through the MBR. In A and B the integrated test
wrote 64 authorized sectors on the first boot and verified them on the
second, and the host found track 0 and every other sector unchanged. The
contrast with ATA/ATAPI-6 led to four corrections of the backend, each with
a host test that fails with the code before them. The latencies of B are
not reliable: the guest TSC of Fusion repeats values (section 6).

## 1. What was asked and where it is

| Item of the instruction | Where |
| --- | --- |
| 1. Backend, primary channel, master, LBA28, four commands, polling with nIEN = 1, port access separated from the logic, at most 255 sectors per command | `servers/files/arch/x86_64/ata_pio.c` and `.h` (logic), `ata_puertos.c` and `.h` (seL4) |
| 2. Polling limit per stage, three distinct results with their record | `ata_pio.h`, «Phases of a command and their polling limits» |
| 3. Durability | `ata_pio.c`, `vaciar_cache` |
| 4. Host tests over a simulated ATA device | `test/ata/` (739 checks; `test-ata.txt`) |
| 5. Image h9a | `test/h9a/servers.toml`, `test/h9a/CMakeLists.txt`, `servers/files/servidor.c` (`OS2_FILES_H9A`) |
| 6. Integrated test, two boots | `test/h9a/h9a.c` |
| 7. `scripts/test-h9a.sh` | `scripts/test-h9a.sh` and `scripts/h9a.py` |
| 8. Measurements (D-324) | Lines `H9A medida`, section 6 |
| 9. h9a in `ci.sh --run` | `scripts/ci.sh` (build-A, build-B, run-A, run-B) |
| 10. Baseline, green run, evidence | `out/baseline-H9a-R3/`, section 5, this directory |
| Source of ATA (D-331, `3409187`) | `docs/fuentes.md`, «ATA PIO»; section 7 |

## 2. Backend

- **Structure.** The logic is plain C without seL4 or the C library; the
  four port accesses are behind `struct ata_puertos`. On seL4,
  `ata_puertos.c` takes the caps of the two port ranges of `servers.toml`; a
  refused access reads as 0xFF or 0xFFFF and is counted, so the stage ends
  by its limit. The autonomy test shows that `ata_pio.c` needs only
  `blq_rango` and `blq_diagnosticar`.
- **Commands.** `ata_iniciar` writes nIEN = 1 on the device control
  register, selects the master (0xA0) and runs IDENTIFY. `leer` and
  `escribir` check the range, split the request into commands of at most 255
  sectors and select the master with 0xE0 and LBA bits 27 to 24. The count
  register never gets 0.
- **Stages and limits** (D-331, 2), in reads of the alternate status. The
  equivalences use the 4 to 5 µs per port access of R1.

  | Stage | Waits for | Source | Limit | Approximate |
  | --- | --- | --- | --- | --- |
  | PREVIA | BSY = 0 and DRQ = 0, before writing the device register | 7.7.3 | 100 000 | 0.4 to 0.5 s |
  | LISTO | BSY = 0, DRQ = 0 and DRDY = 1, before writing the command register | 7.4.3, 7.15.6.2 | 100 000 | 0.4 to 0.5 s |
  | DATOS | BSY = 0 and DRQ = 1, before every sector; ERR or DF end the command | 9.5, 9.6 | 1 000 000 | 4 to 5 s |
  | FIN | BSY = 0 and DRQ = 0, after the data or a command without data; ERR or DF end it | 9.4 to 9.6 | 1 000 000 | 4 to 5 s |

  PREVIA and LISTO do not check ERR or DF: ERR stays set until a new
  command is written (7.15.6.7), as after the abort of the controlled
  test. After writing the device or the command register, four reads of
  the alternate status make the 400 ns pause (9.4 to 9.6). After every data
  block, one read is discarded (9.5, HPIOI1; 9.6, HPIOO0). These are
  provisional limits, not a real-time guarantee.
- **Diagnostic record.** The phase carries the command in bits 23 to 16
  and the stage in the low bits (`ATA_FASE`); for example 0x300101 is
  DATOS of WRITE SECTORS and 0x300103 is PREVIA. With ERR or DF the record
  holds the status and the error register (`hay_error` 1); with the limit,
  the last status read (`hay_error` 0).
- **Capacity.** Words 60 and 61 are the number of sectors, capped at
  0FFFFFFFh (8.15.29); the last valid LBA is at most 0FFFFFFEh, and
  `blq_rango` refuses anything beyond before a command is sent.
- **Durability** (D-323, D-331). After the last WRITE SECTORS, `escribir`
  sends FLUSH CACHE. If word 85 announces the write cache, any failure of
  that FLUSH CACHE is returned. If not, the command is sent all the same,
  and an abort (ERR with ABRT, without DF) is accepted, counted in
  `abrt_aceptados` and kept in `ultimo_abrt`; any other failure is returned.
  `vaciar` applies the same rule. A failed WRITE SECTORS ends the request
  without FLUSH CACHE.
- **[OBS] Host tests** (`test-ata.txt`): 14 tests and 739 checks, with ASan
  and UBSan, over a simulated device. They cover IDENTIFY, including words
  60 and 61 beyond LBA28 and a floating bus; requests of 1, 255, 256 and
  600 sectors, and of 256 sectors near the end of LBA28; ERR and DF in
  DATOS and FIN, in the first and in the second command of a request; ERR
  and DF ignored in PREVIA and LISTO; the limit of every stage; FLUSH CACHE
  with and without the cache announced, including the accepted abort and
  the refused cases; `escribir` never `BLQ_OK` when the FLUSH CACHE it
  needs fails; the controlled command; and the four cases of section 7.

## 3. Image h9a and integrated test

- **Image** (D-331, 3). `test/h9a/servers.toml` is `idl/servers.toml` with
  two changes: `files` has `ioports = [[0x1F0, 0x1F7], [0x3F6, 0x3F6]]`
  and no `irq`, and the personality is `h9aper`, which only reports that it
  is ready. **[INF]** The personality of production needs the monitor, and
  the monitor needs VT-x, which A lacks. The code of the test is built into
  `files` only in h9a (`OS2_FILES_H9A`); in every other image `files`
  compiles as before.
- **Raw device.** `files` uses it only in `blq_particion_abrir`; from there
  on, the test has only the view of the partition. The controlled command
  uses the ports of the backend, not the block device.
- **Precision of 11 December 2026 (`efa6a5f`).** The guest compares only
  the boot sector of the partition, through the view; it never reads track
  0. The host compares track 0. No new interface was added.
- **Controlled command** (D-331, precision of 11 December 2026). Opcode
  0x01, without data, reserved in ATA/ATAPI-6 (Table E.1).
- **Run identifier.** The first boot takes it from the TSC (bit 0 set) and
  writes it in every authorized sector, in the pattern of `scripts/h9a.py`;
  the second boot reads it from the first sector and verifies the 64.

## 4. Results in A and B

Runs of the close, inside `ci.sh --run` on `92b7aea`: `A/`
(`2026-12-11T153913-A`, QEMU 9.2.3 with hvf) and `B/`
(`2026-12-11T155120-B`, vmrun 1.17.0). Both end with `rc=0`. The runs on
`6280d48`, before the contrast, are in `corrida-6280d48/` and gave the same
results.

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
  of the images is in `sha256-imagenes.txt`: the reconstructed template has
  the registered SHA-256 (`003e0f25…`), and the image after boot 2 equals
  the image after boot 1.
- **[OBS]** In B, the device does not announce the write cache and FLUSH
  CACHE succeeded on every call, as in R1: no abort was accepted.
- **[OBS]** COM1 of h9a has only `S7 consola`, after the messages of
  SeaBIOS and iPXE in A; the integrated test writes nothing there.
- **[DESC]** How a device without the cache announced answers an aborted
  FLUSH CACHE: neither A nor B produced one, so only the host tests cover
  that path.
- **Acceptance criteria of H9a.** **[OBS]** 3: in A and B the integrated
  test passes both boots, and from the host only the authorized sectors
  changed. 4: success, device error and exhausted limit are distinct
  results with their COM2 record (the controlled command shows the device
  error in A and B; the limit and DF only in the host tests).

## 5. Close

- **[OBS] Baseline:** `out/baseline-H9a-R3/`, the 83 outputs of
  `out/ci/serial/` of the green run of the maintenance (`092bbd6`), copied
  before any change of R3.
- **[OBS] `scripts/ci.sh`** green before each commit of code: on the state
  of `9f66a1e` (the integration set aside with `git stash`, and the old
  build directories of h9a moved away, because the analysis read their
  `compile_commands`), of `6280d48` and of `92b7aea`.
- **[OBS] `scripts/ci.sh --run`** on `92b7aea` started at 18:21:30Z and
  ended in `ci: OK` at 18:51:51Z (`ci-run-cierre.txt`): `test-host` with 29
  of 29 suites with ASan and UBSan, among them `test/ata`; builds of A and
  B; analysis and architecture without new findings; runs in A and B,
  including `test-h9a.sh`. The architecture rule raised no objection, and no
  exception of N1 was added. The ArcaOS VM of VirtualBox was powered off.
  The run on `6280d48` was also green (`corrida-6280d48/ci-run.txt`).
- **[OBS] Comparison with `out/baseline-H9a-R3/`**
  (`compare-baseline-resumen.txt`): of 82 files, 80 are equal under the
  rules of `scripts/compare-baseline.py`. The other 2 have only the
  variations of measurement and time accepted in R2 of H9a and in the
  maintenance:
  - `B-h6b.com2`: 3 lines, the calibration `time: tsc hz` and the ns of
    `ldt cerrojo publicar` and `ldt cerrojo retirar`.
  - `B-h6bk.com2`: both have 12 378 lines. The calibration line differs, and
    in 104 lines `S0 VIOKBD.*` (95 `car_*` and 9 `tecla_*`) only bytes 6 and
    7 of the field `bytes`, the time stamp, change.
- **[OBS] COM1 of the existing images** is equal under the rules in every
  file (acceptance criterion 5). In the run on `6280d48`, the five files
  that differed byte by byte differed only in lines that the rules exclude
  (measurements of the S0 probes, the segments `S0 S12ARCH.*_s<k>` of S12
  and the line `hito5: esperas` of H5b).
- The new files `A-h9a.*` and `B-h9a.*` are not in the baseline. **[INF]**
  Their COM2 changes in every run (run identifier and cycles): a later
  comparison needs a rule for the lines `H9A medida` and the identifier.

## 6. Measurements (D-324)

The cycles are those of the TSC in the guest; the µs use only the line
`time: tsc hz` of the same log (`resumen-*.txt`). R1 values are medians per
sector of its section 10.

| Operation | A, boot 1 | A, boot 2 | A per sector | R1 in A per sector | Difference |
| --- | --- | --- | --- | --- | --- |
| `leer` 1 sector | 1 474.3 µs | 1 452.9 µs | 1 474.3 µs | 1 375.0 µs (read by polling) | +7.2 % |
| `leer` 64 sectors | 84 861.9 µs | 85 656.3 µs | 1 326.0 µs | 1 375.0 µs | −3.6 % |
| `escribir` 64 sectors, FLUSH CACHE included | 78 886.1 µs | — | 1 232.6 µs | 1 293.2 µs (write by polling, no flush) | −4.7 % |
| `vaciar` | 148.4 µs | — | — | 218.5 µs (FLUSH CACHE) | — |
| `leer` 64 sectors, reread | 85 204.1 µs | — | 1 331.3 µs | 1 375.0 µs | −3.2 % |

- **[OBS]** In A the frequency comes from the line `time: tsc hz` of each
  log; that line also says `invariante=0`.
- **[INF]** In A, the latency per sector stays within 8 % of R1, and the
  backend's extra reads (PREVIA, LISTO, the discarded read) do not show.
  Most of the cost is still the transfer by the data port, one seL4 call
  per word (R1, section 10).
- **[INF]** The TSC of A is not invariant according to the CPU; the values
  assume that it did not change during the test.
- **[OBS] B:** the cycles repeat across different operations. In the run of
  the close, `leer` and `escribir` of 64 sectors both took 218 275 806
  cycles, and `leer` of 1 sector and `vaciar` both took 103 449. The run on
  `6280d48` showed the same pattern.
- **[INF]** The guest TSC of Fusion advances in steps that are coarse for
  these intervals, so 31.2 µs for reading one sector, against 1 161.7 µs
  per sector in R1, is an artifact, not a latency.
- **[DESC]** The latency of B. The values of 64 sectors (65.9 ms, about
  1.03 ms per sector) are of the order of R1, but I cannot tell how much of
  them is the step of the counter. Comparing B with R1 needs another time
  source; I did not add one, because it is outside the scope.
- No optimization was made (D-324, D-331).

## 7. Contrast with ATA/ATAPI-6

The promoter added `misc/ata-atapi-6-3b.pdf` to the corpus (index
generation `sha256:4f4a9198…f0bc`). The plan of E7 (`context_e7 plan
--task-type document_research --mcp`) was not degraded: MCP 1.5.0 with that
generation. Every page was located with the MCP and with the text of the
PDF, and its printed page read from its footer. The corpus marks the text
«unverified».

- **[OBS] Citations.** Every ATA entry of `docs/fuentes.md` cites section,
  printed page and physical page, and separates what the standard documents
  from what R1 and R3 observed. The passages of 9.5 (HPIOI1) and 9.6
  (HPIOO0) are transcribed verbatim, because the state diagrams of those
  pages come out split.
- **[OBS] Opcode 0x01** is «R», reserved, in Table E.1 (p. 475/489), and is
  not in the list of Table E.2. It stays.
- **Four differences, corrected in `92b7aea`** (decision of the promoter of
  11 December 2026, only in the backend):

  | Difference | Source | Correction | Host test |
  | --- | --- | --- | --- |
  | The device register was written without checking BSY = 0 and DRQ = 0 | 7.7.3, p. 66/80 | Stage PREVIA | `drq_antes_de_device` |
  | The command register was written without checking DRQ = 0 | 7.4.3, p. 64/78 | LISTO also waits for DRQ = 0 | `drq_o_sin_drdy_antes_de_command` |
  | The first status read after a data block was used | 9.5 and 9.6, p. 333/347 and 337/351 | One read discarded after every block | `lectura_descartada_tras_bloque` |
  | Words 60 and 61 were capped at 0x10000000 | 8.15.29, p. 124/138 | Capped at 0FFFFFFFh; last LBA 0FFFFFFEh | `lba28` |

  **[OBS]** The four tests fail with the code of `6280d48`: 35 of their 76
  checks (`control-ata-6280d48.txt`). Before the corrections, nothing failed
  in A or B.
- **[OBS] I/O addresses.** ATA/ATAPI-6 defines each register only by CS0-
  or CS1- and DA2 to DA0 (7.2 to 7.15); no page of the standard contains
  0x1F0 to 0x1F7 or 0x3F6. The addresses stay as the observation of R1 and
  R3, valid only for A and B (D-319). The search found one document of the
  corpus that does list them: «Table 10. IDE I/O Addressing» of
  `os2powerpc/IBM_PC_&_ThinkPad_Power_Series.pdf` (p. 87/109), for the IBM
  Power Series (PowerPC). The instruction assumed the corpus did not
  document them; I record that page as evidence of another platform, not as
  the source for A and B.
- **[OBS] FLUSH CACHE.** The standard makes it mandatory for a device
  without the PACKET feature set (8.12.2), and B does not announce it in
  word 83 although the command works. D-331 (5) accepts an abort without
  the write cache announced; the standard gives no exception for that case,
  so the rule stays a decision of the project.
- **[DESC] Words 60 and 61.** 8.15.29 says the field holds «a value that is
  one greater than the total number of user addressable sectors». A and B
  give 257 040, the number of sectors of the image. I use the field as the
  number of sectors, as the promoter decided; the wording of the standard
  is not explained by what I read.
- **Not provoked:** DF (D-331, precision of 11 December 2026). It is backed
  only by the standard (7.15.6.3), and so marked.

## 8. Decisions taken during R3 and recorded here

- Source of the ATA values: ATA/ATAPI-6 with the observation of R1 and R3
  (D-331, `3409187`).
- Track 0 is compared by the host only (promoter, `efa6a5f`).
- The opcode of the controlled command is a reserved code (architect);
  confirmed in Table E.1.
- The four corrections of section 7, only in the backend (promoter). They
  also touch `ata_pio.h`, for the new stage, its limit, the discarded read
  and the cap.
- The I/O addresses: the register and its CS/DA address from the standard;
  the addresses as observation of A and B, never attributed to ATA/ATAPI-6
  (architect, approved by the promoter).
- Implementation choices that are not design: the minimal personality
  `h9aper` (A has no VT-x); the CMake variable `H9A_FILES_ARCH` without the
  project prefix, so as not to extend `scripts/kal42-exceptions.txt`.

## 9. Evidence

| File | Content |
| --- | --- |
| `ci-run-cierre.txt` | `scripts/ci.sh --run` on `92b7aea` |
| `compare-baseline-resumen.txt` | Comparison with `out/baseline-H9a-R3/` |
| `test-ata.txt` | Output of `test/ata` inside `test-host` |
| `control-ata-6280d48.txt` | The four new tests against the code of `6280d48` |
| `A/`, `B/` | Run of `scripts/test-h9a.sh` inside the close: COM2 and COM1 of each boot, summaries, SHA-256 of the images and of the binaries, commit, machine; in B, the `.vmx` and the VMDK descriptor |
| `corrida-6280d48/` | The same for the green run on `6280d48`, before the contrast |
