# Image h9a: integrated test of H9a (Spec H9, «H9a», R3)

Test image of D-331 (3), in A and B. `scripts/build.sh A|B h9a` builds it
from `test/h9a/servers.toml`: the servers of production, as in
`idl/servers.toml`, with two changes.

- `files` has the ports of the primary ATA channel, 0x1F0 to 0x1F7 and
  0x3F6, without `irq`: the backend polls with nIEN = 1 (D-331, 1).
- The personality is `h9aper` (`h9aper.c`), which only reports that it is
  ready. The personality of production needs the monitor, and the monitor
  needs VT-x, which A does not have.

`idl/servers.toml`, the other images and their COM1 do not change: the code
of the test is built into `files` only here (`OS2_FILES_H9A`,
`CMakeLists.txt`).

## What runs

`files` calls `h9a_disco()` (`h9a.c`) before it mounts its volumes. Every
line goes to COM2 and starts with `H9A `.

| Step | Line | What it checks |
| --- | --- | --- |
| IDENTIFY | `H9A identify` | Sectors and words 83 and 85; `cache=1` if word 85 announces the write cache. |
| Controlled command | `H9A abrt antes`, `H9A abrt despues` | Opcode 0x01, without data, reserved in ATA/ATAPI-6 (`docs/fuentes.md`, «ATA PIO»). Status and error register before and after. ERR and ABRT are expected; otherwise the test stops without writing. |
| MBR | `H9A mbr` | `blq_particion_abrir` over the raw device, the only use of it, and entry 0 as read (CHS and active mark recorded only). |
| Boot sector of the partition | `H9A arranque_particion` | Read through the view and compared with the template. Track 0 is compared by the host, never here (precision of 11 December 2026). |
| Authorized sectors | `H9A arranque=` | All zero: first boot, it writes the pattern of a run identifier taken from the TSC. All holding one pattern: second boot, it verifies it and writes nothing. Anything else: it stops. |
| First boot | `H9A releido` | The 64 sectors written, then `vaciar`, then read back and compared. |
| Latency | `H9A medida` | `leer`, `escribir` and `vaciar` of the contract, in TSC cycles (D-324). |
| End | `H9A fin … resultado=ok` or `H9A detenida motivo=…` | Counts of accepted aborts of FLUSH CACHE and of failed port accesses. |

The expected boot sector and the authorized sectors come from
`test/fixtures/h9/plantilla/`, through `h9a_esperado.h`, which
`scripts/h9a.py esperado` generates at build time. The pattern is described
in `scripts/h9a.py`.

## Runs

`scripts/test-h9a.sh A|B` rebuilds the disk image from the template in
`out/discos-h9a/` and boots h9a twice on it: in A with
`scripts/run-qemu.sh --imagen h9a --qmp --disco`, in B with Fusion and the
disk in `ide0:0` (VMDK of type `monolithicFlat`, as in H9 R1). After each
boot, `scripts/h9a.py` checks the COM2 of that boot and the image, each check
on its own line: track 0 identical to the template, no sector outside the
authorized ones changed, the pattern of the run identifier, and, after the
second boot, the image identical to the one after the first. The run is kept
in `out/corridas/h9a/<date and time>-<config>/`. `scripts/ci.sh --run`
runs it in A and B.
