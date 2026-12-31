/*
 * Host tests of the command interpreter (Spec H10SH, section 7; D-355): the
 * real guest/h10sh/h10sh.c over a small simulated OS/2. Each test gives a
 * script on handle 0 and looks at what the interpreter wrote, at the files,
 * and at what it left behind.
 *
 * The simulated system can deliver Ctrl+C before or after any call of the
 * interpreter, and make any DosWrite of a command fail. After every session
 * it requires that no program is alive, that no handle and no search is open,
 * and that no program was awaited after a signal without being ended.
 *
 * H10SH_C can name another version of the source, to see which tests it fails
 * (test/h10sh/README.md).
 */

#include <setjmp.h>
#include <stdarg.h>
#include "prueba.h"

extern char **environ;

#ifndef H10SH_C
#define H10SH_C "../../guest/h10sh/h10sh.c"
#endif
#define __syscall
#define main h10sh_main
#include H10SH_C
#undef main

int prueba_fallas;
int prueba_checks;

/* --- The simulated system -------------------------------------------------- */

#define MAX_FILES 400
#define MAX_DATA 20000
#define MAX_HANDLES 64
#define MAX_PROCS 16

typedef struct {
    char name[300];   /* full path, upper case; "" for a free entry */
    ULONG attr, len;
    APIRET del_rc;    /* what DosDelete gives for it */
    char *data;
} FILE_;

enum { H_FREE, H_IN, H_OUT, H_ERR, H_FILE, H_PIPE };
typedef struct {
    int kind;
    FILE_ *f;
    ULONG *pos;       /* shared by the duplicates */
} HANDLE_;

static FILE_ files[MAX_FILES];
static HANDLE_ handles[MAX_HANDLES];
static ULONG positions[4000], npositions;
static struct { int alive, killed; } procs[MAX_PROCS];
static ULONG nprocs, started, waited;

static const char *script;
static ULONG script_len, script_pos;
static ULONG read_error_at;            /* 0, or the DosRead of the script that fails with 21 */
static ULONG script_reads;
static char out[400000], err[100000];  /* what reached the console by handles 1 and 2 */
static char all[500000];               /* both, in their order */
static ULONG out_len, err_len, all_len;

static ULONG calls, sig_at;            /* sig_at: the point of the signal, 2 per call; 0 none */
static int sig_reads;                  /* a signal at a read of the script: 0 data, 1 gives 95, 2 gives 0 bytes */
static int sig_seen, sig_in_line;      /* delivered; since the line that runs was read */
static int in_handler, awaited_after_signal;
static ULONG file_writes, fail_at;     /* writes on a file by handle 1, and the one that fails */
static ULONG after_signal;             /* writes of a command that start after a signal in its line */
static int console_parts;              /* the console takes half of each write */
static enum { F_ERROR, F_ZERO, F_PART, F_95 } fail_mode;
static ULONG searches, find_pos;
static char find_spec[600];
static ULONG find_attr;
static APIRET find_next_rc, seek_rc, dup_rc;
static ULONG changes;                  /* calls that ask to change the disk */
static char log_[60000];               /* the calls that ask it, one per line */
static ULONG disk_calls;               /* opens and searches too */
static jmp_buf ended;

static void ctrl_c(void)
{
    EXCEPTIONREPORTRECORD r;
    memset(&r, 0, sizeof r);
    r.ExceptionNum = XCPT_SIGNAL;
    r.cParameters = 1;
    r.ExceptionInfo[0] = XCPT_SIGNAL_INTR;
    in_handler = 1;
    sig_seen = sig_in_line = 1;
    on_exception(&r, 0, 0, 0);
    in_handler = 0;
}

/* Every call of the interpreter passes by here before and after its work. */
static void point(void)
{
    if (in_handler)
        return;
    calls++;
    if (calls == sig_at)
        ctrl_c();
}

static void logf_(const char *fmt, ...)
{
    va_list a;
    size_t n = strlen(log_);
    va_start(a, fmt);
    vsnprintf(log_ + n, sizeof log_ - n, fmt, a);
    va_end(a);
}

static void full(const char *in, char *o)
{
    ULONG n = 0;
    if (in[0] != 0 && in[1] != ':') {
        strcpy(o, in[0] == '\\' ? "E:" : "E:\\");
        n = strlen(o);
    }
    while (*in && n < 299)
        o[n++] = (char)upper(*in++);
    o[n] = 0;
}

static FILE_ *find_file(const char *name)
{
    char f[300];
    ULONG i;
    full(name, f);
    for (i = 0; i < MAX_FILES; i++)
        if (files[i].name[0] != 0 && strcmp(files[i].name, f) == 0)
            return &files[i];
    return 0;
}

static FILE_ *add_file(const char *name, ULONG attr, const char *data, ULONG len)
{
    ULONG i;
    for (i = 0; i < MAX_FILES && files[i].name[0] != 0; i++)
        ;
    if (i == MAX_FILES)
        abort();
    full(name, files[i].name);
    files[i].attr = attr;
    files[i].del_rc = attr & 1u ? 5 : 0;
    files[i].len = len;
    files[i].data = ASIGNADO((char *)calloc(1, MAX_DATA));
    memcpy(files[i].data, data, len);
    return &files[i];
}

static void drop_file(FILE_ *f)
{
    free(f->data);
    memset(f, 0, sizeof *f);
}

static ULONG new_handle(int kind, FILE_ *f, ULONG *pos)
{
    ULONG h;
    for (h = 3; h < MAX_HANDLES && handles[h].kind != H_FREE; h++)
        ;
    if (h == MAX_HANDLES)
        abort();
    handles[h].kind = kind;
    handles[h].f = f;
    handles[h].pos = pos;
    return h;
}

APIRET DosRead(ULONG h, void *b, ULONG n, ULONG *got)
{
    HANDLE_ *x = &handles[h];
    APIRET rc = 0;
    int mine;
    point();
    *got = 0;
    if (x->kind == H_IN) {
        int before = sig_seen;
        script_reads++;
        point();   /* inside the call, before any data */
        mine = sig_seen != before && sig_reads != 0;
        if (mine)
            rc = sig_reads == 1 ? 95 : 0;
        else if (script_reads == read_error_at)
            rc = 21;
        else {
            *got = script_len - script_pos < n ? script_len - script_pos : n;
            memcpy(b, script + script_pos, *got);
            script_pos += *got;
        }
    } else if (x->kind == H_FILE) {
        *got = x->f->len - *x->pos < n ? x->f->len - *x->pos : n;
        memcpy(b, x->f->data + *x->pos, *got);
        *x->pos += *got;
    } else
        rc = 6;
    point();
    if (x->kind == H_IN && *got != 0)
        sig_in_line = 0;   /* the data arrived: the signal is of before the line */
    return rc;
}

