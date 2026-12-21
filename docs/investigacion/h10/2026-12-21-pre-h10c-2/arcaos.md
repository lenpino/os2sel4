# Second ArcaOS session before H10c: instructions

This session answers the questions that the first one left open
(`../2026-12-20-pre-h10c/README.md`, sections 4 to 8 and 11). The probes
of `test/h10pc2/` record the answers themselves, so the notes asked here
are short. The outcomes are observed, not decided in advance.

`scripts/h10_prec2.sh` prepared the session on 21 December 2026:

- The 11 binaries are in the shared folder, `Y:\H10PC2`, with their
  SHA-256 in `Y:\H10PC2\SHA256.TXT` (also in section 7 of this file).
- The disk is `out/discos-h10/prec2/e.img`, with the descriptor `e.vmdk`.
  Its SHA-256 before the session is
  `003e0f259f7521f0c09cc18fd06f1227aaa0a8065dbd09c745c9a24987e4b91b`, the
  one of the H9 template.

Rules (as in the first session):

- **One image, one VM.** Attach the disk and change the diskette only with
  the VM powered off (`VMState="poweroff"`).
- Use `CMD.EXE` for every command. `VER` must say «The Operating System/2
  Version is 4.50».
- Run on `E:` only the commands written here.
- Every output goes to `C:\H10PC\R2`, never to `E:`.
- Never redirect handle 2 (`2>`) of a probe. Only `CHKDSK` has `2>&1`.
- If a window or a hard-error message appears, write down its text and
  choose the option that returns an error to the program.
- The VM is the one of H9 and H10: `c514ab76-8e25-4bd5-9e9c-d535682e53be`.

## 1. Before the session (on the Mac)

In the first session, drive `A:` held the diskette image `S12-LLENO.IMG`,
so the case of a drive without a medium could not happen. This session
empties the diskette drive and puts the image back at the end (section 6).

```
VM=c514ab76-8e25-4bd5-9e9c-d535682e53be
D=~/os2sel4/out/discos-h10/prec2
shasum -a 256 $D/e.img
VBoxManage showvminfo $VM --machinereadable | grep -E 'VMState=|"Floppy-0-0"'
VBoxManage storageattach $VM --storagectl Floppy --port 0 --device 0 --type fdd --medium emptydrive
VBoxManage storageattach $VM --storagectl IDE --port 0 --device 1 --type hdd --medium $D/e.vmdk
VBoxManage showvminfo $VM --machinereadable | grep -E '"Floppy-0-0"|"IDE-0-1"'
```

- The SHA-256 must be the one above, and the VM must be in
  `VMState="poweroff"`.
- The first `showvminfo` should show
  `"Floppy-0-0"="/Users/lenpino/os2lab/compartida/S0/S12-LLENO.IMG"`. If it
  shows something else, copy the line into the notes: section 6 puts back
  what was there.
- The last `showvminfo` must show `"Floppy-0-0"="emptydrive"` and the path
  of `e.vmdk` for `"IDE-0-1"`.

## 2. Automatic part (no keys)

Boot ArcaOS and open one OS/2 command window. Paste these commands:

```
VER
XCOPY Y:\H10PC2\*.* C:\H10PC\ /S
MD C:\H10PC\R2
C:
CD \H10PC
VER > C:\H10PC\R2\VER.TXT
H10EXE3 > C:\H10PC\R2\EXE3.TXT
```

- If `E:` does not exist after the boot, shut down and tell me.
- `XCOPY` must copy 12 files: the 11 of section 7 and `SHA256.TXT`. If it
  asks whether to overwrite a file, answer yes: `H10XD.EXE`, `H10KID.EXE`,
  `H10SH.EXE` and `MA\H10MA.DLL` are the same bytes as in the first session.
- `H10EXE3` shows `H10EXE3: start` and `H10EXE3: end`, after a few seconds.
  Case y7 hands `DosExecPgm` the header of a DOS program. If a DOS window
  or any other window opens, write down its text, close it, and tell me
  whether `H10EXE3: end` came.

