# BUG-017 · H9a R3 · P3 · Open

- **Location.** [ATA error diagnostics](../../../servers/files/arch/x86_64/ata_pio.c#L42) and [the polling error branch](../../../servers/files/arch/x86_64/ata_pio.c#L71). Introduced in `9f66a1e`. Verified at `2741e83`.
- **Contract.** H9a, Model §1, records the error register when it contains a valid value. ATA/ATAPI-6 §7.9.3 requires ERR set and BSY and DRQ clear. [The project's ATA references](../../fuentes.md#L243) document that condition.
- **Reproduction.** [`h9_disco.c`](../../../test/review/h9_disco.c) issues FLUSH CACHE against the ATA backend with a simulated device. The control returns DRDY|ERR. The second run returns DRDY|DF with ERR clear. See the [build and run commands](../h9a-h9b-2026-12-13.md#verification).
- **Observation.** Both commands return `BLQ_ERROR_DISPOSITIVO`, as required. With status `0x60` (DF alone), the backend still reads the Error register and records `hay_error=1` and `error=0x04`. The test expects zero reads of that register and `hay_error=0` for this status.
- **Impact.** Device diagnostics can report an invalid error code as current and send it through the H9b COM2 path. This case still fails the command. The FLUSH CACHE exception for a device without write cache rejects DF.
- **Follow-up.** The [H9c proposal](../../investigacion/h9/2026-12-13-h9c-alcance/README.md#L79) uses the same ATA backend and exercises write faults in R2 (Q1 and Q5). The decision to correct this in H9c or defer it is pending.
