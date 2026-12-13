# BUG-018 · H9a R3 · P2 · Open

- **Location.** [Serial verifier](../../../scripts/h9a.py#L155) and [the wrapper that compares identifiers and enables the pattern check](../../../scripts/test-h9a.sh#L149). Introduced in `6280d48`. Verified at `2741e83`.
- **Contract.** H9a, Integrated Test §2–4, uses a run identifier in the written pattern. The H9a integration runner compares the guest's identifier across both boots and checks that identifier's pattern in the authorized sectors after each boot.
- **Reproduction.** [`h9_validacion.py`](../../../test/review/h9_validacion.py) removes only `id=…` from the boot line of each tracked COM2 log from QEMU A. It invokes the original verifier on the controls and on the edited logs.
- **Observation.** Both controls and both edited logs return 0. The edited logs produce no `id=` line in the verifier summary. The wrapper therefore compares two empty strings and calls the image verifier without `--id` in both boots. The empty comparison and the omission of `--id` follow directly from the wrapper. The host reproduction exercises the serial verifier without starting a VM.
- **Impact.** If a regression drops the identifier on both boots, the host can pass the run while skipping independent verification of the bytes inside the authorized sectors. The other image checks still run.
