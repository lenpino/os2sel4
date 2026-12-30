# The ArcaOS session

The promoter runs it by hand, so each session is costly: ask everything at once, and make it possible to repeat only
one part. Start from the last instructions that worked, and not from zero:

- no keys: `docs/investigacion/sg/2026-12-28-sg-r1/arcaos.md`, with `arcaos3.md` for one run per case;
- with keys, or a change of diskette: `docs/investigacion/h10/2026-12-21-pre-h10c-2/arcaos.md`.

## What the instructions have

1. The rules of those files: one image, one VM; the disk is attached only with the VM powered off; nothing else runs
   on the test volume.
2. Before, on the Mac: one script that checks the SHA-256 of each binary and of the template, makes a fresh disk, and
   refuses to replace an existing one. `scripts/sg_r1.sh` is the model.
3. The session: commands to copy, how many files each `COPY` reports, the last line of each group, and what to do
   if one stops.
4. After, on the Mac: detach the disk, copy the outputs, and take the SHA-256 of the image.
5. What the promoter writes down: only what the probe cannot record, as a window or a key.

Look in the previous instructions for the identifier of the VM and the paths, and confirm that they are still valid.
Before the session, check that no `ci.sh --run` or measurement is using the iMac: they disturb each other.

## Traps of the earlier sessions

- **One process for each group, or for each risky case.** Group f of SG ended in the middle and cost two sessions
  more. With one run per case, a case that stops does not stop the others.
- **After a failed `DosOpen`, the handle was 0 in the SG probes**, in both systems. It is what those probes saw, not a
  guarantee of the API. They then wrote on it and closed it, which was their standard input, and the later cases
  changed. Check the return code, and never use the handle of an open that failed.
- **The same process layout in both systems.** If os2sel4 runs in one process what ArcaOS ran in several, the
  inherited handles differ, and so do the results.
- **Record the preparation.** The probe writes the return code of each step that makes its files and attributes.
- **Outputs go to `C:`, never to the test volume.** At the end, `CHKDSK` on that volume, and the host checker on its
  image.
- **Text files for ArcaOS need CR LF.**
- **A reference that depends on the size of the binary** is made again in ArcaOS with the new binary (D-293).
- **A case that can raise an exception** follows D-160.
