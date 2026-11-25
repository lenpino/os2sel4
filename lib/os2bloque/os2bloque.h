/*
 * Block of DosExecPgm (Spec H7, R2; D-290, D-291; Spec H7, «Bloque de
 * DosExecPgm»). The monitor builds it from the memory of the parent with
 * os2bloque_armar (conversion monitor.exec_block) and sends it whole in the
 * window of the call; the personality copies it and checks it with
 * os2bloque_leer before using it. The block is self-contained: the
 * personality never reads the pointers of the parent again.
 *
 * Layout: a header word (little-endian) whose bit 0 is «pEnv given», then
 * pName (up to its NUL), pArg (a list), with the flag the environment of the
 * child (a list), and last the environment of the parent (a list). A list is
 * the bytes up to and including the first two consecutive zero bytes: at
 * least 2 bytes, and the empty list is «\0\0». pArg = 0 is packed as the
 * empty list. No versions or lengths.
 *
 * Neutral code with no external symbols.
 */

#pragma once

#include <stdint.h>

#define OS2BLOQUE_CABECERA 4u
#define OS2BLOQUE_ENV_DADO 0x1u     /* bit 0 of the header: pEnv given */

/* Guest pages of 4 KB (LX, D-143): a read never crosses one. */
#define OS2BLOQUE_PAGINA 4096u

/* Reasons of os2bloque_armar, in the order of the conversion monitor.exec_block. */
enum os2bloque_motivo {
    OS2BLOQUE_OK = 0,
    OS2BLOQUE_LARGO,    /* the block does not fit in cap (16 KB in the monitor, D-290, 5) */
    OS2BLOQUE_FALLA,    /* a page cannot be read, or an address wraps, before a terminator */
};

/*
 * Builds the block in buf (capacity cap) and leaves its length in *len.
 * leer is gen_guest_read in the monitor (0 if the n bytes were copied); it is
 * called page by page and never for more than what is left of cap, so a
 * string at the end of the last readable page does not fault and no read goes
 * past the maximum. nombre is pName, arg is pArg (0: the empty list), env is
 * pEnv (0: no flag and no environment of the child) and env_padre is the
 * address of the environment of the calling process (thread_start, D-291, 1;
 * 0 gives the empty list). On a reason other than OS2BLOQUE_OK, buf and *len
 * are not defined.
 */
enum os2bloque_motivo os2bloque_armar(int (*leer)(uint32_t addr, void *buf, uint32_t n), uint32_t nombre,
                                      uint32_t arg, uint32_t env, uint32_t env_padre, uint8_t *buf, uint32_t cap,
                                      uint32_t *len);

/* The parts of a block, pointers into the bytes that os2bloque_leer checked. */
struct os2bloque {
    uint32_t env_dado;          /* 1 if pEnv was given */
    const uint8_t *nombre;      /* pName without its NUL */
    uint32_t nombre_len;
    const uint8_t *arg;         /* the list pArg, with its two final zeros */
    uint32_t arg_len;
    const uint8_t *env;         /* the environment of the child: pEnv or, without the flag, the parent's */
    uint32_t env_len;
    const uint8_t *env_padre;   /* the environment of the parent (PATH, D-291, 2) */
    uint32_t env_padre_len;
};

/*
 * Checks the n bytes of b against the grammar of the block and fills *out:
 * the header has only bit 0, every part has its terminator and the parts
 * take exactly the n bytes. Returns 0, or -1 if the block is not valid (an
 * internal error for the personality, D-92).
 */
int os2bloque_leer(const uint8_t *b, uint32_t n, struct os2bloque *out);

/*
 * Looks for the string «<nombre>=» at the start of a string of the list env
 * (env_len bytes, as os2bloque_leer leaves it), comparing the name byte by
 * byte. Returns 1 and the value (without its NUL) in *valor and *valor_len,
 * or 0 if there is none.
 */
int os2bloque_variable(const uint8_t *env, uint32_t env_len, const char *nombre, const uint8_t **valor,
                       uint32_t *valor_len);
