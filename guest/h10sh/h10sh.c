/*
 * H10SH.EXE: the command interpreter, version 0.2 (Spec H10, R1; Spec H10SH;
 * D-328, D-337, D-341, D-355). An ordinary OS/2 program that uses only public
 * DOSCALLS APIs, built with the Open Watcom C runtime so that the inventory of
 * D-328 includes the imports of its start-up code (U3 of the spec).
 *
 * Internal commands (D-337, 2; D-355): CD and X:, DIR, TYPE, ECHO, SET, VER,
 * EXIT, DEL (ERASE), REN (RENAME), MD (MKDIR) and RD (RMDIR).
 * Any other word is an external program: the interpreter resolves it with its
 * own current PATH (DosSearchPath, current directory first) and runs it with
 * DosExecPgm with the full path and its own environment in pEnv (D-337, 3).
 * Redirection: <, > and >>. One pipe, a | b, between two external programs;
 * an internal command in a pipe is an explicit error (D-337, 4).
 *
 * Commands are read with DosRead on handle 0 (D-341, 1). When handle 0 is not
 * a character device, each command is echoed after the prompt, so that a
 * script given with < leaves a transcript. End of data on handle 0 ends the
 * interpreter.
 *
 * A write that fails, or that writes nothing, stops the command and is reported
 * on handle 2 (Spec H10SH, 4.6). A line that does not fit is refused whole.
 *
 * Ctrl+C (Spec H10SH, 4.5): thread 1 has an exception handler and takes the
 * signal focus. The handler always sets a flag, and ends the process tree of
 * the programs whose PID it knows. An internal command looks at the flag
 * between two calls; at the prompt a signal only gives a new prompt.
 *
 * Signatures, ordinals and constants: docs/fuentes.md, rows cited in
 * h10sh.lnk and below.
 */

#include <stdlib.h>
#include <string.h>

typedef unsigned int ULONG;   /* 32 bits also in the host tests (test/h10sh/) */
typedef unsigned char UCHAR;
typedef ULONG APIRET;

typedef struct {
    ULONG codeTerminate;
    ULONG codeResult;
} RESULTCODES;

typedef struct {
    ULONG ExceptionNum;
    ULONG fHandlerFlags;
    void *NestedExceptionReportRecord;
    ULONG ExceptionAddress;
    ULONG cParameters;
    ULONG ExceptionInfo[4];
} EXCEPTIONREPORTRECORD;

typedef struct XREG {
    struct XREG *prev_structure;
    ULONG (__syscall *ExceptionHandler)(EXCEPTIONREPORTRECORD *, struct XREG *, void *, void *);
} EXCEPTIONREGISTRATIONRECORD;

APIRET __syscall DosRead(ULONG hFile, void *pBuffer, ULONG cbRead, ULONG *pcbActual);
APIRET __syscall DosWrite(ULONG hFile, const void *pBuffer, ULONG cbWrite, ULONG *pcbActual);
APIRET __syscall DosOpen(const char *pszFileName, ULONG *phf, ULONG *pulAction, ULONG cbFile,
                         ULONG ulAttribute, ULONG fsOpenFlags, ULONG fsOpenMode, void *peaop2);
APIRET __syscall DosClose(ULONG hFile);
APIRET __syscall DosSetFilePtr(ULONG hFile, long ib, ULONG method, ULONG *ibActual);
APIRET __syscall DosQueryHType(ULONG hFile, ULONG *pType, ULONG *pAttr);
APIRET __syscall DosDupHandle(ULONG hFile, ULONG *pHfile);
APIRET __syscall DosSetFHState(ULONG hFile, ULONG mode);
APIRET __syscall DosCreatePipe(ULONG *phfRead, ULONG *phfWrite, ULONG cb);
APIRET __syscall DosExecPgm(char *pObjname, long cbObjname, ULONG flags, const char *pszArgs,
                            const char *pszEnv, RESULTCODES *pRes, const char *pszName);
APIRET __syscall DosWaitChild(ULONG action, ULONG option, RESULTCODES *pres, ULONG *ppid, ULONG pid);
APIRET __syscall DosKillProcess(ULONG action, ULONG pid);
APIRET __syscall DosQueryCurrentDisk(ULONG *pdisknum, ULONG *plogical);
APIRET __syscall DosQueryCurrentDir(ULONG disknum, char *pBuf, ULONG *pcbBuf);
APIRET __syscall DosSetCurrentDir(const char *pszDir);
APIRET __syscall DosSetDefaultDisk(ULONG disknum);
APIRET __syscall DosSearchPath(ULONG flag, const char *pszPathOrName, const char *pszFilename,
                               char *pBuf, ULONG cbBuf);
APIRET __syscall DosFindFirst(const char *pszFileSpec, ULONG *phdir, ULONG flAttribute, void *pfindbuf,
                              ULONG cbBuf, ULONG *pcFileNames, ULONG ulInfoLevel);
APIRET __syscall DosFindNext(ULONG hDir, void *pfindbuf, ULONG cbfindbuf, ULONG *pcFilenames);
APIRET __syscall DosFindClose(ULONG hDir);
APIRET __syscall DosDelete(const char *pszFile);
APIRET __syscall DosMove(const char *pszOld, const char *pszNew);
APIRET __syscall DosCreateDir(const char *pszDirName, void *peaop2);
APIRET __syscall DosDeleteDir(const char *pszDir);
APIRET __syscall DosQuerySysInfo(ULONG iStart, ULONG iLast, void *pBuf, ULONG cbBuf);
APIRET __syscall DosSetExceptionHandler(EXCEPTIONREGISTRATIONRECORD *pERegRec);
APIRET __syscall DosUnsetExceptionHandler(EXCEPTIONREGISTRATIONRECORD *pERegRec);
APIRET __syscall DosSetSignalExceptionFocus(ULONG flag, ULONG *pulTimes);
APIRET __syscall DosAcknowledgeSignalException(ULONG ulSignalNum);
void __syscall DosExit(ULONG action, ULONG result);

