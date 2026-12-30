# SB1: the close

**Nothing is needed.** The promoter approved this close and authorized SB2, only for the
probe, on 30 December 2026.

**Summary.** The AHCI probe finds the controller, prepares it and receives the identification of
the disk by DMA in QEMU with hvf and in VMware Fusion. Both passed in their first run. The disk
did not change and no byte was written outside the buffer.

- Date: 30 December 2026. Spec: `docs/specs/SB.md`, sections 4 and 5. Decision: D-354.
- Code: `13c406d`, which has `main` at `d54e256`. The probe is the one of the early part: only
  its script changed, `scripts/test-ahci.sh A` and `B`.
- Early part, in the cloud: `docs/investigacion/sb/2026-12-29-sb1-qemu/README.md`.
- Machine: iMac, macOS 26.7.3. A is QEMU 9.2.3 with hvf; B is Fusion 26.0.1.
- Marks: [OBS] observed; [INF] inferred; [UNK] not known. No time is reported (section 5 of the
  spec).

## 1. Result [OBS]

| Check | A | B |
| --- | --- | --- |
| One AHCI controller, with BAR5 covered by a device Untyped | Yes | Yes |
| MSI present | Yes | Yes |
| Every port stopped before the memory was given to the device | 6 of 6 | 30 of 30 |
| Addresses of the two commands accepted by the check of the pool | Yes | Yes |
| Bytes received by each IDENTIFY | 512 | 512 |
| Bytes changed after the 512, or in the guards | 0 | 0 |
| The two IDENTIFY are equal | Yes | Yes |
| Sectors declared by the disk, those of the image | 257 040 | 257 040 |
| Port stopped and bus master off at the end | Yes | Yes |
| SHA-256 of the disk image, before and after | Equal | Equal |

The SHA-256 of the image is
`43997bac55ae0d74e05f42a24b0e925eb8718350295a3dde35a8ae4a8be83e59` in the four readings.

## 2. The two controllers [OBS]

| | A | B |
| --- | --- | --- |
| PCI identity | 8086:2922 | 15AD:07E0 |
| BAR5 | FEBF1000h | FEBFF000h |
| Interrupt line and pin | 11, 1 | 11, 1 |
| MSI | One message, 64-bit address | One message, 64-bit address |
| AHCI version | 1.0 | 1.3 |
| Ports and slots | 6 and 32 | 30 and 32 |
| Addresses of 64 bits, NCQ | Yes, yes | Yes, yes |
| Handoff from the BIOS, staggered spin-up | No, no | No, no |
| Disk | «QEMU HARDDISK» | «VMware Virtual SATA Hard Drive» |

This answers two [UNK] of the spec: the installed Fusion offers AHCI, and these lines work, over
the same kind of raw image (section 4.1): `sata0.present = "TRUE"`, and `sata0:0` with
`present`, `deviceType = "disk"`, `fileName` and `startConnected`.

## 3. What this means for the next stages

- **Both machines leave the controller active after the boot** [OBS]. The port of the disk is
  running and the bus master is on. In Fusion the 29 ports without a disk also have the
  reception of FIS enabled (`cmd=0x44016`). So every port has to be stopped, and not only the one
  of the disk, before the memory left free by the boot is used [INF].
- **The position of the C bit of the command FIS**, which the early part had seen only in QEMU,
  is also right in Fusion [OBS]: the command completed.
- **The two controllers report the end of IDENTIFY differently** [OBS]. The interrupt status of
  the port is 3h in A and 2h in B: A also marks the bit of the Device to Host Register FIS. SB2
  must accept both, and must not wait for the first bit after a PIO read [INF].
- **OS/2 PPC:** no new architectural difference. No interface is defined.
- **Exceptions of D-354:** only A4 is registered. A3 arrives with the waits of SB2.

## 4. Conditions of the close

| Condition of section 5 | State |
| --- | --- |
| Steps 1 and 2 in A and in B | Met |
| `scripts/ci.sh` green over the code of `main` with SG | Met: «ci: OK» over `13c406d` on the iMac, in 51 minutes |
| Review of the promoter | Approved, 30 December 2026 |

**`scripts/ci.sh`** [OBS]: host tests with the sanitizers in 33 of 33 suites, builds of A and B,
static analysis without new findings, and architecture rules. The preflight met all its
conditions and none was accepted by hand. It gave one notice, which does not block: two GRUB
packages are at `2.12-9+deb13u4`, and `toolchain.lock` has `2.12-9+deb13u2`. This run is also
the one of the close of SB3 and SB4. It was made without `--run`: the integration tests belong to
the close of the whole spec.

## 5. Not covered

- The handoff from the BIOS, staggered spin-up, a controller without 64-bit addresses and a port
  that does not stop. Neither controller has these cases.
- Transfers of sectors, interrupts, errors and the stop with a command in progress. They are SB2.
- The physical machine.
- The raw records are on the iMac, in `out/corridas/sb1/2026-12-30T071333-A-hvf` and
  `2026-12-30T071336-B` of the working copy of the baseline. The one of A has a personal path, so
  it is not published. SHA-256 of `serial.log` in B:
  `13e009cd2a95cef89a6d7a2d7cdee7dc91020d55be6218ce5c8a7a5431ca8ff0`.
