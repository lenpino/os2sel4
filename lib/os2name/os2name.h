/*
 * File names of DosOpen in the OS/2 facade (Spec S12, R4; D-116, D-254, 4).
 * The facade reads pszFileName from the guest and gives files the canonical
 * name: «\NAME», ASCII upper case, without drive, relative to the root of
 * files. The only drive is C: and the current directory is C:\, so «NAME»,
 * «\NAME», «C:NAME» and «C:\NAME» are the same file. There are no
 * subdirectories in S12. Bytes outside ASCII are copied unchanged, which is
 * provisional until the code page is decided (Spec S12, «Modelo»).
 *
 * The functions return a neutral reason; the APIRET of each reason belongs to
 * the map (D-129, convert_errors of DosOpen), from the variant FACHADA of
 * ARCHIVOS. ArcaOS limits the full path to CCHMAXPATH - 1 characters; here the
 * path is C:\ and one component, so the limit of the component
 * (CCHMAXPATHCOMP - 1, inferred, not observed) is the stricter one. Neutral
 * code with no external symbols.
 */

#pragma once

#include <stdint.h>

/* bsedos.h of the Toolkit 4.5, lines 626 to 636 (docs/fuentes.md, row
 * «CCHMAXPATH y CCHMAXPATHCOMP»): both count the terminating NUL. */
#define OS2NAME_CCHMAXPATH 260u
#define OS2NAME_CCHMAXPATHCOMP 256u

/* Longest canonical name: «\» and a component of CCHMAXPATHCOMP - 1. */
#define OS2NAME_CANON_MAX OS2NAME_CCHMAXPATHCOMP

/* Guest pages of 4 KB (LX, D-143): the name is read without crossing one. */
#define OS2NAME_PAGINA 4096u

enum os2name_motivo {
    OS2NAME_OK = 0,
    OS2NAME_VACIO,      /* no name: "", «C:», «\» or «C:\» */
    OS2NAME_UNIDAD,     /* a drive other than C: */
    OS2NAME_RUTA,       /* a subdirectory */
    OS2NAME_COMODIN,    /* «*» or «?» */
    OS2NAME_CARACTER,   /* a control character, «"», «<», «>», «|» or «:» */
    OS2NAME_LARGO,      /* component over CCHMAXPATHCOMP - 1, or no NUL within CCHMAXPATH */
    OS2NAME_DIRECTORIO, /* «.» or «..»: a directory, not a file */
    OS2NAME_FALLA,      /* the guest string cannot be read (os2name_leer only) */
};

/*
 * Canonical name of the n bytes of in (without the NUL) in out, which holds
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