/* bsedos.h (rows «Procesos, handles, pipes y excepciones», «APIs de las sondas
 * de S0» and «H10 R1: directories, enumeration and program search»). */
#define EXIT_PROCESS 1u
#define EXEC_ASYNCRESULT 2u
#define DCWA_PROCESS 0u
#define DCWW_WAIT 0u
#define DKP_PROCESSTREE 0u
#define FILE_BEGIN 0u
#define FILE_END 2u
#define FILE_NORMAL 0u
#define FILE_DIRECTORY 0x10u
#define OPEN_ACTION_FAIL_IF_NEW 0x00u
#define OPEN_ACTION_OPEN_IF_EXISTS 0x01u
#define OPEN_ACTION_REPLACE_IF_EXISTS 0x02u
#define OPEN_ACTION_CREATE_IF_NEW 0x10u
#define OPEN_ACCESS_READONLY 0x00u
#define OPEN_ACCESS_WRITEONLY 0x01u
#define OPEN_SHARE_DENYWRITE 0x20u
#define OPEN_SHARE_DENYNONE 0x40u
#define OPEN_FLAGS_NOINHERIT 0x80u
#define HDIR_CREATE 0xFFFFFFFFu
#define FIL_STANDARD 1u
#define SEARCH_CUR_DIRECTORY 0x01u
#define QSV_VERSION_MAJOR 11u
#define QSV_VERSION_MINOR 12u
#define XCPT_SIGNAL 0xC0010003u
#define XCPT_SIGNAL_INTR 1u
#define XCPT_SIGNAL_BREAK 4u
#define XCPT_CONTINUE_SEARCH 0x00000000u
#define EH_UNWINDING 0x02u
#define EH_EXIT_UNWIND 0x04u
#define XCPT_CONTINUE_EXECUTION 0xFFFFFFFFu
#define SIG_SETFOCUS 1u
#define ERROR_ACCESS_DENIED 5u
#define ERROR_NOT_ENOUGH_MEMORY 8u
#define ERROR_NO_MORE_FILES 18u
#define ERROR_SHARING_VIOLATION 32u
#define ERROR_INVALID_PARAMETER 87u
#define ERROR_INTERRUPT 95u
#define ERROR_DISK_FULL 112u
#define ERROR_FILENAME_EXCED_RANGE 206u
#define NEW_HANDLE 0xFFFFFFFFu

/* FILEFINDBUF3 (bsedos.h): offsets in bytes. */
#define FF_NEXT 0u
#define FF_WDATE 12u
#define FF_WTIME 14u
#define FF_SIZE 16u
#define FF_ATTR 24u
#define FF_CCH 28u
#define FF_NAME 29u

#define MAX_LINE 512u
#define MAX_PATH 260u
#define MAX_ENV 8192u
#define FIND_BUF 4096u
#define FIND_COUNT 64u
#define MAX_NAME 256u   /* cchName is one byte */

static char env[MAX_ENV];   /* "NAME=value\0...\0\0" */
static ULONG env_len;        /* bytes used, the final zero not counted */
static char line[MAX_LINE + 1];
static UCHAR find_buf[FIND_BUF];
static UCHAR io_buf[4096];
static int echo_commands;
static volatile ULONG child_pid[2];
static volatile int interrupted;     /* set by the handler, cleared by the main loop */
static volatile ULONG signals;       /* signals seen, never cleared */

/* State of the command that runs (Spec H10SH, 4.5 and 4.6). */
static APIRET out_rc;                /* the first failure of a write on handle 1 */
static int stopped;                  /* a signal left a part of the command undone */

/* --- Output ---------------------------------------------------------------- */

/* 1 if a signal asks the command to stop; what comes next is not done. */
static int stop(void)
{
    if (!interrupted)
        return 0;
    stopped = 1;
    return 1;
}

/* Writes the n bytes of s, in more than one call after a part. A call that
 * writes nothing and gives no error, as a full FAT volume does, is
 * ERROR_DISK_FULL. With command 1, the output of a command, a signal stops
 * before the next call; what put_raw and the diagnostics write is finished. */
static APIRET write_all(ULONG h, const char *s, ULONG n, int command)
{
    while (n != 0) {
        ULONG done = 0;
        APIRET rc = DosWrite(h, s, n, &done);
        if (rc != 0)
            return rc;
        if (done == 0)
            return ERROR_DISK_FULL;
        if (done >= n)
            break;
        s += done;
        n -= done;
        if (n != 0 && command && stop())
            break;
    }
    return 0;
}

/* The prompt, the echo of a command and handle 2: there is no other place to
 * report a failure, so it is ignored. */
static void put_raw(ULONG h, const char *s)
{
    write_all(h, s, strlen(s), 0);
}

/* An APIRET 95 of a call is a signal, also if the handler did not see it. */
static APIRET note_interrupt(APIRET rc)
{
    if (rc == ERROR_INTERRUPT)
        interrupted = 1;
    return rc;
}

/* 1 while the command can go on: no signal and no failed write. */
static int going(void)
{
    return out_rc == 0 && !stop();
}

/* Handle 1 is the output of the command: nothing after a signal or a failure. */
static void put_n(ULONG h, const char *s, ULONG n)
{
    APIRET rc;
    if (h != 1) {
        write_all(h, s, n, 0);
        return;
    }
    if (!going())
        return;
    rc = note_interrupt(write_all(h, s, n, 1));
    if (rc == ERROR_INTERRUPT)
        stop();
    else
        out_rc = rc;
}

static void put(ULONG h, const char *s)
{
    put_n(h, s, strlen(s));
}

static void put_dec(ULONG h, ULONG v, int width, char fill)
{
    char b[12];
    int i = 11;
    b[i] = 0;
    do {
        b[--i] = (char)('0' + v % 10);
        v /= 10;
        width--;
    } while (v != 0);
    while (width-- > 0)
        b[--i] = fill;
    put(h, b + i);
}

