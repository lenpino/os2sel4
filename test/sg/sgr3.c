/*
 * Spec SG, R1, third session: the cases that SGR2.EXE did not reach, because
 * it ended in DosQueryFileInfo with level 5, and the cases of the calls by
 * path that section 5 of docs/specs/SG.md marks as unknown.
 *
 *     SGR3 <case>
 *
 * Each run does one case, so a case that ends the program does not stop the
 * others (RUN3.CMD). The helpers are the ones of sgr1.c, which does not change.
 */
#define sonda sgr1_sonda
#include "sgr1.c"
#undef sonda

static FS3 fs;

static APIRET set_path(const char *name, ULONG cb)
{
    fill(&fs, OLD_DATE, OLD_TIME, 0);
    return DosSetPathInfo(name, 1, &fs, cb, 0);
}

static void set_h(const char *caso, ULONG h, ULONG cb)
{
    fill(&fs, OLD_DATE, OLD_TIME, 0);
    s0_dec(cn("f.", caso), "set_rc", DosSetFileInfo(h, 1, &fs, cb));
}

static void c_level99(void)
{
    ULONG h;
    RC("f.level99", "open_rc", open_it(p("F.TXT"), OPEN_RW_DENYNONE, &h));
    query_h("level99", h, 99, 100);
    query_h("level3", h, 3, 0);
}

static void c_sizes(void)
{
    static const struct { const char *name; ULONG cb; } t[] = {
        {"cb1", 1}, {"cb12", 12}, {"cb20", 20}, {"cb21", 21}, {"cb22", 22}, {"cb23", 23}, {"cb24", 24}};
    ULONG h, i;
    RC("f.sizes", "open_rc", open_it(p("F.TXT"), OPEN_RW_DENYNONE, &h));
    for (i = 0; i < sizeof t / sizeof t[0]; i++) {
        query_h(t[i].name, h, 1, t[i].cb);
        set_h(t[i].name, h, t[i].cb);
    }
    DosClose(h);
    for (i = 0; i < sizeof t / sizeof t[0]; i++) {
        query(cn("path_", t[i].name), p("F.TXT"), 1, t[i].cb);
        s0_dec(cn("f.path_", t[i].name), "set_rc", set_path(p("F.TXT"), t[i].cb));
    }
}

static void c_grown(void)
{
    ULONG h, got;
    RC("f.grown", "open_rc", open_it(p("F.TXT"), OPEN_RW_DENYNONE, &h));
    DosSetFilePtr(h, 0, FILE_END, &got);
    RC("f.grown", "write_rc", DosWrite(h, "abcdefghij", 10, &got));
    query_h("grown_handle", h, 1, sizeof(FS3));
    query("grown_path", p("F.TXT"), 1, sizeof(FS3));
    state("f.grown", "search", p("F.TXT"));
    DosClose(h);
    query("grown_closed", p("F.TXT"), 1, sizeof(FS3));
}

static void c_closed(void)
{
    ULONG h;
    RC("f.closed", "open_rc", open_it(p("F.TXT"), OPEN_RW_DENYNONE, &h));
    DosClose(h);
    query_h("closed", h, 1, sizeof(FS3));
    query_h("bad", 0x7777u, 1, sizeof(FS3));
}

static void c_writeonly(void)
{
    ULONG h;
    RC("f.write_only", "open_rc", open_it(p("F.TXT"), OPEN_ACCESS_WRITEONLY | OPEN_SHARE_DENYNONE, &h));
    query_h("write_only", h, 1, sizeof(FS3));
    DosClose(h);
}

static void device(const char *caso, const char *name)
{
    ULONG h;
    APIRET rc = open_it(name, OPEN_RW_DENYNONE, &h);
    s0_dec(cn("f.", caso), "open_rc", rc);
    if (rc != 0)
        return;
    query_h(caso, h, 1, sizeof(FS3));
    set_h(caso, h, sizeof(FS3));
}

static void c_con(void) { device("con", "CON"); }
static void c_nul(void) { device("nul", "NUL"); }

/* The standard output: a file, because RUN3.CMD redirects it. */
static void c_stdout(void) { query_h("stdout_file", 1, 1, sizeof(FS3)); }
static void c_stdin(void) { query_h("stdin", 0, 1, sizeof(FS3)); }

static void c_piper(void)
{
    ULONG r, w;
    RC("f.pipe_read", "create_rc", DosCreatePipe(&r, &w, 512));
    query_h("pipe_read", r, 1, sizeof(FS3));
}

static void c_pipew(void)
{
    ULONG r, w;
    RC("f.pipe_write", "create_rc", DosCreatePipe(&r, &w, 512));
    query_h("pipe_write", w, 1, sizeof(FS3));
    set_h("pipe_write", w, sizeof(FS3));
}

static void c_names(void)
{
    static const struct { const char *caso, *name; } t[] = {
        {"drive", "Q:\\F.TXT"}, {"final_slash", "E:\\SGK\\F.TXT\\"}, {"bad_char", "E:\\SGK\\A|B.TXT"},
        {"long_8_3", "E:\\SGK\\ABCDEFGHIJK.TXT"}, {"empty", ""}, {"device", "CON"}};
    ULONG i;
    for (i = 0; i < sizeof t / sizeof t[0]; i++) {
        s0_dec(cn("n.", t[i].caso), "set_rc", set_path(t[i].name, sizeof(FS3)));
        s0_dec(cn("n.", t[i].caso), "rmdir_rc", DosDeleteDir(t[i].name));
    }
    query("path_device", "CON", 1, sizeof(FS3));
}

/* The case where SGR2.EXE stopped, again and alone: the last one of RUN3.CMD. */
static void c_level5(void)
{
    ULONG h;
    RC("f.level5", "open_rc", open_it(p("F.TXT"), OPEN_RW_DENYNONE, &h));
    query_h("level5", h, 5, 260);
}

/* test/sg/image/sgi.c has the entry of the program in the image sg. */
#ifdef SG_IMAGE
#define sonda sgr3_sonda
#endif

ULONG __syscall sonda(const S0_ENTRADA *e)
{
    static const struct { const char *name; void (*run)(void); } t[] = {
        {"level99", c_level99}, {"sizes", c_sizes}, {"grown", c_grown}, {"closed", c_closed},
        {"wronly", c_writeonly}, {"devcon", c_con}, {"devnul", c_nul}, {"stdout", c_stdout}, {"stdin", c_stdin},
        {"piper", c_piper}, {"pipew", c_pipew}, {"names", c_names}, {"level5", c_level5}};
    static char w[16];
    const char *a = s0_args(e->linea);
    ULONG i;

    self = "SGR3.EXE";
    h10_word(&a, w, sizeof w);
    for (i = 0; i < sizeof t / sizeof t[0]; i++) {
        if (!s0_es(w, t[i].name))
            continue;
        s0_ini("SGR3");
        base[5] = 'K';
        DosCreateDir("E:\\SGK", 0);
        DosDelete(p("F.TXT"));
        dated(p("F.TXT"), 0);
        s0_texto("ini", "case", w, sizeof w);
        t[i].run();
        s0_texto("fin", "case", w, sizeof w);
        h10_screen("SGR3: case ended");
        return 0;
    }
    h10_screen("SGR3: unknown case");
    return 1;
}
