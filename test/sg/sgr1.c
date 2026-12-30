/*
 * SGR1.EXE (Spec SG, R1): what ArcaOS does with the file management calls, on
 * a FAT16 volume attached as E:. No keys needed. One group per run:
 *   SGR1 <a|b|c|d|e|f|g|h|i|j|z> > C:\SGR1\<group>.TXT
 * Each group works in its own directory E:\SG<group>, which must not exist.
 * Synchronization with the second process uses C:\SGRDY.TMP and C:\SGGO.TMP.
 *   a  a file in use: each access and sharing mode, by this process and by
 *      another; delete, rename, move, query and set, then again after the close
 *   b  errors of DosDelete and DosForceDelete
 *   c  DosCreateDir
 *   d  DosDeleteDir: contents, current directories, searches
 *   e  DosMove of files and directories
 *   f  DosQueryPathInfo and DosQueryFileInfo: levels, buffers, handles
 *   g  DosSetPathInfo and DosSetFileInfo: dates, attributes, options, modes
 *   h  the date of the last write and ARCHIVE after each kind of use
 *   i  opens of read-only, hidden and system files, with replacement
 *   j  a search whose directory is removed or renamed
 *   z  a full root directory; it deletes what it creates
 * The probe records and assumes no outcome.
 */

#include "sg.h"

#define RDY "C:\\SGRDY.TMP"
#define GO "C:\\SGGO.TMP"
#define OLD_DATE 0x1ECFu   /* 15 June 1995 */
#define OLD_TIME 0x528Fu   /* 10:20:30 */
#define ANY 0x37u          /* every attribute in a search */

static char base[8] = "E:\\SGx\\";
static unsigned char fb[600], qb[600];
static char names[8][300];
static ULONG next_name;
static const char *self;

/* --- Helpers ---------------------------------------------------------------- */

/* The path of name in the directory of the group, in one of eight buffers. */
static const char *p(const char *name)
{
    char *o = names[next_name++ & 7];
    ULONG n = 0;
    const char *s = base;
    while (*s)
        o[n++] = *s++;
    while (*name && n < 299)
        o[n++] = *name++;
    o[n] = 0;
    return o;
}

/* The name of a case, a followed by b, in one of four buffers of its own:
 * h10_cat, which makes the names of the fields, reuses its buffers sooner. */
static const char *cn(const char *a, const char *b)
{
    static char buf[4][60];
    static ULONG next;
    char *o = buf[next++ & 3];
    ULONG n = 0;
    while (*a && n < sizeof buf[0] - 1)
        o[n++] = *a++;
    while (*b && n < sizeof buf[0] - 1)
        o[n++] = *b++;
    o[n] = 0;
    return o;
}

/* «<case> <field>=» of a call. */
#define RC(caso, campo, call) s0_dec(caso, campo, (call))

static void make(const char *name)
{
    APIRET rc = h10_write_file(name, "0123456789", 10);
    if (rc != 0) {
        s0_texto("prep", "make_failed", name, 260);
        s0_dec("prep", "rc", rc);
    }
}

static void mkdir(const char *name)
{
    APIRET rc = DosCreateDir(name, 0);
    if (rc != 0) {
        s0_texto("prep", "mkdir_failed", name, 260);
        s0_dec("prep", "rc", rc);
    }
}

/* The entry of name as a search gives it: APIRET, attributes, size, date. */
static APIRET entry(const char *name, ULONG *attr, ULONG *size, ULONG *date, ULONG *time)
{
    ULONG h = HDIR_CREATE, cnt = 1;
    APIRET rc = DosFindFirst(name, &h, ANY, fb, sizeof fb, &cnt, FIL_STANDARD);
    *attr = *size = *date = *time = NADA;
    if (rc == 0) {
        *attr = *(ULONG *)(fb + FF_ATTR);
        *size = *(ULONG *)(fb + FF_SIZE);
        *date = *(USHORT *)(fb + 12);
        *time = *(USHORT *)(fb + 14);
        DosFindClose(h);
    }
    return rc;
}

/* The state of name: whether a search finds it and, if so, its attributes, its
 * size and whether it keeps the date that dated() gave it. */
static void state(const char *caso, const char *campo, const char *name)
{
    ULONG a, s, d, t;
    APIRET rc = entry(name, &a, &s, &d, &t);
    s0_dec(caso, h10_cat(campo, "_find_rc"), rc);
    if (rc != 0)
        return;
    s0_hex4(caso, h10_cat(campo, "_attr"), a);
    s0_dec(caso, h10_cat(campo, "_size"), s);
    s0_dec(caso, h10_cat(campo, "_old_date"), d == OLD_DATE && t == OLD_TIME);
    s0_hex4(caso, h10_cat(campo, "_date"), d);
    s0_hex4(caso, h10_cat(campo, "_time"), t);
}

static void fill(FS3 *f, ULONG date, ULONG time, ULONG attr)
{
    s0_llenar(f, 0, sizeof *f);
    f->wdate = (USHORT)date;
    f->wtime = (USHORT)time;
    f->attr = attr;
}

static APIRET set(const char *name, ULONG date, ULONG time, ULONG attr)
{
    FS3 f;
    fill(&f, date, time, attr);
    return DosSetPathInfo(name, FIL_STANDARD, &f, sizeof f, 0);
}

/* A file of 10 bytes with the old date and the attributes attr. */
static void dated(const char *name, ULONG attr)
{
    APIRET rc;
    make(name);
    if ((rc = set(name, OLD_DATE, OLD_TIME, attr)) != 0)
        s0_dec("prep", "set_failed", rc);
}

static APIRET open_h(const char *name, ULONG attr, ULONG flags, ULONG mode, ULONG *h, ULONG *action)
{
    *h = *action = NADA;
    return DosOpen(name, h, action, 0, attr, flags, mode | OPEN_FLAGS_NOINHERIT, 0);
}

static APIRET open_it(const char *name, ULONG mode, ULONG *h)
{
    ULONG action;
    return open_h(name, FILE_NORMAL, OPEN_ACTION_OPEN_IF_EXISTS, mode, h, &action);
}