## 3. Keyboard part

### 3.1 Ctrl+C (`H10SIG3`)

Run one command at a time, and wait for the prompt before the next one.
Every case appends to the same file. The probe records the times of every
signal, so the notes ask only for what the probe cannot see.

- «At WAITING» means: when the line `KID <case>: WAITING. Press Ctrl+C once
  now.` appears, press Ctrl+C **once**.
- When `KID: inside the handler … Press Ctrl+C once more NOW, only once.`
  appears, press Ctrl+C **once**, at once. That line appears only once per
  case.
- When `KID <case>: now type z and Enter.` appears, type `z` and Enter.
- After `window over`, `leaving the handler` or `Do not press anything`,
  press nothing until the prompt comes back.

| Command | Keys | Note |
| --- | --- | --- |
| `H10SIG3 a3 >> C:\H10PC\R2\SIG3.TXT` | At WAITING; then once more at «inside the handler» | how many times you pressed Ctrl+C |
| `H10SIG3 a4 >> C:\H10PC\R2\SIG3.TXT` | As a3 | as a3 |
| `H10SIG3 a5 >> C:\H10PC\R2\SIG3.TXT` | As a3 | as a3 |
| `H10SIG3 m4 >> C:\H10PC\R2\SIG3.TXT` | At WAITING | — |
| `H10SIG3 f5 >> C:\H10PC\R2\SIG3.TXT` | At WAITING | — |
| `H10SIG3 f6 >> C:\H10PC\R2\SIG3.TXT` | At WAITING | — |
| `H10SIG3 r1 >> C:\H10PC\R2\SIG3.TXT` | At WAITING; then `z` and Enter when asked | anything that is not in these instructions |
| `H10SIG3 r2 >> C:\H10PC\R2\SIG3.TXT` | As r1 | whether «now type z» appeared |
| `H10SIG3 r3 >> C:\H10PC\R2\SIG3.TXT` | As r1 | as r1 |

If a case leaves the command window without the line
`H10SIG3: end of case <case>`, take a screenshot and go on with the next
case.

### 3.2 The interpreter by hand (`H10SH`)

This is step 3.3 of the first session, whose screen was not recorded. Take
a screenshot after each of the three points.

```
H10SH
```

1. At the prompt `[C:\H10PC]`, press Ctrl+C once. Then type `VER` and
   Enter. **Screenshot.**
2. Type `H10KID sig sh.leer leer nada` and Enter. When
   `ESPERANDO: pulse Ctrl+C una vez` appears, press Ctrl+C once. Wait 5 s.
   If the prompt `[C:\H10PC]` has not come back, press Enter once.
   **Screenshot**, and note whether you pressed Enter.
3. Type `EXIT`. **Screenshot** of the prompt of the command window.

### 3.3 Drive `A:` without a diskette (`H10EXE3 a`)

```
H10EXE3 a >> C:\H10PC\R2\EXE3.TXT
```

The first three calls run with hard-error popups turned off and should
show nothing. Then the probe shows `a window may appear now`. If a window
appears, write down its full text, take a screenshot, and choose the
option that returns an error to the program («Return error code» or
similar). Note whether a window appeared.

## 4. The free units (`H10LIB2`) and a reboot

This part fills `E:`.

```
H10LIB2 > C:\H10PC\R2\LIB2.TXT
H10LIB2 q antes >> C:\H10PC\R2\LIB2.TXT
CHKDSK E: > C:\H10PC\R2\CHKDSK1.TXT 2>&1
```

- `H10LIB2` shows `H10LIB2: start` and `H10LIB2: end`. It may take some
  minutes.
- `CHKDSK` without `/F` should not ask anything. If it seems to wait for an
  answer, type `N` and Enter, and tell me.

Now restart ArcaOS from ArcaOS (Shut down, then Restart, or the restart
option of the shutdown dialog). Do not power the VM off from VirtualBox.
After the restart, open one OS/2 command window:

