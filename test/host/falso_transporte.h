/*
 * Transporte falso para las pruebas en el host (Spec S2, R7; D-52). Registra
 * cada mensaje y deja que la prueba arme la respuesta.
 */

#ifndef FALSO_TRANSPORTE_H
#define FALSO_TRANSPORTE_H

#include "gen_transport.h"

#define FT_MAX_REGISTROS 16
#define FT_SEG_BYTES 65536

/* Copia de un mensaje recibido por el transporte. */
struct ft_registro {
    int envio;                   /* 1 si llegó por gen_send */
    enum gen_server servidor;
    struct gen_msg msg;
    unsigned char *datos[GEN_MSG_SEGS];   /* copia de los segmentos */
};

extern struct ft_registro ft_registros[FT_MAX_REGISTROS];
extern int ft_n;                 /* mensajes registrados (call y send) */
extern int ft_n_call;            /* de ellos, por gen_call */
extern uint32_t ft_max_bytes;    /* valor de gen_max_bytes() */

/*
 * Arma la respuesta de gen_call. rep llega en cero, con los segmentos de la
 * petición y nsegs copiado. Si es NULL, la respuesta queda en cero.
 */
extern void (*ft_responder)(enum gen_server servidor, const struct gen_msg *req, struct gen_msg *rep);

/* Se llama en gen_send, si no es NULL. */
extern void (*ft_al_enviar)(enum gen_server servidor, const struct gen_msg *msg);

void ft_reiniciar(void);

#endif /* FALSO_TRANSPORTE_H */
