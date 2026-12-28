# ArcaOS session of Spec SG, R1: third session

`SGR3.EXE` (`test/sg/sgr3.c`) runs the cases that the second session did not reach. Each
case is a run of its own, so a case that stops does not stop the others. It takes less than
a minute. The rules are the ones of `arcaos.md`.

## 1. Before the session (on the Mac)

```
cd ~/os2sel4
scripts/sg_r1.sh 3
VM=c514ab76-8e25-4bd5-9e9c-d535682e53be
D=~/os2sel4/out/discos-sg/r1c
VBoxManage showvminfo $VM --machinereadable | grep VMState=
VBoxManage storageattach $VM --storagectl IDE --port 0 --device 1 --type hdd --medium $D/e.vmdk
```

- The script says `SGR3.EXE: OK` and prints the SHA-256 of the disk, which must
  be `003e0f259f7521f0c09cc18fd06f1227aaa0a8065dbd09c745c9a24987e4b91b`.
- If `VMState` is not `"poweroff"`, shut the VM down before the last command.

## 2. The session (in ArcaOS)

```
VER
MD C:\SGR3
COPY Y:\SGR3\*.* C:\SGR3\
C:
CD \SGR3
RUN3
```

- `SGR3: case ended` appears once per case, up to 13 times. A `SYS1808` message is
  possible, above all in the last case. `RUN3` goes on by itself.
- Then `COPY` copies 15 files, and `RUN3: end` appears.

Shut ArcaOS down from ArcaOS, and wait for `VMState="poweroff"`.

## 3. After the session (on the Mac)

```
VM=c514ab76-8e25-4bd5-9e9c-d535682e53be
D=~/os2sel4/out/discos-sg/r1c
VBoxManage storageattach $VM --storagectl IDE --port 0 --device 1 --medium none
VBoxManage closemedium disk $D/e.vmdk
cp -R ~/os2lab/compartida/SGR3/SALIDA $D/
shasum -a 256 $D/e.img
ls $D/SALIDA
```

## 4. SHA-256 of the binary

```
a01c7f8e6176cba9cda47a1c74e701096679d41d6b62b2f3040d9af37591ba07  SGR3.EXE
```
