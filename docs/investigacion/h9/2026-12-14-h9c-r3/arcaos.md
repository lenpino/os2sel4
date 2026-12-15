# H9c R3: CHKDSK on the images written by os2sel4, and the slack probe

These instructions run `CHKDSK E:` without `/F` in ArcaOS on an isolated
copy of every image that os2sel4 wrote in the closing run of R3, and the
slack probe `H9CHOL.EXE` on its own copy of the H9 template (Spec H9,
«H9c», R3, items 4 and 5; D-333, 6; D-334, 16). The outcomes are observed,
not decided in advance.

The copies were made by `scripts/h9c.py preparar out/discos-h9c/r3` from
the images of `scripts/ci.sh --run` (section 2 of the report gives the
commit and the runs). Each copy is in its own directory with a VMDK
descriptor:

| Session | Copy | What os2sel4 wrote on it | SHA-256 before the session |
| --- | --- | --- | --- |
| 1 | `h9c-b/h9c-b.img` | `H9COS2.EXE` in B, cases a to f, then boot 2 (read only) | `53eab8fa1d81f2d5b8be4d689c726cca0c4d2bcb34ce73355fd5114dd50f4aa5` |
| 2 | `h9cn-a/h9cn-a.img` | the native client in A, cases a to f, then boot 2 | `53eab8fa1d81f2d5b8be4d689c726cca0c4d2bcb34ce73355fd5114dd50f4aa5` |
| 3 | `h9cn-b/h9cn-b.img` | the native client in B, cases a to f, then boot 2 | `53eab8fa1d81f2d5b8be4d689c726cca0c4d2bcb34ce73355fd5114dd50f4aa5` |
| 4 | `h9c-b-w/h9c-b-w.img` | `H9CR3.EXE` in B over disk W: the `DosWrite` cases; the volume ends full | `1c89551e20fdb3fa776d68f39ff773e655f7f2cd0a16096dce30b96ab5f376a2` |
| 5 | `holgura/holgura.img` | nothing: a fresh copy of the H9 template, for `H9CHOL.EXE` | `003e0f259f7521f0c09cc18fd06f1227aaa0a8065dbd09c745c9a24987e4b91b` |

Copies 1 to 3 hold the same bytes: os2sel4 wrote the same image in A and
in B, with the OS/2 program and with the native client. Each one still
gets its own session, as the instruction of R3 asks.

The five boots are one ArcaOS session of R3 in the sense of the R2 design
(no session is added for the slack probe). The probe needs a fresh template
as `E:`, and only one image is attached per boot, as in R1, so it takes
the fifth boot.

- **One image per boot and per VM.** Never attach the same image to two
  VMs, and never attach two copies at once. The VM is powered off
  (`VMState="poweroff"`) before every attach.
- `H9CHOL.EXE` is in the shared folder, `Y:\H9C-R3\H9CHOL.EXE` (SHA-256
  `cfc19748a9c774dcc78af50a919006b199532e6823d2d0871b77e800a87f60ad`). It runs from `C:\H9C3`, and every
  output goes to a file on `C:`, never on `E:`: in session 5, `E:` ends
  full.
- On `E:`, run only the commands written here: no `DIR`, `TYPE`, `COPY`,
  `FORMAT` or MiniLVM, and do not open `E:` on the desktop.
- Use `CMD.EXE` for every command (check with `VER` that it does not say
  4OS2).
- If a window or a hard-error message appears, write down its text and
  choose the option that returns an error to the program.
- `CHKDSK` without `/F` should not ask anything. If the window seems to
  wait for an answer, type `N` and Enter, and tell me.

The VM is the one of H9a, H9b and H9c R1: `c514ab76-8e25-4bd5-9e9c-d535682e53be`.

## A. Before session 1 (on the Mac)

```
VM=c514ab76-8e25-4bd5-9e9c-d535682e53be
D=~/os2sel4/out/discos-h9c/r3
shasum -a 256 $D/*/*.img
VBoxManage showvminfo $VM --machinereadable | grep VMState=
VBoxManage storageattach $VM --storagectl IDE --port 0 --device 1 --type hdd --medium $D/h9c-b/h9c-b.vmdk
```

The five SHA-256 must be the ones of the table, and the VM must be in
`VMState="poweroff"` before the disk is attached.

## B. Sessions 1 to 4 (CHKDSK only)

For session N with copy C (1 `h9c-b`, 2 `h9cn-a`, 3 `h9cn-b`, 4 `h9c-b-w`):

