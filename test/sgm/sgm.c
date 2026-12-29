/*
 * SGM.EXE (Spec SG, R5; section 8, «Measurement of R5»): the guest of the
 * measurement image sgm, run once by the startup list from the bootfs. It is
 * for os2sel4 only, and writes its lines on COM1 (scripts/sgm.py).
 *
 *   SGM            the case of the buffers at the end of a page; then, for each
 *                  operation and each size, the other process asks during a
 *                  window, and this one deletes a file in the middle of it
 *   SGM ask <op>   the other process
 *
 * The other process calls one operation without stop, and keeps the longest time
 * between two answers and when it began. The operations are:
 *   o  DosQueryCurrentDisk, which os2 serves
 *   f  DosSetFilePtr on a file of the bootfs, which files serves without the disk
 *   n  none: it only reads the clock. Its longest time is the one in which it did
 *      not have the processor, with no server in its way.
 *
 * Times are in units of 1024 cycles of the time stamp counter, which is the same
 * for both processes: the machine has one processor. In 32 bits they pass 20
 * minutes. Under Fusion the counter advances in coarse steps (H9a R3, section
 * 6), so a time of a few milliseconds says nothing.
 */

#include "sg.h"

#define SELF "D:\\SGM.EXE"
#define WINDOW_K 12000000ul      /* about 3.5 s at 3.5 GHz */
#define BEFORE_MS 500ul          /* from the start of the other process to the delete */
#define PAGE 4096ul
#define OLD_DATE 0x1ECFu         /* 15 June 1995 */
#define OLD_TIME 0x528Fu

extern ULONG clock_k(void);
#pragma aux clock_k = \
    0x0F 0x31                    /* rdtsc */ \
    0x0F 0xAC 0xD0 0x0A          /* shrd eax, edx, 10 */ \
    __value [__eax] __modify [__edx];

/* --- The other process ------------------------------------------------------------- */

static ULONG ask(char op)
{
    static char name[] = "ask_x";
    ULONG h = 0, a, b, first, longest = 0, when = 0, calls = 0, errors = 0;

    s0_nombre("SGM");
    name[4] = op;
    if (op == 'f' && DosOpen(SELF, &h, &a, 0, FILE_NORMAL, OPEN_ACTION_OPEN_IF_EXISTS, OPEN_R_DENYNONE, 0) != 0) {
        s0_dec(name, "open_failed", 1);
        return 1;
    }
    first = b = clock_k();
    do {
        ULONG x, y;
        APIRET rc = 0;

        a = b;
        if (op == 'o')
            rc = DosQueryCurrentDisk(&x, &y);
        else if (op == 'f')
            rc = DosSetFilePtr(h, 0, FILE_CURRENT, &x);
        b = clock_k();
        calls++;
        errors += rc != 0;
        if (b - a > longest) {
            longest = b - a;
            when = a;
        }
    } while (b - first < WINDOW_K);
    s0_dec(name, "calls", calls);
    s0_dec(name, "errors", errors);
    s0_dec(name, "window_k", b - first);
    s0_dec(name, "longest_k", longest);
    s0_dec(name, "when_k", when);
    return 0;
}

/* --- The delete ---------------------------------------------------------------------- */

/* One window of the other process; size is the name of the file to delete, or "" for none. */
static void window(char op, const char *size)
{
    static char fail[PC_FAIL], file[] = "E:\\x00.DAT", args[] = "ask x", name[] = "del_x00";
    RESULTCODES r;
    ULONG pid, t0, t1;
    APIRET rc;

    args[4] = op;
    file[3] = name[4] = op;
    file[4] = name[5] = size[0] ? size[0] : '0';
    file[5] = name[6] = size[0] ? size[1] : '0';
    rc = pc_exec(EXEC_ASYNCRESULT, SELF, args, &r, fail, sizeof fail);
    if (rc != 0) {
        s0_dec(name, "exec_rc", rc);
        return;
    }
    pid = r.codeTerminate;
    DosSleep(BEFORE_MS);
    t0 = clock_k();
    rc = size[0] ? DosDelete(file) : 0;
    t1 = clock_k();
    DosWaitChild(DCWA_PROCESS, DCWW_WAIT, &r, &pid, pid);
    /* After the lines of the other process, which has ended. */
    s0_dec(name, "rc", rc);
    s0_dec(name, "start_k", t0);
    s0_dec(name, "time_k", t1 - t0);
}

