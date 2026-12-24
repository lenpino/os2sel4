/*
 * H10C.EXE (Spec H10, H10c; D-347, 9, and the provisional rules of H10c):
 * the guest of the image h10c, run once by the startup list from the bootfs,
 * in A and B. The keys come from the test (scripts/h10c_teclas.py: QMP in A,
 * VNC on 127.0.0.1 in B). Every case that waits for keys first writes its
 * marker, «S0 H10C.<case> cb=<n>» or «S0 H10C.<case> wait=1»; the test sends
 * the keys of that case after it. Results go to handle 1 (COM1), one
 * «S0 H10C.<case> <field>=<value>» line per datum, with the bytes read in
 * hexadecimal. The echo of the console goes to COM1 too, between them.
 *
 * Reader threads only call the API and keep the result: thread 1 writes
 * every line, because lib/s0.c builds each line in one shared buffer.
 *
 * With an argument, H10C.EXE is the child of the cases of the end of a
 * process (test/h10c/README.md): «child_edit», «child_read» or
 * «child_partial».
 *
 * After its cases it runs D:\H10LEE.EXE (the binary of R1, for the contrast
 * with ArcaOS) and D:\H10SH.EXE, each with DosExecPgm (EXEC_SYNC), and ends
 * with «S0 H10C.fin ok=1».
 *
 * Signatures and constants: docs/fuentes.md, the rows of test/s0/lib/s0.h,
 * of H10 R1 (test/h10/h10.h) and «Firmas de 32 bits del subconjunto»
 * (guest/h6/text32.h).
 */

#include "h10.h"
#include "text32.h"

#define BUF_MAX 600u
#define FILLER 0xEEu
#define MARK_WAIT(c) s0_dec((c), "wait", 1)

static unsigned char buf[BUF_MAX];
static char objname[80];

/* --- One read, by thread 1 -------------------------------------------------------- */

/* The bytes go in one field «bytes», or, beyond 128 bytes, in fields of
 * 128 bytes named by their offset («b000», «b128», ...): one line of
 * lib/s0.c holds at most 600 characters. */
static void print_read(const char *c, APIRET rc, ULONG got, const unsigned char *b)
{
    static const char *const names[] = { "b000", "b128", "b256", "b384", "b512" };
    ULONG off;

    s0_dec(c, "rc", rc);
    s0_dec(c, "pcb", got);
    if (got == NADA || got > BUF_MAX)
        return;
    if (got <= 128) {
        s0_bytes(c, "bytes", b, got);
        return;
    }
    for (off = 0; off < got; off += 128)
        s0_bytes(c, names[off / 128], b + off, got - off < 128 ? got - off : 128);
}

/* Writes the marker cb=<n>, reads h once and writes the result. */
static APIRET read_h(const char *c, ULONG h, ULONG cb)
{
    ULONG got = NADA;
    APIRET rc;

    s0_llenar(buf, FILLER, sizeof buf);
    s0_dec(c, "cb", cb);
    rc = DosRead(h, buf, cb, &got);
    print_read(c, rc, got, buf);
    return rc;
}

/* --- Reader threads ---------------------------------------------------------------- */

static struct {
    ULONG delay;        /* ms before the call */
    ULONG cb;
    ULONG got;
    APIRET rc;
    unsigned char b[BUF_MAX];
    unsigned char key[KBDKEYINFO_CB];
    const char *write;  /* a DosWrite instead of a read */
} t2;

static void __syscall thread_read(ULONG arg)
{
    (void)arg;
    if (t2.delay != 0)
        DosSleep(t2.delay);
    t2.got = NADA;
    t2.rc = DosRead(0, t2.b, t2.cb, &t2.got);
}

static void __syscall thread_key(ULONG arg)
{
    (void)arg;
    if (t2.delay != 0)
        DosSleep(t2.delay);
    t2.rc = KbdCharIn(t2.key, IO_WAIT, 0);
}

static void __syscall thread_write(ULONG arg)
{
    ULONG n = 0;

    (void)arg;
    DosSleep(t2.delay);
    while (t2.write[n] != 0)
        n++;
    t2.rc = DosWrite(1, t2.write, n, &n);
}

static ULONG start_thread(void (__syscall *fn)(ULONG), ULONG delay, ULONG cb)
{
    ULONG tid = 0;

    s0_llenar(&t2, 0, sizeof t2);
    s0_llenar(t2.b, FILLER, sizeof t2.b);
    t2.delay = delay;
    t2.cb = cb;
    if (DosCreateThread(&tid, fn, 0, CREATE_READY | STACK_COMMITTED, 16384) != 0)
        return 0;
    return tid;
}

static void join(ULONG tid)
{
    DosWaitThread(&tid, DCWW_WAIT);
}

/* --- The rules of D-347 (1) and the provisional rules ------------------------------- */

