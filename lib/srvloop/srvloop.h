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
