# ArcaOS session of Spec SG, R1: second session

`SGR2.EXE` (`test/sg/sgr2.c`) runs the cases of group f that did not run in the
first session. It takes less than a minute. The rules are the ones of
`arcaos.md`.

## 1. Before the session (on the Mac)

```
cd ~/os2sel4
scripts/sg_r1.sh 2
VM=c514ab76-8e25-4bd5-9e9c-d535682e53be
D=~/os2sel4/out/discos-sg/r1b
VBoxManage showvminfo $VM --machinereadable | grep VMState=
VBoxManage storageattach $VM --storagectl IDE --port 0 --device 1 --type hdd --medium $D/e.vmdk
```

- The script says `SGR2.EXE: OK` and prints the SHA-256 of the disk, which must
  be `003e0f259f7521f0c09cc18fd06f1227aaa0a8065dbd09c745c9a24987e4b91b`.
- If `VMState` is not `"poweroff"`, shut the VM down before the last command.

## 2. The session (in ArcaOS)

```
VER
MD C:\SGR2
COPY Y:\SGR2\*.* C:\SGR2\
C:
CD \SGR2
RUN2
```

- `SGR2: start` and `SGR2: end` must appear, then `COPY` copies 3 files, and
  `RUN2: end` appears.
- If a window appears, write down its text before closing it.

Shut ArcaOS down from ArcaOS, and wait for `VMState="poweroff"`.

## 3. After the session (on the Mac)

```
VM=c514ab76-8e25-4bd5-9e9c-d535682e53be
D=~/os2sel4/out/discos-sg/r1b
VBoxManage storageattach $VM --storagectl IDE --port 0 --device 1 --medium none
VBoxManage closemedium disk $D/e.vmdk
cp -R ~/os2lab/compartida/SGR2/SALIDA $D/
shasum -a 256 $D/e.img
ls $D/SALIDA
```

## 4. SHA-256 of the binary

```
417b3bf70505df02500a530c3bd67474b5df5267c9f81480c17c1c401b5151b3  SGR2.EXE
```