static void rules(void)
{
    read_h("r1.abc", 0, 128);
    read_h("r2.backspace", 0, 128);
    read_h("r3.esc", 0, 128);
    read_h("r4.ctrlz", 0, 128);
    read_h("r4.after", 0, 128);
    read_h("r5.empty", 0, 128);
    read_h("r6.tab", 0, 128);
    read_h("r7.short", 0, 4);
    read_h("r7.next", 0, 128);         /* no keys: the rest comes at once */
    read_h("r8.zero", 0, 0);
    read_h("r8.next", 0, 128);         /* no keys */
    read_h("r9.exact", 0, 6);
    read_h("r9.next", 0, 128);         /* waits for a new line */
    read_h("r10.split_cr", 0, 3);
    read_h("r10.lf", 0, 128);          /* no keys */
    /* Ctrl+Z after the first character [PROV]. */
    read_h("z1.abc_ctrlz", 0, 128);
    read_h("z2.abc_ctrlz_def", 0, 128);
    read_h("z3.two_bytes", 0, 2);
    read_h("z3.rest", 0, 2);           /* no keys */
    read_h("z3.after", 0, 2);          /* waits: no CR LF was added */
    /* Other control characters and keys without a character [PROV]. */
    read_h("c1.controls", 0, 128);
    read_h("c2.backspace_ctrl", 0, 128);
    read_h("c3.tab_row_edge", 0, 128);
    /* The provisional limit of 437 bytes (D-347, 2). */
    read_h("l1.436", 0, 440);
    read_h("l2.437", 0, 440);
    read_h("l3.438", 0, 440);
    read_h("l4.limit_backspace", 0, 440);
    read_h("l5.limit_controls", 0, 440);
}

/* --- Arbitration (D-347, 6) ------------------------------------------------------------ */

static void arbitration(void)
{
    ULONG tid, got = NADA;
    APIRET rc;

    /* Two threads reading at once: thread 2 first. */
    tid = start_thread(thread_read, 0, 128);
    DosSleep(300);
    s0_llenar(buf, FILLER, sizeof buf);
    MARK_WAIT("a1.two_threads");
    rc = DosRead(0, buf, 128, &got);
    join(tid);
    print_read("a1.thread2", t2.rc, t2.got, t2.b);
    print_read("a1.thread1", rc, got, buf);

    /* DosRead first, then KbdCharIn: the key read waits for the line. */
    tid = start_thread(thread_key, 300, 0);
    s0_llenar(buf, FILLER, sizeof buf);
    got = NADA;
    MARK_WAIT("a2.read_then_key");
    rc = DosRead(0, buf, 128, &got);
    join(tid);
    print_read("a2.read", rc, got, buf);
    s0_dec("a2.key", "rc", t2.rc);
    s0_bytes("a2.key", "info", t2.key, KBDKEYINFO_CB);

    /* KbdCharIn first, then DosRead: the first key goes to KbdCharIn. */
    tid = start_thread(thread_key, 0, 0);
    DosSleep(300);
    s0_llenar(buf, FILLER, sizeof buf);
    got = NADA;
    MARK_WAIT("a3.key_then_read");
    rc = DosRead(0, buf, 128, &got);
    join(tid);
    s0_dec("a3.key", "rc", t2.rc);
    s0_bytes("a3.key", "info", t2.key, KBDKEYINFO_CB);
    print_read("a3.read", rc, got, buf);

    /* A write from another thread during a pending read is served. */
    tid = start_thread(thread_write, 300, 0);   /* t2.write is read after the delay */
    t2.write = "H10C OUTPUT DURING THE READ\r\n";
    s0_llenar(buf, FILLER, sizeof buf);
    got = NADA;
    MARK_WAIT("a4.write_during_read");
    rc = DosRead(0, buf, 128, &got);
    join(tid);
    s0_dec("a4.write", "rc", t2.rc);
    print_read("a4.read", rc, got, buf);
}

/* --- Ownership (D-347, 7): the end of a thread and of a process ------------------------ */

static ULONG exec_child(const char *mode, ULONG flags, RESULTCODES *r)
{
    static const char name[] = "D:\\H10C.EXE";
    char args[40];
    char *d = args;
    const char *s = name;

    while ((*d++ = *s++) != 0)
        ;
    s = mode;
    while ((*d++ = *s++) != 0)
        ;
    *d = 0;
    s0_llenar(objname, 0, sizeof objname);
    r->codeTerminate = r->codeResult = NADA;
    return DosExecPgm(objname, sizeof objname, flags, args, 0, r, name);
}

