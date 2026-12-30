# h9cm: measurements of the requests of the FAT16 PFS

Spec SC, section 6; D-324 and D-351. Native measurement image, in A and B,
built by `scripts/build.sh A|B h9cm`. Like `h10am`, it is not part of
`scripts/ci.sh`: it measures performance and depends on the machine.

- **Content:** the servers of `h9cn` (`test/h9cn/servers.toml`), with
  `OS2_FILES_MEDIDA` in `files`; the personality of `h9cn`
  (`test/h9cn/h9cnper.c`) built as `h9cmper`; and the native client `h9cmc`.
- **Requests:** `h9cmc.c` makes those of section 2.2 of the spec, in the order
  of `test/files/test_fat16_sectors.c`, which counts their sectors in the
  host. The phases `prep.*` only prepare the next ones.
- **Output, on COM2:** one line `H9CM <phase> op=<op> llamadas=<n>
  muestras=<n> ciclos=<n>` for each phase, with the time seen by the client;
  when it ends, one line `files: medida op=<op> ciclos=<n>` for each request,
  with the time that `files` was busy; and `H9CM OK <config>`. A call that
  fails prints `H9CM FALLA …` and stops the client.
- **Test:** `scripts/test-h9cm.sh A|B [runs [plantilla|lejos]]` makes each boot
  on a fresh disk: the H9 template, or the same with the first free cluster at
  60 000 (`scripts/h9cm.py disco`). The host checker must find nothing in the
  image written, and the images of all the boots must be equal. The runs go to
  `out/corridas/h9cm/`, with the summary of `scripts/h9cm.py resumen`.

On the disk `lejos` the root has one entry more (`RELLENO.DAT`), so its
listing makes 209 requests instead of 208.

In B the clock advances in coarse steps (H9a R3, section 6): there, only the
totals of a sequence are used.

## h9cms

The same image with the time stamps of Spec SB in `files`
(`servers/files/sellos.h`), built by `scripts/build.sh A|B h9cms` from this
directory. It exists only to show that the stamps do not disturb
(criterion 2 of the spec): `scripts/test-lb-perturba.sh`.

`scripts/test-g5.sh` compares the times of two builds of `h9cm` (G5, D-356): ten alternating pairs,
and the control of the image of before against itself. The rule is in `scripts/g5.py`.
