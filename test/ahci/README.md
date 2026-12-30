# Image `ahci`: AHCI probe (Spec SB)

Test infrastructure only (D-354). It is not a driver: there is no block contract, no
server and no PFS, and the images of CI do not change. The definitive driver, the disk
server and the asynchronous block contract are not authorized.

`scripts/build.sh A|B ahci` builds an image whose root task is the probe,
`arch/x86_64/sonda.c`. It writes on COM2, in lines that start with `AHCI `.

| File | Content |
| --- | --- |
| `ahci.h` | Registers and structures of AHCI, with no code. Their pages are in `docs/fuentes.md`, «AHCI probe (Spec SB)» |
| `dma.c` | `dma_check()`: every address and length of a command is inside the pool. Portable |
| `command.c` | `ahci_build()`: the FIS, the header and the descriptors of a command; `write_allowed()`: the range of the writes; the pattern of the sectors. Portable |
| `host/` | Tests of `dma.c` and `command.c` in the host, run by `scripts/test-host.sh` |
| `arch/x86_64/sonda.c` | The probe: steps 1 to 9 of section 4.3 of the spec |

## Steps

1. **Find.** It walks the PCI bus and takes the first controller of class 01-06-01. It
   prints BAR5, the interrupt, the capabilities and whether a device Untyped covers BAR5.
2. **Prepare.** It enables AHCI, stops every port, starts the first one with a disk and
   sends IDENTIFY DEVICE twice.
3. **Transfer.** 64 reads, 64 writes and 64 FLUSH CACHE EXT of 512, 4096, 16 384 and
   65 536 bytes, by polling. Each flush follows a write and is measured apart.
4. **Interrupt.** The same with one MSI message. There is no code for the interrupt line,
   because the two controllers have MSI; without it, the probe stops.
5. **Processor.** A counter of lower priority during 2 s of reads or writes of 65 536
   bytes, compared with the counter alone before and after. Then the parts of 64 commands:
   build and check, issue, wait, and clear.
6. **Copy.** Between the DMA buffer and normal memory, in the two directions.
7. **Error.** A read past the end, the recovery of 6.2.2.1 of AHCI, and a good read, by
   polling and by interrupt.
8. **Stop and reset.** 10 attempts without any stop, that show that the test sees the
   writes, and 100 for each procedure of section 4.5 of the spec. The reset of the
   controller goes first, in case the other procedure leaves the machine unusable.
9. **Close.** Port, MSI and bus master off.

The time of a transfer goes from the construction of the command to the clearing of its
interrupt cause. It includes the check of the addresses and not the check of the data.

## Safety

- The memory given to the device is one contiguous pool: guard, command list and received
  FIS, command table, data (16 frames), guard. The probe stops if the frames
  are not consecutive. The guards are checked after each step.
- `issue()` is the only function that starts a command, once for each `check()`, which
  calls `dma_check()` and stops the probe if an address is outside the pool or a write is
  outside LBA 16384 to 41087.
- Before the bus master and the port are used, every port is idle. After a failure, the
  bus master is cleared.

## Run

`scripts/test-ahci.sh --tcg` makes the disk again (`scripts/ahci_imagen.py base`), runs the
probe in QEMU without acceleration, checks the record with `scripts/ahci_comprobar.py` and
every sector of the disk with `scripts/ahci_imagen.py comprobar`. The result is functional
only: its times are not a measurement. On macOS, `scripts/test-ahci.sh A` does the same with
hvf, and `scripts/test-ahci.sh B` in Fusion, with the disk on `sata0:0`. The runs are kept in
`out/corridas/sb2/`.

A late write after a stop is a result, not a failure of the test: the summary prints it as
`info`. The absence of late writes is evidence of that machine and version only.

Architecture: the PCI ports, the time stamp counter and the calls to seL4 are in
`arch/x86_64/`; `ahci.h`, `dma.c` and `command.c` do not depend on it (D-143).

Decisions: D-04, D-143, D-293, D-353, D-354.