static void error(const char *what, const char *arg, APIRET rc)
{
    put(2, "H10SH: ");
    put(2, what);
    if (arg != 0 && *arg != 0) {
        put(2, " ");
        put(2, arg);
    }
    put(2, ": error ");
    put_dec(2, rc, 0, ' ');
    put(2, "\r\n");
}

/* --- Environment ----------------------------------------------------------- */

static int upper(int c)
{
    return c >= 'a' && c <= 'z' ? c - 'a' + 'A' : c;
}

/* 1 if the entry e starts with name (n bytes, any case) followed by '='. */
static int env_match(const char *e, const char *name, ULONG n)
{
    ULONG i;
    for (i = 0; i < n; i++)
        if (upper(e[i]) != upper(name[i]))
            return 0;
    return e[n] == '=';
}

static const char *env_get(const char *name)
{
    const char *e = env;
    ULONG n = strlen(name);
    while (*e) {
        if (env_match(e, name, n))
            return e + n + 1;
        e += strlen(e) + 1;
    }
    return 0;
}

/* 1 if env_set has room for name (n bytes) with value (BUG-026). */
static int env_fits(const char *name, ULONG n, const char *value)
{
    const char *e;
    ULONG vn = strlen(value), kept = env_len;
    for (e = env; *e; e += strlen(e) + 1)
        if (env_match(e, name, n))
            kept -= strlen(e) + 1;
    return vn == 0 || kept + n + vn + 3 <= MAX_ENV;
}

/* Removes name and, when value is not empty, appends NAME=value, for which
 * env_fits gave 1. */
static void env_set(const char *name, ULONG n, const char *value)
{
    char *e = env;
    ULONG i, vn = strlen(value);
    while (*e) {
        ULONG len = strlen(e) + 1;
        if (env_match(e, name, n)) {
            memmove(e, e + len, env_len + 1 - (ULONG)(e - env) - len);
            env_len -= len;
        } else
            e += len;
    }
    if (env_len == 0)
        env[1] = 0;   /* an empty block is two zeros */
    if (vn == 0)
        return;
    for (i = 0; i < n; i++)
        env[env_len++] = (char)upper(name[i]);
    env[env_len++] = '=';
    memcpy(env + env_len, value, vn + 1);
    env_len += vn + 1;
    env[env_len] = 0;
}

static void env_init(void)
{
    char **p;
    env_len = 0;
    for (p = environ; p != 0 && *p != 0; p++) {
        ULONG n = strlen(*p) + 1;
        if (env_len + n + 1 > MAX_ENV)
            break;
        memcpy(env + env_len, *p, n);
        env_len += n;
    }
    env[env_len] = 0;
    if (env_len == 0)
        env[1] = 0;   /* an empty block is two zeros */
}

/* --- Current drive and directory ------------------------------------------ */

/* Writes "X:\dir" of drive d (0: the current one) into b. */
static APIRET current_path(ULONG d, char *b, ULONG cb)
{
    ULONG disk, map, n;
    APIRET rc;
    if (d == 0) {
        rc = DosQueryCurrentDisk(&disk, &map);
        if (rc != 0)
            return rc;
        d = disk;
    }
    b[0] = (char)('A' + d - 1);
    b[1] = ':';
    b[2] = '\\';
    n = cb - 3;
    return DosQueryCurrentDir(d, b + 3, &n);
}

static void prompt(void)
{
    char b[MAX_PATH + 3];
    put_raw(1, "[");
    if (current_path(0, b, sizeof b) == 0)
        put_raw(1, b);
    put_raw(1, "]");
}

/* --- Signals --------------------------------------------------------------- */

static ULONG __syscall on_exception(EXCEPTIONREPORTRECORD *r, EXCEPTIONREGISTRATIONRECORD *reg, void *ctx,
                                    void *disp)
{
    ULONG sig;
    (void)reg;
    (void)ctx;
    (void)disp;
    if (r->fHandlerFlags & (EH_UNWINDING | EH_EXIT_UNWIND))
        return XCPT_CONTINUE_SEARCH;
    if (r->ExceptionNum != XCPT_SIGNAL || r->cParameters < 1)
        return XCPT_CONTINUE_SEARCH;
    sig = r->ExceptionInfo[0];
    if (sig != XCPT_SIGNAL_INTR && sig != XCPT_SIGNAL_BREAK)
        return XCPT_CONTINUE_SEARCH;
    DosAcknowledgeSignalException(sig);
    /* The flag first: start() stores a PID and then looks at the flag. */
    signals++;
    interrupted = 1;
    if (child_pid[0] != 0)
        DosKillProcess(DKP_PROCESSTREE, child_pid[0]);
    if (child_pid[1] != 0)
        DosKillProcess(DKP_PROCESSTREE, child_pid[1]);
    return XCPT_CONTINUE_EXECUTION;
}

/* --- Parsing --------------------------------------------------------------- */

typedef struct {
    char cmd[MAX_LINE + 1];   /* command and arguments, trimmed */
    char in[MAX_PATH];        /* file of <, or "" */
    char out[MAX_PATH];       /* file of > or >>, or "" */
    int append;               /* 1 for >> */
} SEGMENT;

static char *skip_spaces(char *s)
{
    while (*s == ' ' || *s == '\t')
        s++;
    return s;
}

static void trim_end(char *s)
{
    ULONG n = strlen(s);
    while (n > 0 && (s[n - 1] == ' ' || s[n - 1] == '\t'))
        s[--n] = 0;
}

/* Splits s into the command and its redirections. Returns 0, or -1 if an
 * operator has no file name or the name is too long. */
static int parse_segment(const char *s, SEGMENT *g)
{
    ULONG w = 0;
    int quoted = 0;
    g->in[0] = g->out[0] = 0;
    g->append = 0;
    while (*s) {
        if (*s == '"')
            quoted = !quoted;
        if (!quoted && (*s == '<' || *s == '>')) {
            char *dst = *s == '<' ? g->in : g->out;
            ULONG n = 0;
            if (s[0] == '>')
                g->append = s[1] == '>';
            s += 1 + (s[0] == '>' && s[1] == '>');
            while (*s == ' ' || *s == '\t')
                s++;
            while (*s && *s != ' ' && *s != '\t' && *s != '<' && *s != '>') {
                if (n + 1 >= MAX_PATH)
                    return -1;
                dst[n++] = *s++;
            }
            if (n == 0)
                return -1;
            dst[n] = 0;
            continue;
        }
        g->cmd[w++] = *s++;
    }
    g->cmd[w] = 0;
    trim_end(g->cmd);
    return 0;
}