APIRET DosWrite(ULONG h, const void *b, ULONG n, ULONG *got)
{
    HANDLE_ *x = &handles[h];
    APIRET rc = 0;
    if (x->kind == H_FILE)
        after_signal += sig_in_line;
    point();
    *got = n;
    if (x->kind == H_FILE) {
        if (++file_writes == fail_at) {
            *got = fail_mode == F_PART ? (n + 1) / 2 : 0;
            rc = fail_mode == F_ERROR ? 29 : fail_mode == F_95 ? 95 : 0;
        }
        if (*x->pos + *got > MAX_DATA)
            abort();
        memcpy(x->f->data + *x->pos, b, *got);
        *x->pos += *got;
        if (x->f->len < *x->pos)
            x->f->len = *x->pos;
    } else if (x->kind == H_OUT || x->kind == H_ERR) {
        char *t = x->kind == H_OUT ? out : err;
        ULONG *l = x->kind == H_OUT ? &out_len : &err_len;
        if (console_parts)
            n = *got = (n + 1) / 2;
        if (*l + n + 1 > (x->kind == H_OUT ? sizeof out : sizeof err) || all_len + n + 1 > sizeof all)
            abort();
        memcpy(t + *l, b, n);
        *l += n;
        t[*l] = 0;
        memcpy(all + all_len, b, n);
        all_len += n;
        all[all_len] = 0;
    } else
        rc = 6;
    point();
    if (x->kind == H_OUT && *got == 1 && *(const char *)b == ']')
        sig_in_line = 0;   /* the end of the prompt: what came before is of the line before */
    return rc;
}

APIRET DosOpen(const char *name, ULONG *h, ULONG *action, ULONG size, ULONG attr, ULONG flags, ULONG mode, void *ea)
{
    FILE_ *f;
    APIRET rc = 0;
    (void)size, (void)attr, (void)mode, (void)ea;
    point();
    disk_calls++;
    *action = 1;
    f = find_file(name);
    if (f == 0 && (flags & OPEN_ACTION_CREATE_IF_NEW))
        f = add_file(name, 0x20, "", 0);
    if (f == 0)
        rc = 2;
    else if (f->attr & 0x10u)
        rc = 5;
    else {
        if ((flags & 3u) == OPEN_ACTION_REPLACE_IF_EXISTS)
            f->len = 0;
        positions[npositions] = 0;
        *h = new_handle(H_FILE, f, &positions[npositions++]);
    }
    point();
    return rc;
}

APIRET DosClose(ULONG h)
{
    point();
    if (h >= MAX_HANDLES || handles[h].kind == H_FREE) {
        printf("DosClose of a handle that is not open: %u\n", h);
        prueba_fallas++;
        return 6;
    }
    handles[h].kind = H_FREE;
    point();
    return 0;
}

APIRET DosSetFilePtr(ULONG h, long ib, ULONG method, ULONG *pos)
{
    (void)ib;
    point();
    if (seek_rc == 0) {
        if (method != FILE_END)
            abort();
        *pos = *handles[h].pos = handles[h].f->len;
    }
    point();
    return seek_rc;
}

APIRET DosQueryHType(ULONG h, ULONG *type, ULONG *attr)
{
    (void)h;
    point();
    *type = *attr = 0;   /* a file: the interpreter echoes the commands */
    point();
    return 0;
}

APIRET DosDupHandle(ULONG h, ULONG *t)
{
    point();
    if (dup_rc != 0)
        return dup_rc;
    if (*t == NEW_HANDLE)
        *t = new_handle(handles[h].kind, handles[h].f, handles[h].pos);
    else
        handles[*t] = handles[h];
    point();
    return 0;
}

APIRET DosSetFHState(ULONG h, ULONG mode)
{
    (void)h, (void)mode;
    point();
    point();
    return 0;
}

APIRET DosCreatePipe(ULONG *r, ULONG *w, ULONG cb)
{
    (void)cb;
    point();
    *r = new_handle(H_PIPE, 0, 0);
    *w = new_handle(H_PIPE, 0, 0);
    point();
    return 0;
}

/* Program NOP does not start (2). Any other runs until it is ended or awaited. */
APIRET DosExecPgm(char *o, long cb, ULONG f, const char *a, const char *e, RESULTCODES *r, const char *name)
{
    (void)o, (void)cb, (void)f, (void)a, (void)e;
    point();
    if (strstr(name, "NOP") != 0)
        return 2;
    if (++nprocs == MAX_PROCS)
        abort();
    started++;
    procs[nprocs].alive = 1;
    procs[nprocs].killed = 0;
    point();   /* the program runs, and the interpreter does not know its PID yet */
    r->codeTerminate = 76 + nprocs;
    r->codeResult = 0;
    return 0;
}

APIRET DosWaitChild(ULONG a, ULONG o, RESULTCODES *r, ULONG *p, ULONG pid)
{
    ULONG i = pid - 76;
    (void)a, (void)o;
    point();
    if (i == 0 || i > nprocs || !procs[i].alive) {
        printf("DosWaitChild of a program that does not run: %u\n", pid);
        prueba_fallas++;
        return 128;
    }
    if (sig_in_line && !procs[i].killed)
        awaited_after_signal = 1;   /* it could run for ever */
    procs[i].alive = 0;
    waited++;
    *p = pid;
    r->codeTerminate = procs[i].killed ? 3 : 0;
    r->codeResult = 0;
    point();
    return 0;
}

APIRET DosKillProcess(ULONG a, ULONG pid)
{
    ULONG i = pid - 76;
    (void)a;
    if (i == 0 || i > nprocs)
        abort();
    procs[i].killed = 1;
    return 0;
}

APIRET DosQueryCurrentDisk(ULONG *d, ULONG *map)
{
    point();
    *d = 5;
    *map = 0;
    point();
    return 0;
}

APIRET DosQueryCurrentDir(ULONG d, char *b, ULONG *cb)
{
    (void)d, (void)cb;
    point();
    b[0] = 0;
    point();
    return 0;
}

APIRET DosSetCurrentDir(const char *d)
{
    (void)d;
    point();
    point();
    return 0;
}

