/*
 * Spec SG, R1, second session: the cases of group f of SGR1.EXE that did not
 * run, because the program ended in the query of level 4 of a path
 * (docs/investigacion/sg/2026-12-28-sg-r1/README.md, section 3.6). Level 4 is
 * not asked again: its buffer needs input pointers that the probe does not
 * build. The helpers are the ones of sgr1.c, which stays as it was built for
 * the first session.
 */
#define sonda sgr1_sonda
#include "sgr1.c"
#undef sonda

static void set_h(const char *caso, ULONG h)
{
    static FS3 f;
    s0_llenar(&f, 0, sizeof f);
    f.wdate = OLD_DATE;
    f.wtime = OLD_TIME;
    RC(cn("k.", caso), "set_rc", DosSetFileInfo(h, 1, &f, sizeof f));
}

static void group_k(void)
{
    ULONG h, r, w, got;

    dated(p("F.TXT"), 0);
    mkdir(p("DIR"));
    query("level6", p("F.TXT"), 6, 100);
    query("level99", p("F.TXT"), 99, 100);
    query("missing_level99", p("NO.TXT"), 99, 100);
    query("full", p("F.TXT"), 5, 260);
    query("full_short", p("F.TXT"), 5, 4);
    query("full_missing", p("NO.TXT"), 5, 260);
    query("full_missing_path", p("NO\\F.TXT"), 5, 260);
    query("full_wildcard", p("*.TXT"), 5, 260);
    RC("f.full_relative", "chdir_rc", DosSetCurrentDir(p("DIR")));
    query("full_relative", "E:..\\f.txt", 5, 260);
    DosSetCurrentDir("E:\\");
    RC("f.handle", "open_rc", open_it(p("F.TXT"), OPEN_RW_DENYNONE, &h));
    query_h("handle", h, 1, sizeof(FS3));
    query_h("handle_cb23", h, 1, 23);
    query_h("handle_cb0", h, 1, 0);
    query_h("handle_level0", h, 0, 100);
    query_h("handle_level2", h, 2, 28);
    query_h("handle_level5", h, 5, 260);
    query_h("handle_level99", h, 99, 100);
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
    RC("f.device", "open_rc", open_it("CON", OPEN_RW_DENYNONE, &h));
    query_h("device", h, 1, sizeof(FS3));
    set_h("device", h);
    DosClose(h);
    /* The standard output of the program: a file, because RUN2.CMD redirects it. */
    query_h("stdout_file", 1, 1, sizeof(FS3));
    RC("f.pipe", "create_rc", DosCreatePipe(&r, &w, 512));
    query_h("pipe_read", r, 1, sizeof(FS3));
    query_h("pipe_write", w, 1, sizeof(FS3));
    set_h("pipe_write", w);
    DosClose(r);
    DosClose(w);
}

ULONG __syscall sonda(const S0_ENTRADA *e)
{
    static char top[] = "E:\\SGK";
    APIRET rc;

    (void)e;
    self = "SGR2.EXE";
    h10_screen("SGR2: start");
    s0_ini("SGR2");
    base[5] = 'K';
    rc = DosCreateDir(top, 0);
    s0_dec("prep", "top_rc", rc);
    if (rc != 0) {
        h10_screen("SGR2: the directory could not be made; stop");
        return 1;
    }
    group_k();
    s0_dec("fin", "ok", 1);
    h10_screen("SGR2: end");
    return 0;
}