/* --- The second process ------------------------------------------------------- */

static int wait_file(const char *name, ULONG tenths)
{
    ULONG h, action;
    while (tenths-- > 0) {
        if (DosOpen(name, &h, &action, 0, FILE_NORMAL, OPEN_ACTION_OPEN_IF_EXISTS, OPEN_R_DENYNONE, 0) == 0) {
            DosClose(h);
            return 1;
        }
        DosSleep(100);
    }
    return 0;
}

static ULONG kid_pid;

/* Starts «SGR1 kid <args>» and waits until it says that it is ready. */
static void kid(const char *args)
{
    static char fail[PC_FAIL];
    RESULTCODES r;
    APIRET rc;
    DosDelete(RDY);
    DosDelete(GO);
    kid_pid = 0;
    rc = pc_exec(EXEC_ASYNCRESULT, self, h10_cat("kid ", args), &r, fail, sizeof fail);
    if (rc != 0) {
        s0_dec("kid", "exec_rc", rc);
        return;
    }
    kid_pid = r.codeTerminate;
    if (!wait_file(RDY, 200))
        s0_dec("kid", "not_ready", 1);
}

static void kid_end(void)
{
    RESULTCODES r;
    ULONG pid;
    if (kid_pid == 0)
        return;
    h10_write_file(GO, "g", 1);
    DosWaitChild(DCWA_PROCESS, DCWW_WAIT, &r, &pid, kid_pid);
    kid_pid = 0;
    DosDelete(RDY);
    DosDelete(GO);
}

/* kid o <mode> <file>...  opens the files, waits for GO and closes them
 * kid x <mode> <file>     the same, and ends without closing
 * kid d <directory>       makes it its current directory and waits */
static ULONG kid_main(const char *a)
{
    static char w[300];
    char what;
    ULONG mode = 0, h[8], n = 0, i;
    APIRET rc;
    s0_nombre("SGR1");
    h10_word(&a, w, sizeof w);
    what = w[0];
    if (what == 'd') {
        h10_word(&a, w, sizeof w);
        if ((rc = DosSetCurrentDir(w)) != 0)
            s0_dec("kid", "chdir_rc", rc);
    } else {
        h10_word(&a, w, sizeof w);
        mode = h10_num(w);
        while (*a && n < 8) {
            h10_word(&a, w, sizeof w);
            if ((rc = open_it(w, mode, &h[n])) != 0)
                s0_dec("kid", "open_rc", rc);
            else
                n++;
        }
    }
    h10_write_file(RDY, "r", 1);
    if (!wait_file(GO, 600))
        s0_dec("kid", "no_go", 1);
    if (what == 'o')
        for (i = 0; i < n; i++)
            DosClose(h[i]);
    return 0;
}

/* --- a: a file in use ------------------------------------------------------------ */

static const struct {
    const char *name;
    ULONG mode;
} modes[] = {
    {"r_none", OPEN_ACCESS_READONLY | OPEN_SHARE_DENYNONE},
    {"r_write", OPEN_ACCESS_READONLY | OPEN_SHARE_DENYWRITE},
    {"r_read", OPEN_ACCESS_READONLY | OPEN_SHARE_DENYREAD},
    {"r_all", OPEN_ACCESS_READONLY | OPEN_SHARE_DENYREADWRITE},
    {"w_none", OPEN_ACCESS_WRITEONLY | OPEN_SHARE_DENYNONE},
    {"rw_none", OPEN_ACCESS_READWRITE | OPEN_SHARE_DENYNONE},
    {"rw_write", OPEN_ACCESS_READWRITE | OPEN_SHARE_DENYWRITE},
    {"rw_read", OPEN_ACCESS_READWRITE | OPEN_SHARE_DENYREAD},
    {"rw_all", OPEN_ACCESS_READWRITE | OPEN_SHARE_DENYREADWRITE},
};
#define MODES (sizeof modes / sizeof modes[0])

#define OPS 6u
static const char *const op_name[OPS] = {"delete", "force", "rename", "move", "query", "set"};

/* The file of the operation o with the mode m; t: the target of a move. */
static const char *file_a(char who, ULONG m, ULONG o, int t)
{
    static char n[] = "F000.TXT", d[] = "T000.TXT", s[] = "SUB\\M000.TXT";
    char *x = !t ? n : o == 2 ? d : s + 4;
    x[1] = who;
    x[2] = (char)('0' + m);
    x[3] = (char)('0' + o);
    return p(!t ? n : o == 2 ? d : s);
}

static APIRET operate(char who, ULONG m, ULONG o)
{
    const char *f = file_a(who, m, o, 0);
    FS3 s;
    if (o == 0)
        return DosDelete(f);
    if (o == 1)
        return DosForceDelete(f);
    if (o <= 3)
        return DosMove(f, file_a(who, m, o, 1));
    if (o == 4)
        return DosQueryPathInfo(f, FIL_STANDARD, &s, sizeof s);
    return set(f, OLD_DATE, OLD_TIME, FILE_HIDDEN);
}

static const char *case_a(char who, ULONG m, ULONG o)
{
    return cn(cn(who == 'S' ? "a.self." : "a.other.", modes[m].name), h10_cat(".", op_name[o]));
}