1. **Boot**, and before anything touches `E:`:

   ```
   MD C:\H9C3
   CHKDSK E: > C:\H9C3\CHKDSK-N.TXT 2>&1
   LVM /QUERY:ALL > C:\H9C3\LVM-N.TXT
   ```

   (with the number of the session in place of `N`). If `E:` does not
   exist, do not create it with MiniLVM: shut down and tell me.
2. **Outputs.** `COPY C:\H9C3\*-N.TXT Y:\H9C-R3\`. Take a screenshot of
   the window.
3. Shut ArcaOS down from ArcaOS and wait for `VMState="poweroff"`.
4. **On the Mac**, between sessions. Paste the SHA-256: `CHKDSK` without
   `/F` is expected not to change the copy. If it changed, tell me, but go
   on. (Correction of 14 December 2026: the first version of this step had
   the placeholders `C` and `NEXT` inside the commands.)

   After session 1 (`h9c-b`), before session 2 (`h9cn-a`):

   ```
   VBoxManage storageattach $VM --storagectl IDE --port 0 --device 1 --medium none
   VBoxManage closemedium disk $D/h9c-b/h9c-b.vmdk
   shasum -a 256 $D/h9c-b/h9c-b.img
   VBoxManage showvminfo $VM --machinereadable | grep VMState=
   VBoxManage storageattach $VM --storagectl IDE --port 0 --device 1 --type hdd --medium $D/h9cn-a/h9cn-a.vmdk
   ```

   After session 2 (`h9cn-a`), before session 3 (`h9cn-b`):

   ```
   VBoxManage storageattach $VM --storagectl IDE --port 0 --device 1 --medium none
   VBoxManage closemedium disk $D/h9cn-a/h9cn-a.vmdk
   shasum -a 256 $D/h9cn-a/h9cn-a.img
   VBoxManage showvminfo $VM --machinereadable | grep VMState=
   VBoxManage storageattach $VM --storagectl IDE --port 0 --device 1 --type hdd --medium $D/h9cn-b/h9cn-b.vmdk
   ```

   After session 3 (`h9cn-b`), before session 4 (`h9c-b-w`):

   ```
   VBoxManage storageattach $VM --storagectl IDE --port 0 --device 1 --medium none
   VBoxManage closemedium disk $D/h9cn-b/h9cn-b.vmdk
   shasum -a 256 $D/h9cn-b/h9cn-b.img
   VBoxManage showvminfo $VM --machinereadable | grep VMState=
   VBoxManage storageattach $VM --storagectl IDE --port 0 --device 1 --type hdd --medium $D/h9c-b-w/h9c-b-w.vmdk
   ```

   After session 4 (`h9c-b-w`), before session 5 (`holgura`):

   ```
   VBoxManage storageattach $VM --storagectl IDE --port 0 --device 1 --medium none
   VBoxManage closemedium disk $D/h9c-b-w/h9c-b-w.vmdk
   shasum -a 256 $D/h9c-b-w/h9c-b-w.img
   VBoxManage showvminfo $VM --machinereadable | grep VMState=
   VBoxManage storageattach $VM --storagectl IDE --port 0 --device 1 --type hdd --medium $D/holgura/holgura.vmdk
   ```

## C. Session 5 (the slack probe, copy `holgura`)

1. **Boot.** Then:

   ```
   LVM /QUERY:ALL > C:\H9C3\LVM-5.TXT
   COPY Y:\H9C-R3\H9CHOL.EXE C:\H9C3\
   C:
   CD \H9C3
   H9CHOL > C:\H9C3\H9C-HOL.TXT
   CHKDSK E: > C:\H9C3\CHKDSK-5.TXT 2>&1
   ```

   `H9CHOL` creates `E:\LLENO.DAT` with the whole free space of the volume
   (about 131 MB): it may take a while and prints nothing on the screen.
2. **Outputs.** `COPY C:\H9C3\*-5.TXT Y:\H9C-R3\` and
   `COPY C:\H9C3\H9C-HOL.TXT Y:\H9C-R3\`. Take a screenshot of the window.
3. Shut ArcaOS down from ArcaOS and wait for `VMState="poweroff"`.

## D. After session 5 (on the Mac)

```
VBoxManage storageattach $VM --storagectl IDE --port 0 --device 1 --medium none
VBoxManage closemedium disk $D/holgura/holgura.vmdk
shasum -a 256 $D/*/*.img
```

Paste the SHA-256 and the five screenshots, and leave the VM powered off.
Then tell me. I will copy `Y:\H9C-R3\` into this directory, read the five
`CHKDSK` outputs (criterion 1 of H9c: no «Errors found»), analyse the copy
of session 5 with `scripts/h9c_r1.py analizar` and compare `H9C-HOL.TXT`
with the os2sel4 side of the probe (`w.holgura_*` of disk W).
