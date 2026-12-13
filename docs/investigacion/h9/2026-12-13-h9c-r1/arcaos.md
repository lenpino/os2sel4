# H9c R1: running H9COS2.EXE and CHKDSK in ArcaOS (the oracle)

These instructions run `H9COS2.EXE` (`test/h9c/h9cos2.c`) and `CHKDSK E:`
without `/F` in ArcaOS on three copies of the H9 template (Spec H9, «H9c»,
R1; D-333, 4, 6 and 9). The outcomes are observed, not decided in advance.

- **Copy AF** gets cases a to f, written by ArcaOS in session 1. Session 2
  boots it again and runs `CHKDSK E:` before anything else touches `E:`,
  then reads the files back.
  Image: `out/discos-h9c/r1/copia-af/h9c-af.img`, descriptor `h9c-af.vmdk`.
- **Copy G** gets only case g, the full root directory (session 3).
  Image: `out/discos-h9c/r1/copia-g/h9c-g.img`, descriptor `h9c-g.vmdk`.
- **Copy X** is the crafted copy: on the host, the cluster chain of
  `H9A.TXT` (40 bytes) was lengthened from cluster 2 to clusters 2, 17 and
  18, in both FATs; clusters 17 and 18 hold a known text; the directory
  entry did not change. Session 4 runs `CHKDSK E:` first, then reads
  `H9A.TXT`.
  Image: `out/discos-h9c/r1/copia-x/h9c-x.img`, descriptor `h9c-x.vmdk`.
- Copies AF and G have the SHA-256 of the template,
  `003e0f259f7521f0c09cc18fd06f1227aaa0a8065dbd09c745c9a24987e4b91b`.
  Copy X has `e71f47f6bb5a4b837b37a185015bdb1869401bfc851243101240282b965303d0`.
  The reconstruction `out/discos-h9c/r1/h9c-reconstruida.img` is read only
  and is never attached.
- **One image per session and per VM.** Never attach the same image to two
  VMs, and never attach two copies at once.
- The program is in the shared folder, `Y:\H9C-R1\H9COS2.EXE` (SHA-256
  `4274248c94a7f4269a71b32de6278f4a686ffebccaed5f426306febb1daf461b`). It
  runs from `C:\H9C`, and every output goes to a file on `C:`, which is
  then copied to the shared folder.
- On `E:`, run only the commands written here: no `DIR`, `TYPE`, `COPY`,
  `FORMAT` or MiniLVM, and do not open `E:` on the desktop.
- Use `CMD.EXE` for every command (run `CMD` in the window and check with
  `VER` that it does not say 4OS2). The letters of the cases are in lower
  case.
- If a window or a hard-error message appears, write down its text and
  choose the option that returns an error to the program (for example
  «Return error code to program»).
- `CHKDSK` without `/F` should not ask anything. If the window seems to
  wait for an answer, type `N` and Enter, and tell me: the output is
  redirected, so a question would not be visible.

The VM is the one of H9a and H9b: `c514ab76-8e25-4bd5-9e9c-d535682e53be`.
Below, `VM` stands for that identifier.

## A. Before session 1 (on the Mac)

```
VM=c514ab76-8e25-4bd5-9e9c-d535682e53be
D=~/os2sel4/out/discos-h9c/r1
shasum -a 256 $D/copia-af/h9c-af.img $D/copia-g/h9c-g.img $D/copia-x/h9c-x.img
VBoxManage showvminfo $VM --machinereadable | grep VMState=
VBoxManage storageattach $VM --storagectl IDE --port 0 --device 1 --type hdd --medium $D/copia-af/h9c-af.vmdk
```

The three SHA-256 must be the ones above, and the VM must be in
`VMState="poweroff"` before the disk is attached.

## B. Session 1 in ArcaOS (copy AF: write cases a to f)

1. **Boot.** Write down any message about the disk. Then:

   ```
   MD C:\H9C
   LVM /QUERY:ALL > C:\H9C\LVM-1.TXT
   ```

   If `E:` does not exist, do not create it with MiniLVM: shut down and
   tell me.
2. **The subdirectory of case f.** Immediately before the program:

   ```
   MD E:\H9CDIR > C:\H9C\MD-1.TXT 2>&1
   IF EXIST E:\H9CDIR\NUL ECHO H9CDIR existe >> C:\H9C\MD-1.TXT
   ```

   Write down anything that `MD` prints on the screen.
3. **Program.**

   ```
   COPY Y:\H9C-R1\H9COS2.EXE C:\H9C\
   C:
   CD \H9C
   H9COS2 abcdef > C:\H9C\H9C-AF.TXT
   ```

   The command takes a few seconds and prints nothing on the screen.