static void group_a(void)
{
    static char args[280];
    ULONG h[OPS], m, o, i, k;
    char who;
    mkdir(p("SUB"));
    for (k = 0; k < 2; k++) {
        who = k == 0 ? 'S' : 'K';
        for (m = 0; m < MODES; m++) {
            ULONG n = 0;
            const char *s;
            for (o = 0; o < OPS; o++)
                make(file_a(who, m, o, 0));
            if (who == 'S') {
                for (o = 0; o < OPS; o++)
                    if ((i = open_it(file_a(who, m, o, 0), modes[m].mode, &h[o])) != 0)
                        s0_dec(case_a(who, m, o), "open_rc", i);
            } else {
                for (s = h10_cat("o ", pc_dec(modes[m].mode)); *s; s++)
                    args[n++] = *s;
                for (o = 0; o < OPS; o++) {
                    args[n++] = ' ';
                    for (s = file_a(who, m, o, 0); *s; s++)
                        args[n++] = *s;
                }
                args[n] = 0;
                kid(args);
            }
            for (o = 0; o < OPS; o++) {
                s0_dec(case_a(who, m, o), "rc", operate(who, m, o));
                state(case_a(who, m, o), "in_use", file_a(who, m, o, 0));
            }
            if (who == 'S') {
                for (o = 0; o < OPS; o++)
                    if (h[o] != NADA)
                        DosClose(h[o]);
            } else {
                kid_end();
            }
            for (o = 0; o < OPS; o++)
                s0_dec(case_a(who, m, o), "closed_rc", operate(who, m, o));
        }
    }
    /* A process that ends without closing. */
    make(p("LEAVE.TXT"));
    kid(h10_cat(h10_cat("x ", pc_dec(OPEN_RW_DENYNONE)), h10_cat(" ", p("LEAVE.TXT"))));
    RC("a.leave", "alive_rc", DosDelete(p("LEAVE.TXT")));
    kid_end();
    RC("a.leave", "ended_rc", DosDelete(p("LEAVE.TXT")));
}

/* --- b: errors of the delete ------------------------------------------------------ */

static void del(const char *caso, const char *name)
{
    s0_dec(cn("b.", caso), "delete_rc", DosDelete(name));
    s0_dec(cn("b.", caso), "force_rc", DosForceDelete(name));
}

static void group_b(void)
{
    mkdir(p("DIR"));
    dated(p("RO.TXT"), FILE_READONLY);
    make(p("KEEP.TXT"));
    del("missing", p("NO.TXT"));
    del("missing_path", p("NODIR\\NO.TXT"));
    del("file_as_dir", p("KEEP.TXT\\NO.TXT"));
    del("directory", p("DIR"));
    del("readonly", p("RO.TXT"));
    state("b.readonly", "after", p("RO.TXT"));
    del("wildcard", p("K*.TXT"));
    del("question", p("KEEP.TX?"));
    del("final_slash", p("KEEP.TXT\\"));
    del("root", "E:\\");
    del("empty", "");
    del("bad_char", p("A|B.TXT"));
    del("long_8_3", p("ABCDEFGHIJK.TXT"));
    del("two_dots", p("A.B.C"));
    del("drive", "Q:\\NO.TXT");
    dated(p("HID.TXT"), FILE_HIDDEN);
    dated(p("SYS.TXT"), FILE_SYSTEM);
    RC("b.hidden", "delete_rc", DosDelete(p("HID.TXT")));
    RC("b.system", "delete_rc", DosDelete(p("SYS.TXT")));
    RC("b.cleared", "set_rc", set(p("RO.TXT"), 0, 0, 0));
    RC("b.cleared", "delete_rc", DosDelete(p("RO.TXT")));
    make(p("FORCE.TXT"));
    RC("b.force", "rc", DosForceDelete(p("FORCE.TXT")));
    state("b.keep", "after", p("KEEP.TXT"));
}

/* --- c: make a directory ------------------------------------------------------------ */

static void list(const char *caso, const char *pattern)
{
    ULONG h = HDIR_CREATE, cnt = 1, k = 0;
    APIRET rc = DosFindFirst(pattern, &h, ANY, fb, sizeof fb, &cnt, FIL_STANDARD);
    while (rc == 0 && cnt == 1 && k < 40) {
        k++;
        s0_texto(caso, h10_cat("n", pc_dec(k)), (const char *)fb + FF_NAME, fb[FF_CCH] + 1);
        s0_hex4(caso, h10_cat("attr", pc_dec(k)), *(ULONG *)(fb + FF_ATTR));
        cnt = 1;
        rc = DosFindNext(h, fb, sizeof fb, &cnt);
    }
    s0_dec(caso, "end_rc", rc);
    DosFindClose(h);
}

static void md(const char *caso, const char *name)
{
    s0_dec(cn("c.", caso), "rc", DosCreateDir(name, 0));
}

static void group_c(void)
{
    make(p("FILE.TXT"));
    md("new", p("NEW"));
    state("c.new", "entry", p("NEW"));
    list("c.new", p("NEW\\*"));
    md("exists_dir", p("NEW"));
    md("exists_file", p("FILE.TXT"));
    md("missing_parent", p("NO\\NEW"));
    md("file_as_parent", p("FILE.TXT\\NEW"));
    md("final_slash", p("SLASH\\"));
    md("lower_case", p("lower.x"));
    md("root", "E:\\");
    md("dot", p("NEW\\."));
    md("dot_dot", p("NEW\\.."));
    md("wildcard", p("N*"));
    md("bad_char", p("A|B"));
    md("long_8_3", p("ABCDEFGHIJK"));
    md("empty", "");
    md("drive", "Q:\\NEW");
    list("c.all", p("*"));
}

/* --- d: remove a directory ------------------------------------------------------------ */

static void rd(const char *caso, const char *name)
{
    s0_dec(cn("d.", caso), "rc", DosDeleteDir(name));
}

