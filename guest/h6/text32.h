/*
 * The fourteen 32-bit functions of the subset of hito 6 (Spec H6,
 * «Subconjunto»; D-261, D-267, D-268), for H6.EXE and the S0 probe
 * VIOKBD32. Signatures of os2powerpc/bsesub.h (docs/fuentes.md, «Firmas de
 * 32 bits del subconjunto»); APIENTRY is _System (__syscall in Open Watcom).
 * The structures are handled as bytes with the offsets of the rows
 * «VIOMODEINFO de 32 bits», «KBDKEYINFO de 32 bits» and «KBDINFO de 32
 * bits», so that no packing of the compiler is involved. The program links
 * against TEXT32.LIB on os2sel4 and against OS2CHAR2.LIB on ArcaOS (D-268,
 * D-270): the same source in both systems.
 *
 * ULONG, UCHAR and APIRET are defined by the includer.
 */

#ifndef TEXT32_H
#define TEXT32_H

APIRET __syscall VioGetMode(UCHAR *pvioModeInfo, ULONG hvio);
APIRET __syscall VioGetCurPos(ULONG *pusRow, ULONG *pusColumn, ULONG hvio);
APIRET __syscall VioSetCurPos(ULONG ulRow, ULONG ulColumn, ULONG hvio);
APIRET __syscall VioWrtTTY(const char *pch, ULONG cb, ULONG hvio);
APIRET __syscall VioWrtCharStr(const char *pchStr, ULONG cb, ULONG ulRow, ULONG ulColumn, ULONG hvio);
APIRET __syscall VioWrtCellStr(const UCHAR *pchCellStr, ULONG cb, ULONG ulRow, ULONG ulColumn, ULONG hvio);
APIRET __syscall VioReadCellStr(UCHAR *pchCellStr, ULONG *pcb, ULONG ulRow, ULONG ulColumn, ULONG hvio);
APIRET __syscall VioScrollUp(ULONG ulTopRow, ULONG ulLeftCol, ULONG ulBotRow, ULONG ulRightCol, ULONG cbLines,
                             const UCHAR *pCell, ULONG hvio);
APIRET __syscall VioGetAnsi(ULONG *pfAnsi, ULONG hvio);
APIRET __syscall VioSetAnsi(ULONG fAnsi, ULONG hvio);
APIRET __syscall KbdCharIn(UCHAR *CharData, ULONG Wait, ULONG hkbd);
APIRET __syscall KbdPeek(UCHAR *pkbci, ULONG hkbd);
APIRET __syscall KbdFlushBuffer(ULONG hkbd);
APIRET __syscall KbdGetStatus(UCHAR *pkbdinfo, ULONG hkbd);

/* Constants of os2powerpc/bsesub.h (same row). */
#define ANSI_ON 1u
#define ANSI_OFF 0u
#define IO_WAIT 0u
#define IO_NOWAIT 1u
#define IO_PEEK 2u

/* Sizes and offsets (rows of the structures, D-267). */
#define VIOMODEINFO_CB 36u
#define VMI_CB 0u
#define VMI_COL 4u
#define VMI_ROW 6u
#define VMI_RESVD 14u
#define VMI_BUF_ADDR 16u
#define VMI_BUF_LENGTH 20u
#define KBDKEYINFO_CB 16u
#define KKI_UNICHAR 0u
#define KKI_CHAR 2u
#define KKI_SCAN 4u
#define KKI_STATUS 5u
#define KKI_STATE 6u
#define KKI_VKEY 8u
#define KKI_TIME 12u
#define KBDINFO_CB 10u
#define KI_CB 0u
#define KI_MASK 2u
#define KI_TURNAROUND 4u

/* Return codes (docs/fuentes.md, «Errores de fila y columna de VIO» and
 * «Errores de TEXT32»). */
#define ERROR_VIO_ROW 358u
#define ERROR_VIO_COL 359u
#define ERROR_KBD_INVALID_IOWAIT 375u
#define ERROR_KBD_INVALID_LENGTH 376u
#define ERROR_VIO_INVALID_PARMS 421u
#define ERROR_VIO_INVALID_HANDLE 436u
#define ERROR_KBD_INVALID_HANDLE 439u

#endif