APIRET DosSetDefaultDisk(ULONG d)
{
    (void)d;
    point();
    point();
    return 0;
}

APIRET DosSearchPath(ULONG f, const char *p, const char *name, char *b, ULONG cb)
{
    (void)f, (void)p, (void)cb;
    point();
    strcpy(b, "E:\\");
    strcat(b, name);
    point();
    return strcmp(name, "NOEXISTE.EXE") == 0 ? 2 : 0;
}

static int like(const char *p, const char *s)
{
    if (strcmp(p, "*.*") == 0)
        return 1;
    for (; *p; p++, s++) {
        if (*p == '*') {
            do
                if (like(p + 1, s))
                    return 1;
            while (*s++);
            return 0;
        }
        if (*s == 0 || (*p != '?' && *p != *s))
            return 0;
    }
    return *s == 0;
}

/* Up to *count entries from find_pos: a search keeps a position, and a delete
 * moves nothing (Spec H10SH, 4.2). */
static APIRET next_entries(UCHAR *b, ULONG cb, ULONG *count)
{
    const char *cut = strrchr(find_spec, '\\') + 1;
    ULONG n = 0, at = 0, last = 0, d = (ULONG)(cut - find_spec);
    for (; find_pos < MAX_FILES && n < *count; find_pos++) {
        FILE_ *f = &files[find_pos];
        ULONG l;
        if (f->name[0] == 0 || strncmp(f->name, find_spec, d) != 0 || strchr(f->name + d, '\\') != 0
            || !like(cut, f->name + d) || (f->attr & 0x16u & ~find_attr) != 0)
            continue;
        l = strlen(f->name + d);
        if (at + FF_NAME + l + 1 > cb)
            break;
        memset(b + at, 0, FF_NAME);
        *(unsigned short *)(b + at + FF_WDATE) = 0x5D9E;
        *(ULONG *)(b + at + FF_SIZE) = f->len;
        *(ULONG *)(b + at + FF_ATTR) = f->attr;
        b[at + FF_CCH] = (UCHAR)l;
        memcpy(b + at + FF_NAME, f->name + d, l + 1);
        if (n != 0)
            *(ULONG *)(b + last + FF_NEXT) = at - last;
        last = at;
        at += (FF_NAME + l + 1 + 3) & ~3u;
        n++;
    }
    *count = n;
    return n == 0 ? 18 : 0;
}

APIRET DosFindFirst(const char *s, ULONG *hdir, ULONG attr, void *b, ULONG cb, ULONG *count, ULONG level)
{
    APIRET rc;
    (void)level;
    point();
    disk_calls++;
    if (*hdir != HDIR_CREATE || searches != 0)
        abort();
    full(s, find_spec);
    find_attr = attr;
    find_pos = 0;
    rc = next_entries(b, cb, count);
    if (rc == 0) {
        searches++;
        *hdir = 7;
    }
    point();
    return rc;
}

APIRET DosFindNext(ULONG hdir, void *b, ULONG cb, ULONG *count)
{
    APIRET rc;
    point();
    if (hdir != 7 || searches != 1)
        abort();
    rc = find_next_rc != 0 ? find_next_rc : next_entries(b, cb, count);
    point();
    return rc;
}

APIRET DosFindClose(ULONG hdir)
{
    point();
    if (hdir != 7 || searches != 1)
        abort();
    searches--;
    point();
    return 0;
}

APIRET DosDelete(const char *name)
{
    FILE_ *f;
    APIRET rc;
    point();
    changes++;
    logf_("DEL %s\n", name);
    f = find_file(name);
    rc = f == 0 ? 2 : f->attr & 0x10u ? 5 : f->del_rc;
    if (rc == 0)
        drop_file(f);
    point();
    return rc;
}

APIRET DosMove(const char *a, const char *b)
{
    FILE_ *f;
    point();
    changes++;
    logf_("MOVE %s %s\n", a, b);
    f = find_file(a);
    if (f != 0)
        full(b, f->name);
    point();
    return f != 0 ? 0 : 2;
}

APIRET DosCreateDir(const char *d, void *ea)
{
    int there;
    point();
    if (ea != 0)
        abort();
    changes++;
    logf_("MD %s\n", d);
    there = find_file(d) != 0;
    if (!there)
        add_file(d, 0x10, "", 0);
    point();
    return there ? 5 : 0;
}

APIRET DosDeleteDir(const char *d)
{
    FILE_ *f;
    point();
    changes++;
    logf_("RD %s\n", d);
    f = find_file(d);
    if (f != 0)
        drop_file(f);
    point();
    return f != 0 ? 0 : 3;
}

APIRET DosQuerySysInfo(ULONG a, ULONG b, void *v, ULONG cb)
{
    (void)a, (void)b, (void)cb;
    point();
    ((ULONG *)v)[0] = 20;
    ((ULONG *)v)[1] = 45;
    point();
    return 0;
}

APIRET DosSetExceptionHandler(EXCEPTIONREGISTRATIONRECORD *r)
{
    (void)r;
    return 0;
}

APIRET DosUnsetExceptionHandler(EXCEPTIONREGISTRATIONRECORD *r)
{
    (void)r;
    return 0;
}

APIRET DosSetSignalExceptionFocus(ULONG f, ULONG *t)
{
    (void)f, (void)t;
    return 0;
}

APIRET DosAcknowledgeSignalException(ULONG s)
{
    (void)s;
    return 0;
}

void DosExit(ULONG a, ULONG r)
{
    (void)a, (void)r;
    longjmp(ended, 1);
}

/* --- Sessions --------------------------------------------------------------- */

/* A new disk, and no failure asked for. */
static void prepare(void)
{
    ULONG i;
    for (i = 0; i < MAX_FILES; i++)
        if (files[i].name[0] != 0)
            drop_file(&files[i]);
    sig_at = fail_at = read_error_at = 0;
    sig_reads = console_parts = 0;
    find_next_rc = seek_rc = dup_rc = 0;
}