static void group_d(void)
{
    ULONG h = HDIR_CREATE, cnt = 1;
    mkdir(p("EMPTY"));
    mkdir(p("FULL"));
    make(p("FULL\\F.TXT"));
    mkdir(p("HID"));
    dated(p("HID\\F.TXT"), FILE_HIDDEN);
    mkdir(p("TREE"));
    mkdir(p("TREE\\SUB"));
    mkdir(p("RO"));
    make(p("FILE.TXT"));
    rd("empty", p("EMPTY"));
    state("d.empty", "after", p("EMPTY"));
    rd("with_file", p("FULL"));
    RC("d.emptied", "delete_rc", DosDelete(p("FULL\\F.TXT")));
    rd("emptied", p("FULL"));
    rd("with_hidden", p("HID"));
    rd("with_dir", p("TREE"));
    RC("d.readonly", "set_rc", set(p("RO"), 0, 0, FILE_READONLY));
    state("d.readonly", "before", p("RO"));
    rd("readonly", p("RO"));
    rd("file", p("FILE.TXT"));
    rd("missing", p("NO"));
    rd("missing_path", p("NO\\NO"));
    rd("final_slash", p("TREE\\SUB\\"));
    rd("root", "E:\\");
    rd("wildcard", p("T*"));
    rd("dot", p("TREE\\."));
    rd("empty_name", "");
    rd("drive", "Q:\\NO");
    /* The current directory, of this process and of another. */
    mkdir(p("CUR"));
    mkdir(p("CUR\\IN"));
    RC("d.cur_self", "chdir_rc", DosSetCurrentDir(p("CUR\\IN")));
    rd("cur_self", p("CUR\\IN"));
    rd("cur_self_parent", p("CUR"));
    DosSetCurrentDir("E:\\");
    state("d.cur_self", "after", p("CUR\\IN"));
    mkdir(p("CUR2"));
    mkdir(p("CUR2\\IN"));
    kid(h10_cat("d ", p("CUR2\\IN")));
    rd("cur_other", p("CUR2\\IN"));
    rd("cur_other_parent", p("CUR2"));
    kid_end();
    rd("cur_other_ended", p("CUR2\\IN"));
    /* A search in progress. */
    mkdir(p("FIND"));
    RC("d.search", "first_rc", DosFindFirst(p("FIND\\*"), &h, ANY, fb, sizeof fb, &cnt, FIL_STANDARD));
    rd("search", p("FIND"));
    DosFindClose(h);
    rd("search_closed", p("FIND"));
}

/* --- e: rename and move ------------------------------------------------------------------ */

static void mv(const char *caso, const char *from, const char *to)
{
    const char *c = cn("e.", caso);
    s0_dec(c, "rc", DosMove(from, to));
}

/* The same for A.TXT, made again if an earlier case took it away. */
static void mv_a(const char *caso, const char *to)
{
    make(p("A.TXT"));
    mv(caso, p("A.TXT"), to);
}

static void group_e(void)
{
    ULONG h;
    mkdir(p("D"));
    mkdir(p("D2"));
    dated(p("SAME.TXT"), 0);
    mv("rename", p("SAME.TXT"), p("REN.TXT"));
    state("e.rename", "after", p("REN.TXT"));
    mv("other_dir", p("REN.TXT"), p("D\\MOVED.TXT"));
    state("e.other_dir", "after", p("D\\MOVED.TXT"));
    state("e.other_dir", "source", p("REN.TXT"));
    dated(p("RO.TXT"), FILE_READONLY);
    mv("readonly", p("RO.TXT"), p("RO2.TXT"));
    mv("readonly_dir", p("RO2.TXT"), p("D\\RO2.TXT"));
    state("e.readonly", "after", p("D\\RO2.TXT"));
    dated(p("HID.TXT"), FILE_HIDDEN);
    mv("hidden", p("HID.TXT"), p("HID2.TXT"));
    make(p("B.TXT"));
    mv_a("same_name", p("A.TXT"));
    mv_a("same_case", p("a.txt"));
    mv_a("exists", p("B.TXT"));
    mv_a("exists_dir", p("D"));
    mv_a("exists_readonly", p("D\\RO2.TXT"));
    RC("e.exists_open", "open_rc", open_it(p("B.TXT"), OPEN_R_DENYNONE, &h));
    mv_a("exists_open", p("B.TXT"));
    if (h != NADA)
        DosClose(h);
    mv_a("other_drive", "C:\\SGA.TXT");
    mv_a("other_drive_bad", "Q:\\SGA.TXT");
    mv("missing", p("NO.TXT"), p("NO2.TXT"));
    mv("missing_exists", p("NO.TXT"), p("B.TXT"));
    mv("missing_path", p("NO\\A.TXT"), p("NO2.TXT"));
    mv_a("missing_target", p("NO\\A.TXT"));
    make(p("A.TXT"));
    mv("wild_source", p("A.*"), p("W.TXT"));
    mv_a("wild_target", p("W.*"));
    mv_a("bad_target", p("A|B.TXT"));
    mv_a("long_target", p("ABCDEFGHIJK.TXT"));
    mv_a("target_slash", p("D2\\"));
    mv_a("empty_target", "");
    mv("root", "E:\\", p("ROOT"));
    state("e.kept", "after", p("A.TXT"));
    /* Directories. */
    mkdir(p("R1"));
    make(p("R1\\F.TXT"));
    RC("e.dir_rename", "set_rc", set(p("R1"), OLD_DATE, OLD_TIME, FILE_HIDDEN));
    state("e.dir_rename", "before", p("R1"));
    mv("dir_rename", p("R1"), p("R2"));
    state("e.dir_rename", "after", p("R2"));
    state("e.dir_rename", "file", p("R2\\F.TXT"));
    mv("dir_exists", p("R2"), p("D"));
    mv("dir_circular", p("R2"), p("R2\\R3"));
    mkdir(p("R2\\S"));
    mv("dir_circular_deep", p("R2"), p("R2\\S\\R3"));
    mv("dir_other_parent", p("R2"), p("D2\\R2"));
    state("e.dir_other_parent", "file", p("D2\\R2\\F.TXT"));
    RC("e.dir_other_parent", "chdir_rc", DosSetCurrentDir(p("D2\\R2\\..")));
    h10_dir("e.dir_other_parent", "dir_e", 5);
    DosSetCurrentDir("E:\\");
    /* Directories in use. */
    mkdir(p("U1"));
    mkdir(p("U1\\IN"));
    make(p("U1\\F.TXT"));
    RC("e.dir_file_self", "open_rc", open_it(p("U1\\F.TXT"), OPEN_RW_DENYNONE, &h));
    mv("dir_file_self", p("U1"), p("U2"));
    if (h != NADA) {
        ULONG got = NADA;
        RC("e.dir_file_self", "write_rc", DosWrite(h, "x", 1, &got));
        RC("e.dir_file_self", "close_rc", DosClose(h));
    }
    mkdir(p("V1"));
    make(p("V1\\F.TXT"));
    kid(h10_cat(h10_cat("o ", pc_dec(OPEN_RW_DENYNONE)), h10_cat(" ", p("V1\\F.TXT"))));
    mv("dir_file_other", p("V1"), p("V2"));
    kid_end();
    mkdir(p("W1"));
    mkdir(p("W1\\IN"));
    DosSetCurrentDir(p("W1\\IN"));
    mv("dir_cur_self", p("W1\\IN"), p("W1\\IN2"));
    mv("dir_cur_self_parent", p("W1"), p("W2"));
    h10_dir("e.dir_cur_self", "dir_e", 5);
    DosSetCurrentDir("E:\\");
    mkdir(p("X1"));
    mkdir(p("X1\\IN"));
    kid(h10_cat("d ", p("X1\\IN")));
    mv("dir_cur_other", p("X1\\IN"), p("X1\\IN2"));
    mv("dir_cur_other_parent", p("X1"), p("X2"));
    kid_end();
    list("e.all", p("*"));
}

