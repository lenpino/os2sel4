# SB1, early part: the AHCI probe in QEMU, in the cloud

**Needed from the promoter:** nothing now. The review of this report belongs to the close
of SB1, which is pending (section 6).

**Summary.** In QEMU without acceleration, a program over seL4 finds the AHCI controller,
prepares it, and receives the 512 bytes of IDENTIFY by DMA, twice and equal. No address
left the pool, the guards did not change, and the disk image is identical. This shows only
that the steps work: no time was measured, and A with hvf and B in Fusion were not run.

- Date: 29 December 2026. Spec: `docs/specs/SB.md`, sections 4.2 to 4.4 and 5. Decision:
  D-354.
- Commit of the probe and of the runs: `a4868da`, in the branch
  `claude/project-thread-q6a9r5`, over `main` at `6973856`, without SG.
- Machine: QEMU 10.0.13 of the container, TCG, one processor, `pc` with `ich9-ahci`. The
  project uses 9.2.3 with hvf in the iMac, which was not touched.
- Marks: [OBS] observed, with its record; [INF] inferred; [UNK] not known.

## 1. What was built

| File | Content |
| --- | --- |
| `test/ahci/` | Image `ahci`: the probe, the check of the DMA addresses and its host tests |
| `scripts/test-ahci.sh` | Runs the probe with a new disk and keeps the record |
| `scripts/ahci_comprobar.py` | Checks the record and decodes IDENTIFY |
| `scripts/run-qemu.sh` | Option `--ahci`. Without it, the arguments of QEMU do not change |
| `docs/fuentes.md` | The source of each value, written before the code (`3e39f2f`) |

It is not a driver. There is no server, no block contract, and no change in the images of
the system.

## 2. Step 1: find (`serial.log`) [OBS]

- The PCI bus has 7 functions, and one is an AHCI controller: 0:4.0, identifier
  8086:2922, class 01-06-01.
- BAR5 is FEBF1000h. A device Untyped of 4 MB at FE800000h covers it, so the root task can
  map the registers without a change in the kernel.
- The interrupt is line 11, pin A. MSI is present, with one message and addresses of 64
  bits. SB1 does not enable any interrupt.
- The controller declares 32 slots, 6 ports, addresses of 64 bits and AHCI 1.0. It has no
  handoff from the BIOS, and no staggered spin-up.

## 3. Step 2: prepare (`serial.log`) [OBS]

- **The boot leaves the port of the disk running and the bus master on** (`cmd=0xc017`,
  `comando=0x107`). The probe stops the six ports before it gives them any memory.
- The pool is 5 contiguous frames at 08001000h. seL4 gave their addresses.
- The check accepted the addresses of the two commands. Each one transferred 512 bytes,
  and nothing changed after them in the buffer nor in the two guards.
- The disk is «QEMU HARDDISK», with 257 040 sectors, which is the size of the image.
- At the end the port is stopped and the bus master is off. The SHA-256 of the image is
  the same before and after (`resumen.txt`).

## 4. Other cases (`casos/`) [OBS]

| Machine | Result |
| --- | --- |
| Without an AHCI controller | The probe stops with «sin controlador AHCI» |
| Controller without a disk | It stops the six ports, and stops with «ningun puerto tiene un disco» |
| CD in port 0 and disk in port 1 | It skips the CD and completes IDENTIFY in port 1 |

These three were run with QEMU by hand in the container, with the arguments of
`run-qemu.sh --tcg` and these devices instead of its disk:

- Without a controller: `-drive file=…,format=raw,if=ide,index=0,media=disk`.
- Without a disk: `-device ich9-ahci,id=ahci0`.
- With a CD: a file in `-device ide-cd,bus=ahci0.0` and the disk in
  `-device ide-hd,bus=ahci0.1`.

In the first two, `ahci_comprobar.py` also reports the failure, as it must.

## 5. What this means for the next stages

- **[INF]** A driver has to stop every port before the memory left free by the boot is
  used for something else, because the controller still has the addresses that the BIOS
  gave it. The probe did not record those addresses. Proposed for the spec of stage 2b.
- **[INF]** The position of the C bit of the command FIS, which `docs/fuentes.md` marks as
  inferred, is right for the device of QEMU. In Fusion it is still not verified.
- **OS/2 PPC:** no new architectural difference. The probe does not define any interface.
- **Other architectures:** the PCI ports and the calls that depend on x86 are in
  `test/ahci/arch/x86_64/`; the structures and the check of addresses are common (D-143).
- **Exceptions of D-354.** Only A4 is registered. A3 allows the waits for the interrupt,
  which start in SB2, and the rule checker reports an exception without use.

## 6. Pending for the close of SB1

1. SG closed, and the branch updated over that `main`.
2. The probe in A, with hvf and QEMU 9.2.3, and in B, in Fusion. `scripts/test-ahci.sh`
   only has `--tcg`: the two variants are written then. The image of B was built, but it
   was not booted. [UNK] The controller of Fusion, its registers and its handoff.
3. `scripts/ci.sh` green over that code.
4. The review of the promoter. SB2 does not start before it.

Paths not exercised here: the handoff from the BIOS, staggered spin-up, a controller
without addresses of 64 bits, and a port that does not stop.

## 7. Checks of the repository

Run in the cloud over `a4868da`. **The full `scripts/ci.sh` was not run**: it belongs to
the close (section 6).

- `scripts/test-host.sh`: all the tests passed, with the sanitizers in 33 of 33 suites. The
  suite of `dma_check()` has 38 checks, with cases at the limits and with overflow.
- Portability, kal42 naming and architecture rules: no new finding.
- Builds: `ahci` in A and B, and `s1` and `h9` in A.
- `scripts/check-analisis.sh` ends with an error in this container, and it does not count
  as passed. `-fanalyzer` has no new finding. The exceptions it calls obsolete are of
  images that were not built. cppcheck is version 2.13.0, not the 2.17.1 of the project,
  and it does not recognize the macro `OS2SEL4_CONFIG` in this probe, in the one of H9 nor
  in `roottask/main.c`. With the macro defined by hand, the probe has no warning. The
  valid run is the one of the close.