static void ownership(void)
{
    RESULTCODES r;
    ULONG pid = 0;
    APIRET rc;

    /* The end of a thread while it edits a line: the child's thread 2 ends
     * the process while thread 1 edits; the line is dropped. */
    rc = exec_child("child_edit", EXEC_SYNC, &r);
    s0_dec("o1.child_edit", "exec_rc", rc);
    s0_hex("o1.child_edit", "code_terminate", r.codeTerminate);
    read_h("o1.after", 0, 128);

    /* The end of a process with a pending read: the parent kills it. */
    rc = exec_child("child_read", EXEC_ASYNCRESULT, &r);
    s0_dec("o2.child_read", "exec_rc", rc);
    DosSleep(5000);   /* the child writes its marker and gets its keys first */
    s0_dec("o2.child_read", "kill_rc", DosKillProcess(DKP_PROCESS, r.codeTerminate));
    s0_dec("o2.child_read", "wait_rc", DosWaitChild(DCWA_PROCESS, DCWW_WAIT, &r, &pid, r.codeTerminate));
    read_h("o2.after", 0, 128);

    /* A finished line partly consumed stays in the session after the end of
     * the process that read it. */
    rc = exec_child("child_partial", EXEC_SYNC, &r);
    s0_dec("o3.child_partial", "exec_rc", rc);
    read_h("o3.rest", 0, 128);          /* no keys */
}

static ULONG child(const char *mode)
{
    s0_ini("H10CK");
    if (s0_es(mode, "child_read")) {
        read_h("child_read", 0, 128);
        return 0;
    }
    if (s0_es(mode, "child_partial")) {
        read_h("child_partial", 0, 2);
        return 0;
    }
    return 1;
}

/* child_edit: thread 1 edits a line; thread 2 ends the process after 2 s. */
static void __syscall thread_exit(ULONG arg)
{
    (void)arg;
    DosSleep(2000);
    DosExit(EXIT_PROCESS, 7);
}

static ULONG child_edit(void)
{
    ULONG tid = 0, got;

    s0_ini("H10CK");
    if (DosCreateThread(&tid, thread_exit, 0, CREATE_READY | STACK_COMMITTED, 16384) != 0)
        return 1;
    s0_dec("child_edit", "cb", 128);
    DosRead(0, buf, 128, &got);
    s0_dec("child_edit", "returned", 1);   /* must not be written */
    return 0;
}

/* --- Rights of the handles ------------------------------------------------------------ */

static void rights(void)
{
    static const char text[] = "line of the file\r\n";
    ULONG h, hr, hw, action, n, mode, i, dup = 0xFFFFFFFFu;

    for (i = 0; i < 3; i++) {
        mode = NADA;
        s0_dec("h.fhstate", "rc", DosQueryFHState(i, &mode));
        s0_hex("h.fhstate", "mode", mode);
    }
    read_h("h1.read_handle1", 1, 128);
    read_h("h2.read_handle2", 2, 128);
    s0_dec("h3.dup", "rc", DosDupHandle(0, &dup));
    mode = NADA;
    s0_dec("h3.dup", "fhstate_rc", DosQueryFHState(dup, &mode));
    s0_hex("h3.dup", "fhstate", mode);
    read_h("h3.read_dup", dup, 128);
    s0_dec("h3.dup", "write_rc", DosWrite(dup, "H10C DUP WRITE\r\n", 16, &n));
    DosClose(dup);
    /* A file opened for reading reads and does not write; for writing, the reverse. */
    s0_dec("h4.file", "create_rc", h10_write_file("C:\\H10C.TXT", text, sizeof text - 1));
    s0_dec("h4.file_read", "open_rc",
           DosOpen("C:\\H10C.TXT", &h, &action, 0, FILE_NORMAL, OPEN_ACTION_OPEN_IF_EXISTS,
                   OPEN_SHARE_DENYNONE | OPEN_ACCESS_READONLY, 0));
    s0_dec("h4.file_read", "write_rc", DosWrite(h, "x", 1, &n));
    read_h("h4.file_read", h, 128);
    DosClose(h);
    s0_dec("h5.file_write", "open_rc",
           DosOpen("C:\\H10C.TXT", &h, &action, 0, FILE_NORMAL, OPEN_ACTION_OPEN_IF_EXISTS,
                   OPEN_SHARE_DENYNONE | OPEN_ACCESS_WRITEONLY, 0));
    s0_dec("h5.file_write", "write_rc", DosWrite(h, "x", 1, &n));
    read_h("h5.file_write", h, 128);
    DosClose(h);
    /* The ends of a pipe, each with its rights. */
    s0_dec("h6.pipe", "create_rc", DosCreatePipe(&hr, &hw, 512));
    s0_dec("h6.pipe", "write_on_read_end_rc", DosWrite(hr, "x", 1, &n));
    read_h("h6.read_on_write_end", hw, 128);
    s0_dec("h6.pipe", "write_rc", DosWrite(hw, text, sizeof text - 1, &n));
    read_h("h6.read", hr, 128);
    DosClose(hr);
    DosClose(hw);
}