/* --- f: query ------------------------------------------------------------------------------ */

static void query(const char *caso, const char *name, ULONG level, ULONG cb)
{
    ULONG i, last = 0;
    APIRET rc;
    const char *c = cn("f.", caso);
    s0_llenar(qb, 0xEE, sizeof qb);
    rc = DosQueryPathInfo(name, level, qb, cb);
    s0_dec(c, "rc", rc);
    for (i = 0; i < sizeof qb; i++)
        if (qb[i] != 0xEE)
            last = i + 1;
    s0_dec(c, "written_to", last);
    if (rc == 0 && level == 5)
        s0_texto(c, "text", (const char *)qb, 260);
    else if (rc == 0)
        s0_bytes(c, "data", qb, last > 40 ? 40 : last);
}

static void query_h(const char *caso, ULONG h, ULONG level, ULONG cb)
{
    ULONG i, last = 0;
    APIRET rc;
    const char *c = cn("f.", caso);
    s0_llenar(qb, 0xEE, sizeof qb);
    rc = DosQueryFileInfo(h, level, qb, cb);
    s0_dec(c, "rc", rc);
    for (i = 0; i < sizeof qb; i++)
        if (qb[i] != 0xEE)
            last = i + 1;
    s0_dec(c, "written_to", last);
    if (rc == 0)
        s0_bytes(c, "data", qb, last > 40 ? 40 : last);
}

static void group_f(void)
{
    ULONG h, r, w, got;
    dated(p("F.TXT"), 0);
    mkdir(p("DIR"));
    set(p("DIR"), OLD_DATE, OLD_TIME, 0);
    query("file", p("F.TXT"), 1, sizeof(FS3));
    query("directory", p("DIR"), 1, sizeof(FS3));
    query("final_slash", p("DIR\\"), 1, sizeof(FS3));
    query("root", "E:\\", 1, sizeof(FS3));
    query("missing", p("NO.TXT"), 1, sizeof(FS3));
    query("missing_path", p("NO\\F.TXT"), 1, sizeof(FS3));
    query("wildcard", p("*.TXT"), 1, sizeof(FS3));
    query("bad_char", p("A|B.TXT"), 1, sizeof(FS3));
    query("long_8_3", p("ABCDEFGHIJK.TXT"), 1, sizeof(FS3));
    query("empty", "", 1, sizeof(FS3));
    query("drive", "Q:\\F.TXT", 1, sizeof(FS3));
    query("cb0", p("F.TXT"), 1, 0);
    query("cb23", p("F.TXT"), 1, 23);
    query("cb25", p("F.TXT"), 1, 25);
    query("level0", p("F.TXT"), 0, 100);
    query("level2", p("F.TXT"), 2, 28);
    query("level2_cb27", p("F.TXT"), 2, 27);
    query("level4", p("F.TXT"), 4, 100);
    query("level6", p("F.TXT"), 6, 100);
    query("level99", p("F.TXT"), 99, 100);
    query("missing_level99", p("NO.TXT"), 99, 100);
    query("full", p("F.TXT"), 5, 260);
    query("full_short", p("F.TXT"), 5, 4);
    query("full_missing", p("NO.TXT"), 5, 260);
    query("full_missing_path", p("NO\\F.TXT"), 5, 260);
    query("full_wildcard", p("*.TXT"), 5, 260);
    DosSetCurrentDir(p("DIR"));
    query("full_relative", "E:..\\f.txt", 5, 260);
    DosSetCurrentDir("E:\\");
    RC("f.handle", "open_rc", open_it(p("F.TXT"), OPEN_RW_DENYNONE, &h));
    query_h("handle", h, 1, sizeof(FS3));
    query_h("handle_cb23", h, 1, 23);
    query_h("handle_level0", h, 0, 100);
    query_h("handle_level2", h, 2, 28);
    query_h("handle_level5", h, 5, 260);
    query_h("handle_level99", h, 99, 100);
    /* The size of an open file that grew, before and after the close. */
    DosSetFilePtr(h, 0, FILE_END, &got);
    RC("f.grown", "write_rc", DosWrite(h, "abcdefghij", 10, &got));
    query_h("grown_handle", h, 1, sizeof(FS3));
    query("grown_path", p("F.TXT"), 1, sizeof(FS3));
    state("f.grown", "search", p("F.TXT"));
    DosClose(h);
    query("grown_closed", p("F.TXT"), 1, sizeof(FS3));
    query_h("handle_closed", h, 1, sizeof(FS3));
    query_h("handle_bad", 0x7777u, 1, sizeof(FS3));
    RC("f.write_only", "open_rc", open_it(p("F.TXT"), OPEN_ACCESS_WRITEONLY | OPEN_SHARE_DENYNONE, &h));
    query_h("write_only", h, 1, sizeof(FS3));
    DosClose(h);
    RC("f.device", "open_rc", open_it("CON", OPEN_R_DENYNONE, &h));
    query_h("device", h, 1, sizeof(FS3));
    DosClose(h);
    RC("f.pipe", "create_rc", DosCreatePipe(&r, &w, 512));
    query_h("pipe", r, 1, sizeof(FS3));
    DosClose(r);
    DosClose(w);
}

/* --- g: set ---------------------------------------------------------------------------------- */

