/* LBO.EXE (Spec SB, 3.1 to 3.3; test/lbo/README.md): the baseline seen by OS/2
 * programs, for os2sel4 only (B). The same schedule, loads and records as the
 * native programs of test/lbm/, with Dos* calls: the probe is the program that
 * the image starts, and the load is its child («LBO c»). os2sel4 has no shared
 * memory yet, so each one keeps and writes its own records. The load writes
 * after its last phase and ends; a second thread of the probe waits for that
 * end, so the schedule makes no extra call; then the probe writes.
 *
 * E: is the FAT volume, C: is ram and D: the bootfs. Times are the counter of
 * the processor shifted right 10 bits (clock_k), 32 bits: they wrap after more
 * than 20 minutes.
 *   LB B <base> <clock_k of the base>
 *   LB L <operation> <bytes> <start> <end>    as test/lbm/lbcarga.c
 *   LB P <start> <before> <after>             as test/lbm/lbsonda.c
 * in hexadecimal, on COM1. The start is counted from the base, every 20 ms of
 * the counter, whose frequency is measured against QSV_MS_COUNT for the
 * schedule only; the host uses the frequency that time writes on COM2.
 */

#include "h10pc.h"

extern ULONG clock_k(void);
#pragma aux clock_k = \
    0x0F 0x31                    /* rdtsc */ \
    0x0F 0xAC 0xD0 0x0A          /* shrd eax, edx, 10 */ \
    __value [__eax] __modify [__edx];

#define SELF "D:\\LBO.EXE"     /* the current directory is C:\, without a PATH */
#define LOADS 2048u
#define PROBES 32768u
#define WRITE_BYTES 65536u
#define READ_BYTES 16384u
#define FILE_WRITES 16u      /* 1 MB */
#define FILE_READS 256u      /* 4 MB */
#define RAM_BYTES 16384u
#define PIECE 512u
#define PERIOD_MS 20u
#define CONFIG "E:\\LB.CFG"
#define STACK 0x4000u
#define OBJ_FLAGS (PAG_READ | PAG_WRITE | PAG_COMMIT)

typedef struct {
    ULONG op, bytes, start, end;
} LOAD;
typedef struct {
    ULONG start, before, after;
} PROBE;

/* Of the load */
static LOAD *loads;
static ULONG n_loads, lost_loads, failed, failed_rc;
/* Of the probe: written by its second thread when the load ends */
static volatile ULONG done;
static ULONG wait_rc;
static RESULTCODES result;

static UCHAR *data;
static char line[4096];
static ULONG used;

/* --- The configuration: «<probe> <idle s> <write calls> <read calls>» --- */

static char probe;
static ULONG idle_s, writes, reads;

static ULONG config(void)
{
    static char text[64], w[16];
    const char *p = text;
    ULONG h, action, n = 0;
    APIRET rc = DosOpen(CONFIG, &h, &action, 0, FILE_NORMAL, OPEN_ACTION_OPEN_IF_EXISTS, OPEN_R_DENYNONE, 0);

    if (rc != 0)
        return rc;
    rc = DosRead(h, text, sizeof text - 1, &n);
    DosClose(h);
    h10_word(&p, w, sizeof w);
    probe = w[0];
    h10_word(&p, w, sizeof w);
    idle_s = h10_num(w);
    h10_word(&p, w, sizeof w);
    writes = h10_num(w);
    h10_word(&p, w, sizeof w);
    reads = h10_num(w);
    return rc;
}

/* --- The load -------------------------------------------------------------- */

static void record(char op, ULONG bytes, ULONG start, APIRET rc)
{
    ULONG end = clock_k();

    if (rc != 0 && failed == 0) {
        failed_rc = rc;
        failed = (ULONG)op;
    }
    if (n_loads == LOADS) {
        lost_loads++;
        return;
    }
    loads[n_loads].op = (ULONG)op;
    loads[n_loads].bytes = bytes;
    loads[n_loads].start = start;
    loads[n_loads].end = end;
    n_loads++;
}

static ULONG open_file(const char *path, ULONG flags, ULONG mode)
{
    ULONG h = 0, action, t = clock_k();
    APIRET rc = DosOpen(path, &h, &action, 0, FILE_NORMAL, flags, mode, 0);

    record('o', 0, t, rc);
    return h;
}

static void close_file(ULONG h)
{
    ULONG t = clock_k();

    record('c', 0, t, DosClose(h));
}

static void write_call(ULONG h, char op)
{
    ULONG n = 0, t = clock_k();
    APIRET rc = DosWrite(h, data, WRITE_BYTES, &n);

    record(op, WRITE_BYTES, t, rc != 0 ? rc : n != WRITE_BYTES);
}

static void idle(ULONG ms)
{
    ULONG t = clock_k();

    record('i', 0, t, DosSleep(ms));
}

/* --- Output, in lines of at most 60 bytes ------------------------------------ */

static void flush_lines(void)
{
    ULONG n;

    if (used != 0)
        DosWrite(1, line, used, &n);
    used = 0;
}