/* --- Redirection ----------------------------------------------------------- */

typedef struct {
    ULONG target;
    ULONG saved;
} SAVED;

static APIRET redirect(ULONG target, ULONG fh, SAVED *s)
{
    APIRET rc;
    ULONG t = target;
    s->target = target;
    s->saved = NEW_HANDLE;
    rc = DosDupHandle(target, &s->saved);
    if (rc != 0) {
        s->saved = NEW_HANDLE;
        return rc;
    }
    DosSetFHState(s->saved, OPEN_FLAGS_NOINHERIT);
    rc = DosDupHandle(fh, &t);
    return rc;
}

static void restore(SAVED *s)
{
    ULONG t = s->target;
    if (s->saved == NEW_HANDLE)
        return;
    DosDupHandle(s->saved, &t);
    DosClose(s->saved);
    s->saved = NEW_HANDLE;
}

static APIRET open_in(const char *name, ULONG *fh)
{
    ULONG action;
    return DosOpen(name, fh, &action, 0, FILE_NORMAL, OPEN_ACTION_OPEN_IF_EXISTS | OPEN_ACTION_FAIL_IF_NEW,
                   OPEN_SHARE_DENYWRITE | OPEN_ACCESS_READONLY | OPEN_FLAGS_NOINHERIT, 0);
}

static APIRET open_out(const char *name, int append, ULONG *fh)
{
    ULONG action, pos;
    APIRET rc = DosOpen(name, fh, &action, 0, FILE_NORMAL,
                        OPEN_ACTION_CREATE_IF_NEW
                            | (append ? OPEN_ACTION_OPEN_IF_EXISTS : OPEN_ACTION_REPLACE_IF_EXISTS),
                        OPEN_SHARE_DENYWRITE | OPEN_ACCESS_WRITEONLY | OPEN_FLAGS_NOINHERIT, 0);
    if (rc == 0 && append) {
        rc = DosSetFilePtr(*fh, 0, FILE_END, &pos);
        if (rc != 0)
            DosClose(*fh);   /* the caller closes only what it got (BUG-025) */
    }
    return rc;
}

/* Applies the redirections of g; on error nothing stays redirected. */
static int apply(const SEGMENT *g, SAVED *in, SAVED *out)
{
    ULONG fh;
    APIRET rc;
    in->saved = out->saved = NEW_HANDLE;
    if (g->in[0] != 0) {
        rc = open_in(g->in, &fh);
        if (rc == 0) {
            rc = redirect(0, fh, in);
            DosClose(fh);
        }
        if (rc != 0) {
            restore(in);
            error("cannot open", g->in, rc);
            return -1;
        }
    }
    if (g->out[0] != 0) {
        rc = open_out(g->out, g->append, &fh);
        if (rc == 0) {
            rc = redirect(1, fh, out);
            DosClose(fh);
        }
        if (rc != 0) {
            restore(out);
            restore(in);
            error("cannot open", g->out, rc);
            return -1;
        }
    }
    return 0;
}

/* --- Internal commands ----------------------------------------------------- */

/* The commands get arguments that accepts(), below, did not refuse. */

/* Length of the first word of s (up to a space or the end). */
static ULONG word_len(const char *s)
{
    ULONG n = 0;
    while (s[n] && s[n] != ' ' && s[n] != '\t')
        n++;
    return n;
}

static int word_is(const char *s, ULONG n, const char *w)
{
    ULONG i;
    if (strlen(w) != n)
        return 0;
    for (i = 0; i < n; i++)
        if (upper(s[i]) != w[i])
            return 0;
    return 1;
}

static int is_drive(const char *s, ULONG n)
{
    return n == 2 && s[1] == ':' && upper(s[0]) >= 'A' && upper(s[0]) <= 'Z';
}

static void cmd_cd(char *arg)
{
    char b[MAX_PATH + 3];
    APIRET rc;
    ULONG n = word_len(arg);
    if (n == 0 || is_drive(arg, n)) {
        rc = current_path(n == 0 ? 0 : (ULONG)(upper(arg[0]) - 'A' + 1), b, sizeof b);
        if (rc != 0) {
            error("CD", n == 0 ? 0 : arg, rc);
            return;
        }
        put(1, b);
        put(1, "\r\n");
        return;
    }
    trim_end(arg);
    rc = DosSetCurrentDir(arg);
    if (rc != 0)
        error("CD", arg, rc);
}

static void cmd_drive(const char *arg)
{
    APIRET rc = DosSetDefaultDisk((ULONG)(upper(arg[0]) - 'A' + 1));
    if (rc != 0)
        error("drive", arg, rc);
}

static void put_entry(const UCHAR *e)
{
    unsigned short d = *(const unsigned short *)(e + FF_WDATE);
    unsigned short t = *(const unsigned short *)(e + FF_WTIME);
    ULONG attr = *(const ULONG *)(e + FF_ATTR);
    put_dec(1, 1980u + (d >> 9), 4, '0');
    put(1, "-");
    put_dec(1, (d >> 5) & 15u, 2, '0');
    put(1, "-");
    put_dec(1, d & 31u, 2, '0');
    put(1, " ");
    put_dec(1, t >> 11, 2, '0');
    put(1, ":");
    put_dec(1, (t >> 5) & 63u, 2, '0');
    if (attr & FILE_DIRECTORY)
        put(1, "      <DIR> ");
    else {
        put(1, " ");
        put_dec(1, *(const ULONG *)(e + FF_SIZE), 11, ' ');
    }
    put(1, " ");
    put_n(1, (const char *)e + FF_NAME, e[FF_CCH]);
    put(1, "\r\n");
}

