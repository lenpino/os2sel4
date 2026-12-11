# H9b R1: running H9BOS2.EXE in ArcaOS (the oracle)

These instructions run `H9BOS2.EXE` (`test/h9b/h9bos2.c`) in ArcaOS on two
copies of the H9 template (Spec H9, «H9b», «Probe and manifest»; D-332, 1
and 5). The outcomes are observed, not decided in advance.

- **Copy A** runs cases 1, 2, 3, 4 and 6 (reads only).
  Image: `out/discos-h9b/r1/copia-a/h9b-a.img`, descriptor `h9b-a.vmdk`.
- **Copy B** runs only case 5 (an open for writing that never writes).
  Image: `out/discos-h9b/r1/copia-b/h9b-b.img`, descriptor `h9b-b.vmdk`.
- Both copies were reconstructed from `test/fixtures/h9/plantilla/` and
  have the SHA-256 of the template,
  `003e0f259f7521f0c09cc18fd06f1227aaa0a8065dbd09c745c9a24987e4b91b`.
  The reconstruction `out/discos-h9b/r1/h9b-reconstruida.img` is read-only
  and is never attached.
- **One image per session and per VM.** Never attach the same image to two
  VMs, and never attach both copies at once. Session 1 uses copy A only;
  session 2 uses copy B only.
- The program is in the shared folder, `Y:\H9B-R1\H9BOS2.EXE` (SHA-256
  `eb568b34b18f3784a772e9008b8ed135019b39e637b79f877b3bab6466a5c079`). It
  runs from `C:`, and its output goes to a file on `C:`, which is then
  copied to the shared folder.
- In both sessions **nothing else touches `E:`**: no `DIR`, `TYPE`, `COPY`,
  `CHKDSK`, `FORMAT` or MiniLVM on it, and do not open it on the desktop.
  The only program that opens files on `E:` is `H9BOS2.EXE`.
- Use `CMD.EXE` for every command (run `CMD` in the window and check with
  `VER` that it does not say 4OS2).

## A. Before session 1 (on the Mac)

```
shasum -a 256 ~/os2sel4/out/discos-h9b/r1/copia-a/h9b-a.img ~/os2sel4/out/discos-h9b/r1/copia-b/h9b-b.img
VBoxManage showvminfo c514ab76-8e25-4bd5-9e9c-d535682e53be --machinereadable | grep VMState=
VBoxManage storageattach c514ab76-8e25-4bd5-9e9c-d535682e53be --storagectl IDE --port 0 --device 1 --type hdd --medium ~/os2sel4/out/discos-h9b/r1/copia-a/h9b-a.vmdk
```

Both SHA-256 must be `003e0f25…e4b91b`, and the VM must be in
`VMState="poweroff"` before the disk is attached.

## B. Session 1 in ArcaOS (copy A, `CMD.EXE`)

1. **Boot.** Write down any message about the disk. Check that `E:` exists
   with `LVM /QUERY:ALL > C:\H9B\LVM-A.TXT` (create `C:\H9B` first with
   `MD C:\H9B` if it does not exist). If `E:` does not exist, do not create
   it with MiniLVM: go to step 4 and tell me.
2. **Program.**

   ```
   COPY Y:\H9B-R1\H9BOS2.EXE C:\H9B\
   C:
   CD \H9B
   H9BOS2 12346 > C:\H9B\H9B-A.TXT
   ```

   The command takes a few seconds and prints nothing on the screen. If a
   window or a hard-error message appears, write down its text and choose
   the option that returns an error to the program (for example «Return
   error code to program»).
3. **Letter of case 6.** Case 6 uses `F:`. In `LVM-A.TXT`, check that no
   volume has the letter `F:`. If one has it, tell me: case 6 then needs
   another letter.
4. **Outputs.** `COPY C:\H9B\*-A.TXT Y:\H9B-R1\`. Take a screenshot of the
   window with every command.
5. Shut ArcaOS down from ArcaOS and wait for `VMState="poweroff"`.

## C. Between the sessions (on the Mac)

```
VBoxManage storageattach c514ab76-8e25-4bd5-9e9c-d535682e53be --storagectl IDE --port 0 --device 1 --medium none
VBoxManage closemedium disk ~/os2sel4/out/discos-h9b/r1/copia-a/h9b-a.vmdk
shasum -a 256 ~/os2sel4/out/discos-h9b/r1/copia-a/h9b-a.img
VBoxManage showvminfo c514ab76-8e25-4bd5-9e9c-d535682e53be --machinereadable | grep VMState=
VBoxManage storageattach c514ab76-8e25-4bd5-9e9c-d535682e53be --storagectl IDE --port 0 --device 1 --type hdd --medium ~/os2sel4/out/discos-h9b/r1/copia-b/h9b-b.vmdk
```

Paste the SHA-256 of copy A. Copy A must not change; if it changed, stop
here and tell me before session 2.

## D. Session 2 in ArcaOS (copy B, `CMD.EXE`)

1. **Boot.** Write down any message about the disk, then
   `LVM /QUERY:ALL > C:\H9B\LVM-B.TXT`.
2. **Program.**

   ```
   C:
   CD \H9B
   H9BOS2 5 > C:\H9B\H9B-B.TXT
   ```

   As in session 1, write down the text of any window or hard-error message
   and return the error to the program.
3. **Outputs.** `COPY C:\H9B\*-B.TXT Y:\H9B-R1\`. Take a screenshot of the
   window.
4. Shut ArcaOS down from ArcaOS and wait for `VMState="poweroff"`.

## E. After session 2 (on the Mac)

```
VBoxManage storageattach c514ab76-8e25-4bd5-9e9c-d535682e53be --storagectl IDE --port 0 --device 1 --medium none
VBoxManage closemedium disk ~/os2sel4/out/discos-h9b/r1/copia-b/h9b-b.vmdk
shasum -a 256 ~/os2sel4/out/discos-h9b/r1/copia-b/h9b-b.img
```

Paste the SHA-256 of copy B and both screenshots, and leave the VM powered
off or paused. Then tell me. I will copy `Y:\H9B-R1\` into this directory,
check the manifest against the known files and compare both images with the
reconstruction: any change of copy B is recorded sector by sector, and any
change of copy A is a finding of its own.
