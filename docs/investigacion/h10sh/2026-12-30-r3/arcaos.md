# ArcaOS session of Spec H10SH, R3: instructions

One session runs `H10SH.EXE` 0.2, the same binary as os2sel4, on a fresh copy of the H9
template attached as `E:`. It also runs `H10CB.EXE`, a new probe of `DosOpen` with an
initial size in a full subdirectory. It takes about 20 minutes, and most of it needs no
keys. The outcomes are observed, not decided in advance.

Rules, as in the sessions of H10 and SG:

- **One image, one VM.** Attach the disk only with the VM powered off
  (`VMState="poweroff"`).
- Use `CMD.EXE`. `VER` must say «The Operating System/2 Version is 4.50».
- Run on `E:` only what is written here. Do not open `E:` on the desktop.
- If a window or a hard-error message appears, write down its text and choose the option
  that returns an error to the program.
- The VM is the one of H9 and H10: `c514ab76-8e25-4bd5-9e9c-d535682e53be`.

## 1. Before the session (on the Mac)

`scripts/h10sh_r3.sh`, run in `~/os2sel4/out/h10sh-r1/os2sel4`, prepared the session: the files are in
`Y:\H10R3`, and the disk in `out/discos-h10sh/r3/` of that folder. Do not run it again: it refuses to replace them.

```
VM=c514ab76-8e25-4bd5-9e9c-d535682e53be
D=~/os2sel4/out/h10sh-r1/os2sel4/out/discos-h10sh/r3
shasum -a 256 $D/e.img
VBoxManage showvminfo $VM --machinereadable | grep VMState=
VBoxManage storageattach $VM --storagectl IDE --port 0 --device 1 --type hdd --medium $D/e.vmdk
```

- The SHA-256 must be `003e0f259f7521f0c09cc18fd06f1227aaa0a8065dbd09c745c9a24987e4b91b`.
- If `VMState` is not `"poweroff"`, shut the VM down before the last command.

## 2. First part, without keys (in ArcaOS)

Boot ArcaOS and open one OS/2 command window:

```
VER
MD C:\H10R1
XCOPY Y:\H10R3\*.* C:\H10R1\ /S
C:
CD \H10R1
RUN1
```

- The folder is `C:\H10R1` again, because `SESION.TXT` has that path. `MD` gives an error
  if it exists from the session of H10 R1; go on. If `XCOPY` asks, answer that it can
  replace the files. The outputs of that session are in the repository.
- `XCOPY` must copy 18 files.
- `RUN1` ends with `RUN1: end`. It runs `SESION.TXT` of H10 R1 and then `S4.TXT`, the file
  commands. If one of them shows no progress for more than three minutes, take a
  screenshot, press Ctrl+C, and tell me.

## 3. Second part, Ctrl+C with the keyboard

Take a screenshot after each step, and write down what the table asks. In every
step, press Ctrl+C **once**. In steps 2, 3 and 5 os2sel4 answers `H10SH: interrupted` and a new
prompt. If nothing happens in 5 seconds, press Enter once and write it
down.

```
H10SH
SET PATH=C:\H10R1
E:
```

| Step | Type at the prompt `[E:\]` | Then | Write down |
| --- | --- | --- | --- |
| 1 | Nothing | Ctrl+C | Whether another prompt appears |
| 2 | `TYPE CTRLC\GRANDE.TXT` and Enter | Ctrl+C while the numbered lines go by | The number of the last line, any message, and whether the prompt comes back |
| 3 | `DEL CTRLC\UNO\*` and Enter | At `(Y/N)?`, Ctrl+C | Any message, and whether the prompt comes back |
| 4 | `DIR CTRLC\UNO > C:\H10R1\K1.TXT` and Enter | Nothing | |
| 5 | `DEL CTRLC\UNO\*` and Enter | At `(Y/N)?`, `Y` **without Enter**, and then Ctrl+C | The same as step 3 |
| 6 | `DIR CTRLC\UNO > C:\H10R1\K2.TXT` and Enter | Nothing | |
| 7 | `H10KID sig sh.bucle bucle nada` and Enter | When `ESPERANDO` appears, Ctrl+C | The line of `H10SH` with `codeTerminate`, if there is one |
| 8 | `VER` and Enter; then `EXIT` and Enter | Nothing | Whether `VER` answers and the prompt of `CMD.EXE` comes back |