/* Sets a fresh file with the old date by path, and shows its state. */
static void put(const char *caso, ULONG date, ULONG time, ULONG attr)
{
    const char *c = cn("g.", caso);
    dated(p("P.TXT"), 0);
    s0_dec(c, "rc", set(p("P.TXT"), date, time, attr));
    state(c, "after", p("P.TXT"));
    set(p("P.TXT"), 0, 0, 0);
    DosDelete(p("P.TXT"));
}

static void set_x(const char *caso, const char *name, ULONG level, ULONG cb, ULONG options)
{
    FS3 f[2];
    const char *c = cn("g.", caso);
    s0_llenar(f, 0, sizeof f);
    f[0].attr = FILE_HIDDEN;
    s0_dec(c, "rc", DosSetPathInfo(name, level, f, cb, options));
    state(c, "after", name);
    set(name, 0, 0, 0);
}

static void group_g(void)
{
    static const ULONG attrs[] = {0x00, 0x01, 0x02, 0x04, 0x08, 0x10, 0x20, 0x27, 0x40, 0x80, 0x100};
    static const struct {
        const char *name;
        ULONG options;
    } opts[] = {{"opt_through", DSPI_WRTTHRU}, {"opt_1", 1}, {"opt_20", 0x20}, {"opt_all", 0xFFFFFFFFu}};
    FS3 f;
    ULONG i, h, got;
    put("date_time", 0x2A21, 0x6000, 0);
    put("zero_zero", 0, 0, 0);
    put("date_only", 0x2A21, 0, 0);
    put("time_only", 0, 0x6000, 0);
    put("month_13", 0x2BA1, 0x6000, 0);
    put("month_0", 0x2A01, 0x6000, 0);
    put("day_0", 0x2A20, 0x6000, 0);
    put("february_31", 0x2A5F, 0x6000, 0);
    put("hour_25", 0x2A21, 0xC800, 0);
    put("minute_61", 0x2A21, 0x67A0, 0);
    put("second_62", 0x2A21, 0x601F, 0);
    for (i = 0; i < sizeof attrs / sizeof attrs[0]; i++)
        put(h10_cat("attr_", pc_dec(attrs[i])), 0, 0, attrs[i]);
    /* The other dates and the sizes of the buffer. */
    dated(p("O.TXT"), 0);
    fill(&f, 0, 0, 0);
    f.cdate = f.adate = 0x2A21;
    f.ctime = f.atime = 0x6000;
    f.size = 5;
    f.alloc = 7;
    RC("g.other_fields", "rc", DosSetPathInfo(p("O.TXT"), 1, &f, sizeof f, 0));
    state("g.other_fields", "after", p("O.TXT"));
    RC("g.other_fields", "query_rc", DosQueryPathInfo(p("O.TXT"), 1, &f, sizeof f));
    s0_bytes("g.other_fields", "data", &f, sizeof f);
    set_x("cb0", p("O.TXT"), 1, 0, 0);
    set_x("cb23", p("O.TXT"), 1, 23, 0);
    set_x("cb30", p("O.TXT"), 1, 30, 0);
    set_x("level0", p("O.TXT"), 0, 24, 0);
    set_x("level5", p("O.TXT"), 5, 24, 0);
    set_x("level99", p("O.TXT"), 99, 24, 0);
    for (i = 0; i < sizeof opts / sizeof opts[0]; i++)
        set_x(opts[i].name, p("O.TXT"), 1, 24, opts[i].options);
    RC("g.missing", "rc", set(p("NO.TXT"), 0, 0, 0));
    RC("g.missing_path", "rc", set(p("NO\\F.TXT"), 0, 0, 0));
    RC("g.wildcard", "rc", set(p("O.*"), 0, 0, 0));
    RC("g.root", "rc", set("E:\\", 0, 0, FILE_HIDDEN));
    mkdir(p("DIR"));
    for (i = 0; i < 4; i++) {
        static const ULONG da[4] = {0x00, 0x02, 0x10, 0x12};
        const char *c = cn("g.dir_attr_", pc_dec(da[i]));
        s0_dec(c, "rc", set(p("DIR"), OLD_DATE, OLD_TIME, da[i]));
        state(c, "after", p("DIR"));
    }
    /* By handle, with each mode; then a write through the same handle. */
    for (i = 0; i < MODES; i++) {
        const char *c = cn("g.handle_", modes[i].name);
        make(p("H.TXT"));
        s0_dec(c, "open_rc", open_it(p("H.TXT"), modes[i].mode, &h));
        fill(&f, OLD_DATE, OLD_TIME, FILE_READONLY);
        s0_dec(c, "rc", DosSetFileInfo(h, 1, &f, sizeof f));
        got = NADA;
        s0_dec(c, "write_rc", DosWrite(h, "x", 1, &got));
        DosClose(h);
        state(c, "after", p("H.TXT"));
        set(p("H.TXT"), 0, 0, 0);
        DosDelete(p("H.TXT"));
    }
    make(p("H.TXT"));
    open_it(p("H.TXT"), OPEN_ACCESS_READWRITE | OPEN_SHARE_DENYREADWRITE, &h);
    fill(&f, OLD_DATE, OLD_TIME, 0);
    RC("g.handle_cb23", "rc", DosSetFileInfo(h, 1, &f, 23));
    RC("g.handle_level0", "rc", DosSetFileInfo(h, 0, &f, 24));
    RC("g.handle_level99", "rc", DosSetFileInfo(h, 99, &f, 24));
    f.wdate = 0x2BA1;
    RC("g.handle_month_13", "rc", DosSetFileInfo(h, 1, &f, 24));
    fill(&f, 0, 0, FILE_DIRECTORY);
    RC("g.handle_directory", "rc", DosSetFileInfo(h, 1, &f, 24));
    DosClose(h);
    fill(&f, 0, 0, 0);
    RC("g.handle_bad", "rc", DosSetFileInfo(0x7777u, 1, &f, 24));
    open_it("CON", OPEN_R_DENYNONE, &h);
    RC("g.handle_device", "rc", DosSetFileInfo(h, 1, &f, 24));
    DosClose(h);
}

/* --- h: date and ARCHIVE after each use ---------------------------------------------------------- */

