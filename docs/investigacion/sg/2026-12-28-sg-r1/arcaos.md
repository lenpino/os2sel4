# ArcaOS session of Spec SG, R1: instructions

One session runs `SGR1.EXE` (`test/sg/`) on a fresh copy of the H9 template
attached as `E:`. No keys are needed. The outcomes are observed, not decided
in advance.

Rules, as in the sessions of H10:

- **One image, one VM.** Attach the disk only with the VM powered off
  (`VMState="poweroff"`).
- Use `CMD.EXE`. `VER` must say «The Operating System/2 Version is 4.50».
- Run on `E:` only what is written here. Do not open `E:` on the desktop.
- If a window or a hard-error message appears, write down its text and choose
  the option that returns an error to the program.
- The VM is the one of H9 and H10: `c514ab76-8e25-4bd5-9e9c-d535682e53be`.

## 1. Before the session (on the Mac)

```
cd ~/os2sel4
scripts/sg_r1.sh
VM=c514ab76-8e25-4bd5-9e9c-d535682e53be
D=~/os2sel4/out/discos-sg/r1
VBoxManage showvminfo $VM --machinereadable | grep VMState=
VBoxManage storageattach $VM --storagectl IDE --port 0 --device 1 --type hdd --medium $D/e.vmdk
```

- The script says `SGR1.EXE: OK` and prints the SHA-256 of the disk, which must
  be `003e0f259f7521f0c09cc18fd06f1227aaa0a8065dbd09c745c9a24987e4b91b`.
- If `VMState` is not `"poweroff"`, shut the VM down before the last command.

## 2. The session (in ArcaOS)

Boot ArcaOS and open one OS/2 command window:

```
VER
MD C:\SGR1
COPY Y:\SGR1\*.* C:\SGR1\
C:
CD \SGR1
RUN
```

- `COPY` must copy 2 files, `RUN.CMD` and `SGR1.EXE`.
- Each group shows `start of group` and `end of group`, in the order a, b, c, d,
  e, f, g, h, i, j, z. A group that shows no end for more than two minutes is
  stuck: take a screenshot, press Ctrl+C, and let `RUN` go on if it asks.
- At the end `COPY` must copy 13 files, and `RUN: end` appears.

Shut ArcaOS down from ArcaOS, and wait for `VMState="poweroff"`.

## 3. After the session (on the Mac)

```
VM=c514ab76-8e25-4bd5-9e9c-d535682e53be
D=~/os2sel4/out/discos-sg/r1
VBoxManage showvminfo $VM --machinereadable | grep VMState=
VBoxManage storageattach $VM --storagectl IDE --port 0 --device 1 --medium none
VBoxManage closemedium disk $D/e.vmdk
cp -R ~/os2lab/compartida/SGR1/SALIDA $D/
shasum -a 256 $D/e.img
ls $D/SALIDA
```

The outputs and the image then stay in `out/discos-sg/r1/`, where the analysis
reads them. Notes to send: any window and its text, and any group without its
`end of group`.

## 4. SHA-256 of the binary

```
6dee0bcd31ee915e79161206887fac4a9d6bc72873c55c8ee1154f90cf0efea1  SGR1.EXE
```