static void text(const char *s)
{
    while (*s)
        line[used++] = *s++;
}

static void hex(ULONG v)
{
    int n = 28;

    line[used++] = ' ';
    while (n > 0 && (v >> n) == 0)
        n -= 4;
    for (; n >= 0; n -= 4)
        line[used++] = "0123456789abcdef"[(v >> n) & 0xFu];
}

static void end_line(void)
{
    text("\r\n");
    if (used > sizeof line - 80)
        flush_lines();
}

static ULONG fail(const char *step, ULONG v)
{
    flush_lines();
    text("LB FALLA ");
    text(step);
    hex(v);
    end_line();
    flush_lines();
    return 1;
}

/* --- The phases of the load --- */

static ULONG load(void)
{
    static char path[] = "E:\\W00.DAT";
    ULONG h, i, n, t, pos;
    APIRET rc = DosAllocMem((void **)&loads, LOADS * sizeof *loads, OBJ_FLAGS);

    if (rc != 0)
        return fail("loads", rc);
    idle(idle_s * 1000u);
    h = open_file("E:\\P.DAT", OPEN_ACTION_CREATE_IF_NEW, OPEN_RW_DENYNONE);
    write_call(h, 'p');
    close_file(h);
    idle(1000);
    for (i = 0; i < writes && failed == 0; i++) {
        if (i % FILE_WRITES == 0) {
            if (i != 0)
                close_file(h);
            path[4] = (char)('0' + i / FILE_WRITES / 10u % 10u);
            path[5] = (char)('0' + i / FILE_WRITES % 10u);
            h = open_file(path, OPEN_ACTION_CREATE_IF_NEW, OPEN_RW_DENYNONE);
        }
        write_call(h, 'w');
    }
    if (writes != 0)
        close_file(h);
    idle(1000);
    h = open_file("E:\\R4MB.DAT", OPEN_ACTION_OPEN_IF_EXISTS, OPEN_R_DENYNONE);
    for (i = 0; i < reads && failed == 0; i++) {
        if (i != 0 && i % FILE_READS == 0) {
            t = clock_k();
            rc = DosSetFilePtr(h, 0, FILE_BEGIN, &pos);
            record('k', 0, t, rc);
        }
        n = 0;
        t = clock_k();
        rc = DosRead(h, data, READ_BYTES, &n);
        record('r', READ_BYTES, t, rc != 0 ? rc : n != READ_BYTES);
    }
    close_file(h);
    idle(1000);
    if (failed != 0)
        return fail("load", failed_rc << 8 | failed);
    for (i = 0; i < n_loads; i++) {
        text("LB L");
        hex(loads[i].op);
        hex(loads[i].bytes);
        hex(loads[i].start);
        hex(loads[i].end);
        end_line();
        /* The probe and the counter still run, and COM1 stops everybody while it
         * sends: about 45 ms for a piece, with a wait in which they read the clock.
         * One long write would look like the stop of I-8. */
        if (used >= 512u) {
            flush_lines();
            DosSleep(1);
        }
    }
    text("LB L fin n=");
    text(pc_dec(n_loads));
    text(" perdidos=");
    text(pc_dec(lost_loads));
    end_line();
    flush_lines();
    return 0;
}

/* --- The probe ----------------------------------------------------------------- */

static PROBE *records;
static ULONG file, pipe_r, pipe_w, position;

static APIRET prepare(void)
{
    ULONG action, n = 0, pos;
    APIRET rc = 0;

    if (probe == 't')
        return DosCreatePipe(&pipe_r, &pipe_w, 512);
    if (probe == 'r' || probe == 'q') {
        rc = DosOpen("C:\\PS.DAT", &file, &action, 0, FILE_NORMAL, OPEN_ACTION_CREATE_IF_NEW, OPEN_RW_DENYNONE, 0);
        if (rc == 0)
            rc = DosWrite(file, data, RAM_BYTES, &n);
        if (rc == 0)
            rc = DosSetFilePtr(file, 0, FILE_BEGIN, &pos);
    }
    return rc;
}

/* s: the wait is the operation; q: a query of the position, which touches no volume. */
static APIRET operate(void)
{
    ULONG h, action, n = 0;
    UCHAR byte = 0x5A;
    APIRET rc = 0;

    if (probe == 't') {
        rc = DosWrite(pipe_w, &byte, 1, &n);
        if (rc == 0)
            rc = DosRead(pipe_r, &byte, 1, &n);
    } else if (probe == 'r') {
        rc = DosRead(file, data, PIECE, &n);
    } else if (probe == 'd') {
        rc = DosOpen(CONFIG, &h, &action, 0, FILE_NORMAL, OPEN_ACTION_OPEN_IF_EXISTS, OPEN_R_DENYNONE, 0);
        if (rc == 0)
            rc = DosClose(h);
    } else if (probe == 'q') {
        rc = DosSetFilePtr(file, 0, FILE_CURRENT, &n);
    }
    return rc;
}

