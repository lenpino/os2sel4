/*
 * Fake transport for the host tests (Spec S2, R7; D-52). It records every
 * message and lets the test build the reply.
 */

#ifndef FALSO_TRANSPORTE_H
#define FALSO_TRANSPORTE_H

#include "gen_transport.h"

#define FT_MAX_REGISTROS 16
#define FT_SEG_BYTES 65536

/* Copy of a message received by the transport. */
struct ft_registro {
    int envio;                   /* 1 if it came through gen_send */
    enum gen_server servidor;
    struct gen_msg msg;
    unsigned char *datos[GEN_MSG_SEGS];   /* copy of the segments */
};

extern struct ft_registro ft_registros[FT_MAX_REGISTROS];
extern int ft_n;                 /* recorded messages (call and send) */
extern int ft_n_call;            /* of them, through gen_call */
extern uint32_t ft_max_bytes;    /* value of gen_max_bytes() */

/*
 * Builds the reply of gen_call. rep arrives zeroed, with the segments of the
 * request and nsegs copied. If NULL, the reply stays zeroed.
 */
extern void (*ft_responder)(enum gen_server servidor, const struct gen_msg *req, struct gen_msg *rep);

/* Called in gen_send, if not NULL. */
extern void (*ft_al_enviar)(enum gen_server servidor, const struct gen_msg *msg);

void ft_reiniciar(void);

/*
 * Fake bank of deferred replies (Spec S9, R1; D-200). gen_defer_save returns
 * ft_ficha_siguiente (0: bank full) and records the caller; gen_defer_reply
 * keeps the token and a copy of the reply.
 */
extern gen_token_t ft_ficha_siguiente;
extern struct gen_caller ft_guardado;
extern int ft_n_diferidas;           /* tokens handed out */
extern gen_token_t ft_ficha_respondida;
extern struct gen_msg ft_respuesta_diferida;
extern int ft_n_respuestas_diferidas;

#endif /* FALSO_TRANSPORTE_H */
