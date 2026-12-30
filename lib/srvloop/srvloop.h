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

/*
 * The parts of that loop, for a server that has its own (lib/requests; Spec SR,
 * R2): the demultiplexer of the service of req, or the reply without a status; the
 * hooks below for the bits of the bound notification.
 */
int srv_dispatch(const struct srv_service *services, unsigned n, const struct gen_caller *caller,
                 const struct gen_msg *req, struct gen_msg *rep);
void srv_deliver_notice(uint64_t bits);

/*
 * One receive of that loop. Sends answer to the last caller, if it is not 0, and waits for a
 * message or a notice; with wait 0 it only takes what is there, and the bound
 * notification goes before a message (seL4_NBRecv; seL4 Reference Manual 16.0.0,
 * section 2.2). SRV_NOTHING: there was nothing, or it was ignored as srv_loop does.
 */
enum srv_received { SRV_NOTHING, SRV_MESSAGE, SRV_NOTICE };
enum srv_received srv_receive(int wait, const struct gen_msg *answer, struct gen_caller *caller, struct gen_msg *req,
                              uint64_t *bits);
/* The answer to the last message received. */
void srv_answer(const struct gen_msg *rep);

/* Hook: the bound notification of the server woke the loop up with bits. The
 * bit KAL42_NOTIFY_ALARM is not among them: it goes to srv_on_alarm. */
void srv_notify(uint64_t bits);

/*
 * Hook: the alarm the server armed with time.alarm expired (Spec SM, R1;
 * D-218). Every server that can call time.alarm (servers.toml, callers of
 * the operation) defines it; the default one only logs, so a notification
 * without a hook is visible. A stale or spurious notification is possible:
 * the hook compares with the state in force.
 */
void srv_on_alarm(void);

/*
 * Runs fn once, after the reply to the request in progress has been sent
 * (or after srv_notify returns) and before the next receive (Spec S9, R6:
 * the OS/2 server ends a process after answering, D-133). A second call
 * before that replaces fn.
 */
void srv_after_reply(void (*fn)(void));

/*
 * Deferred replies (Spec S9, R2; D-200): the bank of the server has slots
 * slots from GEN_SLOT_DEFERRED(0) (GEN_DEFERRED_SLOTS_<SERVER>, at most
 * GEN_DEFERRED_MAX). Called once before srv_loop; without it every
 * gen_defer_save returns 0 (bank full). The generated _defer and _reply call
 * gen_defer_save and gen_defer_reply of gen_transport.h, implemented here.
 */
void srv_defer_init(uint32_t slots);

/* Slots of the bank holding a saved caller (Spec S10, R8): the OS/2 server logs it. */
uint32_t kal42_defer_in_use(void);

#ifdef OS2_PRUEBA_SENAL
/* Test image h10de (Spec H10, H10d, section 5, level 3): one line «<srv>:
 * prueba diferidas=… respondidas=… descartadas=… pendientes=… marcas=…». */
void srv_defer_report(const char *srv, uint32_t marks);
#endif
