# ArcaOS session before H10c: instructions

One ArcaOS session (Spec H10, «ArcaOS session before H10c (consolidated
list)») runs the probes of `test/h10pc/`, `H10SH.EXE` and `H10KID.EXE` of R1
on a fresh copy of the H9 template attached as `E:`. The outcomes are
observed, not decided in advance.

`scripts/h10_prec.sh` prepared the session on 20 December 2026:

- The 25 binaries are in the shared folder, `Y:\H10PC`, with their SHA-256
  in `Y:\H10PC\SHA256.TXT` (also in section 6 of this file).
- The disk is `out/discos-h10/prec/e.img`, with the descriptor `e.vmdk`.
  Its SHA-256 before the session is
  `003e0f259f7521f0c09cc18fd06f1227aaa0a8065dbd09c745c9a24987e4b91b`, the
  one of the H9 template.

Rules:

- **One image, one VM.** Attach the disk only with the VM powered off
  (`VMState="poweroff"`), and never attach it to a second VM.
- Use `CMD.EXE` for every command. `VER` must say «The Operating System/2
  Version is 4.50». If it names 4OS2, stop and tell me.
- Run on `E:` only the commands written here. Do not open `E:` on the
  desktop and do not use MiniLVM.
- Every output goes to `C:\H10PC`, never to `E:`, because the last probe
  fills `E:`.
- Never redirect handle 2 (`2>`) of a probe: the probes write their notices
  on handle 2, the screen. Only `CHKDSK` has `2>&1`.
- If a window or a hard-error message appears, write down its text and
  choose the option that returns an error to the program.
- The VM is the one of H9 and H10: `c514ab76-8e25-4bd5-9e9c-d535682e53be`.

## 1. Before the session (on the Mac)

```
VM=c514ab76-8e25-4bd5-9e9c-d535682e53be
D=~/os2sel4/out/discos-h10/prec
shasum -a 256 $D/e.img
VBoxManage showvminfo $VM --machinereadable | grep VMState=
VBoxManage storageattach $VM --storagectl IDE --port 0 --device 1 --type hdd --medium $D/e.vmdk
```

The SHA-256 must be the one above. The VM must be in
`VMState="poweroff"` before the disk is attached.

## 2. Automatic part (no keys)

Boot ArcaOS and open one OS/2 command window. Paste these commands as they
are:

```
VER
MD C:\H10PC
XCOPY Y:\H10PC\*.* C:\H10PC\ /S
C:
CD \H10PC
VER > C:\H10PC\VER.TXT
TYPE C:\CONFIG.SYS | FIND "LIBPATH" > C:\H10PC\LIBPATH.TXT
H10PIPE2 > C:\H10PC\PIPE2.TXT
H10MOD > C:\H10PC\MOD.TXT
H10EXE2 > C:\H10PC\EXE2.TXT
H10BUS > C:\H10PC\BUS.TXT
H10SIG2 auto > C:\H10PC\SIG2.TXT
```

- If `E:` does not exist after the boot, shut down and tell me.
- `XCOPY` must copy 26 files: the 25 of section 6 and `SHA256.TXT`.
- Each probe shows `<PROBE>: start` and `<PROBE>: end` on the screen.
  `H10SIG2 auto` shows nothing. If a probe shows no `end` line, or seems to
  wait for more than a minute, take a screenshot and tell me.
- `H10MOD` runs about 15 s. The others take a few seconds.

## 3. Keyboard part

Take a screenshot at the end of each step, and write down what the step
asks for.

### 3.1 Console reading (`H10LEE2`)

```
H10LEE2 > C:\H10PC\LEE2.TXT
```

Each case shows its instruction, then `>> TYPE NOW`. Type only after
`>> TYPE NOW`. After the read, the program shows `<< done: do not type.`
with the name of the case.

| Case | Keys after `>> TYPE NOW` | Note |
| --- | --- | --- |
| d1 | `a` `b` `c` Enter | — |
| d2 | `a` `b` `c` `X`, Backspace once, `d`, Enter | — |
| d3 | `a` `b` `c`, Esc, `x` `y`, Enter | — |
| d4 | Ctrl+Z, then Enter | — |
| d5 | Enter alone | — |
| d6 | `a`, Tab, `b`, Enter | — |
| d7 | `a` to `h` (8 letters), Enter | — |
| d7b | nothing; if no `<< done` line comes within 5 s, `z` and Enter | whether you typed |
| d8 | nothing; if no `<< done` line comes within 5 s, `z` and Enter | whether you typed |
| d8b | nothing; if no `<< done` line comes within 5 s, `y` and Enter | whether you typed |
| d9 | `a` `b` `c` `d`, Enter | — |
| d9b | nothing; if no `<< done` line comes within 5 s, `z` and Enter | whether you typed |
| d10 | Ctrl+C once | whether the program ended (no line `H10LEE2: end`) |

