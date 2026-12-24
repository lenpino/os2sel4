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
 *
 * Break key (Spec H10, H10d, section 2, rule 1; D-348). With a subscribed
 * server (text.break_subscribe), Ctrl+C does not enter the queue: the byte
 * 0x03 of a terminal and the key event with character 0x03 (Ctrl and C of
 * PS/2) are counted for the subscriber, which the router notifies through
 * the function of struct consola_break, at once, before the keys still in
 * the queue are read. With os2 subscribed, Ctrl+C is a signal (D-348).
 * Without a subscriber, console delivers the key 0x03: the key event 0x03
 * enters the queue and the terminal translator drops the byte 0x03. The
 * event is neutral: it knows no signal.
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
    struct consola_break *brk;   /* 0: the image has no break key (Spec H10, H10d) */
};

/* Break key: the subscribed server (id + 1; 0 = none) and the keys counted
 * for it since its last take. notify is called with the server id for every
 * break key counted. */
struct consola_break {
    uint32_t subscriber;
    uint32_t count;
    void (*notify)(void *ctx, uint32_t server);
    void *ctx;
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

/* --- Break key (Spec H10, H10d) ------------------------------------------------------ */

/* Gives the router its break state, empty, with the function that notifies
 * the subscriber. */
void consola_break_init(struct consola *c, struct consola_break *b, void (*notify)(void *ctx, uint32_t server),
                        void *ctx);

/* text.break_subscribe: on = 1 subscribes server (replacing another one,
 * whose count is dropped); on = 0 ends the subscription of server, if it is
 * the subscriber. */
void consola_break_subscribe(struct consola *c, uint32_t server, int on);

/* text.break_take: 0 and the keys counted since the last take in *count,
 * which starts again from 0, and the active session in *session; -1 if
 * server is not the subscriber. */
int consola_break_take(struct consola *c, uint32_t server, uint32_t *count, uint32_t *session);
