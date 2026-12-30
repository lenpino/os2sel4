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
| `host/` | Tests of `dma_check()` in the host, run by `scripts/test-host.sh` |
| `arch/x86_64/sonda.c` | The probe: steps 1 and 2 of section 4.3 of the spec |

## What it does today (SB1)

1. **Find.** It walks the PCI bus, prints every function, and takes the first controller
   of class 01-06-01. It prints BAR5, the interrupt line and pin, the capabilities, MSI
   included, and whether a device Untyped covers BAR5.
2. **Prepare.** It enables AHCI, applies the handoff from the BIOS if there is one, prints
   the state in which the boot left each port, and stops them all. Then it starts the
   first port with a disk and sends IDENTIFY DEVICE twice, by polling. At the end it stops
   the port and clears the bus master.

Steps 3 to 9 (transfers, interrupts, processor, copy, errors, stop and reset) belong to
SB2.

## Safety

- The memory given to the device is one contiguous pool of 5 frames: guard, command list
  and received FIS, command table, data, guard. The probe asks seL4 for the physical
  address of each frame and stops if they are not consecutive.
- `issue()` is the only function that starts a command. It reads back the addresses that
  the port and the structures have, calls `dma_check()`, and stops if one is outside the
  pool.
- Before the bus master and the port are used, every port is idle. After a failure, the
  bus master is cleared.
- The guards are checked after each step. The probe does not write the disk.

## Run

`scripts/test-ahci.sh --tcg` makes the disk again, runs the probe in QEMU without
acceleration, and checks the record with `scripts/ahci_comprobar.py` and the SHA-256 of the
disk. The result is functional only: no time is reported. The run is kept in
`out/corridas/sb1/`. On macOS, `scripts/test-ahci.sh A` does the same with hvf, and
`scripts/test-ahci.sh B` in Fusion, with the disk on `sata0:0`.

Architecture: the PCI ports, the time stamp counter and the calls to seL4 are in
`arch/x86_64/`; `ahci.h` and `dma.c` do not depend on it (D-143).

Decisions: D-04, D-143, D-293, D-353, D-354.