#define USE_READ 1
#define USE_WRITE 2
#define USE_APPEND 3
#define USE_ZERO 4
#define USE_SEEK 5
#define USE_SET_WRITE 6
#define USE_WRITE_SET 7
#define USE_APPEND_SET 8
#define USE_SET_ONLY 9

/* A file with the old date and without attributes, used once by a handle of
 * mode and then closed: its state before the close and after it. */
static void use(const char *caso, ULONG mode, int what)
{
    const char *c = cn("h.", caso);
    ULONG h, got = 0, pos;
    FS3 f;
    char b[4];
    dated(p("U.TXT"), 0);
    s0_dec(c, "open_rc", open_it(p("U.TXT"), mode, &h));
    if (h == NADA)
        return;
    fill(&f, OLD_DATE, OLD_TIME, 0);
    if (what == USE_READ)
        s0_dec(c, "read_rc", DosRead(h, b, 4, &got));
    if (what == USE_SET_WRITE || what == USE_SET_ONLY)
        s0_dec(c, "set_rc", DosSetFileInfo(h, 1, &f, sizeof f));
    if (what == USE_APPEND || what == USE_SEEK || what == USE_APPEND_SET)
        s0_dec(c, "seek_rc", DosSetFilePtr(h, 0, FILE_END, &pos));
    if (what == USE_WRITE || what == USE_APPEND || what == USE_SET_WRITE || what == USE_WRITE_SET ||
        what == USE_APPEND_SET)
        s0_dec(c, "write_rc", DosWrite(h, "ab", 2, &got));
    if (what == USE_ZERO)
        s0_dec(c, "write_rc", DosWrite(h, "ab", 0, &got));
    if (what == USE_WRITE_SET || what == USE_APPEND_SET)
        s0_dec(c, "set_rc", DosSetFileInfo(h, 1, &f, sizeof f));
    state(c, "open", p("U.TXT"));
    DosClose(h);
    state(c, "closed", p("U.TXT"));
}

static void replace(const char *caso, ULONG attr, ULONG write)
{
    const char *c = cn("h.", caso);
    ULONG h, action, got;
    dated(p("U.TXT"), 0);
    s0_dec(c, "open_rc", open_h(p("U.TXT"), attr, OPEN_ACTION_REPLACE_IF_EXISTS, OPEN_RW_DENYNONE, &h, &action));
    if (h == NADA)
        return;
    if (write)
        DosWrite(h, "abc", 3, &got);
    DosClose(h);
    state(c, "closed", p("U.TXT"));
    set(p("U.TXT"), 0, 0, 0);
}

static void group_h(void)
{
    const ULONG all = OPEN_ACCESS_READWRITE | OPEN_SHARE_DENYREADWRITE;
    use("open_read", OPEN_R_DENYNONE, 0);
    use("read", OPEN_R_DENYNONE, USE_READ);
    use("open_write", OPEN_RW_DENYNONE, 0);
    use("rw_read", OPEN_RW_DENYNONE, USE_READ);
    use("write", OPEN_RW_DENYNONE, USE_WRITE);
    use("append", OPEN_RW_DENYNONE, USE_APPEND);
    use("write_zero", OPEN_RW_DENYNONE, USE_ZERO);
    use("seek", OPEN_RW_DENYNONE, USE_SEEK);
    use("set_only", all, USE_SET_ONLY);
    use("set_then_write", all, USE_SET_WRITE);
    use("write_then_set", all, USE_WRITE_SET);
    use("append_then_set", all, USE_APPEND_SET);
    replace("replace", 0, 0);
    replace("replace_write", 0, 1);
    replace("replace_archive", FILE_ARCHIVED, 0);
    replace("replace_hidden", FILE_HIDDEN, 0);
    replace("replace_readonly", FILE_READONLY, 1);
    dated(p("M.TXT"), 0);
    RC("h.rename", "rc", DosMove(p("M.TXT"), p("M2.TXT")));
    state("h.rename", "after", p("M2.TXT"));
    mkdir(p("SUB"));
    set(p("SUB"), OLD_DATE, OLD_TIME, 0);
    make(p("SUB\\F.TXT"));
    state("h.dir_create", "after", p("SUB"));
    DosDelete(p("SUB\\F.TXT"));
    state("h.dir_delete", "after", p("SUB"));
    RC("h.set_archive", "rc", set(p("M2.TXT"), 0, 0, FILE_ARCHIVED));
    state("h.set_archive", "after", p("M2.TXT"));
}

/* --- i: opens of files with attributes ------------------------------------------------------------- */

static void open_attr(const char *caso, ULONG has, ULONG attr, ULONG flags, ULONG mode)
{
    const char *c = cn("i.", caso);
    ULONG h, action, got = NADA;
    dated(p("I.TXT"), has);
    s0_dec(c, "open_rc", open_h(p("I.TXT"), attr, flags, mode, &h, &action));
    s0_hex(c, "action", action);
    if (h != NADA) {
        if ((mode & 7u) != OPEN_ACCESS_READONLY)
            s0_dec(c, "write_rc", DosWrite(h, "xy", 2, &got));
        DosClose(h);
    }
    state(c, "after", p("I.TXT"));
    set(p("I.TXT"), 0, 0, 0);
    DosDelete(p("I.TXT"));
}

static void group_i(void)
{
    const ULONG ex = OPEN_ACTION_OPEN_IF_EXISTS, re = OPEN_ACTION_REPLACE_IF_EXISTS;
    const ULONG r = OPEN_R_DENYNONE, w = OPEN_ACCESS_WRITEONLY | OPEN_SHARE_DENYNONE, rw = OPEN_RW_DENYNONE;
    open_attr("ro_read", FILE_READONLY, 0, ex, r);
    open_attr("ro_write", FILE_READONLY, 0, ex, w);
    open_attr("ro_rw", FILE_READONLY, 0, ex, rw);
    open_attr("ro_replace_read", FILE_READONLY, 0, re, r);
    open_attr("ro_replace_write", FILE_READONLY, 0, re, w);
    open_attr("ro_replace_rw", FILE_READONLY, 0, re, rw);
    open_attr("ro_replace_ro", FILE_READONLY, FILE_READONLY, re, rw);
    open_attr("ro_fail_if_exists", FILE_READONLY, 0, OPEN_ACTION_CREATE_IF_NEW, rw);
    open_attr("hidden_rw", FILE_HIDDEN, 0, ex, rw);
    open_attr("hidden_replace", FILE_HIDDEN, 0, re, rw);
    open_attr("hidden_replace_hidden", FILE_HIDDEN, FILE_HIDDEN, re, rw);
    open_attr("system_rw", FILE_SYSTEM, 0, ex, rw);
    open_attr("system_replace", FILE_SYSTEM, 0, re, rw);
    open_attr("system_replace_system", FILE_SYSTEM, FILE_SYSTEM, re, rw);
    open_attr("normal_replace_read", 0, 0, re, r);
}