static void session_n(const char *s, ULONG n)
{
    ULONG h, i;
    memset(handles, 0, sizeof handles);
    memset(procs, 0, sizeof procs);
    handles[0].kind = H_IN;
    handles[1].kind = H_OUT;
    handles[2].kind = H_ERR;
    npositions = nprocs = started = waited = searches = 0;
    out_len = err_len = all_len = script_reads = script_pos = 0;
    out[0] = err[0] = all[0] = log_[0] = 0;
    calls = file_writes = changes = disk_calls = after_signal = 0;
    sig_seen = sig_in_line = awaited_after_signal = 0;
    script = s;
    script_len = n;
    /* The state of a new process. */
    in_have = in_pos = 0;
    echo_commands = 0;
    interrupted = 0;
    child_pid[0] = child_pid[1] = 0;
    if (setjmp(ended) == 0)
        h10sh_main();
    for (h = 3; h < MAX_HANDLES; h++)
        CHECK_EQ(handles[h].kind, H_FREE);
    CHECK_EQ(handles[0].kind, H_IN);
    CHECK_EQ(handles[1].kind, H_OUT);
    CHECK_EQ(handles[2].kind, H_ERR);
    CHECK_EQ(searches, 0);
    for (i = 1; i <= nprocs; i++)
        CHECK(!procs[i].alive);
    CHECK(!awaited_after_signal);
    CHECK_EQ(after_signal, 0);
}

static void session(const char *s)
{
    session_n(s, strlen(s));
}

static int said(const char *s)
{
    return strstr(all, s) != 0;
}

static ULONG times(const char *t, const char *s)
{
    ULONG n = 0;
    while ((t = strstr(t, s)) != 0) {
        n++;
        t++;
    }
    return n;
}

static ULONG files_in(const char *dir)
{
    ULONG i, n = 0;
    for (i = 0; i < MAX_FILES; i++)
        n += files[i].name[0] != 0 && strncmp(files[i].name, dir, strlen(dir)) == 0;
    return n;
}

static void many(ULONG n)
{
    char b[40];
    ULONG i;
    for (i = 0; i < n; i++) {
        sprintf(b, "E:\\D\\F%03u.TXT", i);
        add_file(b, 0x20, "x", 1);
    }
}

/* --- The defects of 0.1 (Spec H10SH, 2.2 and 2.3) ---------------------------- */

static void bug_025_append_that_fails(void)
{
    prepare();
    add_file("E:\\SAL.TXT", 0x20, "uno", 3);
    seek_rc = 25;
    session("ECHO hola >> E:\\SAL.TXT\r\nECHO next\r\n");
    CHECK(said("H10SH: cannot open E:\\SAL.TXT: error 25\r\n"));
    CHECK(said("\r\nnext\r\n"));
}

static void bug_026_set_without_room(void)
{
    static char fill[MAX_ENV - 12];
    static char old[MAX_ENV];
    char path[] = "PATH=E:\\";
    char *initial[] = {path, fill, 0};
    char **previous = environ;

    prepare();
    memset(fill, 'a', sizeof fill - 1);
    fill[0] = 'X';
    fill[1] = '=';
    environ = initial;
    env_init();
    memcpy(old, env, sizeof env);
    session("SET PATH=D:\\;E:\\\r\nSET PATH\r\n");
    CHECK(said("H10SH: SET PATH=D:\\;E:\\: error 8\r\n"));
    CHECK(said("SET PATH\r\nPATH=E:\\\r\n"));
    CHECK(memcmp(old, env, sizeof env) == 0);
    /* One that fits, one that is removed, and an empty environment. */
    session("SET PATH=C:\\\r\nSET PATH\r\nSET X=\r\nSET PATH=\r\nSET\r\nSET A=1\r\nSET\r\n");
    CHECK(said("SET PATH\r\nPATH=C:\\\r\n"));
    CHECK(said("[E:\\]SET\r\n[E:\\]SET A=1\r\n[E:\\]SET\r\nA=1\r\n"));
    environ = previous;
}

static void i15_s1_signal_during_type(void)
{
    static char big[MAX_DATA];
    ULONG i;
    memset(big, 't', sizeof big);
    for (i = 1; i < 90; i++) {
        prepare();
        add_file("E:\\BIG.TXT", 0x20, big, sizeof big);
        sig_at = i;
        session("TYPE E:\\BIG.TXT\r\nECHO uno\r\nECHO dos\r\n");
        CHECK(said("]ECHO uno\r\n") && said("]ECHO dos\r\n"));
        CHECK(said("\r\ndos\r\n") || said("H10SH: interrupted\r\n"));
    }
    /* In the second read of the file, the third one is not made. */
    prepare();
    add_file("E:\\BIG.TXT", 0x20, big, sizeof big);
    session("TYPE E:\\BIG.TXT\r\n");
    CHECK(out_len > sizeof big);
    for (i = 1; i < calls; i++) {
        prepare();
        add_file("E:\\BIG.TXT", 0x20, big, sizeof big);
        sig_at = i;
        session("TYPE E:\\BIG.TXT\r\n");
        if (out_len > 5000 && out_len < sizeof big)
            break;
    }
    CHECK(out_len > 5000 && out_len < sizeof big);
    CHECK(said("H10SH: interrupted\r\n"));
}

static void i15_s2_output_that_is_lost(void)
{
    prepare();
    fail_at = 1;
    fail_mode = F_ZERO;
    session("ECHO hola > E:\\SAL.TXT\r\nECHO next\r\n");
    CHECK_EQ(times(all, "H10SH: write: error 112\r\n"), 1);
    CHECK_EQ(file_writes, 1);
    CHECK(said("\r\nnext\r\n"));
}

static void i15_s3_signal_while_a_program_starts(void)
{
    ULONG i, n, ended_ = 0, not_started = 0;
    prepare();
    session("PROG\r\nECHO next\r\n");
    n = calls;
    CHECK_EQ(started, 1);
    for (i = 1; i <= n; i++) {
        prepare();
        sig_at = i;
        session("PROG\r\nECHO next\r\n");
        ended_ += said("codeTerminate=3");
        not_started += started == 0;
        CHECK(started == 1 || said("H10SH: interrupted\r\n"));
    }
    CHECK(ended_ >= 2);
    CHECK(not_started != 0);
}