### 3.2 Ctrl+C with a child (`H10SIG2`)

Run one command at a time, and wait for its prompt before the next one.
Every case appends to the same file.

- «At WAITING» means: when the line `KID <case>: WAITING. Press Ctrl+C once
  now.` appears, press Ctrl+C **once**.
- After `KID <case>: window over` or `PARENT: … Do not press anything`, do
  not press anything until the prompt comes back.
- For each case, note which `signal received` lines appeared (`KID` or
  `PARENT`), whether you pressed the key before the line `window over`, and
  whether the command window showed its prompt without the line
  `H10SIG2: end of case <case>` (the parent was ended).

| Command | Keys | Also note |
| --- | --- | --- |
| `H10SIG2 m0 >> C:\H10PC\SIG2.TXT` | At WAITING | — |
| `H10SIG2 m1 >> C:\H10PC\SIG2.TXT` | At WAITING | the case of R1 that recorded no signal |
| `H10SIG2 m1 >> C:\H10PC\SIG2.TXT` | At WAITING, a second run | — |
| `H10SIG2 m2 >> C:\H10PC\SIG2.TXT` | At WAITING | — |
| `H10SIG2 m3 >> C:\H10PC\SIG2.TXT` | At WAITING; if nothing happens within 5 s, Enter | whether you pressed Enter |
| `H10SIG2 f1 >> C:\H10PC\SIG2.TXT` | At WAITING | — |
| `H10SIG2 f2 >> C:\H10PC\SIG2.TXT` | At WAITING | — |
| `H10SIG2 f3 >> C:\H10PC\SIG2.TXT` | No WAITING line: at `PARENT: the child has ended. Press Ctrl+C once now.`, Ctrl+C once | — |
| `H10SIG2 f4 >> C:\H10PC\SIG2.TXT` | As f3 | — |
| `H10SIG2 a1 >> C:\H10PC\SIG2.TXT` | At WAITING; then, at `KID: inside the handler for 8 s. Press Ctrl+C once more NOW.`, Ctrl+C once more | whether a second `signal received` came before `leaving the handler` or after it |
| `H10SIG2 a2 >> C:\H10PC\SIG2.TXT` | As a1 | as a1 |
| `H10SIG2 n1 >> C:\H10PC\SIG2.TXT` | At WAITING | any message of `CMD.EXE` |
| `H10SIG2 n2 >> C:\H10PC\SIG2.TXT` | At WAITING; if nothing happens within 5 s, Enter | whether you pressed Enter; any message of `CMD.EXE` |
| `H10SIG2 n3 >> C:\H10PC\SIG2.TXT` | As n2 | as n2 |
| `H10SIG2 b1 >> C:\H10PC\SIG2.TXT` | At WAITING. **Do not press Enter**: the child reads a pipe, not the keyboard. The case may take 35 s. | — |
| `H10SIG2 b2 >> C:\H10PC\SIG2.TXT` | At WAITING | — |

### 3.3 The interpreter by hand (`H10SH`)

```
H10SH
```

At the prompt `[C:\H10PC]`:

1. Press Ctrl+C once. Note what the screen shows. Then type `VER` and
   Enter, and note whether `H10SH` answers.
2. Type `H10KID sig sh.leer leer nada` and Enter. When
   `ESPERANDO: pulse Ctrl+C una vez` appears, press Ctrl+C once. If nothing
   happens within 5 s, press Enter. Note what happens, and whether the
   prompt `[C:\H10PC]` comes back.
3. Type `EXIT`. The prompt of the command window must come back.

The screenshot is the record of this step: nothing is redirected.

### 3.4 A drive without a medium (`H10EXE2 a`)

```
H10EXE2 a >> C:\H10PC\EXE2.TXT
```

The probe runs `DosExecPgm` of `A:\H10X.EXE`. If a window appears, write
down its text and choose the option that returns an error to the program.
Note whether a window appeared.

## 4. The free units (`H10LIB`)

This is the last step that touches `E:`; it fills it:

```
H10LIB > C:\H10PC\LIB.TXT
CHKDSK E: > C:\H10PC\CHKDSK.TXT 2>&1
H10LIB q >> C:\H10PC\LIB.TXT
MD Y:\H10PC\SALIDA
COPY C:\H10PC\*.TXT Y:\H10PC\SALIDA\
```

- `H10LIB` shows `H10LIB: start` and `H10LIB: end`. It may take some
  minutes.
- `CHKDSK` without `/F` should not ask anything. If it seems to wait for an
  answer, type `N` and Enter, and tell me.
