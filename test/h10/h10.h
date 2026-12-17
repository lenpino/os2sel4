/*
 * Common declarations of the H10 R1 probes (Spec H10, R1). They extend
 * test/s0/lib/s0.h, which stays unchanged so that no other probe binary
 * changes (D-293). Signatures, ordinals and constants: docs/fuentes.md, row
 * «H10 R1: directories, enumeration and program search» (bsedos.h of the
 * Toolkit 4.5, cp1.inf and the IMPDEF records of os2386.lib), unless another
 * row is cited.
 */
#ifndef H10_H
#define H10_H

#include "s0.h"

/* bsedos.h, lines 21-36 and 81-96 of the extract of the row. */
#define FILE_READONLY 0x01u
#define FILE_HIDDEN 0x02u
#define FILE_SYSTEM 0x04u
#define FILE_DIRECTORY 0x10u
#define FILE_ARCHIVED 0x20u
#define MUST_HAVE_DIRECTORY 0x1010u
#define HDIR_SYSTEM 1u
#define HDIR_CREATE 0xFFFFFFFFu
#define FIL_STANDARD 1u
#define SEARCH_CUR_DIRECTORY 0x01u
#define SEARCH_ENVIRONMENT 0x02u
#define OPEN_ACTION_FAIL_IF_NEW 0x00u
#define OPEN_ACTION_FAIL_IF_EXISTS 0x00u
#define OPEN_FLAGS_FAIL_ON_ERROR 0x2000u
#define SIG_UNSETFOCUS 0u
#define SIG_SETFOCUS 1u
/* Row «Excepciones y señales (Spec H7b, R0)» and «Procesos, handles, pipes y
 * excepciones»: bsexcpt.h. */
#define XCPT_SIGNAL 0xC0010003u
#define XCPT_SIGNAL_INTR 1u
#define XCPT_SIGNAL_KILLPROC 3u
#define XCPT_SIGNAL_BREAK 4u
#define DKP_PROCESSTREE 0u
/* Row «DosSleep» and the rows of the timer (Spec ST): DosQuerySysInfo. */
#define QSV_MS_COUNT 14u
/* Row «H9c R3: DosQueryFSInfo» (H9CHOL.EXE). */
#define FSIL_ALLOC 1u

/* FILEFINDBUF3 (bsedos.h): offsets in bytes. */
#define FF_NEXT 0u
#define FF_SIZE 16u
#define FF_ALLOC 20u
#define FF_ATTR 24u
#define FF_CCH 28u
#define FF_NAME 29u

#define NADA 0xEEEEEEEEu

APIRET __syscall DosSetDefaultDisk(ULONG disknum);
APIRET __syscall DosSetCurrentDir(const char *pszDir);
APIRET __syscall DosCreateDir(const char *pszDirName, void *peaop2);
APIRET __syscall DosSearchPath(ULONG flag, const char *pszPathOrName, const char *pszFilename, char *pBuf,
                               ULONG cbBuf);
APIRET __syscall DosFindFirst(const char *pszFileSpec, ULONG *phdir, ULONG flAttribute, void *pfindbuf,
                              ULONG cbBuf, ULONG *pcFileNames, ULONG ulInfoLevel);
APIRET __syscall DosFindNext(ULONG hDir, void *pfindbuf, ULONG cbfindbuf, ULONG *pcFilenames);
APIRET __syscall DosFindClose(ULONG hDir);
APIRET __syscall DosFreeModule(ULONG hmod);
APIRET __syscall DosQueryProcAddr(ULONG hmod, ULONG ordinal, const char *pszName, void **ppfn);
APIRET __syscall DosQueryFSInfo(ULONG disknum, ULONG infolevel, void *pBuf, ULONG cbBuf);
APIRET __syscall DosSetSignalExceptionFocus(ULONG flag, ULONG *pulTimes);
APIRET __syscall DosAcknowledgeSignalException(ULONG ulSignalNum);

/* --- Helpers (h10.c) ------------------------------------------------------- */

/* Copies the next word of *p (up to a space) into out, at most max-1 bytes,
 * and advances *p past it and the spaces after it. */
void __syscall h10_word(const char **p, char *out, ULONG max);
/* Unsigned decimal of s, 0 if none. */
ULONG __syscall h10_num(const char *s);
/* Writes a text line on handle 2 (instructions on the screen). */
void __syscall h10_screen(const char *s);
/* Creates (or replaces) the file name with the n bytes of p. Returns the
 * APIRET of the first call that failed, or 0. */
APIRET __syscall h10_write_file(const char *name, const void *p, ULONG n);
/* Copies the file from into to (replacing it). Returns 0 or an APIRET. */
APIRET __syscall h10_copy(const char *from, const char *to);
/* «<case> <field>=» the current directory of drive d (DosQueryCurrentDir),
 * and «<field>_rc=» its APIRET. */
void __syscall h10_dir(const char *caso, const char *campo, ULONG d);
/* «<case> disk=» the current drive and «dir_c=», «dir_e=». */
void __syscall h10_dirs(const char *caso);
/* Free units of drive d and bytes per unit (DosQueryFSInfo level 1);
 * returns the APIRET. */
APIRET __syscall h10_free(ULONG d, ULONG *free_units, ULONG *unit_bytes);
/* Milliseconds since boot (DosQuerySysInfo QSV_MS_COUNT). */
ULONG __syscall h10_ms(void);
/* Concatenation of a and b into a static buffer (one of four in turn). */
const char * __syscall h10_cat(const char *a, const char *b);

#endif