static void line_too_long(void)
{
    static char s[3000];
    ULONG n;
    /* 512 bytes fit; one more does not. The name of the cut line exists. */
    for (n = 511; n <= 1600; n = n < 514 ? n + 1 : n + 543) {
        prepare();
        memset(s, 0, sizeof s);
        memset(s, 'A', n);
        memcpy(s, "ECHO ", 5);
        strcpy(s + n, "\r\nECHO next\r\n");
        session(s);
        CHECK_EQ(said("H10SH: line too long\r\n"), n > 512);
        CHECK(said("\r\nnext\r\n"));
        memcpy(s, "DEL  ", 5);
        session(s);
        CHECK_EQ(changes, n <= 512);
        CHECK_EQ(said("cannot find"), 0);   /* no part of it is another command */
    }
    /* The last line, without LF. */
    s[600] = 0;
    session(s);
    CHECK_EQ(changes, 0);
    CHECK(said("H10SH: line too long\r\n"));
    /* A read that fails in the middle of a line. */
    prepare();
    memset(s, ' ', sizeof s);
    strcpy(s + 500, "\r\nDEL E:\\ABCDEF.TXT\r\n");
    read_error_at = 2;
    session(s);
    CHECK_EQ(changes, 0);
    CHECK(said("H10SH: read: error 21\r\n"));
}

/* --- DEL --------------------------------------------------------------------- */

static void del_one_name(void)
{
    prepare();
    add_file("E:\\A.TXT", 0x20, "x", 1);
    add_file("E:\\RO.TXT", 0x21, "x", 1);
    add_file("E:\\DIR", 0x10, "", 0);
    session("DEL A.TXT\r\nerase A.TXT\r\nDEL RO.TXT\r\nDEL DIR\r\n");
    CHECK(strcmp(log_, "DEL A.TXT\nDEL A.TXT\nDEL RO.TXT\nDEL DIR\n") == 0);
    CHECK(strcmp(err, "H10SH: DEL A.TXT: error 2\r\nH10SH: DEL RO.TXT: error 5\r\nH10SH: DEL DIR: error 5\r\n") == 0);
}

static void del_patterns(void)
{
    static const ULONG sizes[] = {0, 1, 64, 65, 200};
    ULONG i;
    for (i = 0; i < 5; i++) {
        prepare();
        many(sizes[i]);
        add_file("E:\\D\\OTRO.DAT", 0x20, "", 0);
        add_file("E:\\D\\FDIR.TXT", 0x10, "", 0);
        add_file("E:\\D\\FHID.TXT", 0x22, "", 0);
        add_file("E:\\D\\FSYS.TXT", 0x24, "", 0);
        session("DEL E:\\D\\F*.TXT\r\nECHO next\r\n");
        CHECK_EQ(changes, sizes[i]);
        CHECK_EQ(files_in("E:\\D\\"), 4);
        CHECK(strcmp(err, sizes[i] == 0 ? "H10SH: DEL E:\\D\\F*.TXT: error 18\r\n" : "") == 0);
        CHECK(said("\r\nnext\r\n"));
    }
}

static void del_errors_in_the_middle(void)
{
    char longdir[320], s[700];
    static const APIRET rcs[] = {5, 32, 21, 1};
    ULONG i;
    for (i = 0; i < 4; i++) {
        prepare();
        many(70);
        files[10].del_rc = rcs[i];
        files[66].del_rc = 5;
        session("DEL E:\\D\\F*\r\nECHO next\r\n");
        sprintf(s, "H10SH: DEL E:\\D\\F010.TXT: error %u\r\n", rcs[i]);
        CHECK(said(s));
        CHECK_EQ(files_in("E:\\D\\"), i < 2 ? 2 : 60);
        CHECK_EQ(times(err, "\r\n"), i < 2 ? 2 : 1);
        CHECK(said("\r\nnext\r\n"));
    }
    /* The search fails after the first answer. */
    prepare();
    many(70);
    find_next_rc = 21;
    session("DEL E:\\D\\F*\r\n");
    CHECK_EQ(files_in("E:\\D\\"), 6);
    CHECK(said("H10SH: DEL E:\\D\\F*: error 21\r\n"));
    /* 206: E:\ and 247 bytes, \, and names of 8 and of 9 bytes: 260 with the zero, and 261. */
    prepare();
    memset(longdir, 'L', sizeof longdir);
    memcpy(longdir, "E:\\", 3);
    strcpy(longdir + 250, "\\");
    sprintf(s, "%sAB.TXTXX", longdir);
    add_file(s, 0x20, "", 0);
    sprintf(s, "%sABC.TXTXX", longdir);
    add_file(s, 0x20, "", 0);
    sprintf(s, "%sA", longdir);
    add_file(s, 0x20, "", 0);
    sprintf(s, "DEL %sA*\r\n", longdir);
    session(s);
    CHECK_EQ(changes, 2);
    CHECK_EQ(times(err, "error 206\r\n"), 1);
    CHECK(said("ABC.TXTXX: error 206\r\n"));
}

static void del_all_asks(void)
{
    static const struct { const char *answer; int yes; } a[] = {
        {"Y\r\n", 1}, {"y\r\n", 1}, {"yes\r\n", 1}, {"N\r\n", 0}, {"\r\n", 0}, {" Y\r\n", 0}, {"n\r\n", 0},
    };
    static const char *specs[] = {"E:\\D\\*", "E:\\D\\*.*"};
    static char s[1200];
    ULONG i, k;
    for (k = 0; k < 2; k++)
        for (i = 0; i < 7; i++) {
            prepare();
            many(3);
            sprintf(s, "DEL %s\r\n%sECHO next\r\n", specs[k], a[i].answer);
            session(s);
            CHECK_EQ(files_in("E:\\D\\"), a[i].yes ? 0 : 3);
            CHECK_EQ(changes, a[i].yes ? 3 : 0);
            sprintf(s, "H10SH: delete all files of %s (Y/N)?%s", specs[k], a[i].answer);
            CHECK(said(s));
            CHECK(said("\r\nnext\r\n"));
        }
    /* The end of the input, a line too long, a read that fails. */
    prepare();
    many(3);
    session("DEL E:\\D\\*");
    CHECK_EQ(changes, 0);
    strcpy(s, "DEL E:\\D\\*\r\n");
    memset(s + 12, 'Y', 600);
    strcpy(s + 612, "\r\nECHO next\r\n");
    session(s);
    CHECK_EQ(changes, 0);
    CHECK(said("H10SH: line too long\r\n") && said("\r\nnext\r\n"));
    /* With <, 87 and nothing is opened. */
    session("DEL E:\\D\\* < E:\\D\\F000.TXT\r\nECHO next\r\n");
    CHECK_EQ(changes + disk_calls, 0);
    CHECK(said("H10SH: DEL E:\\D\\*: error 87\r\n") && !said("(Y/N)"));
    /* With >, the question and the answer stay on the console, and N makes no file. */
    session("DEL E:\\D\\* > E:\\LOG\r\nN\r\nECHO next\r\n");
    CHECK_EQ(changes + disk_calls, 0);
    CHECK(said("(Y/N)?N\r\n"));
    /* A pattern of some files does not ask. */
    session("DEL E:\\D\\F*.*\r\n");
    CHECK_EQ(changes, 3);
    CHECK(!said("(Y/N)"));
}

