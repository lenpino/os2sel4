# H10b: instructions of the ArcaOS sessions of the integrated test

Spec H10, H10b; D-344 (7) and its precision 3 of 18 December 2026. The
integrated test works on subdirectories prepared in ArcaOS, because creating
directories is out of H10b (`test/h10bi/README.md`). It needs two sessions:

- **Session 1** prepares `C:\H10R1\BI` and the subdirectories of a fresh copy
  of the H9 template attached as `E:`.
- **Session 2** runs `CHKDSK` on the disk that os2sel4 wrote. It comes after
  `scripts/test-h10bi.sh B`.

Rules (as in H10 R1, `docs/investigacion/h10/2026-12-17-r1/arcaos.md`):

- **One image, one VM.** Attach a disk only with the VM powered off
  (`VMState="poweroff"`), and never attach it to a second VM.
- Use `CMD.EXE` for every command. `VER` must not say 4OS2.
- Run on `E:` only the commands written here. Do not open `E:` on the
  desktop and do not use MiniLVM.
- Every output goes to `C:\H10R1\BI`, never to `E:`.
- If a window or a hard-error message appears, write down its text and
  choose the option that returns an error to the program.
- The VM is the one of H9, H9c and H10 R1:
  `c514ab76-8e25-4bd5-9e9c-d535682e53be`.

## Session 1: the preparation

### 1.1 Before the session (on the Mac)

```
cd ~/os2sel4
scripts/h10bi_arcaos.sh preparar
VM=c514ab76-8e25-4bd5-9e9c-d535682e53be
D=~/os2sel4/out/discos-h10bi/arcaos
shasum -a 256 $D/e.img
VBoxManage showvminfo $VM --machinereadable | grep VMState=
VBoxManage storageattach $VM --storagectl IDE --port 0 --device 1 --type hdd --medium $D/e.vmdk
```

- The SHA-256 of `e.img` must be
  `003e0f259f7521f0c09cc18fd06f1227aaa0a8065dbd09c745c9a24987e4b91b`, the
  one of the H9 template.
- `VMState` must be `"poweroff"` before the disk is attached.
- `scripts/h10bi_arcaos.sh preparar` prints the SHA-256 of `H10KID.EXE`. It
  must be `3ff90202bdf5b1875551a4594a44ed4b74a8a5c302ed7b7e3024ec0e42f8a793`,
  the binary of R1.

### 1.2 In ArcaOS

Boot ArcaOS and open one OS/2 command window. Paste these commands as they
are:

```
VER
IF NOT EXIST C:\H10R1\NUL MD C:\H10R1
MD C:\H10R1\BI
XCOPY Y:\H10BI\*.* C:\H10R1\BI\
MD E:\H10I
MD E:\H10I\DATOS
MD E:\H10I\PROG
ECHO original> E:\H10I\DATOS\VIEJO.TXT
COPY C:\H10R1\BI\H10KID.EXE E:\H10I\PROG\
DIR E:\H10I /S > C:\H10R1\BI\PREP.TXT
CHKDSK E: > C:\H10R1\BI\CHKPREP.TXT 2>&1
MD Y:\H10BI\SALIDA
COPY C:\H10R1\BI\*.TXT Y:\H10BI\SALIDA\
```

- If `E:` does not exist after the boot, shut down and tell me.
- `C:\H10R1` exists if the session of R1 left it; the `IF` line creates it
  otherwise. If `MD C:\H10R1\BI` says that it already exists, go on.
- `XCOPY` must copy 2 files: `H10KID.EXE` and `SHA256.TXT`.
- There is no space between `original` and `>`, so the file holds
  `original` and CR LF.
- `CHKDSK` without `/F` should not ask anything. If it seems to wait for an
  answer, type `N` and Enter, and tell me.

Shut ArcaOS down from ArcaOS, and wait for `VMState="poweroff"`.

### 1.3 After the session (on the Mac)

```
VBoxManage showvminfo $VM --machinereadable | grep VMState=
VBoxManage storageattach $VM --storagectl IDE --port 0 --device 1 --medium none
VBoxManage closemedium disk $D/e.vmdk
shasum -a 256 $D/e.img
ls ~/os2lab/compartida/H10BI/SALIDA
```

Send me the SHA-256 of `e.img` and anything that the screen showed outside
the commands. I then run `scripts/test-h10bi.sh B`, which copies `e.img`
and never writes it. With the VM of ArcaOS powered off, VMware Fusion and
VirtualBox do not run at the same time.

## Session 2: CHKDSK on the disk of os2sel4

This session comes after `scripts/test-h10bi.sh B`. I will say when.

### 2.1 Before the session (on the Mac)

```
cd ~/os2sel4
scripts/h10bi_arcaos.sh chkdsk
VM=c514ab76-8e25-4bd5-9e9c-d535682e53be
D=~/os2sel4/out/discos-h10bi/chkdsk
VBoxManage showvminfo $VM --machinereadable | grep VMState=
VBoxManage storageattach $VM --storagectl IDE --port 0 --device 1 --type hdd --medium $D/e.vmdk
```

`scripts/h10bi_arcaos.sh chkdsk` prints the SHA-256 of the copy. It must
be the last one of `sha256-imagenes.txt` in the run of
`out/corridas/h10bi/`.

### 2.2 In ArcaOS

```
CHKDSK E: > C:\H10R1\BI\CHK2.TXT 2>&1
DIR E:\H10I /S > C:\H10R1\BI\DIR2.TXT
TYPE E:\H10I\DATOS\VIEJO.TXT > C:\H10R1\BI\VIEJO2.TXT
TYPE E:\H10I\PROG\LOG.TXT > C:\H10R1\BI\LOG2.TXT
COPY E:\H10I\DATOS\NUEVO.TXT C:\H10R1\BI\NUEVO2.TXT
COPY C:\H10R1\BI\*2.TXT Y:\H10BI\SALIDA\
```

Shut ArcaOS down from ArcaOS, and wait for `VMState="poweroff"`.

### 2.3 After the session (on the Mac)

```
VBoxManage storageattach $VM --storagectl IDE --port 0 --device 1 --medium none
VBoxManage closemedium disk $D/e.vmdk
shasum -a 256 $D/e.img
ls ~/os2lab/compartida/H10BI/SALIDA
```