/* --- Standard input redirected: no console discipline --------------------------------- */

static void redirected(void)
{
    static const char raw[] = "ab\x08" "c\x1b\x1a\x01\r\nxyz";
    ULONG saved = 0xFFFFFFFFu, zero = 0, h, hr, hw, action, n;

    s0_dec("i.save", "rc", DosDupHandle(0, &saved));
    /* A file. */
    s0_dec("i1.file", "create_rc", h10_write_file("C:\\H10CIN.TXT", raw, sizeof raw - 1));
    s0_dec("i1.file", "open_rc",
           DosOpen("C:\\H10CIN.TXT", &h, &action, 0, FILE_NORMAL, OPEN_ACTION_OPEN_IF_EXISTS,
                   OPEN_SHARE_DENYNONE | OPEN_ACCESS_READONLY, 0));
    zero = 0;
    s0_dec("i1.file", "dup_rc", DosDupHandle(h, &zero));
    DosClose(h);
    read_h("i1.read", 0, 100);
    read_h("i1.end", 0, 100);
    /* A pipe. */
    s0_dec("i2.pipe", "create_rc", DosCreatePipe(&hr, &hw, 512));
    s0_dec("i2.pipe", "write_rc", DosWrite(hw, raw, sizeof raw - 1, &n));
    DosClose(hw);
    zero = 0;
    s0_dec("i2.pipe", "dup_rc", DosDupHandle(hr, &zero));
    DosClose(hr);
    read_h("i2.read", 0, 100);
    read_h("i2.end", 0, 100);
    zero = 0;
    s0_dec("i.restore", "rc", DosDupHandle(saved, &zero));
    DosClose(saved);
    read_h("i3.console_again", 0, 128);
}

/* --- H10LEE and H10SH ------------------------------------------------------------------- */

static void run(const char *c, const char *path)
{
    char a[32];
    char *d = a;
    const char *s = path;
    RESULTCODES r;
    APIRET rc;

    while ((*d++ = *s++) != 0)
        ;
    *d = 0;
    s0_llenar(objname, 0, sizeof objname);
    r.codeTerminate = r.codeResult = NADA;
    rc = DosExecPgm(objname, sizeof objname, EXEC_SYNC, a, 0, &r, path);
    s0_dec(c, "exec_rc", rc);
    s0_texto(c, "objname", objname, sizeof objname - 1);
    s0_hex(c, "code_terminate", r.codeTerminate);
    s0_hex(c, "code_result", r.codeResult);
}

/*
 * Around H10LEE.EXE only (Spec H10, «Expectations that change in d2»): d10
 * sends Ctrl+C with no process holding the focus, so rule 3 sends KILLPROC
 * to every OS/2 process of the session, this one included. This handler
 * continues only XCPT_SIGNAL of type 3, so that H10SH.EXE still runs; any
 * other exception goes on with the search. It does not take the focus.
 */
static volatile ULONG lee_signals, lee_type;

static ULONG __syscall lee_handler(EXCEPTIONREPORTRECORD *r, EXCEPTIONREGISTRATIONRECORD *reg, void *ctx,
                                   void *disp)
{
    (void)reg;
    (void)ctx;
    (void)disp;
    if (r->ExceptionNum != XCPT_SIGNAL || r->ExceptionInfo[0] != XCPT_SIGNAL_KILLPROC)
        return XCPT_CONTINUE_SEARCH;
    lee_signals++;
    lee_type = r->ExceptionInfo[0];
    return XCPT_CONTINUE_EXECUTION;
}

/* run("lee") with the handler; the record is on the stack and leaves the
 * chain after. The signal comes when DosExecPgm returns (rule 4). */
static void run_lee(void)
{
    EXCEPTIONREGISTRATIONRECORD reg;

    reg.prev_structure = 0;
    reg.ExceptionHandler = lee_handler;
    lee_signals = 0;
    lee_type = 0;
    s0_dec("lee", "set_rc", DosSetExceptionHandler(&reg));
    run("lee", "D:\\H10LEE.EXE");
    s0_dec("lee", "signals", lee_signals);
    s0_dec("lee", "signal_type", lee_type);
    s0_dec("lee", "unset_rc", DosUnsetExceptionHandler(&reg));
}

ULONG __syscall sonda(const S0_ENTRADA *e)
{
    const char *p = s0_args(e->linea);
    char mode[20];

    h10_word(&p, mode, sizeof mode);
    if (s0_es(mode, "child_edit"))
        return child_edit();
    if (mode[0] != 0)
        return child(mode);
    s0_ini("H10C");
    rules();
    arbitration();
    ownership();
    rights();
    redirected();
    run_lee();
    run("sh", "D:\\H10SH.EXE");
    s0_dec("fin", "ok", 1);
    return 0;
}
