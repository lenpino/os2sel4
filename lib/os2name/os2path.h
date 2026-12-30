/*
 * Drives, current directories and the resolution of OS/2 paths in the
 * facade (Spec H10, H10b; D-344, 1 and 2; D-288 and its precision of 18
 * December 2026). Neutral code with no external symbols and no state of its
 * own: the personality keeps one struct os2path_cwd per process and calls
 * these functions from its single loop, so the threads of a process see a
 * whole state, never half of a change (D-344, 1).
 *
 * The letters of an image name volumes of files through a map (struct
 * os2path_map), declared per image in servers.toml with D-288 as the default.
 * Two letters may name the same volume: they reach the same files, with the
 * same identities, because files sees only the volume (D-344, precision 7).
 *
 * A name is resolved without I/O to a full OS/2 path «X:\c1\...\cn», in
 * which every «.» and «..» is gone and every separator is «\», each
 * component as the program wrote it (observed in H10 R1, DIR.TXT: the
 * current directory keeps the case of the call), then converted to the
 * neutral path of files, «/<volume>/c1/.../cn» (os2path_to_neutral). Rules,
 * observed in H10 R1 (docs/fuentes.md, row «H10b: the resolver of os2»):
 * «\» and «/» separate; a name without «X:» is on the current drive; a name
 * without a leading separator is relative to the current directory of its
 * drive; «..» above the root, and a separator at the end, are RUTA (3).
 */

#pragma once

#include <stdint.h>

#include "os2name.h"

#define OS2PATH_DRIVES 26u          /* A: to Z: (DosSetDefaultDisk: 1 = A to 26 = Z, cp1.inf toc:1563) */
#define OS2PATH_MAPPED_MAX 8u       /* letters with a volume in one image (stubgen checks it) */
#define OS2PATH_VOLUME_MAX 6u       /* bytes of a volume name, so that every path fits files (264 bytes) */
/* A directory without «X:\» and without the NUL: a full path has at most CCHMAXPATH - 1 characters. */
#define OS2PATH_DIR_MAX (OS2NAME_CCHMAXPATH - 4u)
/* A full path «X:\...» with its NUL. */
#define OS2PATH_FULL_MAX OS2NAME_CCHMAXPATH
/* A neutral path: «/», a volume, «/» and the directory and name. */
#define OS2PATH_NEUTRAL_MAX (2u + OS2PATH_VOLUME_MAX + OS2PATH_DIR_MAX)

/* The volume of each letter: volume[0] is A:, 0 for a letter without a volume. */
struct os2path_map {
    const char *const *volume;
};

/*
 * The drives of one process (D-344, 1): the current drive and the directory
 * of each mapped letter. slot[d] is the row of dir of the letter d, or
 * OS2PATH_NO_SLOT for a letter without a volume, whose directory is the root.
 */
#define OS2PATH_NO_SLOT 0xFFu
struct os2path_cwd {
    uint32_t drive;                               /* 0 = A: ... 25 = Z: */
    uint8_t slot[OS2PATH_DRIVES];
    uint32_t len[OS2PATH_MAPPED_MAX];             /* bytes of dir; 0 is the root */
    char dir[OS2PATH_MAPPED_MAX][OS2PATH_DIR_MAX];
};

/*
 * How a name is used: a file (DosOpen, DosExecPgm), a directory
 * (DosSetCurrentDir), a pattern (DosFindFirst), or an object of either kind
 * (DosDelete, DosQueryPathInfo; Spec SG, R2).
 */
enum os2path_use {
    OS2PATH_FILE = 0,
    OS2PATH_DIRECTORY,
    OS2PATH_PATTERN,
    OS2PATH_OBJECT,
};

/* 1 if the name in (n bytes) is that of a device: CON, the only one with an observation (D-341, 2; Spec SG, 5). */
int os2path_is_device(const char *in, uint32_t n);

/*
 * A process without a parent (D-339, 4; D-344, 2): the current drive is C:
 * and every directory the root. 0, or 1 if the map has no C: or more than
 * OS2PATH_MAPPED_MAX letters, which stubgen refuses.
 */
int os2path_cwd_init(struct os2path_cwd *cwd, const struct os2path_map *map);

/*
 * The name in (n bytes, without the NUL) of a process whose drives are cwd,
 * as a full OS/2 path in out (OS2PATH_FULL_MAX bytes, without a NUL) of
 * *out_len bytes. OS2NAME_OK, or the reason (the map translates it):
 * VACIO, no name for a file («», «X:», «\», «X:\»); UNIDAD, a letter without
 * a volume; RUTA, «..» above the root, a separator at the end or two together,
 * a wildcard of a pattern before its last component or in a directory, and
 * for a directory the empty name; COMODIN, a wildcard in the name of a file or an
 * object, whose empty name is VACIO and which may name the root; CARACTER, a byte that no name may have
 * («"», «<», «>», «|», «:» after the drive, or a control character); LARGO, a
 * component over CCHMAXPATHCOMP - 1, a name or a full path over CCHMAXPATH -
 * 1; DIRECTORIO, a file name whose last component is «.» or «..».
 */
enum os2name_motivo os2path_resolve(const struct os2path_map *map, const struct os2path_cwd *cwd, const char *in,
                                    uint32_t n, enum os2path_use use, char *out, uint32_t *out_len);

/*
 * The full path «X:\...» of len bytes as the neutral path of files in out
 * (OS2PATH_NEUTRAL_MAX bytes): «/<volume>» for the root, «/<volume>/c1/...»
 * otherwise. The length, or 0 if full is not a full path of a mapped letter.
 */
uint32_t os2path_to_neutral(const struct os2path_map *map, const char *full, uint32_t len, char *out);

/*
 * 1 if the neutral path a (alen bytes) names the directory top (tlen bytes) or
 * something below it (Spec SG, R4): component by component, ignoring ASCII case
 * and one dot at the end of a component, as FAT does. os2 only compares paths of
 * a volume that files has just refused to change.
 */
int os2path_below(const char *a, uint32_t alen, const char *top, uint32_t tlen);

/* 1 if the last component of the name in (n bytes) is «.» or «..». */
int os2path_ends_in_dots(const char *in, uint32_t n);

/* The current directory of the drive of full becomes full (os2path_resolve gave it, and files said it is a directory). */
void os2path_set_dir(struct os2path_cwd *cwd, const char *full, uint32_t len);

/*
 * DosQueryCurrentDir (cp1.inf, toc:1112): the directory of disk (0 = the
 * current drive, 1 = A: to 26 = Z:) without the letter and without the
 * leading «\», in *dir and *len. 0, or 15 for a number over 26 (observed in
 * H10 R1: 27 gives 15). A letter without a volume has the root, "" (observed
 * in H10 R1: Z: gives "" and 0).
 */
uint32_t os2path_query_dir(const struct os2path_cwd *cwd, uint32_t disk, const char **dir, uint32_t *len);

/* DosSetDefaultDisk (cp1.inf, toc:1563): 0, or 15 for 0, a number over 26 or a letter without a volume. */
uint32_t os2path_set_disk(struct os2path_cwd *cwd, const struct os2path_map *map, uint32_t disk);

/* DosQueryCurrentDisk: the current drive, 1 = A: to 26 = Z:. */
uint32_t os2path_query_disk(const struct os2path_cwd *cwd);
