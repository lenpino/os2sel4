/*
 * Declarations of the ArcaOS probe of Spec SG, R1 (file management calls).
 * They extend test/h10pc/h10pc.h, which stays unchanged with its objects, so
 * that no existing binary changes (D-293). Signatures, ordinals and constants:
 * docs/fuentes.md, row «Spec SG, R1: file management calls».
 */
#ifndef SG_H
#define SG_H

#include "h10pc.h"

/* bsedos.h: lines 1477-1552 (DosForceDelete, 110), 1630-1715 (DosDeleteDir,
 * 226) and 1716-1789 (the four calls of information: 279, 218, 223, 219). */
APIRET __syscall DosForceDelete(const char *pszFile);
APIRET __syscall DosDeleteDir(const char *pszDir);
APIRET __syscall DosQueryFileInfo(ULONG hf, ULONG ulInfoLevel, void *pInfo, ULONG cbInfoBuf);
APIRET __syscall DosSetFileInfo(ULONG hf, ULONG ulInfoLevel, void *pInfoBuf, ULONG cbInfoBuf);
APIRET __syscall DosQueryPathInfo(const char *pszPathName, ULONG ulInfoLevel, void *pInfoBuf, ULONG cbInfoBuf);
APIRET __syscall DosSetPathInfo(const char *pszPathName, ULONG ulInfoLevel, void *pInfoBuf, ULONG cbInfoBuf,
                                ULONG flOptions);
/* The same fragment: «write through» of DosSetPathInfo. */
#define DSPI_WRTTHRU 0x10u

/* FILESTATUS3 (cp2.inf, toc:268), 24 bytes: six 16-bit dates and times, then
 * three 32-bit fields. */
typedef struct {
    USHORT cdate, ctime, adate, atime, wdate, wtime;
    ULONG size, alloc, attr;
} FS3;

#endif
