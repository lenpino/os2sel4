/*
 * gen_call and gen_send on seL4 for native tasks (Spec S3, R2): they use the
 * badged endpoint of the current thread, GEN_SLOT_SERVER(tid, server).
 */

#include "gen_cspace.h"
#include "os2sel4_boot.h"
#include "transport_sel4.h"

void gen_call(enum gen_server server, const struct gen_msg *req, struct gen_msg *rep)
{
    seL4_MessageInfo_t info = transport_encode(req);

    info = seL4_Call(GEN_SLOT_SERVER(os2sel4_tid(), server), info);
    if (transport_decode(info, rep) != 0) {
        /*
         * Malformed reply: nwords = 0, no status (amendment S8). The
         * generated code treats it as INTERNAL (core/) or as
         * ERROR_INVALID_PARAMETER (os2/).
         */
        rep->nwords = 0;
        rep->nsegs = 0;
    }
}

void gen_send(enum gen_server server, const struct gen_msg *msg)
{
    seL4_Send(GEN_SLOT_SERVER(os2sel4_tid(), server), transport_encode(msg));
}