static void cmd_dir(char *arg)
{
    char spec[MAX_PATH + 3];
    ULONG hdir = HDIR_CREATE, count = 1, files = 0, dirs = 0, bytes = 0, n;
    APIRET rc;
    trim_end(arg);
    n = strlen(arg);
    memcpy(spec, arg, n + 1);
    if (n == 0 || spec[n - 1] == '\\' || spec[n - 1] == ':')
        strcpy(spec + n, "*");
    else if (strchr(spec, '*') == 0 && strchr(spec, '?') == 0) {
        /* A directory named without wildcards: list its content. */
        rc = DosFindFirst(spec, &hdir, FILE_DIRECTORY, find_buf, FIND_BUF, &count, FIL_STANDARD);
        if (rc == 0) {
            DosFindClose(hdir);
            if (*(ULONG *)(find_buf + FF_ATTR) & FILE_DIRECTORY)
                strcpy(spec + n, "\\*");
        }
        hdir = HDIR_CREATE;
    }
    if (stop())
        return;
    count = FIND_COUNT;
    rc = DosFindFirst(spec, &hdir, FILE_DIRECTORY, find_buf, FIND_BUF, &count, FIL_STANDARD);
    if (rc != 0) {
        error("DIR", spec, rc);
        return;
    }
    while (rc == 0) {
        const UCHAR *e = find_buf;
        ULONG i;
        for (i = 0; i < count && going(); i++) {
            put_entry(e);
            if (*(const ULONG *)(e + FF_ATTR) & FILE_DIRECTORY)
                dirs++;
            else {
                files++;
                bytes += *(const ULONG *)(e + FF_SIZE);
            }
            if (*(const ULONG *)(e + FF_NEXT) == 0)
                break;
            e += *(const ULONG *)(e + FF_NEXT);
        }
        if (!going())
            break;
        count = FIND_COUNT;
        rc = note_interrupt(DosFindNext(hdir, find_buf, FIND_BUF, &count));
    }
    DosFindClose(hdir);
    if (rc != 0 && rc != ERROR_NO_MORE_FILES && rc != ERROR_INTERRUPT)
        error("DIR", spec, rc);
    put_dec(1, files, 0, ' ');
    put(1, " file(s) ");
    put_dec(1, bytes, 0, ' ');
    put(1, " bytes, ");
    put_dec(1, dirs, 0, ' ');
    put(1, " dir(s)\r\n");
}

static void cmd_type(char *arg)
{
    ULONG fh, got;
    APIRET rc;
    trim_end(arg);
    if (stop())
        return;
    rc = open_in(arg, &fh);
    if (rc != 0) {
        error("TYPE", arg, rc);
        return;
    }
    while (going() && (rc = note_interrupt(DosRead(fh, io_buf, sizeof io_buf, &got))) == 0 && got != 0)
        put_n(1, (const char *)io_buf, got);
    if (rc == ERROR_INTERRUPT)
        stop();
    else if (rc != 0)
        error("TYPE", arg, rc);
    DosClose(fh);
}

static void cmd_set(char *arg)
{
    const char *e;
    char *eq;
    trim_end(arg);
    eq = strchr(arg, '=');
    if (eq == 0) {
        ULONG n = strlen(arg);
        for (e = env; *e && going(); e += strlen(e) + 1)
            if (n == 0 || env_match(e, arg, n)) {
                put(1, e);
                put(1, "\r\n");
            }
        return;
    }
    env_set(arg, (ULONG)(eq - arg), eq + 1);
}

static void cmd_ver(void)
{
    ULONG v[2] = {0, 0};
    DosQuerySysInfo(QSV_VERSION_MAJOR, QSV_VERSION_MINOR, v, sizeof v);
    put(1, "H10SH 0.2 (os2sel4), OS/2 version ");
    put_dec(1, v[0], 0, ' ');
    put(1, ".");
    put_dec(1, v[1], 2, '0');
    put(1, "\r\n");
}

/* --- File commands (Spec H10SH, 4.1 to 4.4) -------------------------------- */

static char file_path[MAX_LINE + MAX_NAME + 1];   /* a directory and a name */

/* Number of words of s. */
static ULONG count_words(const char *s)
{
    ULONG n = 0;
    while (*s) {
        s += word_len(s);
        while (*s == ' ' || *s == '\t')
            s++;
        n++;
    }
    return n;
}

/* The last part of a path: after the last separator, or the whole path. */
static const char *last_part(const char *s)
{
    const char *p = s;
    for (; *s; s++)
        if (*s == '\\' || *s == '/' || *s == ':')
            p = s + 1;
    return p;
}

static int has_wildcard(const char *s)
{
    return strchr(s, '*') != 0 || strchr(s, '?') != 0;
}

/* Puts the directory of path (with its separator) and name into file_path.
 * Returns 0, or 206 if the result does not fit in MAX_PATH bytes; file_path
 * holds the whole result also then. path fits in a line, and name in
 * MAX_NAME bytes or in the same line as path. */
static APIRET join(const char *path, const char *name, ULONG n)
{
    ULONG d = (ULONG)(last_part(path) - path);
    memcpy(file_path, path, d);
    memcpy(file_path + d, name, n);
    file_path[d + n] = 0;
    return d + n + 1 > MAX_PATH ? ERROR_FILENAME_EXCED_RANGE : 0;
}

/* The files that a pattern finds. The search is not started again: a delete
 * frees an entry and does not move the others. */
