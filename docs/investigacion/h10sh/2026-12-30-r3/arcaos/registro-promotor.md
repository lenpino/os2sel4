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
