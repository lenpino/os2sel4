/*
 * Helpers of the probes of the pre-H10c session (h10pc.h).
 */

#include "h10pc.h"

static char dec_buf[4][12];
static ULONG dec_next;

void __syscall pc_args(char *out, ULONG max, const char *prog, const char *args)
{
    ULONG i = 0;
    while (*prog && i < max - 3)
        out[i++] = *prog++;
    out[i++] = 0;
    while (*args && i < max - 2)
        out[i++] = *args++;
    out[i++] = 0;
    out[i] = 0;
}

APIRET __syscall pc_exec(ULONG flags, const char *exe, const char *args, RESULTCODES *r, char *fail,
                         ULONG cbfail)
{
    static char a[300];
    pc_args(a, sizeof a, exe, args);
    s0_llenar(fail, '#', PC_FAIL - 1);
    fail[PC_FAIL - 1] = 0;
    r->codeTerminate = r->codeResult = NADA;
    return DosExecPgm(fail, (long)cbfail, flags, a, 0, r, exe);
}

APIRET __syscall pc_open(const char *caso, const char *campo, const char *name, ULONG mode)
{
    ULONG fh = NADA, action;
    APIRET rc = DosOpen(name, &fh, &action, 0, FILE_NORMAL, OPEN_ACTION_OPEN_IF_EXISTS | OPEN_ACTION_FAIL_IF_NEW,
                        mode, 0);
    s0_dec(caso, h10_cat(campo, "_rc"), rc);
    if (rc == 0)
        DosClose(fh);
    return rc;
}

void __syscall pc_screen2(const char *a, const char *b)
{
    h10_screen(h10_cat(a, b));
}

const char * __syscall pc_dec(ULONG v)
{
    char *o = dec_buf[dec_next++ & 3];
    char t[12];
    ULONG n = 0, i = 0;
    do {
        t[n++] = (char)('0' + v % 10);
        v /= 10;
    } while (v != 0);
    while (n > 0)
        o[i++] = t[--n];
    o[i] = 0;
    return o;
}
