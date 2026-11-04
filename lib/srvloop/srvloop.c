/*
 * Generic server loop (Spec S3, R2). See srvloop.h.
 */

#include <sel4/sel4.h>

#include "gen_cspace.h"
#include "kal42_boot.h"
#include "srvloop.h"
#include "transport_sel4.h"

static void (*despues)(void);   /* work after the reply (srv_after_reply) */

void srv_after_reply(void (*fn)(void))
{
    despues = fn;
}

/* Runs the pending work, if any. */
static void hacer_despues(void)
{
    void (*fn)(void) = despues;

    despues = 0;
    if (fn != 0)
        fn();
}

/* By default, a server without notifications ignores them. */
void __attribute__((weak)) srv_notify(uint64_t bits)
{
    (void)bits;
}

static void registrar(const char *motivo, seL4_Word badge)
{
    kal42_puts("srvloop: ");
    kal42_puts(motivo);
    kal42_puts(" badge=");
    kal42_put_hex(badge);
    kal42_puts("\n");
}

/* By default, a server without the alarm hook logs the notification. */
void __attribute__((weak)) srv_on_alarm(void)
{
    registrar("alarma sin gancho", KAL42_NOTIFY_ALARM);
}

/* Delivers the bits of the bound notification: the alarm to its hook, the rest to srv_notify. */
static void entregar_aviso(seL4_Word bits)
{
    if ((bits & KAL42_NOTIFY_ALARM) != 0)
        srv_on_alarm();
    if ((bits & ~(seL4_Word)KAL42_NOTIFY_ALARM) != 0)
        srv_notify(bits & ~(seL4_Word)KAL42_NOTIFY_ALARM);
}

static int despachar(const struct srv_service *services, unsigned n, const struct gen_caller *caller,
                     const struct gen_msg *req, struct gen_msg *rep)
{
    unsigned i;

    for (i = 0; i < n; i++) {
        if (services[i].id == req->label >> 8)
            return services[i].demux(caller, req, rep);
    }
    /*
     * Service this server does not serve: reply without a status (nwords =
     * 0), which the generated client treats as malformed (amendment S8). A
     * value in w[0] would be read differently in core/ (status) and os2/
     * (APIRET).
     */
    rep->label = req->label;
    rep->nwords = 0;
    rep->nsegs = 0;
    return GEN_DEMUX_REPLY;
}

void srv_loop(const struct srv_service *services, unsigned n)
{
    seL4_Word badge;
    seL4_MessageInfo_t info = seL4_Recv(GEN_SLOT_ENDPOINT, &badge);

    for (;;) {
        uint32_t kind = KAL42_BADGE_KIND(badge);
        struct gen_caller caller;
        struct gen_msg req, rep;

        if (kind == 0 && badge != 0) {
            /* No kind: the bound notification woke it up (D-25). */
            entregar_aviso(badge);
            hacer_despues();
            info = seL4_Recv(GEN_SLOT_ENDPOINT, &badge);
            continue;
        }
        if (badge == 0 || kind == GEN_KIND_FAULT) {
            registrar(badge == 0 ? "mensaje sin badge ignorado" : "badge de fallo ignorado", badge);
            info = seL4_Recv(GEN_SLOT_ENDPOINT, &badge);
            continue;
        }
        caller.kind = kind;
        caller.pid = KAL42_BADGE_PID(badge);
        caller.tid = KAL42_BADGE_TID(badge);
        transport_decode(info, &req);
        if (despachar(services, n, &caller, &req, &rep) == GEN_DEMUX_REPLY) {
            if (despues == 0) {
                info = seL4_ReplyRecv(GEN_SLOT_ENDPOINT, transport_encode(&rep), &badge);
                continue;
            }
            seL4_Reply(transport_encode(&rep));
        }
        hacer_despues();
        info = seL4_Recv(GEN_SLOT_ENDPOINT, &badge);
    }
}
