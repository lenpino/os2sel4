# ArcaOS session of Spec SG, R1: third session, the mark on the volume

The condition of the promoter for the move between directories is that it keeps the
volume usable in ArcaOS. This session attaches a disk in the state that an interrupted
move leaves (`scripts/sg_marca.py`) and records what ArcaOS does. It runs no program of
its own. The rules are the ones of `arcaos.md`. Nothing is repaired: do not use
`CHKDSK /F`.

## 1. Before the session (on the Mac)

```
cd ~/os2sel4
scripts/sg_r1.sh 3
VM=c514ab76-8e25-4bd5-9e9c-d535682e53be
D=~/os2sel4/out/discos-sg/r1c
shasum -a 256 $D/e.img
VBoxManage showvminfo $VM --machinereadable | grep VMState=
VBoxManage storageattach $VM --storagectl IDE --port 0 --device 1 --type hdd --medium $D/e.vmdk
```

- The script ends with `FAT1[1]=0x7fff`, and `shasum` gives
  `2a673c890f0c6e9a68df5ae2d8d4af75c3640e8797c7c9ca369092f0c0547ca8`.
- If `VMState` is not `"poweroff"`, shut the VM down before the last command.

## 2. The session (in ArcaOS)

Write down any message about `E:` during the boot, and whether `CHKDSK` runs by itself.
Then, in one OS/2 command window:

```
MD C:\SGR3
COPY Y:\SGR3\*.* C:\SGR3\
C:
CD \SGR3
RUN3
```

If a window with an error appears, write down its text and choose the option that
returns an error to the program. At the end `RUN3: end` appears. Shut ArcaOS down from
ArcaOS, and wait for `VMState="poweroff"`.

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

## 4. What the analysis looks at

1. Whether ArcaOS gives access to the volume, and whether it can write to it.
2. Whether it warns or repairs by itself, and what it changes.
3. Whether it keeps, clears or writes again `FAT[1]`, and in which copy.
4. Whether it accepts and keeps `DIR_CrtTimeTenth` in `DONE.TXT`, and after its rename.
5. Whether `CHKDSK` reports the shared cluster, and says anything about `DONE.TXT`.
