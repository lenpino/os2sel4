/*
 * Generic server loop (Spec S3, "Transporte básico y bucle de servidor";
 * D-13, D-25, D-55). Receives on its endpoint (slot 4), decodes the badge
 * into gen_caller and dispatches per service to the generated demultiplexer.
 */

#pragma once

#include "gen_transport.h"

typedef int (*srv_demux_fn)(const struct gen_caller *caller, const struct gen_msg *req, struct gen_msg *rep);

/* Service served by the server: IDL id and its generated demultiplexer. */
struct srv_service {
    uint32_t id;
    srv_demux_fn demux;
};

/*
 * Serves requests forever. services has n entries. An unknown service gets a
 * reply without a status (nwords = 0; amendment S8); a badge 0 or of fault
 * kind is ignored and logged.
 */
void srv_loop(const struct srv_service *services, unsigned n) __attribute__((noreturn));

/* Hook: the bound notification of the server woke the loop up with bits. */
void srv_notify(uint64_t bits);
