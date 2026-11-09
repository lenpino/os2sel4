/* Fake transport for the host tests (Spec S2, R7; D-52). */

#include <stdlib.h>
#include <string.h>

#include "falso_transporte.h"
#include "prueba.h"

struct ft_registro ft_registros[FT_MAX_REGISTROS];
int ft_n;
int ft_n_call;
uint32_t ft_max_bytes = FT_SEG_BYTES;
void (*ft_responder)(enum gen_server, const struct gen_msg *, struct gen_msg *);
void (*ft_al_enviar)(enum gen_server, const struct gen_msg *);

static uint8_t buf_seg[GEN_MSG_SEGS][FT_SEG_BYTES];

gen_token_t ft_ficha_siguiente;
struct gen_caller ft_guardado;
int ft_n_diferidas;
gen_token_t ft_ficha_respondida;
struct gen_msg ft_respuesta_diferida;
int ft_n_respuestas_diferidas;
static int diferida;   /* the handler in progress deferred */

gen_token_t gen_defer_save(const struct gen_caller *caller)
{
    if (ft_ficha_siguiente == 0)
        return 0;
    ft_guardado = *caller;
    ft_n_diferidas++;
    diferida = 1;
    return ft_ficha_siguiente;
}

int gen_defer_taken(void)
{
    int r = diferida;

    diferida = 0;
    return r;
}

void gen_defer_reply(gen_token_t token, const struct gen_msg *rep)
{
    ft_ficha_respondida = token;
    ft_respuesta_diferida = *rep;
    ft_n_respuestas_diferidas++;
}

void ft_reiniciar(void)
{
    int i, j;

    for (i = 0; i < ft_n && i < FT_MAX_REGISTROS; i++)
        for (j = 0; j < GEN_MSG_SEGS; j++)
            free(ft_registros[i].datos[j]);
    memset(ft_registros, 0, sizeof ft_registros);
    memset(buf_seg, 0, sizeof buf_seg);
    ft_n = ft_n_call = 0;
    ft_max_bytes = FT_SEG_BYTES;
    ft_responder = NULL;
    ft_al_enviar = NULL;
    ft_ficha_siguiente = 0;
    memset(&ft_guardado, 0, sizeof ft_guardado);
    ft_n_diferidas = ft_n_respuestas_diferidas = 0;
    ft_ficha_respondida = 0;
    memset(&ft_respuesta_diferida, 0, sizeof ft_respuesta_diferida);
    diferida = 0;
}

static void registrar(int envio, enum gen_server servidor, const struct gen_msg *m)
{
    struct ft_registro *r;
    unsigned j;

    if (ft_n >= FT_MAX_REGISTROS) {
        ft_n++;
        return;
    }
    r = &ft_registros[ft_n++];
    r->envio = envio;
    r->servidor = servidor;
    r->msg = *m;
    for (j = 0; j < GEN_MSG_SEGS; j++) {
        uint32_t n = j < m->nsegs ? m->seg_len[j] : 0;

        r->datos[j] = ASIGNADO(calloc(1, n ? n : 1));
        if (n && m->seg[j])
            memcpy(r->datos[j], m->seg[j], n);
    }
}

void gen_call(enum gen_server server, const struct gen_msg *req, struct gen_msg *rep)
{
    unsigned j;

    registrar(0, server, req);
    ft_n_call++;
    memset(rep, 0, sizeof *rep);
    rep->label = req->label;
    rep->nsegs = req->nsegs;
    for (j = 0; j < GEN_MSG_SEGS; j++)
        rep->seg[j] = buf_seg[j];
    if (ft_responder)
        ft_responder(server, req, rep);
}

void gen_send(enum gen_server server, const struct gen_msg *msg)
{
    registrar(1, server, msg);
    if (ft_al_enviar)
        ft_al_enviar(server, msg);
}

uint32_t gen_max_bytes(void)
{
    return ft_max_bytes;
}

/* Weak: the tests of the transfer window define their own (Spec S11). */
uint8_t * __attribute__((weak)) gen_client_window(void)
{
    return NULL;
}

uint8_t *gen_seg_buf(unsigned i)
{
    return i < GEN_MSG_SEGS ? buf_seg[i] : NULL;
}