/* --- REN, MD and RD ------------------------------------------------------------ */

static void ren_targets(void)
{
    static const char *const good[][2] = {
        {"A.TXT B.TXT", "MOVE A.TXT B.TXT\n"},
        {"E:A.TXT B.TXT", "MOVE E:A.TXT E:B.TXT\n"},
        {"\\A.TXT B.TXT", "MOVE \\A.TXT \\B.TXT\n"},
        {"E:\\SUB\\A.TXT   B.TXT", "MOVE E:\\SUB\\A.TXT E:\\SUB\\B.TXT\n"},
        {"E:/SUB/A.TXT\tB.TXT", "MOVE E:/SUB/A.TXT E:/SUB/B.TXT\n"},
        {"..\\A.TXT B.TXT", "MOVE ..\\A.TXT ..\\B.TXT\n"},
        {"E:\\SUB DIR2", "MOVE E:\\SUB E:\\DIR2\n"},
        /* "." and ".." are refused only as a whole last part. */
        {"A. B.", "MOVE A. B.\n"},
        {"E:\\SUB\\..A ..B", "MOVE E:\\SUB\\..A E:\\SUB\\..B\n"},
        {"A.. .B", "MOVE A.. .B\n"},
    };
    static const char *const bad[] = {
        "", "A.TXT", "A.TXT B.TXT C.TXT", "A.TXT E:B.TXT", "A.TXT \\B.TXT", "A.TXT SUB/B.TXT",
        "A.TXT ..\\B.TXT", "A*.TXT B.TXT", "A.TXT B?.TXT", "E:\\SUB\\ X", "E: X", ".. X", "E:\\SUB\\. X",
        "A.TXT ..", "A.TXT .", ". X", "E:\\SUB\\.. X", "E:.. X",
    };
    static char s[700];
    ULONG i;
    for (i = 0; i < sizeof good / sizeof good[0]; i++) {
        prepare();
        sprintf(s, "%s %s\r\n", i % 2 ? "RENAME" : "REN", good[i][0]);
        session(s);
        CHECK(strcmp(log_, good[i][1]) == 0);
        sprintf(s, "H10SH: REN %s: error 2\r\n", good[i][0]);
        CHECK(strcmp(err, s) == 0);
    }
    for (i = 0; i < sizeof bad / sizeof bad[0]; i++) {
        prepare();
        sprintf(s, "REN %s\r\nECHO next\r\n", bad[i]);
        session(s);
        CHECK_EQ(changes + disk_calls, 0);
        CHECK(strstr(err, ": error 87\r\n") != 0 && times(err, "\r\n") == 1);
    }
    /* 260 bytes with the zero go to the call; 261 do not. */
    for (i = 0; i < 2; i++) {
        prepare();
        memset(s, 'L', sizeof s);
        memcpy(s, "REN E:\\", 7);
        strcpy(s + 4 + 250, i == 0 ? "\\A 12345678\r\n" : "\\A 123456789\r\n");
        session(s);
        CHECK_EQ(changes, i == 0);
        CHECK(strstr(err, i == 0 ? ": error 2\r\n" : ": error 206\r\n") != 0);
    }
}

static void md_rd_and_word_counts(void)
{
    static const char *const names[] = {"DEL", "ERASE", "MD", "MKDIR", "RD", "RMDIR"};
    static const char *const called[] = {"DEL", "DEL", "MD", "MD", "RD", "RD"};
    char s[200];
    ULONG i;
    prepare();
    session("MD E:\\N\r\nMKDIR E:\\N\r\nRD E:\\N\r\nrmdir E:\\N\r\n");
    CHECK(strcmp(log_, "MD E:\\N\nMD E:\\N\nRD E:\\N\nRD E:\\N\n") == 0);
    CHECK(strcmp(err, "H10SH: MD E:\\N: error 5\r\nH10SH: RD E:\\N: error 3\r\n") == 0);
    for (i = 0; i < 6; i++) {
        sprintf(s, "%s\r\n%s A.TXT B.TXT\r\nPROG | %s A\r\n", names[i], names[i], names[i]);
        session(s);
        CHECK_EQ(changes + disk_calls + started, 0);
        sprintf(s, "H10SH: %s: error 87\r\nH10SH: %s A.TXT B.TXT: error 87\r\n"
                   "H10SH: an internal command cannot be used in a pipe\r\n", called[i], called[i]);
        CHECK(strcmp(err, s) == 0);
    }
}

/* --- A write that fails, at every write of every command ------------------------ */

static void setup(void)
{
    static const char text[] = "0123456789";
    prepare();
    add_file("E:\\D", 0x10, "", 0);
    many(5);
    add_file("E:\\T.TXT", 0x20, text, 10);
    add_file("E:\\D\\R.TXT", 0x21, "", 0);
}

static void writes_that_fail(void)
{
    static const char *const cmds[] = {"ECHO hola", "TYPE E:\\T.TXT", "DIR E:\\D", "SET", "VER", "CD"};
    static char good[MAX_DATA];
    char s[200], msg[80];
    ULONG c, i, m, n, good_len;
    for (c = 0; c < 6; c++) {
        sprintf(s, "%s > E:\\OUT\r\nECHO next\r\n", cmds[c]);
        setup();
        session(s);
        n = file_writes;
        good_len = find_file("E:\\OUT")->len;
        memcpy(good, find_file("E:\\OUT")->data, good_len);
        CHECK(n != 0);
        CHECK(strcmp(err, "") == 0);
        for (m = F_ERROR; m <= F_95; m++)
            for (i = 1; i <= n; i++) {
                FILE_ *f;
                setup();
                fail_at = i;
                fail_mode = m;
                session(s);
                f = find_file("E:\\OUT");
                CHECK(memcmp(good, f->data, f->len) == 0);
                CHECK(said("\r\nnext\r\n"));
                if (m == F_PART) {
                    CHECK(f->len == good_len && err_len == 0);
                    continue;
                }
                CHECK_EQ(file_writes, i);   /* nothing more on handle 1 */
                CHECK(f->len < good_len);
                strcpy(msg, m == F_ERROR ? "H10SH: write: error 29\r\n"
                       : m == F_ZERO ? "H10SH: write: error 112\r\n" : "H10SH: interrupted\r\n");
                CHECK(strcmp(err, msg) == 0);
            }
    }
}

