/*
 * Basic transport over seL4 IPC (Spec S3, R2): gen_msg encoding and per-thread
 * segment buffers. See transport_sel4.h. Used by the tasks and the root task;
 * gen_call and gen_send are in call.c.
 */

#include "transport_sel4.h"

#define LABEL_BITS 16
#define NWORDS_SHIFT 16
#define NSEGS_SHIFT 20
#define BITS_LIBRES 22

static __thread uint8_t seg_buf[GEN_MSG_SEGS][TRANSPORT_MAX_BYTES] __attribute__((aligned(8)));

uint32_t gen_max_bytes(void)
{
    return TRANSPORT_MAX_BYTES;
}

uint8_t *gen_seg_buf(unsigned i)
{
    return seg_buf[i < GEN_MSG_SEGS ? i : 0];
}

/* Bytes of message register i (MR10 onwards) as a byte array. */
static uint8_t *bytes_ipc(void)
{
    return (uint8_t *)&seL4_GetIPCBuffer()->msg[TRANSPORT_HDR_MRS];
}

seL4_MessageInfo_t transport_encode(const struct gen_msg *m)
{
    uint8_t *dst = bytes_ipc();
    uint32_t total = 0, i, k;

    for (i = 0; i < GEN_MSG_WORDS; i++)
        seL4_SetMR(i, i < m->nwords ? m->w[i] : 0);
    for (i = 0; i < GEN_MSG_SEGS; i++) {
        uint32_t n = i < m->nsegs ? m->seg_len[i] : 0;

        seL4_SetMR(GEN_MSG_WORDS + i, n);
        for (k = 0; k < n; k++)
            dst[total + k] = m->seg[i][k];
        total += n;
    }
    return seL4_MessageInfo_new((m->label & 0xFFFFu) | (seL4_Word)m->nwords << NWORDS_SHIFT |
                                    (seL4_Word)m->nsegs << NSEGS_SHIFT,
                                0, 0, TRANSPORT_HDR_MRS + (total + 7) / 8);
}

static int mal_formado(struct gen_msg *m)
{
    m->nwords = TRANSPORT_NWORDS_BAD;
    m->nsegs = 0;
    m->seg_len[0] = m->seg_len[1] = 0;
    return -1;
}

int transport_decode(seL4_MessageInfo_t info, struct gen_msg *m)
{
    seL4_Word label = seL4_MessageInfo_get_label(info);
    seL4_Word len = seL4_MessageInfo_get_length(info);
    const uint8_t *src = bytes_ipc();
    uint32_t total = 0, i, k;

    m->label = (uint32_t)(label & ((1u << LABEL_BITS) - 1));
    m->nwords = (uint32_t)(label >> NWORDS_SHIFT) & 0xFu;
    m->nsegs = (uint32_t)(label >> NSEGS_SHIFT) & 0x3u;
    for (i = 0; i < GEN_MSG_SEGS; i++) {
        m->seg[i] = gen_seg_buf(i);
        m->seg_len[i] = 0;
    }
    for (i = 0; i < GEN_MSG_WORDS; i++)
        m->w[i] = 0;
    if ((label >> BITS_LIBRES) != 0 || m->nwords > GEN_MSG_WORDS || m->nsegs > GEN_MSG_SEGS ||
        len < TRANSPORT_HDR_MRS)
        return mal_formado(m);
    for (i = 0; i < GEN_MSG_SEGS; i++) {
        seL4_Word n = seL4_GetMR(GEN_MSG_WORDS + i);

        if (n > TRANSPORT_MAX_BYTES)
            return mal_formado(m);
        m->seg_len[i] = (uint32_t)n;
        total += (uint32_t)n;
    }
    if (len < TRANSPORT_HDR_MRS + (total + 7) / 8)
        return mal_formado(m);
    for (i = 0; i < m->nwords; i++)
        m->w[i] = seL4_GetMR(i);
    total = 0;
    for (i = 0; i < GEN_MSG_SEGS; i++) {
        for (k = 0; k < m->seg_len[i]; k++)
            m->seg[i][k] = src[total + k];
        total += m->seg_len[i];
    }
    return 0;
}

void transport_reply_saved(seL4_CPtr cap, const struct gen_msg *m)
{
    seL4_NBSend(cap, transport_encode(m));
}

void transport_signal(seL4_CPtr cap)
{
    seL4_Signal(cap);
}