4. **Outputs.** `COPY C:\H9C\*-1.TXT Y:\H9C-R1\` and
   `COPY C:\H9C\H9C-AF.TXT Y:\H9C-R1\`. Take a screenshot of the window
   with every command.
5. Shut ArcaOS down from ArcaOS and wait for `VMState="poweroff"`.

## C. Between sessions 1 and 2 (on the Mac)

```
VBoxManage storageattach $VM --storagectl IDE --port 0 --device 1 --medium none
VBoxManage closemedium disk $D/copia-af/h9c-af.vmdk
shasum -a 256 $D/copia-af/h9c-af.img
cp $D/copia-af/h9c-af.img $D/copia-af/h9c-af-sesion1.img
VBoxManage showvminfo $VM --machinereadable | grep VMState=
VBoxManage storageattach $VM --storagectl IDE --port 0 --device 1 --type hdd --medium $D/copia-af/h9c-af.vmdk
```

Paste the SHA-256 of copy AF: it is expected to change, because ArcaOS
wrote on it. The `cp` keeps the image as session 1 left it, for the
analysis; the copy `h9c-af-sesion1.img` is never attached.

## D. Session 2 in ArcaOS (copy AF again: CHKDSK, then the read-back)

1. **Boot**, and before anything touches `E:`:

   ```
   CHKDSK E: > C:\H9C\CHKDSK-AF.TXT 2>&1
   ```

2. Then:

   ```
   LVM /QUERY:ALL > C:\H9C\LVM-2.TXT
   C:
   CD \H9C
   H9COS2 v > C:\H9C\H9C-V.TXT
   ```

3. **Outputs.** `COPY C:\H9C\CHKDSK-AF.TXT Y:\H9C-R1\`,
   `COPY C:\H9C\LVM-2.TXT Y:\H9C-R1\` and `COPY C:\H9C\H9C-V.TXT Y:\H9C-R1\`.
   Take a screenshot of the window.
4. Shut ArcaOS down from ArcaOS and wait for `VMState="poweroff"`.

## E. Between sessions 2 and 3 (on the Mac)

```
VBoxManage storageattach $VM --storagectl IDE --port 0 --device 1 --medium none
VBoxManage closemedium disk $D/copia-af/h9c-af.vmdk
shasum -a 256 $D/copia-af/h9c-af.img $D/copia-af/h9c-af-sesion1.img
VBoxManage showvminfo $VM --machinereadable | grep VMState=
VBoxManage storageattach $VM --storagectl IDE --port 0 --device 1 --type hdd --medium $D/copia-g/h9c-g.vmdk
```

Paste both SHA-256. If session 2 changed copy AF, that is a finding of its
own; tell me, but go on.

## F. Session 3 in ArcaOS (copy G: the full root directory)

1. **Boot.** `LVM /QUERY:ALL > C:\H9C\LVM-3.TXT`.
2. **Program.**

   ```
   C:
   CD \H9C
   H9COS2 g > C:\H9C\H9C-G.TXT
   ```

   It creates about 500 empty files on `E:`; it may take a little longer.
3. **Outputs.** `COPY C:\H9C\LVM-3.TXT Y:\H9C-R1\` and
   `COPY C:\H9C\H9C-G.TXT Y:\H9C-R1\`. Take a screenshot of the window.
4. Shut ArcaOS down from ArcaOS and wait for `VMState="poweroff"`.

## G. Between sessions 3 and 4 (on the Mac)

```
VBoxManage storageattach $VM --storagectl IDE --port 0 --device 1 --medium none
VBoxManage closemedium disk $D/copia-g/h9c-g.vmdk
shasum -a 256 $D/copia-g/h9c-g.img $D/copia-x/h9c-x.img
VBoxManage showvminfo $VM --machinereadable | grep VMState=
VBoxManage storageattach $VM --storagectl IDE --port 0 --device 1 --type hdd --medium $D/copia-x/h9c-x.vmdk
```

Paste both SHA-256. Copy X must still have `e71f47f6…5303d0`; if it
changed, stop here and tell me.

## H. Session 4 in ArcaOS (copy X: CHKDSK, then the read)

1. **Boot**, and before anything touches `E:`:

   ```
   CHKDSK E: > C:\H9C\CHKDSK-X.TXT 2>&1
   ```

2. Then:

   ```
   LVM /QUERY:ALL > C:\H9C\LVM-4.TXT
   C:
   CD \H9C
   H9COS2 h > C:\H9C\H9C-H.TXT
   ```

3. **Outputs.** `COPY C:\H9C\CHKDSK-X.TXT Y:\H9C-R1\`,
   `COPY C:\H9C\LVM-4.TXT Y:\H9C-R1\` and `COPY C:\H9C\H9C-H.TXT Y:\H9C-R1\`.
   Take a screenshot of the window.
4. Shut ArcaOS down from ArcaOS and wait for `VMState="poweroff"`.

## I. After session 4 (on the Mac)

```
VBoxManage storageattach $VM --storagectl IDE --port 0 --device 1 --medium none
VBoxManage closemedium disk $D/copia-x/h9c-x.vmdk
shasum -a 256 $D/copia-af/h9c-af.img $D/copia-g/h9c-g.img $D/copia-x/h9c-x.img
```

Paste the three SHA-256 and the four screenshots, and leave the VM powered
off or paused. Then tell me. I will copy `Y:\H9C-R1\` into this directory
and analyse each image with `scripts/h9c_r1.py analizar` against the
template and against its manifest: the directory entry of every new or
changed file, the chains, FAT1 = FAT2, and the content of the `cbFile`
region. Dates and times written by ArcaOS are an expected difference with
D-325.
