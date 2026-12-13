# BUG-020 · H9b R3 · P2 · Open

- **Location.** [Manifest parser](../../../scripts/h9b_contrastar.py#L46) and [completeness check](../../../scripts/h9b_contrastar.py#L145). Introduced in `1120dbe`. Verified at `2741e83`.
- **Contract.** H9b requires one manifest line per case and compares each case against the oracle and the corresponding native results.
- **Reproduction.** [`h9_validacion.py`](../../../test/review/h9_validacion.py) builds a 24-case control from the tracked oracle files, with the H9b write-open rejection. It runs the OS/2 verifier with that control, with a single bad hash, and with the bad record followed by the correct record for the same case. Each manifest reports its actual line count.
- **Observation.** The verifier returns 0 for the control, 1 for the single bad hash and 0 for the duplicated case. The dictionary overwrites the earlier result and still has 24 keys. The same parser is used by the native and combined commands.
- **Impact.** A client can emit a conflicting result for a case and still pass the integration check. A matching disk hash cannot detect a conflicting manifest record.
- **Follow-up.** The [H9c proposal](../../investigacion/h9/2026-12-13-h9c-alcance/README.md#L70) calls for a logical comparison of manifests in Q7. If it reuses this verifier, the decision to correct this in H9c or defer it is pending.