```
C:
CD \H10PC
H10LIB2 q reinicio >> C:\H10PC\R2\LIB2.TXT
CHKDSK E: > C:\H10PC\R2\CHKDSK2.TXT 2>&1
H10LIB2 d >> C:\H10PC\R2\LIB2.TXT
H10LIB2 q fin >> C:\H10PC\R2\LIB2.TXT
MD Y:\H10PC2\SALIDA
COPY C:\H10PC\R2\*.TXT Y:\H10PC2\SALIDA\
```

`COPY` must copy 6 files: `CHKDSK1.TXT`, `CHKDSK2.TXT`, `EXE3.TXT`,
`LIB2.TXT`, `SIG3.TXT` and `VER.TXT`. Note the number.

Shut ArcaOS down from ArcaOS, and wait for `VMState="poweroff"`.

## 5. Notes to send

- 2: whether a window opened during `H10EXE3`, and its text.
- 3.1: for a3, a4 and a5, how many times Ctrl+C was pressed; anything
  unexpected in r1 to r3; any case without its `end of case` line.
- 3.2: the three screenshots, and whether Enter was pressed in point 2.
- 3.3: whether a window appeared, its text, the option chosen, and a
  screenshot.
- 4: the number of files copied.

## 6. After the session (on the Mac)

```
VM=c514ab76-8e25-4bd5-9e9c-d535682e53be
D=~/os2sel4/out/discos-h10/prec2
VBoxManage showvminfo $VM --machinereadable | grep VMState=
VBoxManage storageattach $VM --storagectl IDE --port 0 --device 1 --medium none
VBoxManage closemedium disk $D/e.vmdk
VBoxManage storageattach $VM --storagectl Floppy --port 0 --device 0 --type fdd --medium /Users/lenpino/os2lab/compartida/S0/S12-LLENO.IMG
VBoxManage showvminfo $VM --machinereadable | grep -E '"Floppy-0-0"|"IDE-0-1"'
shasum -a 256 $D/e.img
ls ~/os2lab/compartida/H10PC2/SALIDA
```

If the first `showvminfo` of section 1 showed another diskette, use that
path instead of `S12-LLENO.IMG`. Send me the notes of section 5, the
screenshots, and the output of these commands.

## 7. SHA-256 of the files of `Y:\H10PC2`

```
de96cb8be37fc14469d19161001a884efa106d6b423bf701210c7d13940462f9  H10EXE3.EXE
3ff90202bdf5b1875551a4594a44ed4b74a8a5c302ed7b7e3024ec0e42f8a793  H10KID.EXE
284a653f07f3a3adf66748db727ef0556fd1067be52594baff8639716406174f  H10LIB2.EXE
1d8a36c5bc235995b15035f2f2ae2216fee265e084334a2d7688bade29817c17  H10SH.EXE
9c631e051eb7abbb9436387e69c5e9fce19e2c0f79d93c6b8e5713dd0070f0c7  H10SIG3.EXE
092ddad88e30ed22199e669440af5db4bc0e5e3d4835057c760d2060ee7d3d1a  H10XD.EXE
0214002ffbdea675153e298c9d86f79a93edd5daf1b89ceb0bd87be1c11eb462  H10XK.EXE
26f67bd65967ae29c38ddf2bc7ef5b2c99f636303ec9feb65e397b449c6238e4  H10XT.EXE
bee7e37c73822731132b4699135b4559da338feafc2eccb2ca7221b9e9ea2c0e  H10XV.EXE
96274a662c068b04e5acf3ca6fed5b0e855f399b315446a4af0c21efa39b56aa  H10XW.EXE
ff9674c04d497de195de68125ed299e82d08d0f4d16a954a173707f497d4a3de  MA/H10MA.DLL
```

`H10XD.EXE` and `MA/H10MA.DLL` are those of the first session.
`H10KID.EXE` is the binary of R1, and `H10SH.EXE` the one of `out/guest/`.
