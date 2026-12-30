/*
 * I-15 (docs/incidencias.md): S1, S2 and S3 of H10SH, reproduced on the host with
 * the C code of guest/h10sh/h10sh.c and substitutes of DOSCALLS (Spec H10SH, 2.2).
 * Exits with 1 while a defect is present. From the root of the repository:
 *   cc -w -g -fsanitize=address,undefined test/review/h10sh_i15.c -o out/h10sh_i15
 * It needs the source of 0.1 (git show d54e256:guest/h10sh/h10sh.c). The tests of
 * 0.2 are in test/h10sh/.
 */
#include <stdio.h>

extern char **environ;

#define __syscall
#define main h10sh_main
#include "../../guest/h10sh/h10sh.c"
#undef main

static const char *script;
static int sig_in_exec, sig_before_read, full, killed, reads;
static char out[70000];
static ULONG out_len;

static void ctrl_c(void)
{
    EXCEPTIONREPORTRECORD r;

    memset(&r, 0, sizeof r);
    r.ExceptionNum = XCPT_SIGNAL;
    r.cParameters = 1;
    r.ExceptionInfo[0] = XCPT_SIGNAL_INTR;
    on_exception(&r, 0, 0, 0);
}

/* Handle 0 gives the script; another handle, a file of 20 blocks, with Ctrl+C in the second. */
APIRET DosRead(ULONG h, void *b, ULONG n, ULONG *got)
{
    if (h == 0) {
        ULONG len = strlen(script);

        if (sig_before_read) {
            sig_before_read = 0;
            ctrl_c();
        }
        *got = len < n ? len : n;
        memcpy(b, script, *got);
        script += *got;
        return 0;
    }
    if (++reads == 2)
        ctrl_c();
    *got = reads > 20 ? 0 : n;
    memset(b, 't', *got);
    return 0;
}

/* A full disk gives APIRET 0 with 0 bytes, as ArcaOS (docs/fuentes.md, S12 R0). */
APIRET DosWrite(ULONG h, const void *b, ULONG n, ULONG *got)
{
    *got = h == 1 && full ? 0 : n;
    if (*got != 0 && out_len + n < sizeof out) {
        memcpy(out + out_len, b, n);
        out_len += n;
        out[out_len] = 0;
    }
    return 0;
}

APIRET DosExecPgm(char *o, long cb, ULONG f, const char *a, const char *e, RESULTCODES *r, const char *n)
{
    if (sig_in_exec) {
        sig_in_exec = 0;
        ctrl_c();
    }
    r->codeTerminate = 77;
    return 0;
}

APIRET DosWaitChild(ULONG a, ULONG o, RESULTCODES *r, ULONG *p, ULONG pid)
{
    r->codeTerminate = killed ? 3 : 0;
    r->codeResult = 0;
    return 0;
}

APIRET DosKillProcess(ULONG a, ULONG pid)
{
    killed++;
    return 0;
}

APIRET DosSearchPath(ULONG f, const char *p, const char *n, char *b, ULONG cb)
{
    strcpy(b, "E:\\P.EXE");
    return 0;
}

APIRET DosOpen(const char *n, ULONG *h, ULONG *a, ULONG s, ULONG t, ULONG f, ULONG m, void *e)
{
    *h = 9;
    return 0;
}

#define UNUSED_API(name, ...) APIRET name(__VA_ARGS__) { return 0; }
UNUSED_API(DosClose, ULONG h)
UNUSED_API(DosSetFilePtr, ULONG h, long i, ULONG m, ULONG *p)
UNUSED_API(DosQueryHType, ULONG h, ULONG *a, ULONG *b)
UNUSED_API(DosDupHandle, ULONG h, ULONG *t)
UNUSED_API(DosSetFHState, ULONG h, ULONG m)
UNUSED_API(DosCreatePipe, ULONG *a, ULONG *b, ULONG c)
UNUSED_API(DosQueryCurrentDisk, ULONG *a, ULONG *b)
UNUSED_API(DosQueryCurrentDir, ULONG d, char *b, ULONG *c)
UNUSED_API(DosSetCurrentDir, const char *d)
UNUSED_API(DosSetDefaultDisk, ULONG d)
UNUSED_API(DosFindFirst, const char *a, ULONG *b, ULONG c, void *d, ULONG e, ULONG *f, ULONG g)
UNUSED_API(DosFindNext, ULONG a, void *b, ULONG c, ULONG *d)
UNUSED_API(DosFindClose, ULONG a)
UNUSED_API(DosQuerySysInfo, ULONG a, ULONG b, void *c, ULONG d)
UNUSED_API(DosSetExceptionHandler, EXCEPTIONREGISTRATIONRECORD *r)
UNUSED_API(DosUnsetExceptionHandler, EXCEPTIONREGISTRATIONRECORD *r)
UNUSED_API(DosSetSignalExceptionFocus, ULONG a, ULONG *b)
UNUSED_API(DosAcknowledgeSignalException, ULONG a)

void DosExit(ULONG a, ULONG b)
{
    exit(2);
}

int main(void)
{
    char type[] = "BIG.TXT", echo[] = "ECHO hola";
    SEGMENT g;
    int r, bad = 0;

    cmd_type(type);
    printf("S1: Ctrl+C in read 2 of TYPE, reads made: %d\n", reads);
    bad |= reads > 3;
    script = "LINE1\r\nLINE2\r\nLINE3\r\n";
    r = read_line();
    printf("S1: next line: %s; bytes of the script still to use: %lu\n", r == 0 ? line : "(dropped)",
           (unsigned long)(strlen(script) + in_have - in_pos));
    bad |= r != 0;

    interrupted = 0;
    in_have = in_pos = 0;
    sig_before_read = 1;
    script = "DIR\r\n";
    r = read_line();
    printf("S1: Ctrl+C just before DosRead: %s\n", r == 0 ? line : "(line dropped)");
    bad |= r != 0;

    out_len = 0;
    out[0] = 0;
    full = 1;
    internal(echo, 1);
    full = 0;
    printf("S2: ECHO on a full disk, message: %s\n", out_len != 0 ? out : "(none)");

    interrupted = 0;
    sig_in_exec = 1;
    if (parse_segment("P", &g) != 0)
        return 2;
    run_one(&g);
    printf("S3: Ctrl+C inside DosExecPgm, programs ended: %d\n", killed);
    return bad || out_len == 0 || killed == 0;
}
