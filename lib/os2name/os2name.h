/*
 * File names and open modes of DosOpen in the OS/2 facade (Spec S12, R4;
 * Spec H7, R1; D-116, D-254, 4; D-281, D-282, D-288). The facade reads
 * pszFileName from the guest and gives files a path «/<volume>/<name>»: the
 * drive C: (and a name without drive: the current directory is C:\) is the
 * volume ram, the drive D: the volume bootfs (D-288); since Spec H9, H9b R3,
 * the drive E: is the volume disk in every image (D-332, 7): without a
 * mounted disk, files answers NO_VOLUME, which the map translates to 15, the
 * APIRET of ArcaOS for a letter without a volume (H9b R1, case 6). Any other
 * letter is UNIDAD. The name keeps the case as the program wrote it: the volume applies
 * its own name rules (D-282). There are no subdirectories. Bytes outside
 * ASCII are copied unchanged, which is provisional until the code page is
 * decided (Spec S12, «Modelo»).
 *
 * The functions return a neutral reason; the APIRET of each reason belongs to
 * the map (D-129, convert_errors of DosOpen), from the variant FACHADA of
 * ARCHIVOS. ArcaOS limits the full path to CCHMAXPATH - 1 characters; here the
 * path is a drive and one component, so the limit of the component
 * (CCHMAXPATHCOMP - 1, inferred, not observed) is the stricter one.
 *
 * os2name_modo translates fsOpenMode to the neutral open mode of objref.open
 * (D-281). Neutral code with no external symbols.
 */

#pragma once

#include <stdint.h>

/* bsedos.h of the Toolkit 4.5, lines 626 to 636 (docs/fuentes.md, row
 * «CCHMAXPATH y CCHMAXPATHCOMP»): both count the terminating NUL. */
#define OS2NAME_CCHMAXPATH 260u
#define OS2NAME_CCHMAXPATHCOMP 256u

/* Volumes of the drives (D-288): the prefix of the path that files receives. */
#define OS2NAME_VOLUMEN_C "/ram/"
#define OS2NAME_VOLUMEN_D "/bootfs/"
#define OS2NAME_VOLUMEN_E "/disk/"    /* Spec H9, H9b R3 (D-332, 7) */

/* Longest path: the longest prefix and a component of CCHMAXPATHCOMP - 1. */
#define OS2NAME_CANON_MAX (sizeof OS2NAME_VOLUMEN_D - 1u + OS2NAME_CCHMAXPATHCOMP - 1u)

/* Guest pages of 4 KB (LX, D-143): the name is read without crossing one. */
#define OS2NAME_PAGINA 4096u

enum os2name_motivo {
    OS2NAME_OK = 0,
    OS2NAME_VACIO,      /* no name: "", «C:», «\» or «C:\» */
    OS2NAME_UNIDAD,     /* a drive other than C:, D: and E: */
    OS2NAME_RUTA,       /* a subdirectory */
    OS2NAME_COMODIN,    /* «*» or «?» */
    OS2NAME_CARACTER,   /* a control character, «"», «<», «>», «|» or «:» */
    OS2NAME_LARGO,      /* component over CCHMAXPATHCOMP - 1, or no NUL within CCHMAXPATH */
    OS2NAME_DIRECTORIO, /* «.» or «..»: a directory, not a file */
    OS2NAME_FALLA,      /* the guest string cannot be read (os2name_leer only) */
};

/*
 * Path of the n bytes of in (without the NUL) in out, which holds
 * OS2NAME_CANON_MAX bytes, and its length in *largo. On a reason other than
 * OS2NAME_OK, out and *largo are not defined.
 */
enum os2name_motivo os2name_canonico(const char *in, uint32_t n, char *out, uint32_t *largo);

/*
 * Reads the string at addr with leer (gen_guest_read in the monitor: 0 if the
 * n bytes were copied), page by page so that a short string at the end of a
 * page does not fault, up to the NUL or CCHMAXPATH bytes, and gives its
 * canonical name. OS2NAME_FALLA if a page of the string cannot be read.
 */
enum os2name_motivo os2name_leer(int (*leer)(uint32_t addr, void *buf, uint32_t n), uint32_t addr, char *out,
                                 uint32_t *largo);

/*
 * Spec H10, H10b (D-344, 1): reads the string at addr as os2name_leer, and
 * gives its bytes as they are, without the NUL, in out (OS2NAME_CCHMAXPATH
 * bytes) and *largo: the name that os2 resolves. OS2NAME_OK, OS2NAME_LARGO
 * without a NUL within CCHMAXPATH bytes, or OS2NAME_FALLA.
 */
enum os2name_motivo os2name_read_raw(int (*leer)(uint32_t addr, void *buf, uint32_t n), uint32_t addr, char *out,
                                     uint32_t *largo);

/*
 * fsOpenMode, already checked by the bits table of the map, to the neutral
 * mode of objref.open (idl/core/objref.toml, D-281): access 0, 1 and 2 ->
 * read, write, both; sharing 1 to 4 -> deny both, deny write, deny read,
 * none, always with deny remove (Spec SG, 4.3; observed in ArcaOS: a file in
 * use is not deleted, 32); bit 15 (OPEN_FLAGS_DASD) -> device. Any other access or sharing gives
 * a mode without access, which files rejects (INVALID_ARGUMENT, 12). The
 * other bits (inheritance, cache, fail-on-error, write-through and the
 * locality) have no effect in files and are dropped.
 */
uint32_t os2name_modo(uint32_t fs_open_mode);

/*
 * ulAttribute of DosOpen to refuse_attrs of objref.open (Spec SG, 4.8; D-352,
 * 12): FILE_HIDDEN and FILE_SYSTEM, each one unless the call gives it. Observed
 * in ArcaOS with one attribute at a time; a file with both needs both [INF].
 * Any other bit is ignored, as before.
 */
uint32_t os2name_replace_refusal(uint32_t attribute);

/* Lowest free index for objects.dup (idl/core/objects.toml). */
#define OS2NAME_DUP_NUEVO 0xFFFFFFFFu

/*
 * Target of DosDupHandle read from *pHfile (Spec H7, R3; D-287, 4) to the
 * target of objects.dup: 0xFFFFFFFF (cp1.inf, toc:372) and 0xFFFF (observed in
 * ArcaOS) ask for a new handle, OS2NAME_DUP_NUEVO; any other value goes as it
 * is, and objects rejects the ones out of the table. ArcaOS keeps only the low
 * 16 bits of the target; this conversion does not (provisional deviation,
 * decision of 29 November 2026).
 */
uint32_t os2name_destino_dup(uint32_t destino);

/*
 * cb of DosCreatePipe to the capacity in bytes of objects.create_pair (Spec
 * H7, R4; D-295, 5): its low 16 bits, GEN_DOSCALLS_PIPE_DEFAULT_SIZE (512,
 * observed with cb 0 and 65536) if they are 0, and at most
 * GEN_DOSCALLS_PIPE_MAX_SIZE (65512, observed with cb 65512, 65513, 65534 and
 * 65535; decision of 30 November 2026).
 */
uint32_t os2name_tam_pipe(uint32_t cb);