static void del_pattern(const char *spec)
{
    ULONG hdir = HDIR_CREATE, count = FIND_COUNT;
    APIRET rc = DosFindFirst(spec, &hdir, FILE_NORMAL, find_buf, FIND_BUF, &count, FIL_STANDARD);
    if (rc != 0) {
        error("DEL", spec, rc);
        return;
    }
    while (rc == 0) {
        const UCHAR *e = find_buf;
        ULONG i;
        for (i = 0; i < count && !stop(); i++) {
            rc = join(spec, (const char *)e + FF_NAME, e[FF_CCH]);
            if (rc == 0)
                rc = DosDelete(file_path);
            if (rc != 0) {
                error("DEL", file_path, rc);
                if (rc != ERROR_ACCESS_DENIED && rc != ERROR_SHARING_VIOLATION && rc != ERROR_FILENAME_EXCED_RANGE) {
                    DosFindClose(hdir);
                    return;
                }
            }
            if (*(const ULONG *)(e + FF_NEXT) == 0)
                break;
            e += *(const ULONG *)(e + FF_NEXT);
        }
        if (stop())
            break;
        count = FIND_COUNT;
        rc = note_interrupt(DosFindNext(hdir, find_buf, FIND_BUF, &count));
    }
    DosFindClose(hdir);
    if (rc == ERROR_INTERRUPT)
        stop();
    else if (rc != 0 && rc != ERROR_NO_MORE_FILES)
        error("DEL", spec, rc);
}

static void cmd_del(const char *arg)
{
    APIRET rc;
    if (stop())
        return;
    if (has_wildcard(arg)) {
        del_pattern(arg);
        return;
    }
    rc = DosDelete(arg);
    if (rc != 0)
        error("DEL", arg, rc);
}

/* 1 for a last part that names no entry of its directory: empty, or exactly
 * "." or "..". A name that only ends in a dot, or starts with one, is a name. */
static int no_entry(const char *s)
{
    return s[0] == 0 || strcmp(s, ".") == 0 || strcmp(s, "..") == 0;
}

/* Splits "old new" into old_path and file_path. The new name goes in the
 * directory of the old one, so REN never asks for a move between directories.
 * Returns 0, or the error of a command that is refused. */
static char old_path[MAX_LINE + 1];

static APIRET ren_paths(const char *arg)
{
    const char *new_name;
    ULONG n = word_len(arg);
    if (count_words(arg) != 2 || has_wildcard(arg))
        return ERROR_INVALID_PARAMETER;
    memcpy(old_path, arg, n);
    old_path[n] = 0;
    new_name = skip_spaces((char *)arg + n);
    if (last_part(new_name) != new_name || no_entry(new_name) || no_entry(last_part(old_path)))
        return ERROR_INVALID_PARAMETER;
    return join(old_path, new_name, strlen(new_name));
}

static void cmd_ren(const char *arg)
{
    APIRET rc = ren_paths(arg);
    if (rc == 0)
        rc = DosMove(old_path, file_path);
    if (rc != 0)
        error("REN", arg, rc);
}

static void cmd_md(const char *arg)
{
    APIRET rc = DosCreateDir(arg, 0);
    if (rc != 0)
        error("MD", arg, rc);
}

static void cmd_rd(const char *arg)
{
    APIRET rc = DosDeleteDir(arg);
    if (rc != 0)
        error("RD", arg, rc);
}

static int is_del(const char *s, ULONG n)
{
    return word_is(s, n, "DEL") || word_is(s, n, "ERASE");
}

/* Looks at the arguments of the internal command s, before its redirections
 * are applied: a refused command opens, makes and empties nothing (Spec H10SH,
 * criterion 6). Returns 1, or 0 after the message. */
static int accepts(const char *s)
{
    ULONG n = word_len(s);
    const char *arg = skip_spaces((char *)s + n), *what = 0, *eq;
    APIRET rc = 0;
    if (word_is(s, n, "DIR")) {
        what = "DIR";
        if (strlen(arg) > MAX_PATH)   /* the buffer of cmd_dir */
            rc = ERROR_FILENAME_EXCED_RANGE;
    } else if (word_is(s, n, "TYPE")) {
        what = "TYPE";
        if (*arg == 0)
            rc = ERROR_INVALID_PARAMETER;
    } else if (word_is(s, n, "SET")) {
        what = "SET";
        eq = strchr(arg, '=');
        if (eq == arg)
            rc = ERROR_INVALID_PARAMETER;
        else if (eq != 0 && !env_fits(arg, (ULONG)(eq - arg), eq + 1))
            rc = ERROR_NOT_ENOUGH_MEMORY;
    } else if (word_is(s, n, "REN") || word_is(s, n, "RENAME")) {
        what = "REN";
        rc = ren_paths(arg);
    } else {
        if (is_del(s, n))
            what = "DEL";
        else if (word_is(s, n, "MD") || word_is(s, n, "MKDIR"))
            what = "MD";
        else if (word_is(s, n, "RD") || word_is(s, n, "RMDIR"))
            what = "RD";
        if (what != 0 && count_words(arg) != 1)
            rc = ERROR_INVALID_PARAMETER;
    }
    if (rc == 0)
        return 1;
    error(what, arg, rc);
    return 0;
}

/* 1 if s names an internal command (that it then runs when run is 1). */
static int internal(char *s, int run)
{
    ULONG n = word_len(s);
    char *arg = skip_spaces(s + n);
    /* CD.. and CD\ without a space. */
    if (n > 2 && upper(s[0]) == 'C' && upper(s[1]) == 'D' && (s[2] == '.' || s[2] == '\\')) {
        if (run)
            cmd_cd(s + 2);
        return 1;
    }
    if (is_drive(s, n)) {
        if (run)
            cmd_drive(s);
        return 1;
    }
    if (word_is(s, n, "CD") || word_is(s, n, "CHDIR")) {
        if (run)
            cmd_cd(arg);
    } else if (word_is(s, n, "DIR")) {
        if (run)
            cmd_dir(arg);
    } else if (word_is(s, n, "TYPE")) {
        if (run)
            cmd_type(arg);
    } else if (word_is(s, n, "ECHO")) {
        if (run) {
            put(1, s[n] == 0 ? "" : s + n + 1);
            put(1, "\r\n");
        }
    } else if (word_is(s, n, "SET")) {
        if (run)
            cmd_set(arg);
    } else if (word_is(s, n, "VER")) {
        if (run)
            cmd_ver();
    } else if (is_del(s, n)) {
        if (run)
            cmd_del(arg);
    } else if (word_is(s, n, "REN") || word_is(s, n, "RENAME")) {
        if (run)
            cmd_ren(arg);
    } else if (word_is(s, n, "MD") || word_is(s, n, "MKDIR")) {
        if (run)
            cmd_md(arg);
    } else if (word_is(s, n, "RD") || word_is(s, n, "RMDIR")) {
        if (run)
            cmd_rd(arg);
    } else if (word_is(s, n, "EXIT")) {
        if (run)
            DosExit(EXIT_PROCESS, 0);
    } else
        return 0;
    return 1;
}

