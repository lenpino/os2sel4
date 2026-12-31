| Import | Name | Origin | Kind in api/ | Stage | Why |
| --- | --- | --- | --- | --- | --- |
| DOSCALLS.220 | `DosSetDefaultDisk` | interpreter | remote | H10b | current drive per process (D-339, 2) |
| DOSCALLS.221 | `DosSetFHState` | interpreter | remote | exists |  |
| DOSCALLS.224 | `DosQueryHType` | interpreter | remote | exists |  |
| DOSCALLS.226 | `DosDeleteDir` | interpreter | local | exists |  |
| DOSCALLS.228 | `DosSearchPath` | interpreter | local | H10b | search of a program along PATH (D-337, 3); it needs relative paths and enumeration |
| DOSCALLS.234 | `DosExit` | interpreter and runtime start-up | remote | exists |  |
| DOSCALLS.235 | `DosKillProcess` | interpreter | remote | H10d | end of the foreground program on Ctrl+C (D-327) |
| DOSCALLS.239 | `DosCreatePipe` | interpreter | remote | exists |  |
| DOSCALLS.255 | `DosSetCurrentDir` | interpreter | local | H10b | current directory per drive and process (D-339, 2) |
| DOSCALLS.256 | `DosSetFilePtr` | interpreter | remote | exists |  |
| DOSCALLS.257 | `DosClose` | interpreter | remote | exists |  |
| DOSCALLS.259 | `DosDelete` | interpreter | local | exists |  |
| DOSCALLS.260 | `DosDupHandle` | interpreter | remote | exists |  |
| DOSCALLS.263 | `DosFindClose` | interpreter | remote | H10b | enumeration (D-339, 1) |
| DOSCALLS.264 | `DosFindFirst` | interpreter | local | H10b | enumeration (D-339, 1) |
| DOSCALLS.265 | `DosFindNext` | interpreter | local | H10b | enumeration (D-339, 1) |
| DOSCALLS.270 | `DosCreateDir` | interpreter | local | exists |  |
| DOSCALLS.271 | `DosMove` | interpreter | local | exists |  |
| DOSCALLS.273 | `DosOpen` | interpreter | remote | H10b | relative paths, «X:name», «..» (D-339, 2) |
| DOSCALLS.274 | `DosQueryCurrentDir` | interpreter | local | H10b | current directory per drive and process (D-339, 2) |
| DOSCALLS.275 | `DosQueryCurrentDisk` | interpreter | remote | H10b | current drive per process (D-339, 2) |
| DOSCALLS.280 | `DosWaitChild` | interpreter | remote | H10d | codeResult in a guest parent after BUG-014 (D-336, 7) |
| DOSCALLS.281 | `DosRead` | interpreter | remote | H10c | line mode on the console (D-341, 1) |
| DOSCALLS.282 | `DosWrite` | interpreter | remote | exists |  |
| DOSCALLS.283 | `DosExecPgm` | interpreter | remote | H10a | EXE from any volume (Spec H10, H10a) |
| DOSCALLS.299 | `DosAllocMem` | runtime library | remote | exists |  |
| DOSCALLS.304 | `DosFreeMem` | runtime library | remote | exists |  |
| DOSCALLS.348 | `DosQuerySysInfo` | interpreter and runtime start-up | remote | exists |  |
| DOSCALLS.354 | `DosSetExceptionHandler` | interpreter | local | H10d | XCPT_SIGNAL delivered to the handler (D-327) |
| DOSCALLS.355 | `DosUnsetExceptionHandler` | interpreter | local | exists |  |
| DOSCALLS.378 | `DosSetSignalExceptionFocus` | interpreter | local | H10d | signal focus (D-327, 2) |
| DOSCALLS.418 | `DosAcknowledgeSignalException` | interpreter | remote | H10d | signal focus (D-327, 2) |