/* A refused command does not apply its redirections: the files of the test keep
 * their bytes, and no file is made (criterion 6). */
static void refused_before_redirections(void)
{
    static const char *const cmds[] = {
        "DEL", "DEL A B", "ERASE A B", "DEL E:\\D\\* < E:\\T.TXT", "MD", "MD A B", "MKDIR A B", "RD", "RD A B", "RMDIR A B",
        "REN", "REN E:\\T.TXT", "RENAME E:\\T.TXT A B", "REN E:\\T.TXT E:\\U.TXT", "REN E:\\T* U.TXT", "REN E:\\T.TXT ..",
        "TYPE", "SET =A", "SET BIG=", "DIR ", "REN E:\\",
    };
    static const char *const redirs[] = {"> E:\\KEEP", ">> E:\\KEEP", "> E:\\NEW", ">> E:\\NEW", "< E:\\KEEP > E:\\NEW"};
    static char s[900], fill[8000], big[300];
    ULONG c, k, n = sizeof cmds / sizeof cmds[0];
    char *initial[] = {fill, 0}, **previous = environ;
    memset(fill, 'a', sizeof fill - 1);
    fill[1] = '=';
    memset(big, 'L', sizeof big - 1);
    environ = initial;
    for (c = 0; c < n; c++)
        for (k = 0; k < 5; k++) {
            FILE_ *f;
            setup();
            add_file("E:\\KEEP", 0x20, "keep", 4);
            /* The last three have a long argument: no room (8), and 206 twice. */
            sprintf(s, "%s%s%s %s\r\nECHO next\r\n", cmds[c], c >= n - 3 ? big : "", c == n - 1 ? "\\A X" : "", redirs[k]);
            session(s);
            CHECK_EQ(changes + disk_calls + file_writes, 0);
            f = find_file("E:\\KEEP");
            CHECK(f != 0 && f->len == 4 && memcmp(f->data, "keep", 4) == 0);
            CHECK(find_file("E:\\NEW") == 0);
            CHECK_EQ(times(err, "\r\n"), 1);
            CHECK(strstr(err, c < n - 3 ? ": error 87\r\n" : c == n - 3 ? ": error 8\r\n" : ": error 206\r\n") != 0);
            CHECK(said("\r\nnext\r\n"));
        }
    environ = previous;
    /* Control: the same redirection of an accepted command empties the file. */
    setup();
    add_file("E:\\KEEP", 0x20, "keep", 4);
    session("MD E:\\N > E:\\KEEP\r\n");
    CHECK_EQ(find_file("E:\\KEEP")->len, 0);
}

/* A part of a write and a signal at every point: session() requires that no
 * write of the command starts after the signal (D-355, 5). */
static void parts_and_signals(void)
{
    static const char *const cmds[] = {"ECHO hola", "TYPE E:\\T.TXT", "DIR E:\\D", "VER", "CD"};
    static char good[MAX_DATA];
    char s[200], echo[60];
    ULONG c, i, k, n, w, good_len, cut = 0;
    for (c = 0; c < 5; c++) {
        sprintf(s, "%s > E:\\OUT\r\nECHO next\r\n", cmds[c]);
        setup();
        session(s);
        w = file_writes;
        good_len = find_file("E:\\OUT")->len;
        memcpy(good, find_file("E:\\OUT")->data, good_len);
        for (k = 1; k <= w; k++) {
            setup();
            fail_at = k;
            fail_mode = F_PART;
            session(s);
            n = calls;
            for (i = 1; i <= n; i++) {
                FILE_ *f;
                setup();
                fail_at = k;
                fail_mode = F_PART;
                sig_at = i;
                session(s);
                f = find_file("E:\\OUT");
                CHECK(f != 0);
                if (f == 0)
                    continue;
                CHECK(f->len <= good_len && memcmp(good, f->data, f->len) == 0);
                /* Without a message, the output is whole. */
                CHECK(f->len == good_len || said("H10SH: interrupted\r\n"));
                CHECK(!said("H10SH: write"));
                cut += file_writes == k && f->len < good_len;
            }
        }
    }
    /* A signal in the last write leaves nothing undone, so there is no message. */
    for (i = n = 0; i <= n; i++) {
        setup();
        sig_at = i;   /* 0: no signal */
        session("ECHO hola > E:\\OUT\r\n");
        if (i == 0)
            n = calls;
        CHECK(!said("H10SH: interrupted") == (find_file("E:\\OUT") != 0 && find_file("E:\\OUT")->len == 6));
    }
    CHECK(cut != 0);   /* the signal came with the part, and the rest was not written */
    /* The prompt, the echo and the diagnostics are finished, also after a signal. */
    for (c = 0; c < 5; c++) {
        static char whole[2000];
        sprintf(s, "%s\r\nNOEXISTE\r\nECHO next\r\n", cmds[c]);
        sprintf(echo, "[E:\\]%s\r\n", cmds[c]);
        setup();
        session(s);
        strcpy(whole, all);
        setup();
        console_parts = 1;
        session(s);
        CHECK(strcmp(whole, all) == 0);
        n = calls;
        for (i = 1; i <= n; i++) {
            setup();
            console_parts = 1;
            sig_at = i;
            session(s);
            CHECK(said(echo) && said("[E:\\]NOEXISTE\r\n") && said("[E:\\]ECHO next\r\n"));
            CHECK(said("H10SH: cannot find NOEXISTE: error 2\r\n") || said("H10SH: interrupted\r\n"));
            CHECK_EQ(times(err, "H10SH: "), times(err, "\r\n"));
        }
    }
}

/* --- A signal at every point ------------------------------------------------------ */