/* --- Buffers at the end of a page (section 5, and 8, «Tests») ---------------------------- */

/*
 * Each size of the table with the buffer against the end of the only page of its object, so that one byte too
 * many is an exception; the byte before it is a guard. Size 100 has only the 24 bytes of the table inside.
 * The file is open only during the calls by handle: a set by path on an open file gives 32 (section 5).
 */
static void page_end(void)
{
    static const struct {
        const char *cb;
        ULONG n, inside, query, set;
    } t[] = {{"cb100", 100, 24, 0, 0}, {"cb25", 25, 25, 0, 0},   {"cb24", 24, 24, 0, 0},   {"cb23", 23, 23, 0, 0},
             {"cb22", 22, 22, 0, 0},   {"cb21", 21, 21, 111, 122}, {"cb12", 12, 12, 111, 122}, {"cb1", 1, 1, 111, 122},
             {"cb0", 0, 0, 111, 122}};
    unsigned char *b = 0, *at;
    ULONG h, action, i, k, bad = 0;
    FS3 f;

    if (h10_write_file("E:\\PAGE.TXT", "0123456789", 10) != 0 || DosAllocMem((void **)&b, PAGE, PAG_READ | PAG_WRITE | PAG_COMMIT) != 0) {
        s0_dec("page", "prepared", 0);
        return;
    }
    s0_llenar(&f, 0, sizeof f);
    f.wdate = OLD_DATE;
    f.wtime = OLD_TIME;
    for (i = 0; i < sizeof t / sizeof t[0]; i++) {
        for (k = 0; k < 4; k++) {
            static const char *const calls[] = {"page_query", "page_query_h", "page_set", "page_set_h"};
            ULONG want = k < 2 ? t[i].query : t[i].set, j;
            APIRET rc;

            at = b + PAGE - t[i].inside;
            s0_llenar(b, 0xA5, PAGE);
            if (k >= 2)
                for (j = 0; j < t[i].inside && j < sizeof f; j++)
                    at[j] = ((unsigned char *)&f)[j];
            if (k % 2 && DosOpen("E:\\PAGE.TXT", &h, &action, 0, FILE_NORMAL, OPEN_ACTION_OPEN_IF_EXISTS, OPEN_RW_DENYNONE, 0) != 0)
                bad++;
            if (k == 0)
                rc = DosQueryPathInfo("E:\\PAGE.TXT", 1, at, t[i].n);
            else if (k == 1)
                rc = DosQueryFileInfo(h, 1, at, t[i].n);
            else if (k == 2)
                rc = DosSetPathInfo("E:\\PAGE.TXT", 1, at, t[i].n, 0);
            else
                rc = DosSetFileInfo(h, 1, at, t[i].n);
            if (k % 2)
                DosClose(h);
            s0_dec(calls[k], t[i].cb, rc);
            bad += rc != want || at[-1] != 0xA5;
            /* The query wrote the size of the file, at its place, only if it succeeded. */
            if (k < 2 && t[i].inside >= 16)
                bad += (at[12] == 10) != (want == 0);
        }
    }
    s0_dec("page", "bad", bad);
}

ULONG __syscall sonda(const S0_ENTRADA *e)
{
    static const char ops[] = "nof";
    static const char *const sizes[] = {"", "01", "08", "32"};
    static char w[16];
    const char *a = s0_args(e->linea);
    ULONG i, k;

    h10_word(&a, w, sizeof w);
    if (s0_es(w, "ask")) {
        h10_word(&a, w, sizeof w);
        return ask(w[0]);
    }
    s0_nombre("SGM");
    page_end();
    for (i = 0; ops[i] != 0; i++)
        for (k = 0; k < sizeof sizes / sizeof sizes[0]; k++)
            window(ops[i], sizes[k]);
    s0_dec("fin", "ok", 1);
    return 0;
}