- If `TYPE` ends before Ctrl+C, with line `LINEA 016384`, repeat step 2.
- If `H10SH` ends by itself in a step, write down the step, start it again with the three
  lines above, and go on with the next step.

## 4. Third part: the full volume, without keys

This part fills `E:`, so it goes last:

```
C:
CD \H10R1
RUN2
```

- It runs `CHKDSK`, `H10VOL` (some minutes, without output), `H10CB lleno`, `S5.TXT`, `H10CB resto`
  and `CHKDSK` again. It ends with `RUN2: end`.
- `CHKDSK` without `/F` should not ask anything. If it seems to wait for an answer, type `N` and
  Enter, and write it down.
- At the end `COPY` must copy 11 files to `Y:\H10R3\SALIDA`. If one is missing, write down its name.

Shut ArcaOS down from ArcaOS, and wait for `VMState="poweroff"`.

## 5. After the session (on the Mac)

```
VM=c514ab76-8e25-4bd5-9e9c-d535682e53be
D=~/os2sel4/out/h10sh-r1/os2sel4/out/discos-h10sh/r3
VBoxManage showvminfo $VM --machinereadable | grep VMState=
VBoxManage storageattach $VM --storagectl IDE --port 0 --device 1 --medium none
VBoxManage closemedium disk $D/e.vmdk
shasum -a 256 $D/e.img
ls ~/os2lab/compartida/H10R3/SALIDA
```

Send the notes of section 3 and the screenshots. The analysis reads the files of `SALIDA` and
the disk.

## 6. Differences accepted before the comparison

Criterion 1 of the spec asks for the same transcripts, except what is written here before the
session. Any other difference goes to the report of R3 and to the promoter.

| File | Compared with | Accepted difference |
| --- | --- | --- |
| `SH.TXT` | `SH.TXT` of H10 R1 | The line of `VER` (0.2 instead of 0.1); the dates and times of `DIR` |
| `SH4.TXT` | `test/h10t/esperado/SH4.TXT` | The dates and times of `DIR` |
| `SH5.TXT` | `test/h10t/esperado/SH5.TXT` | None |

`esperado/SH4.TXT` and `esperado/SH5.TXT` were written from the rules of os2sel4, and nobody has seen them in ArcaOS.
A difference there can be an error of the expected file, of the interpreter or of File
Services. The report says which one, with evidence. The interpreter does not hide a defect of
File Services. These lines are the ones without evidence today:

- `S4.TXT`: `DEL` of more than 64 files of one directory, which deletes while other names are
  still to be read; the order of `DIR` after entries are used again.
- `S5.TXT`: `MD` in the full subdirectory and in the root, where os2sel4 gives 112; output without space.
- `CB1.TXT` and `CB2.TXT`: there is no expected value. os2sel4 gives 112 for an initial size, provisionally
  (D-355, 8). `s.0` of `CB1.TXT` must repeat the 82 of H10 R1; if not, the disk is not in the
  same state and the other cases do not count.

## 7. SHA-256 of the binaries

They are in `test/h10/r3/binarios.sha256`, which `scripts/h10sh_r3.sh` checks:

```
4734bb2f781521afb34067964ca00b44c559dbc84938ea269c3a91d892d8b3db  H10SH.EXE
3ff90202bdf5b1875551a4594a44ed4b74a8a5c302ed7b7e3024ec0e42f8a793  H10KID.EXE
58a2f010b7a872117666c9e65f6b2c5bb64884fc192b4f79e2fe901ddbcf4b87  H10VOL.EXE
bc64d4558064b968db75fdb4e02477ecbf0c8412ad8ef1f362cc26d2ab9f21ff  H10CB.EXE
b3a6a377c02267a0b8b23692f3b47f590c0a468cd8903004ec4341a05cfe136b  G1\H10DA.DLL
```
