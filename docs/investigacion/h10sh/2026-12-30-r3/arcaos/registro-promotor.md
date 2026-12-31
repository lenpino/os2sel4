# H10SH R3: record of what ArcaOS showed on the screen

The promoter ran the session on 30 December 2026 and sent six screenshots, which are not in the repository. This
file is their record. `K1.TXT` and `K2.TXT` of `salida/` belong to the same part. The steps are those of
`../arcaos.md`, section 3.

| Step | What the screenshot shows |
| --- | --- |
| 1, Ctrl+C at the empty prompt | No screenshot |
| 2, `TYPE CTRLC\GRANDE.TXT` | The last line is `LINEA 001664`; then `H10SH: interrupted` and `[E:\]` |
| 3, `DEL CTRLC\UNO\*`, Ctrl+C at `(Y/N)?` | `H10SH: interrupted` and `[E:\]` |
| 5, the same with `Y` before Ctrl+C | `H10SH: interrupted` and `[E:\]` |
| 7, `H10KID sig sh.bucle bucle nada` | `ESPERANDO…`, then `H10SH: program ended, codeTerminate=3 codeResult=0` |
| 8, `VER` and `EXIT` | `H10SH 0.2 (os2sel4), OS/2 version 20.45`; `exit` was typed at `[C:\H10R1]` |

**Before the good `RUN2`,** the last screenshot shows the end of the text of `RUN2.CMD`, wrapped at 80 columns, and then
`exit`. The commands appear as text and without results. Section 3 of `../README.md` checks with data that
nothing ran then.

**The good `RUN2`** shows eleven times «1 file(s) copied», and `RUN2: end`.

## Second session, 31 December 2026: Ctrl+C at the empty prompt

The promoter asked for this check before the closing of R4, and ran it in the same machine, without `E:`. One
screenshot, which is not in the repository, shows this, after `cd h10r1`:

```
[C:\h10r1]H10SH
[C:\h10r1]
[C:\h10r1]
[C:\h10r1]ver
H10SH 0.2 (os2sel4), OS/2 version 20.45
[C:\h10r1]exit

[C:\h10r1]
```

- **On the screen:** there is no message, `H10SH` goes on, and `VER` and `EXIT` work.
- **Keys:** the promoter reported Enter («pulse enter»). Enter and Ctrl+C leave no text, so the screenshot does not show
  which key gave each of the two new prompts.
- **Result:** not conclusive. This session is not evidence of Ctrl+C at the empty prompt with 0.2, and the step was asked
  for again; the third session has it.
- **Earlier evidence:** `../../../h10/2026-12-21-pre-h10c-2/README.md`, section 4.5, observed in ArcaOS, with `H10SH` 0.1,
  that Ctrl+C at the prompt gives a new prompt and no message.

## Third session, 31 December 2026: Ctrl+C at the empty prompt, conclusive

The steps separated the keys: `ver` and Enter; then Ctrl+C alone, once, without Enter, and 5 seconds of wait; then `ver`
and Enter. The promoter ran them and sent one screenshot, taken before `exit` and not in the repository:

```
[C:\h10r1]H10SH
[C:\h10r1]ver
H10SH 0.2 (os2sel4), OS/2 version 20.45
[C:\h10r1]
[C:\h10r1]ver
H10SH 0.2 (os2sel4), OS/2 version 20.45
[C:\h10r1]
```

There is exactly one empty prompt between the two `ver`. Ctrl+C gives one new prompt on the next line, without a message
and without Enter, and `H10SH` goes on. It is the result of section 4.5 of the spec and the one of os2sel4
(`test/h10/imagen/README.md`, step 11).