/* clock_k units in 20 ms, between two changes of QSV_MS_COUNT 2 s apart. */
static ULONG measure_period(void)
{
    ULONG ms, m0, m1, t0, t1;

    ms = h10_ms();
    while ((m0 = h10_ms()) == ms)
        ;
    t0 = clock_k();
    DosSleep(2000);
    ms = h10_ms();
    while ((m1 = h10_ms()) == ms)
        ;
    t1 = clock_k();
    return (t1 - t0) / (m1 - m0) * PERIOD_MS;
}

/* Second thread: it sleeps in os2 until the load ends. */
static void __syscall wait_load(ULONG pid)
{
    ULONG ended;

    wait_rc = DosWaitChild(DCWA_PROCESS, DCWW_WAIT, &result, &ended, pid);
    done = 1;
    DosExit(EXIT_THREAD, 0);
}

static ULONG measure(void)
{
    static char failed_name[PC_FAIL], letter[] = "?";
    ULONG base, period, start = 1, n = 0, lost = 0, i, tid, h, action;
    RESULTCODES r;
    APIRET rc;

    rc = config();
    if (rc != 0)
        return fail("config", rc);
    rc = DosAllocMem((void **)&records, PROBES * sizeof *records, OBJ_FLAGS);
    if (rc != 0)
        return fail("records", rc);
    rc = prepare();
    if (rc != 0)
        return fail("prepare", rc);
    period = measure_period();
    rc = pc_exec(EXEC_ASYNCRESULT, SELF, "c", &r, failed_name, sizeof failed_name);
    if (rc != 0)
        return fail("exec", rc);
    rc = DosCreateThread(&tid, wait_load, r.codeTerminate, CREATE_READY | STACK_COMMITTED, STACK);
    if (rc != 0)
        return fail("thread", rc);
    base = clock_k();
    while (!done) {
        ULONG before = clock_k(), due = base + start * period, k;

        if (probe == 'n') {
            DosSleep(1000);
            continue;
        }
        if ((long)(due - before) > 0)
            DosSleep(((due - before) * PERIOD_MS + period - 1u) / period);
        if (probe != 's')
            before = clock_k();
        rc = operate();
        if (rc != 0)
            return fail("operation", rc);
        if (n < PROBES) {
            records[n].start = start;
            records[n].before = before;
            records[n++].after = clock_k();
        } else {
            lost++;
        }
        if (probe == 'r' && (position += PIECE) == RAM_BYTES) {
            position = 0;
            DosSetFilePtr(file, 0, FILE_BEGIN, &k);
        }
        /* The next start not yet covered; the host counts those skipped. */
        k = (clock_k() - base) / period + 1u;
        start = k > start ? k : start + 1u;
    }
    if (wait_rc != 0)
        return fail("wait", wait_rc);
    if (result.codeTerminate != 0 || result.codeResult != 0)
        return fail("child", result.codeTerminate << 16 | result.codeResult);
    /* The counter writes its lines on COM2 and renames the mark. */
    rc = DosOpen("C:\\FIN", &h, &action, 0, FILE_NORMAL, OPEN_ACTION_CREATE_IF_NEW, OPEN_RW_DENYNONE, 0);
    if (rc != 0)
        return fail("mark", rc);
    DosClose(h);
    for (;;) {
        rc = DosOpen("C:\\FINC", &h, &action, 0, FILE_NORMAL, OPEN_ACTION_OPEN_IF_EXISTS, OPEN_R_DENYNONE, 0);
        if (rc == 0)
            break;
        DosSleep(1000);
    }
    DosClose(h);
    letter[0] = probe;
    text("LB P inicio sonda=");
    text(letter);
    text(" base_k=");
    text(pc_dec(base));
    text(" periodo_k=");
    text(pc_dec(period));
    end_line();
    for (i = 0; i < n; i++) {
        text("LB P");
        hex(records[i].start);
        hex(records[i].before);
        hex(records[i].after);
        end_line();
    }
    text("LB P fin n=");
    text(pc_dec(n));
    text(" perdidos=");
    text(pc_dec(lost));
    end_line();
    flush_lines();
    /* files writes its stamps on COM2 when the mark goes. */
    rc = DosDelete("C:\\FINC");
    if (rc != 0)
        return fail("delete", rc);
    text("LB OK B");
    end_line();
    flush_lines();
    return 0;
}

ULONG __syscall sonda(const S0_ENTRADA *e)
{
    static char w[16];
    const char *a = s0_args(e->linea);
    ULONG i;
    APIRET rc = DosAllocMem((void **)&data, WRITE_BYTES, OBJ_FLAGS);

    if (rc != 0)
        return fail("data", rc);
    for (i = 0; i < WRITE_BYTES; i++)
        data[i] = (UCHAR)(i % 251u + 1u);
    h10_word(&a, w, sizeof w);
    if (w[0] == 'c') {
        rc = config();
        return rc != 0 ? rc : load();
    }
    return measure();
}