- `COPY` must copy 11 files: `BUS.TXT`, `CHKDSK.TXT`, `EXE2.TXT`,
  `LEE2.TXT`, `LIB.TXT`, `LIBPATH.TXT`, `MOD.TXT`, `PIPE2.TXT`,
  `SHA256.TXT`, `SIG2.TXT` and `VER.TXT`. Note the number.

Shut ArcaOS down from ArcaOS, and wait for `VMState="poweroff"`.

## 5. After the session (on the Mac)

```
VM=c514ab76-8e25-4bd5-9e9c-d535682e53be
D=~/os2sel4/out/discos-h10/prec
VBoxManage showvminfo $VM --machinereadable | grep VMState=
VBoxManage storageattach $VM --storagectl IDE --port 0 --device 1 --medium none
VBoxManage closemedium disk $D/e.vmdk
shasum -a 256 $D/e.img
ls ~/os2lab/compartida/H10PC/SALIDA
```

Send me the notes of section 3, the screenshots and the output of these
commands. The files of `SALIDA` and the image are analysed in the report.

## 6. SHA-256 of the files of `Y:\H10PC`

```
343bc5c146de250c67521bbd340d59a449212d8c1a0ac5c867cc115a40396b28  H10BUS.EXE
67b0625544dd917a888eff35b46f81b20398759cc8933fb39153fd4ad6a71084  H10EXE2.EXE
3ff90202bdf5b1875551a4594a44ed4b74a8a5c302ed7b7e3024ec0e42f8a793  H10KID.EXE
bdffc79ca66bfcff27507c9417c4297b2c7b1dc87cbe48a146205bcc16771e62  H10LEE2.EXE
7d31a6463721a60452e641caaa5e1deaba8ade7b189e31bdd8cb342e70846080  H10LIB.EXE
6a73c7ed2dedd308355b945fea996b63ef6d5c94796171aa5fb56e04318ff09b  H10MI.EXE
d37aa1673613ea46eb89f289e6a526fc29261dd50b6d1cea1adf2eb6f5550e4c  H10MOD.EXE
923bbf9d7a2daa61a15eaccd3b0a228a27bbddb5bdd7c80f01fa5abc92e1049c  H10PIPE2.EXE
1d8a36c5bc235995b15035f2f2ae2216fee265e084334a2d7688bade29817c17  H10SH.EXE
8404d57a993f946985eb703f9d3e0f17c903cbdb14635f775eee57d053c24678  H10SIG2.EXE
766302068697020b4f7ba16891c021c19ff8e637fe02d2b36981862adcfbb3b0  H10XC.EXE
092ddad88e30ed22199e669440af5db4bc0e5e3d4835057c760d2060ee7d3d1a  H10XD.EXE
b82cdd4960be07b98b703e769f0e56656723cd63b11886e06835028a1d54abf6  H10XI.EXE
c9856d109535c869ae509ad2ecd6be214d2ea5810bf09dd76474443e4717c3bd  H10XJ.EXE
9d0d2a3506efc306bc96342f807b53f65797e6d43e126d110b6d734562f784aa  H10XS.EXE
ff9674c04d497de195de68125ed299e82d08d0f4d16a954a173707f497d4a3de  MA/H10MA.DLL
3ddff9b011a5e7a969b009f960d5be574c00eea85ed18ad7734ecd619add62a6  MB1/H10MB.DLL
966f8731ea25c1e2a2a8daf48442ad3de51aa59dbbbf1d124501e0e1dbc99e33  MB2/H10MB.DLL
65402ce94113685f4658c9eea234a03b5c8f1ec9d32ac0f6e0295fef2ae03a6a  MC1/H10MC.DLL
c2ecea416cbbd22b43efd56143e1cf5bfeab91f41c06ee615f45588976acfe8a  MC2/H10MC.DLL
6688da9a03cf17d1bcf965fb7c3a953f6d440bba785e8eaa98fb89b5b6945a3e  MD/H10MD.DLL
c7d084442405634bcf2cdfc95107c8bcf2527beee03e84d1ddcb41ab6e6dd5ab  ME/H10ME.DLL
5578fdcf3500b90ae1858ace6ef0aaa054829071e2d24b10d70785926a3d632d  ME2/H10ME.DLL
6871022e874861c77897296795907a2bd26cc25753c2192b844c063e934e2c7e  MF/H10MF.DLL
42806bc04ffeafb30056b031c5ddb164a37cf8feeced92b5ea651970d5bc5c08  MS/H10MS.DLL
```

`H10KID.EXE` is the binary of R1 (`out/s0/h10/`) and `H10SH.EXE` the one of
`out/guest/`; both are unchanged since R1.
