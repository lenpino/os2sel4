# H10 R1: instructions of the ArcaOS session

One ArcaOS session (Spec H10, R1, item 4) runs the probes of `test/h10/`
and the first version of the interpreter, `H10SH.EXE` (`guest/h10sh/`), on
a fresh copy of the H9 template attached as `E:`. The outcomes are
observed, not decided in advance.

`scripts/h10_r1.sh` prepared the session on 17 December 2026:

- The binaries and `SESION.TXT` are in the shared folder, `Y:\H10R1`, with
  their SHA-256 in `Y:\H10R1\SHA256.TXT` (also in section 5 of this file).
- The disk is `out/discos-h10/r1/e.img`, with the descriptor `e.vmdk`.
  Its SHA-256 before the session is
  `003e0f259f7521f0c09cc18fd06f1227aaa0a8065dbd09c745c9a24987e4b91b`, the
  one of the H9 template.

Rules:

- **One image, one VM.** Attach the disk only with the VM powered off
  (`VMState="poweroff"`), and never attach it to a second VM.
- Use `CMD.EXE` for every command. `VER` must not say 4OS2.
- Run on `E:` only the commands written here. Do not open `E:` on the
  desktop and do not use MiniLVM.
- Every output goes to `C:\H10R1`, never to `E:`, because the last probe
  fills `E:`.
- If a window or a hard-error message appears, write down its text and
  choose the option that returns an error to the program.
- The VM is the one of H9 and H9c: `c514ab76-8e25-4bd5-9e9c-d535682e53be`.

## 1. Before the session (on the Mac)

```
VM=c514ab76-8e25-4bd5-9e9c-d535682e53be
D=~/os2sel4/out/discos-h10/r1
shasum -a 256 $D/e.img
VBoxManage showvminfo $VM --machinereadable | grep VMState=
VBoxManage storageattach $VM --storagectl IDE --port 0 --device 1 --type hdd --medium $D/e.vmdk
```

The SHA-256 must be the one above. The VM must be in
`VMState="poweroff"` before the disk is attached.

## 2. Automatic part

Boot ArcaOS and open one OS/2 command window. Paste these commands as they
are:

```
VER
MD C:\H10R1
XCOPY Y:\H10R1\*.* C:\H10R1\ /S
C:
CD \H10R1
VER > C:\H10R1\VER.TXT
SET > C:\H10R1\ENV.TXT
TYPE C:\CONFIG.SYS | FIND "LIBPATH" > C:\H10R1\LIBPATH.TXT
H10DIR > C:\H10R1\DIR.TXT
H10FIND > C:\H10R1\FIND.TXT
SET PATH=C:\H10R1\F\SUB;%PATH%
H10EXEC > C:\H10R1\EXEC.TXT
H10DLL > C:\H10R1\DLL.TXT
H10PIPE > C:\H10R1\PIPE.TXT 2>&1
H10SH < SESION.TXT > C:\H10R1\SH.TXT 2>&1
```

- If `E:` does not exist after the boot, shut down and tell me.
- `XCOPY` must copy 14 files, including `G1\H10DA.DLL` and `G2\H10DA.DLL`.
- No probe in this part needs the keyboard. If a probe seems to wait for
  more than a minute, take a screenshot and tell me.

## 3. Keyboard part

Take a screenshot at the end of each step. Write down anything that the
step asks you to note.

### 3.1 Console reading (`H10LEE`)

```
H10LEE > C:\H10R1\LEE.TXT
```

The program shows one line per case and then waits. Press exactly these
keys:

| Case | Keys | Note |
| --- | --- | --- |
| d1 | `a` `b` `c` Enter | what is echoed on the screen |
| d2 | `a` `b` `c` `X`, Backspace once, `d`, Enter | whether `X` disappears from the screen |
| d3 | `a` `b` `c`, Esc, `x` `y`, Enter | what Esc does on the screen |
| d4 | Ctrl+Z, then Enter | what is echoed |
| d5 | Enter alone | — |
| d6 | `a`, Tab, `b`, Enter | how the Tab is shown |
| d7 | `a` to `h` (8 letters), Enter | — |
| d7b | nothing; if it still waits after 5 s, `z` and Enter | whether it waited |
| d9 | `a` `b` `c` `d`, Enter | — |
| d9b | nothing; if it still waits after 5 s, `z` and Enter | whether it waited |
| d10 | Ctrl+C once | whether the program ended (the line `H10LEE: fin` does not appear) |