/* --- External programs ----------------------------------------------------- */

/* Resolves the program of s into path. Returns 0 or an APIRET. */
static APIRET resolve(const char *s, ULONG n, char *path)
{
    char name[MAX_PATH];
    char found[MAX_PATH];
    const char *dot = 0;
    const char *search;
    ULONG i;
    APIRET rc;
    if (n + 5 > MAX_PATH)
        return ERROR_FILENAME_EXCED_RANGE;
    for (i = 0; i < n; i++) {
        name[i] = s[i];
        if (s[i] == '.')
            dot = s + i;
        else if (s[i] == '\\' || s[i] == '/' || s[i] == ':')
            dot = 0;
    }
    name[n] = 0;
    if (dot == 0)
        strcpy(name + n, ".EXE");
    if (strchr(name, '\\') != 0 || strchr(name, '/') != 0 || strchr(name, ':') != 0) {
        strcpy(path, name);
        return 0;
    }
    search = env_get("PATH");
    rc = DosSearchPath(SEARCH_CUR_DIRECTORY, search != 0 ? search : "", name, found, sizeof found);
    if (rc != 0)
        return rc;
    /* A result without a drive is relative to the current directory. */
    if (found[1] == ':')
        strcpy(path, found);
    else {
        ULONG len;
        rc = current_path(0, path, MAX_PATH);
        if (rc != 0)
            return rc;
        len = strlen(path);
        if (path[len - 1] != '\\')
            path[len++] = '\\';
        if (len + strlen(found) + 1 > MAX_PATH)
            return ERROR_FILENAME_EXCED_RANGE;
        strcpy(path + len, found);
    }
    return 0;
}

/* Starts the program of s; its pid goes to child_pid[slot]. After a signal the
 * program is not started, or is ended as soon as its pid is known. */
static void start(char *s, int slot)
{
    char path[MAX_PATH];
    char args[MAX_LINE + 4];
    char fail[MAX_PATH];
    RESULTCODES rc_start;
    ULONG n = word_len(s), rest_len;
    char *rest = skip_spaces(s + n);
    APIRET rc = resolve(s, n, path);
    if (rc != 0) {
        s[n] = 0;
        error("cannot find", s, rc);
        return;
    }
    /* pArg: the program as typed, then the arguments (CMD.EXE convention,
     * cp1.inf toc:450). */
    memcpy(args, s, n);
    args[n] = 0;
    rest_len = strlen(rest);
    memcpy(args + n + 1, rest, rest_len + 1);
    args[n + 1 + rest_len + 1] = 0;
    fail[0] = 0;
    if (stop())
        return;
    rc = DosExecPgm(fail, sizeof fail, EXEC_ASYNCRESULT, args, env, &rc_start, path);
    if (rc != 0) {
        error("cannot run", path, rc);
        if (fail[0] != 0) {
            put(2, "H10SH: failing module ");
            put(2, fail);
            put(2, "\r\n");
        }
        return;
    }
    child_pid[slot] = rc_start.codeTerminate;
    /* A signal before the line above did not end it; one after it did, and
     * ending it twice does no harm. */
    if (interrupted)
        DosKillProcess(DKP_PROCESSTREE, child_pid[slot]);
}

static void wait_child(int slot)
{
    RESULTCODES res;
    ULONG got;
    APIRET rc;
    do
        rc = DosWaitChild(DCWA_PROCESS, DCWW_WAIT, &res, &got, child_pid[slot]);
    while (rc == ERROR_INTERRUPT);
    child_pid[slot] = 0;
    if (rc != 0)
        error("wait", 0, rc);
    else if (res.codeTerminate != 0) {
        put(2, "H10SH: program ended, codeTerminate=");
        put_dec(2, res.codeTerminate, 0, ' ');
        put(2, " codeResult=");
        put_dec(2, res.codeResult, 0, ' ');
        put(2, "\r\n");
    }
}

/* What the command could not say while its output was redirected. */
static void report(void)
{
    if (out_rc != 0)
        error("write", 0, out_rc);
    else if (stopped)
        put(2, "H10SH: interrupted\r\n");
    out_rc = 0;
    stopped = 0;
}

/* Results of read_line. */
#define READ_LINE 0
#define READ_END 1      /* the end of the data */
#define READ_SIGNAL 2   /* a signal, and no line */
#define READ_LONG 3     /* a line of more than MAX_LINE bytes; line has its start */
static int read_line(void);

/* DEL of every file of a directory asks first (Spec H10SH, 4.2), before the
 * redirections of the command are applied: the answer is the next line of the
 * input of the interpreter. Returns 1 if the command can run. */
static int confirm(const SEGMENT *g, const char *cmd)
{
    ULONG n = word_len(cmd), before = signals;
    const char *arg = skip_spaces((char *)cmd + n), *last = last_part(arg);
    int r;
    if (!is_del(cmd, n) || (strcmp(last, "*") != 0 && strcmp(last, "*.*") != 0))
        return 1;
    if (g->in[0] != 0) {
        error("DEL", arg, ERROR_INVALID_PARAMETER);
        return 0;
    }
    if (stop())
        return 0;
    put(2, "H10SH: delete all files of ");
    put(2, arg);
    put(2, " (Y/N)?");
    r = read_line();
    if (r == READ_LINE || r == READ_LONG) {
        if (echo_commands) {
            put_raw(1, line);
            put_raw(1, "\r\n");
        }
        if (r == READ_LONG)
            put(2, "H10SH: line too long\r\n");
    } else
        put(2, "\r\n");
    if (signals != before || r == READ_SIGNAL) {
        stopped = 1;
        return 0;
    }
    return r == READ_LINE && (line[0] == 'Y' || line[0] == 'y');
}

