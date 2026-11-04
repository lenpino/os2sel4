/*
 * Basic transport over seL4 IPC (Spec S3, "Transporte básico y bucle de
 * servidor"; D-24, D-52). Implements gen_transport.h for native tasks and
 * exposes the encoding of gen_msg in message registers, also used by the
 * server loop and the root task. Copies words and segments without knowing
 * the operations.
 *
 * seL4 label = label | nwords << 16 | nsegs << 20. MR0-MR7 = w[0..7], one
 * 64-bit word per register (amendment S8, D-127); MR8 and MR9 = seg_len[0]
 * and seg_len[1]; from MR10 on, the bytes of segment 0 followed by those of
 * segment 1.
 */

#pragma once

#include <sel4/sel4.h>

#include "gen_transport.h"

#define TRANSPORT_HDR_MRS 10
#define TRANSPORT_MAX_BYTES 440

/* gen_transport.h sets gen_word_t and GEN_MAX_BYTES; they must match seL4. */
_Static_assert(sizeof(seL4_Word) == sizeof(gen_word_t), "gen_word_t debe ser seL4_Word (D-127)");
_Static_assert(TRANSPORT_HDR_MRS == GEN_MSG_WORDS + GEN_MSG_SEGS, "cabecera de MR");
_Static_assert(TRANSPORT_MAX_BYTES == GEN_MAX_BYTES, "GEN_MAX_BYTES de stubgen");
_Static_assert(TRANSPORT_HDR_MRS * sizeof(seL4_Word) + GEN_MSG_SEGS * TRANSPORT_MAX_BYTES <=
                   seL4_MsgMaxLength * sizeof(seL4_Word),
               "los dos segmentos caben en el búfer de IPC");

/*
 * nwords value that marks a malformed received message: no generated
 * demultiplexer accepts it, so it answers INVALID_ARGUMENT (core/) or
 * ERROR_INVALID_PARAMETER (os2/) (S2 decision 5; amendment S8).
 */
#define TRANSPORT_NWORDS_BAD (GEN_MSG_WORDS + 1)

/* Writes m into the IPC buffer of the current thread and returns the MessageInfo. */
seL4_MessageInfo_t transport_encode(const struct gen_msg *m);

/*
 * Reads from the IPC buffer of the current thread the message described by
 * info. The segments end up in gen_seg_buf(0) and gen_seg_buf(1). Returns 0
 * if the message is valid and -1 if it is malformed (then m->nwords is
 * TRANSPORT_NWORDS_BAD and there are no segments).
 */
int transport_decode(seL4_MessageInfo_t info, struct gen_msg *m);

/*
 * Answers m through the reply cap saved in slot cap of the current CSpace
 * (deferred reply, Spec S9, R2; D-200). It uses seL4_NBSend: if the caller
 * was suspended meanwhile the kernel has deleted the cap, and a non-blocking
 * send on an invalid cap fails silently instead of faulting (seL4 Reference
 * Manual 16.0.0, §6.2.1). The reply cap is used up by the send.
 */
void transport_reply_saved(seL4_CPtr cap, const struct gen_msg *m);

/*
 * Signals the notification whose cap is in slot cap of the current CSpace
 * (Spec SM, R1; D-244). It is the only thing it does: no queue, thread,
 * retry or synchronization. The badge of the cap says which bit is raised.
 */
void transport_signal(seL4_CPtr cap);
