/*
 * gen_call y gen_send sobre seL4 para tareas nativas (Spec S3, R2): usan el
 * endpoint con badge del hilo actual, GEN_SLOT_SERVER(tid, servidor).
 */

#include "gen_cspace.h"
#include "gen_errors.h"
#include "os2sel4_boot.h"
#include "transport_sel4.h"

void gen_call(enum gen_server server, const struct gen_msg *req, struct gen_msg *rep)
{
    seL4_MessageInfo_t info = transport_encode(req);

    info = seL4_Call(GEN_SLOT_SERVER(os2sel4_tid(), server), info);
    if (transport_decode(info, rep) != 0) {
        /* Respuesta mal formada: el llamador ve ERROR_INVALID_PARAMETER. */
        rep->nwords = 1;
        rep->w[0] = ERROR_INVALID_PARAMETER;
    }
}

void gen_send(enum gen_server server, const struct gen_msg *msg)
{
    seL4_Send(GEN_SLOT_SERVER(os2sel4_tid(), server), transport_encode(msg));
}