static void run_one(SEGMENT *g)
{
    SAVED in, out;
    char *cmd = skip_spaces(g->cmd);
    if (*cmd == 0)
        return;
    if (!accepts(cmd) || !confirm(g, cmd) || apply(g, &in, &out) != 0)
        return;
    if (!internal(cmd, 1)) {
        start(cmd, 0);
        if (child_pid[0] != 0)
            wait_child(0);
    }
    restore(&out);
    restore(&in);
}

static void run_pipe(SEGMENT *a, SEGMENT *b)
{
    ULONG r, w;
    SAVED s0, s1, in_a, out_a, in_b, out_b;
    APIRET rc;
    char *ca = skip_spaces(a->cmd), *cb = skip_spaces(b->cmd);
    if (*ca == 0 || *cb == 0) {
        error("pipe", 0, ERROR_INVALID_PARAMETER);
        return;
    }
    if (internal(ca, 0) || internal(cb, 0)) {
        put(2, "H10SH: an internal command cannot be used in a pipe\r\n");
        return;
    }
    if (a->out[0] != 0 || b->in[0] != 0) {
        put(2, "H10SH: a redirection conflicts with the pipe\r\n");
        return;
    }
    rc = DosCreatePipe(&r, &w, 4096);
    if (rc != 0) {
        error("pipe", 0, rc);
        return;
    }
    DosSetFHState(r, OPEN_FLAGS_NOINHERIT);
    DosSetFHState(w, OPEN_FLAGS_NOINHERIT);
    /* Writer: its handle 1 is the write end. */
    if (apply(a, &in_a, &out_a) == 0) {
        rc = redirect(1, w, &s1);
        if (rc == 0)
            start(ca, 0);
        else
            error("pipe", 0, rc);
        restore(&s1);
        restore(&in_a);
    }
    DosClose(w);
    /* Reader: its handle 0 is the read end. */
    if (child_pid[0] != 0 && apply(b, &in_b, &out_b) == 0) {
        rc = redirect(0, r, &s0);
        if (rc == 0)
            start(cb, 1);
        else
            error("pipe", 0, rc);
        restore(&s0);
        restore(&out_b);
    }
    DosClose(r);
    if (child_pid[1] != 0)
        wait_child(1);
    if (child_pid[0] != 0)
        wait_child(0);
}

static SEGMENT seg[2];

static void run_line(char *s)
{
    char *bar = 0, *p;
    int quoted = 0;
    for (p = s; *p; p++) {
        if (*p == '"')
            quoted = !quoted;
        else if (*p == '|' && !quoted) {
            if (bar != 0) {
                put(2, "H10SH: only one pipe is supported\r\n");
                return;
            }
            bar = p;
        }
    }
    if (bar != 0)
        *bar = 0;
    if (parse_segment(s, &seg[0]) != 0 || (bar != 0 && parse_segment(bar + 1, &seg[1]) != 0)) {
        put(2, "H10SH: a redirection needs a file name\r\n");
        return;
    }
    if (bar == 0)
        run_one(&seg[0]);
    else
        run_pipe(&seg[0], &seg[1]);
    report();
}

/* --- Main loop ------------------------------------------------------------- */

static char in_buf[MAX_LINE];
static ULONG in_have, in_pos;

/* Reads one line from handle 0 into line, without CR LF, and returns a READ_
 * value. DosRead asks for a whole buffer each time; the bytes after the first
 * LF stay for the next line (redirected input). A line of more than MAX_LINE
 * bytes is read to its end, so that no part of it becomes another command.
 * Bytes that arrived are always used: after a part of a line, a signal only
 * repeats the read. */
static int read_line(void)
{
    ULONG n = 0;
    int too_long = 0;
    APIRET rc;
    for (;;) {
        char c;
        if (in_pos == in_have) {
            in_pos = in_have = 0;
            interrupted = 0;
            rc = DosRead(0, in_buf, sizeof in_buf, &in_have);
            if (rc != 0)
                in_have = 0;
            if (rc == ERROR_INTERRUPT || (rc == 0 && in_have == 0 && interrupted)) {
                if (n == 0)
                    return READ_SIGNAL;
                continue;
            }
            if (rc != 0) {
                /* A part of a line could name another file: it does not run. */
                error("read", 0, rc);
                return READ_END;
            }
            if (in_have == 0) {
                if (n == 0)
                    return READ_END;
                break;
            }
        }
        c = in_buf[in_pos++];
        if (c == '\n')
            break;
        if (c == '\r')
            continue;
        if (n < MAX_LINE)
            line[n++] = c;
        else
            too_long = 1;
    }
    line[n] = 0;
    return too_long ? READ_LONG : READ_LINE;
}

int main(void)
{
    EXCEPTIONREGISTRATIONRECORD reg;
    ULONG type = 0, attr = 0, times = 0;
    env_init();
    reg.prev_structure = 0;
    reg.ExceptionHandler = on_exception;
    DosSetExceptionHandler(&reg);
    DosSetSignalExceptionFocus(SIG_SETFOCUS, &times);
    if (DosQueryHType(0, &type, &attr) == 0 && (type & 0xFFu) != 1u)
        echo_commands = 1;
    for (;;) {
        int r;
        prompt();
        r = read_line();
        if (r == READ_END)
            break;
        if (r == READ_SIGNAL) {
            put_raw(1, "\r\n");
            continue;
        }
        interrupted = 0;   /* a signal of before does not stop this line */
        if (echo_commands) {
            put_raw(1, line);
            put_raw(1, "\r\n");
        }
        if (r == READ_LONG)
            put(2, "H10SH: line too long\r\n");
        else
            run_line(line);
    }
    put_raw(1, "\r\n");
    DosUnsetExceptionHandler(&reg);
    return 0;
}

/* C fixes no size for int: another one stops the build. */
typedef char ulong_has_32_bits[sizeof(ULONG) == 4 ? 1 : -1];