static void signal_at_every_point(void)
{
    static const char *const cmds[] = {
        "ECHO hola", "ECHO hola > E:\\OUT", "ECHO hola >> E:\\T.TXT", "TYPE E:\\T.TXT", "TYPE E:\\NO", "DIR E:\\D",
        "DIR E:\\D > E:\\OUT", "SET", "VER", "CD", "CD E:\\D", "E:", "DEL E:\\T.TXT", "DEL E:\\D\\F*", "DEL E:\\D\\*",
        "REN E:\\T.TXT U.TXT", "MD E:\\N", "RD E:\\D", "PROG a b", "PROG < E:\\T.TXT > E:\\OUT", "NOEXISTE", "NOP",
        "PROG a | PROG b", "PROG a < E:\\T.TXT | PROG b > E:\\OUT", "PROG | NOP", "NOP | PROG", "PROG | NOEXISTE",
        "", "ECHO a | PROG",
    };
    char s[300], echo[120];
    ULONG c, i, n, mode, points = 0, undone;
    for (c = 0; c < sizeof cmds / sizeof cmds[0]; c++) {
        sprintf(s, "%s\r\nY\r\nECHO dos\r\nECHO tres\r\n", cmds[c]);
        setup();
        session(s);
        n = calls;
        CHECK(!said("interrupted"));
        for (mode = 0; mode < 3; mode++)
            for (i = 1; i <= n; i++) {
                setup();
                sig_at = i;
                sig_reads = (int)mode;
                session(s);
                CHECK(sig_seen);
                /* No line that was read is lost: each one is echoed, and only the one with the
                 * signal can stay undone, with a message. */
                sprintf(echo, "%s\r\n", cmds[c]);
                CHECK(said(echo) && said("Y\r\n") && said("ECHO dos\r\n") && said("ECHO tres\r\n"));
                undone = !said("ECHO dos\r\ndos\r\n");
                undone += !said("ECHO tres\r\ntres\r\n");
                CHECK(undone <= 1);
                CHECK(undone == 0 || said("H10SH: interrupted\r\n"));
                CHECK(times(err, "H10SH: interrupted\r\n") <= 1);
                points++;
            }
    }
    printf("signal_at_every_point: %u sesiones\n", points);
}

/* One DosDelete is finished, and no other one starts. */
static void signal_during_del(void)
{
    ULONG i, n, seen_partial = 0;
    prepare();
    many(70);
    session("DEL E:\\D\\F*\r\nECHO next\r\n");
    n = calls;
    for (i = 1; i <= n; i++) {
        ULONG left;
        prepare();
        many(70);
        sig_at = i;
        session("DEL E:\\D\\F*\r\nECHO next\r\n");
        left = files_in("E:\\D\\");
        CHECK_EQ(changes, 70 - left);
        CHECK(left == 0 || said("H10SH: interrupted\r\n"));
        seen_partial += left != 0 && left != 70;
    }
    CHECK(seen_partial >= 69 * 2);
}

/* The question, with the script given line by line, as a keyboard does. */
static void signal_at_the_question(void)
{
    ULONG i, mode, first = 0, last = 0;
    char s[1100];
    /* 512 bytes to the end of the first line, so that the answer is another read. */
    memset(s, ' ', sizeof s);
    memcpy(s, "DEL E:\\D\\*", 10);
    strcpy(s + 510, "\r\nY\r\n");
    prepare();
    many(3);
    session(s);
    CHECK_EQ(changes, 3);
    CHECK_EQ(script_reads, 3);
    for (mode = 0; mode < 3; mode++)
        for (i = 1; i < 60; i++) {
            prepare();
            many(3);
            sig_at = i;
            sig_reads = (int)mode;
            session(s);
            if (changes == 0) {
                CHECK(said("H10SH: interrupted\r\n"));
                first = first == 0 ? i : first;
                last = i;
            }
        }
    /* From the echo of the command to the end of the read of the answer, without a gap. */
    for (i = first; i <= last; i++) {
        prepare();
        many(3);
        sig_at = i;
        session(s);
        CHECK_EQ(changes, 0);
    }
    CHECK(last - first > 10);
}

/* A line in two reads, and a signal in the second: no part is lost. */
static void signal_in_a_line_of_two_reads(void)
{
    char s[1100];
    ULONG i, mode, n;
    memset(s, 'x', sizeof s);
    memcpy(s, "ECHO ", 5);
    strcpy(s + 300, "\r\nECHO ");
    s[307] = 'z';
    strcpy(s + 600, "\r\nECHO next\r\n");
    prepare();
    session(s);
    n = calls;
    CHECK_EQ(times(out, "ECHO z"), 1);
    for (mode = 0; mode < 3; mode++)
        for (i = 1; i <= n; i++) {
            prepare();
            sig_at = i;
            sig_reads = (int)mode;
            session(s);
            CHECK_EQ(times(out, "[E:\\]ECHO z"), 1);
            CHECK_EQ(times(out, "[E:\\]ECHO "), 3);
            CHECK(!said("cannot find"));
        }
}

/* --- What does not change ----------------------------------------------------------- */

static void other_behaviour(void)
{
    prepare();
    session("VER\r\nEXIT\r\nECHO not reached\r\n");
    CHECK(strcmp(all, "[E:\\]VER\r\nH10SH 0.2 (os2sel4), OS/2 version 20.45\r\n[E:\\]EXIT\r\n") == 0);
    session("DIR E:\\NO*\r\nECHO\r\nPROG");
    CHECK(strcmp(all, "[E:\\]DIR E:\\NO*\r\nH10SH: DIR E:\\NO*: error 18\r\n[E:\\]ECHO\r\n\r\n[E:\\]PROG\r\n[E:\\]\r\n")
          == 0);
    /* A redirection of the pipe that fails is said. */
    dup_rc = 4;
    session("PROG | PROG\r\n");
    CHECK(said("H10SH: pipe: error 4\r\n"));
    CHECK_EQ(started, 0);
}

int main(void)
{
    PRUEBA(bug_025_append_that_fails);
    PRUEBA(bug_026_set_without_room);
    PRUEBA(i15_s1_signal_during_type);
    PRUEBA(i15_s2_output_that_is_lost);
    PRUEBA(i15_s3_signal_while_a_program_starts);
    PRUEBA(line_too_long);
    PRUEBA(del_one_name);
    PRUEBA(del_patterns);
    PRUEBA(del_errors_in_the_middle);
    PRUEBA(del_all_asks);
    PRUEBA(ren_targets);
    PRUEBA(md_rd_and_word_counts);
    PRUEBA(writes_that_fail);
    PRUEBA(refused_before_redirections);
    PRUEBA(parts_and_signals);
    PRUEBA(signal_at_every_point);
    PRUEBA(signal_during_del);
    PRUEBA(signal_at_the_question);
    PRUEBA(signal_in_a_line_of_two_reads);
    PRUEBA(other_behaviour);
    prepare();
    return PRUEBA_FIN();
}
