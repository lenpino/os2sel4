/*
 * Contracts and minimal router of the console (Spec H8, R2; D-306, D-307).
 *
 * The console server keeps its text sessions in lib/textses and talks to
 * its device backends only through two neutral contracts:
 *
 *  - Output: a backend draws the session it is given (its cells, attributes
 *    and cursor) and can also send bytes that are not part of the session
 *    (the stream mode of io.write and the diagnostic path of console.write).
 *  - Input: a backend gives the router either the bytes of a terminal, which
 *    the translator of lib/textses decodes (the serial backend), or neutral
 *    key events already decoded (the PS/2 backend, R4).
 *
 * The router (D-306) holds the sessions and the active one: the outputs draw
 * the active session and the inputs enqueue in it. With one session it
 * decides nothing; it exists so that the path does not change when there are
 * several. There is no session switch.
 *
 * Neutral C: no seL4, no OS/2 header, no device. The backends and their
 * registers live in the server and in arch/ (D-181).
 */

#pragma once

#include <stdint.h>

#include "textses.h"

/* Result of an output operation. */
struct consola_res {
    uint32_t enviados;   /* bytes the backend sent to its device */
    int falla;           /* the backend failed (it logs why itself) */
};

/*
 * Output contract. Every function gets the context of the backend.
 *
 * directo: bytes that go to the device as they are, outside the session.
 *   The session is passed so that a backend that draws the same screen can
 *   note that its device no longer shows the session (textses_desalinear).
 * dibujar: the pending changes of the session, in a single burst.
 *
 * At most one backend may draw with textses_dibujar, which consumes the
 * changed regions of the session; any other keeps its own shadow (D-308).
 * donde names the operation in the log lines of the backend.
 */
struct consola_salida {
    void *ctx;
    struct consola_res (*directo)(void *ctx, struct textses *s, const uint8_t *p, uint32_t n, const char *donde);
    struct consola_res (*dibujar)(void *ctx, struct textses *s, const char *donde);
};

struct consola {
    struct textses *sesiones;
    uint32_t n_sesiones;
    uint32_t activa;
    const struct consola_salida *const *salidas;
    uint32_t n_salidas;
};

/* n_sesiones and n_salidas must be at least 1; the active session is the
 * first one. */
void consola_init(struct consola *c, struct textses *sesiones, uint32_t n_sesiones,
                  const struct consola_salida *const *salidas, uint32_t n_salidas);

/* The session the outputs draw and the inputs feed. */
struct textses *consola_activa(const struct consola *c);

/* --- Output: every backend of the image, in order ------------------------------------ */

/* enviados is the smallest count of the backends and falla is set if one
 * failed; every backend is called even after a failure. */
struct consola_res consola_directo(const struct consola *c, const uint8_t *p, uint32_t n, const char *donde);
struct consola_res consola_dibujar(const struct consola *c, const char *donde);

/* --- Input: into the queue of the active session (D-309, 3) -------------------------- */

/* Bytes of a terminal at time ms, decoded by the translator of lib/textses. */
void consola_entrada_terminal(const struct consola *c, const uint8_t *p, uint32_t n, uint64_t ms);
/* A neutral key event (D-309, 4). */
void consola_entrada_tecla(const struct consola *c, const struct textses_tecla *t);
