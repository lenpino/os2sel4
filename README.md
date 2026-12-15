# os2sel4

A 32-bit OS/2 personality on the seL4 microkernel (x86_64 with VT-x). Each
OS/2 program runs unchanged as a guest inside a process container, and a
monitor per thread turns its API calls into seL4 IPC to native servers.

- Specifications: `docs/specs/`
- Decision record: `docs/decisiones.md`
- Source of every compatibility datum: `docs/fuentes.md`
- Architecture: `docs/arquitectura.md` and `docs/arquitectura/`
- Rules for coding agents: `CLAUDE.md` and `AGENTS.md`

Licence: GNU General Public License, version 2 (`LICENSE`; D-33).

## Status (14 December 2026)

Spec H9 (persistent storage) is in its last round. H9a (ATA PIO block
backend) and H9b (read-only FAT16) are closed. In H9c (writing on FAT16),
R3 was presented for review on 14 December 2026: an OS/2 program and a
native client write files on `E:`, read them back after a reboot, and match
the ArcaOS oracle. `scripts/ci.sh --run` is green on `e227df4`. Still
pending: `CHKDSK` in ArcaOS on the images that os2sel4 wrote, and the slack
probe (`docs/investigacion/h9/2026-12-14-h9c-r3/`). R3 closes H9c and H9.

What runs today:

| Area | Specs | What exists |
| --- | --- | --- |
| Build, generator and quality | S1, S2, SK, SP, SQ | Two configurations: A (QEMU, without VT-x) and B (VMware Fusion, with VT-x). `stubgen` generates every stub, marshaller and dispatcher from `idl/` and `api/`. The quality pipeline is `scripts/ci.sh`. |
| Kernel side | S3, S4, S5, S8, S10, S11, ST | The root task, the VT-x monitor and guest memory. Also the core services, threads and memory, the transfer windows and the time service. |
| Servers | S7, S8, S9, S12, H7 | `console`, `memory`, `objects`, `proc`, `time`, `files` and `pipes` (`servers/`). |
| OS/2 personality | S6a, S6b, S13, SM, H5 | The LX loader, the `os2` server, `DOSCALLS.DLL` and `NLS.DLL`, the termination of DLLs and mutex semaphores. H5 is the program of milestone 5. |
| Console | H6, H6b, H8 | The text session, the 16-bit shims and the interactive console (VGA text and PS/2 keyboard). |
| Processes and exceptions | H7, H7b | Processes, handles, pipes, volumes and the delivery of exceptions. |
| Storage | H9 | The ATA PIO backend (`lib/bloques`, `servers/files`) and the FAT16 PFS (`lib/files/fat16.c`). The volume is mounted as `E:`, read/write in the test images. |

ArcaOS 5.0.8, in a VirtualBox VM, is the reference for the behaviour of
OS/2. Every comparison with it is recorded in `docs/investigacion/`.

## Build (Spec S1)

The scripts run in the container of `build/Dockerfile`. Called from macOS,
they re-run themselves there. QEMU with hvf and VMware Fusion run on macOS.
QEMU is taken from `QEMU_X86`, never from `PATH`.

```sh
git clone --recurse-submodules <repo> os2sel4 && cd os2sel4
scripts/build.sh A            # images in out/A/
scripts/run-qemu.sh           # macOS, QEMU_X86 with hvf; waits for «S1 OK A»
scripts/run-qemu.sh --tcg     # container, no acceleration
scripts/build.sh B            # images and os2sel4.iso in out/B/
scripts/run-fusion.sh         # macOS, VMware Fusion; waits for «S1 OK B» and the VT-x probe
scripts/build.sh A|B <image>  # a test image, in out/<config>-<image>/
```

Each test image has its own script, `scripts/test-<image>.sh A|B`, which
boots the image built by `scripts/build.sh` and checks its serial output.
Every image has two serial ports. COM1 (`com1.log`) belongs to the console
server, and COM2 (`serial.log`) to the kernel and debugging (D-61).

Debugging: `scripts/run-qemu.sh --gdb` with `scripts/gdb-A.sh` (port 1234),
and `scripts/run-fusion.sh --gdb` with `scripts/gdb-B.sh` (port 8864).

## Stub generator (Spec S2)

```sh
scripts/stubgen.sh            # generates out/gen/ and links out/test-dll/DOSCALLS.DLL
scripts/test-host.sh          # Python and C host tests, with ASan and UBSan; exit 0 if all pass
```

`scripts/build.sh` runs `scripts/stubgen.sh` before compiling. The inputs
are `idl/` (internal services and `servers.toml`) and `api/` (the map of
the OS/2 API and `errors.toml`). The output in `out/gen/` is not versioned.

## Local verification (D-185)

```sh
scripts/ci.sh                 # container: host tests, builds of A and B, static analysis, architecture rules
scripts/ci.sh --run           # macOS: also every integration test in QEMU (A) and VMware Fusion (B)
scripts/compare-baseline.py out/baseline-<name> out/ci/serial
```

`scripts/ci.sh` runs before every commit that closes a requirement.
`scripts/ci.sh --run` runs when a spec closes. The output of each step goes
to `out/ci/`. With `--run`, the COM1 and COM2 of every test go to
`out/ci/serial/`, and `scripts/compare-baseline.py` compares them with a
baseline. The VirtualBox VM of ArcaOS must not be running during runs in B.

## Reproducibility (S3, R10)

Two builds of A and B from clean clones (14 October 2026) gave files that
are identical byte for byte. These were `kernel.elf`, `kernel.elf32` and
`roottask.elf` of `out/A/` and `out/B/`, `out/B/os2sel4.iso` and
`hello.exe`. `scripts/dump-imports.sh --check` also matched the fixtures.

- The ISO sets its dates (files, volume and UUID) to the date of the last
  commit; see `scripts/build.sh`.
- The repository is always mounted at `/os2sel4` inside the container
  (`scripts/common.sh`), because absolute paths enter the debugging
  information.

## Layout

| Path | Content |
| --- | --- |
| `roottask/`, `monitor/` | The root task and the VT-x monitor |
| `servers/` | The native servers |
| `lib/` | Plain C libraries shared by the servers, the monitor and the host tests |
| `guest/` | The OS/2 side: `DOSCALLS.DLL`, `NLS.DLL` and test programs (Open Watcom) |
| `idl/`, `api/` | The service definitions and the OS/2 API map that `stubgen` reads |
| `tools/` | `stubgen`, `lxdump` and `implib` |
| `test/` | Host tests and one directory per test image, each with its own README |
| `scripts/` | Build, run, test and analysis scripts |
| `docs/` | Specs, decisions, sources, architecture and investigation reports |