/* --- j: a search whose directory changes -------------------------------------------------------------- */

static void group_j(void)
{
    static const char *const cases[5] = {"j.rename", "j.rename_back", "j.remove", "j.remove_again", "j.replace_name"};
    static char f[] = "J0\\A0.TXT";
    ULONG k, i, h, cnt, n;
    APIRET rc;
    for (k = 0; k < 5; k++) {
        static char d[] = "J0", d2[] = "K0";
        const char *c = cases[k];
        d[1] = d2[1] = f[1] = (char)('0' + k);
        mkdir(p(d));
        for (i = 1; i <= 5; i++) {
            f[4] = (char)('0' + i);
            make(p(f));
        }
        h = HDIR_CREATE;
        cnt = 1;
        RC(c, "first_rc", DosFindFirst(p(h10_cat(d, "\\*")), &h, ANY, fb, sizeof fb, &cnt, FIL_STANDARD));
        for (i = 0; i < 3; i++) {
            cnt = 1;
            s0_dec(c, "next_rc", DosFindNext(h, fb, sizeof fb, &cnt));
        }
        if (k == 0 || k == 1 || k == 4)
            s0_dec(c, "move_rc", DosMove(p(d), p(d2)));
        if (k == 1)
            s0_dec(c, "move_back_rc", DosMove(p(d2), p(d)));
        if (k == 2 || k == 3) {
            for (i = 1; i <= 5; i++) {
                f[4] = (char)('0' + i);
                DosDelete(p(f));
            }
            s0_dec(c, "remove_rc", DosDeleteDir(p(d)));
        }
        if (k == 3 || k == 4) {
            /* The same name again, with another file. */
            s0_dec(c, "mkdir_rc", DosCreateDir(p(d), 0));
            make(p(h10_cat(d, "\\Z.TXT")));
        }
        for (n = 0; n < 10; n++) {
            cnt = 1;
            if ((rc = DosFindNext(h, fb, sizeof fb, &cnt)) != 0)
                break;
            s0_texto(c, "name", (const char *)fb + FF_NAME, fb[FF_CCH] + 1);
        }
        s0_dec(c, "end_rc", rc);
        cnt = 1;
        s0_dec(c, "again_rc", DosFindNext(h, fb, sizeof fb, &cnt));
        s0_dec(c, "close_rc", DosFindClose(h));
    }
}

/* --- z: a full root ------------------------------------------------------------------------------------- */

static void group_z(void)
{
    static char n[] = "E:\\ZZ000.TMP";
    ULONG i, made;
    APIRET rc = 0;
    make(p("SRC.TXT"));
    for (made = 0; made < 600; made++) {
        n[5] = (char)('0' + made / 100);
        n[6] = (char)('0' + made / 10 % 10);
        n[7] = (char)('0' + made % 10);
        if ((rc = h10_write_file(n, n, 0)) != 0)
            break;
    }
    s0_dec("z", "made", made);
    s0_dec("z", "create_rc", rc);
    RC("z", "mkdir_rc", DosCreateDir("E:\\ZZDIR", 0));
    RC("z", "move_in_rc", DosMove(p("SRC.TXT"), "E:\\ZZSRC.TXT"));
    state("z", "source", p("SRC.TXT"));
    RC("z", "rename_rc", DosMove("E:\\ZZ000.TMP", "E:\\ZZREN.TMP"));
    RC("z", "rename_back_rc", DosMove("E:\\ZZREN.TMP", "E:\\ZZ000.TMP"));
    for (i = 0; i < made; i++) {
        n[5] = (char)('0' + i / 100);
        n[6] = (char)('0' + i / 10 % 10);
        n[7] = (char)('0' + i % 10);
        if ((rc = DosDelete(n)) != 0)
            s0_dec("z", "delete_rc", rc);
    }
}

/* ------------------------------------------------------------------------------------------------------ */

ULONG __syscall sonda(const S0_ENTRADA *e)
{
    static void (*const groups[])(void) = {group_a, group_b, group_c, group_d, group_e, group_f,
                                           group_g, group_h, group_i, group_j};
    static char w[16], top[] = "E:\\SGx";
    const char *a = s0_args(e->linea);
    char g;
    APIRET rc;
    self = "SGR1.EXE";
    h10_word(&a, w, sizeof w);
    if (s0_es(w, "kid"))
        return kid_main(a);
    g = w[0] >= 'A' && w[0] <= 'Z' ? (char)(w[0] - 'A' + 'a') : w[0];
    if (w[1] != 0 || !((g >= 'a' && g <= 'j') || g == 'z')) {
        h10_screen("Usage: SGR1 <a|b|c|d|e|f|g|h|i|j|z>");
        return 1;
    }
    pc_screen2("SGR1: start of group ", w);
    s0_ini("SGR1");
    top[5] = base[5] = (char)(g - 'a' + 'A');
    rc = DosCreateDir(top, 0);
    s0_dec("prep", "top_rc", rc);
    if (rc != 0) {
        h10_screen("SGR1: the directory of the group could not be made; stop");
        return 1;
    }
    if (g == 'z')
        group_z();
    else
        groups[g - 'a']();
    s0_texto("fin", "group", w, sizeof w);
    s0_dec("fin", "ok", 1);
    pc_screen2("SGR1: end of group ", w);
    return 0;
}