Case d8 needs no key.

### 3.2 Ctrl+C with a child (`H10SIG`)

```
H10SIG foco > C:\H10R1\SIGF.TXT
H10SIG manejador > C:\H10R1\SIGM.TXT
H10SIG nada > C:\H10R1\SIGN.TXT
```

- Each case shows its name (for example `e.bucle.nada`), then
  `ESPERANDO: pulse Ctrl+C una vez`. When that line appears, press Ctrl+C
  **once**.
- In the cases `e.leer.…`, if nothing happens within 5 s after Ctrl+C,
  press Enter.
- `H10SIG foco` runs 9 cases; the other two run 3 each.
- If the command window shows its prompt before `H10SIG: fin`, the parent
  was ended. Write down after which case, then go on with the next
  command.

### 3.3 The interpreter by hand (`H10SH`)

```
H10SH
```

At the prompt `[C:\H10R1]`, type these lines:

```
VER
DIR G1
H10KID sig sh.bucle bucle nada
```

When `ESPERANDO` appears, press Ctrl+C once. Note whether the prompt
`[C:\H10R1]` comes back and what the screen shows. Then:

1. At the prompt, press Ctrl+C once. Note whether `H10SH` goes on.
2. Type `H10KID sig sh.leer leer nada`. At `ESPERANDO`, press Ctrl+C once.
   If nothing happens within 5 s, press Enter. Note what happens.
3. Type `EXIT`. The command window prompt must come back.

## 4. The full volume and the slack (`H10VOL`)

This is the last step that touches `E:`:

```
H10VOL > C:\H10R1\VOL.TXT
CHKDSK E: > C:\H10R1\CHKDSK.TXT 2>&1
MD Y:\H10R1\SALIDA
COPY C:\H10R1\*.TXT Y:\H10R1\SALIDA\
```

- `H10VOL` fills `E:` (about 131 MB) and prints nothing on the screen.
  It may take some minutes.
- `CHKDSK` without `/F` should not ask anything. If it seems to wait for
  an answer, type `N` and Enter, and tell me.

Shut ArcaOS down from ArcaOS, and wait for `VMState="poweroff"`.

## 5. After the session (on the Mac)

```
VBoxManage showvminfo $VM --machinereadable | grep VMState=
VBoxManage storageattach $VM --storagectl IDE --port 0 --device 1 --medium none
VBoxManage closemedium disk $D/e.vmdk
shasum -a 256 $D/e.img
ls ~/os2lab/compartida/H10R1/SALIDA
```

Send me the notes of section 3 and the screenshots. The files of
`SALIDA` and the image are analysed in the report of R1.

SHA-256 of the files of `Y:\H10R1`:

```
97af1bb9151ee00e9d08fbb280fe99a24b08b5dbd70d7d1113bd9f44a8997ea0  H10DIR.EXE
8fdf7bd4fcb2885e657e9991f9fcce7b45b4eb90d38533f80b36397aef09d78f  H10DLL.EXE
e71ba899049ae0b28d26e6e1bc79774b0704c26e4ccf8492e5c6c997c7de19b3  H10EXEC.EXE
d322f19670be65de3fffe8654365c1852a307f075614c35869b019745b7a07fc  H10FIND.EXE
3ff90202bdf5b1875551a4594a44ed4b74a8a5c302ed7b7e3024ec0e42f8a793  H10KID.EXE
48850a08ea3601e758ea3b4657ff12f8773088ad2d35e22b2093078877a033f0  H10LEE.EXE
5a7384869f469b855cf2fe1b9cc358e0a1869fcccad65edd80ff4f40b0391af5  H10PIPE.EXE
1d8a36c5bc235995b15035f2f2ae2216fee265e084334a2d7688bade29817c17  H10SH.EXE
166ffd52a48688a409de352d35f33812c5aaa69c3b6591e5dd1eaf9545717c9f  H10SIG.EXE
58a2f010b7a872117666c9e65f6b2c5bb64884fc192b4f79e2fe901ddbcf4b87  H10VOL.EXE
b3a6a377c02267a0b8b23692f3b47f590c0a468cd8903004ec4341a05cfe136b  G1/H10DA.DLL
6d13f052010149e31f31c06c19825346d5a6ce0625a29d9eb4f9899ae4f1037a  G2/H10DA.DLL
afca58b6bc00efa8a400bff606e6130885c07a165839d9c09529b2eefc95bf0a  SESION.TXT
```
