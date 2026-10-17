/*
 * Bucle genérico de un servidor (Spec S3, "Transporte básico y bucle de
 * servidor"; D-13, D-25, D-55). Recibe en su endpoint (ranura 4), decodifica
 * el badge en gen_caller y despacha por servicio al demultiplexor generado.
 */

#pragma once

#include "gen_transport.h"

typedef int (*srv_demux_fn)(const struct gen_caller *caller, const struct gen_msg *req, struct gen_msg *rep);

/* Servicio que atiende el servidor: id de la IDL y su demultiplexor generado. */
struct srv_service {
    uint32_t id;
    srv_demux_fn demux;
};

/*
 * Atiende peticiones para siempre. services tiene n entradas. Un servicio
 * desconocido recibe una respuesta sin estado (nwords = 0; enmienda S8); un
 * badge 0 o de tipo fallo se ignora y se registra.
 */
void srv_loop(const struct srv_service *services, unsigned n) __attribute__((noreturn));

/* Gancho: la notificación ligada del servidor despertó al bucle con bits. */
void srv_notify(uint64_t bits);
