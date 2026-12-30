/*
 * The state from which every test of the server begins, the menu of requests over it, and
 * how a case runs: in a child, that leaves what it saw as text.
 */

#pragma once

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/wait.h>
#include <unistd.h>

#include "gen_files_const.h"
#include "gen_objref_const.h"
#include "prueba.h"
#include "sut.h"

#define R GEN_OBJREF_MODE_READ
#define W GEN_OBJREF_MODE_WRITE
#define EXISTING GEN_OBJREF_OPEN_EXISTING
#define CREATE GEN_OBJREF_OPEN_CREATE
#define REPLACE GEN_OBJREF_OPEN_REPLACE

#define PROC1 os_procid_make(1, 1)
#define PROC2 os_procid_make(2, 1)
#define PROC3 os_procid_make(3, 1)
#define PROC_FIRST(i) { (uint64_t)1 << 32 | (i) }
#define H(i) os_handle_make((i), 1)

/* Handles of the base state. */
enum { DISK_A = 10, DISK_B, OTHER_A, RAM_A, DISK_A_READ, P2_DISK_A = 20, P2_RAM_A, N3_OTHER_B = 30, NEW = 40 };

static os_procid_t now[4] = { { 0 }, PROC_FIRST(1), PROC_FIRST(2), PROC_FIRST(3) };   /* the processes */
static uint32_t hold_search, hold_dir, hold_file, hold_other;

static inline struct op op_new(enum op_kind kind, enum who who)
{
    static const uint32_t pids[WHO] = { [P1A] = 1, [P1B] = 1, [P2A] = 2, [N3A] = 3, [OBJECTS] = 1, [PROC] = 1, [OS2] = 1 };
    struct op o = { .kind = kind, .who = who, .proc = os_procid_make(pids[who], 1) };

    return o;
}

static inline struct op op_open(os_procid_t proc, uint32_t h, const char *path, uint32_t disp, uint32_t mode, uint32_t size)
{
    struct op o = op_new(OP_OPEN, OBJECTS);

    o.proc = proc;
    o.h = H(h);
    o.path = path;
    o.disp = disp;
    o.mode = mode;
    o.size = size;
    return o;
}

static inline struct op op_ref(enum op_kind kind, os_procid_t proc, uint32_t h)
{
    struct op o = op_new(kind, OBJECTS);

    o.proc = proc;
    o.h = H(h);
    return o;
}

static inline struct op op_io(enum op_kind kind, enum who who, uint32_t h, uint32_t size, uint32_t seed)
{
    struct op o = op_new(kind, who);

    o.h = H(h);
    o.size = size;
    o.seed = seed;
    return o;
}

static inline struct op op_seek(enum who who, uint32_t h, int64_t off, uint32_t whence)
{
    struct op o = op_io(OP_SEEK, who, h, 0, 0);

    o.off = off;
    o.mode = whence;
    return o;
}

static inline struct op op_path(enum op_kind kind, enum who who, const char *path, const char *to)
{
    struct op o = op_new(kind, who);

    o.path = path;
    o.to = to;
    return o;
}

static inline struct op op_hold(uint32_t mode, const char *path)
{
    struct op o = op_path(OP_HOLD, OS2, path, 0);

    o.mode = mode;
    return o;
}

static inline struct op op_held(enum op_kind kind, uint32_t hold)
{
    struct op o = op_new(kind, OS2);

    o.hold = hold;
    return o;
}

static inline struct op op_end(enum op_kind kind, os_procid_t proc, uint32_t slot)
{
    struct op o = op_new(kind, kind == OP_EXIT ? PROC : kind == OP_DRAIN ? OS2 : OBJECTS);

    o.proc = proc;
    o.hold = slot;
    return o;
}

/* The request alone: its answer, with the disks that end at once. */
static const struct answer *serve(struct op o)
{
    kernel_call(&o);
    sut_run();
    if (!answers[o.who].done)
        printf("no answer: %s\n", op_text(&o));
    return &answers[o.who];
}

static inline void must(struct op o)
{
    const struct answer *a = serve(o);

    CHECK_EQ(a->st, OS_OK);
    if (a->st != OS_OK)
        printf("  %s\n", op_text(&o));
}

static inline void base_state(void)
{
    sut_init();
    must(op_open(PROC1, DISK_A, "/disk/A.DAT", CREATE, R | W, 0));
    must(op_io(OP_WRITE, P1A, DISK_A, 9000, 1));
    must(op_open(PROC1, DISK_B, "/disk/B.DAT", CREATE, R | W, 0));
    must(op_io(OP_WRITE, P1A, DISK_B, 3000, 2));
    must(op_open(PROC1, OTHER_A, "/other/A.DAT", CREATE, R | W, 0));
    must(op_io(OP_WRITE, P1A, OTHER_A, 5000, 3));
    must(op_open(PROC1, RAM_A, "/ram/A.DAT", CREATE, R | W, 0));
    must(op_io(OP_WRITE, P1A, RAM_A, 2000, 4));
    must(op_open(PROC1, DISK_A_READ, "/disk/A.DAT", EXISTING, R, 0));
    must(op_open(PROC2, P2_DISK_A, "/disk/A.DAT", EXISTING, R, 0));
    must(op_open(PROC2, P2_RAM_A, "/ram/A.DAT", EXISTING, R, 0));
    must(op_open(PROC3, N3_OTHER_B, "/other/B.DAT", CREATE, R | W, 0));
    must(op_io(OP_WRITE, N3A, N3_OTHER_B, 3000, 5));
    must(op_path(OP_MKDIR, OS2, "/disk/DIR", 0));
    must(op_path(OP_MKDIR, OS2, "/disk/EMPTY", 0));
    must(op_path(OP_MKDIR, OS2, "/other/DIR", 0));
    must(op_open(PROC1, NEW, "/disk/DIR/X.TXT", CREATE, R | W, 100));
    must(op_ref(OP_DROP, PROC1, NEW));
    must(op_open(PROC1, NEW, "/disk/OLD.TXT", CREATE, R | W, 5000));
    must(op_ref(OP_DROP, PROC1, NEW));
    must(op_open(PROC1, NEW, "/ram/OLD.TXT", CREATE, R | W, 500));
    must(op_ref(OP_DROP, PROC1, NEW));
    must(op_hold(GEN_FILES_HOLD_SEARCH, "/disk/DIR"));
    hold_search = answers[OS2].hold;
    must(op_hold(GEN_FILES_HOLD_DIRECTORY, "/disk/DIR"));
    hold_dir = answers[OS2].hold;
    must(op_hold(R, "/disk/H9A.TXT"));
    hold_file = answers[OS2].hold;
    must(op_hold(GEN_FILES_HOLD_SEARCH, "/other/DIR"));
    hold_other = answers[OS2].hold;
    must(op_seek(P1A, DISK_A, 100, 0));
    must(op_seek(P1A, RAM_A, 0, 0));
    must(op_seek(P1A, OTHER_A, 0, 0));
    must(op_seek(N3A, N3_OTHER_B, 0, 0));
}

/* ---- the text of a case */

#define TEXT 12000u
static char *text;             /* shared with the children */

static inline void text_new(void)
{
    text = mmap(0, TEXT, PROT_READ | PROT_WRITE, MAP_SHARED | MAP_ANONYMOUS, -1, 0);
    if (text == MAP_FAILED)
        abort();
}

static void tell(const char *f, const char *a, const char *b)
{
    size_t n = strlen(text);

    snprintf(text + n, TEXT - n, f, a, b);
}

/* Runs fn(arg) in a child of the base state; its text, or how it died. */
static inline void child_run(void (*fn)(void *), void *arg)
{
    int status = 0;
    pid_t p;

    text[0] = 0;
    fflush(stdout);
    p = fork();
    if (p == 0) {
        prueba_fallas = 0;
        fn(arg);
        if (prueba_fallas != 0)
            tell("%schecks failed%s\n", "", "");
        fflush(stdout);
        _exit(0);
    }
    waitpid(p, &status, 0);
    if (!WIFEXITED(status) || WEXITSTATUS(status) != 0) {
        char t[64];

        snprintf(t, sizeof t, "%d", WIFEXITED(status) ? WEXITSTATUS(status) : 1000 + WTERMSIG(status));
        tell("DIED %s%s\n", t, "");
    }
}

static inline void tell_answer(const char *name, enum who w)
{
    tell("%s: %s\n", name, answers[w].done ? answers[w].text : "no answer");
}

/*
 * What programs would see from here: the state, every handle, every path and directory,
 * and that nothing stays taken after the end of the three processes.
 */
static inline void tell_rest(void)
{
    static const struct {
        enum who who;
        uint32_t h;
    } hs[] = {
        { P1B, DISK_A }, { P1B, DISK_B }, { P1B, OTHER_A }, { P1B, RAM_A }, { P1B, DISK_A_READ }, { P2A, P2_DISK_A },
        { P2A, P2_RAM_A }, { N3A, N3_OTHER_B }, { P1B, NEW }, { P1B, NEW + 1 }, { P2A, NEW + 2 },
    };
    static const char *const paths[] = {
        "/disk/A.DAT", "/disk/B.DAT", "/other/A.DAT", "/other/B.DAT", "/ram/A.DAT", "/disk/OLD.TXT", "/ram/OLD.TXT",
        "/disk/NEW.TXT", "/disk/NEW2.TXT", "/other/NEW.TXT", "/ram/NEW.TXT", "/disk/DIR", "/disk/EMPTY", "/disk/DIR/X.TXT",
        "/disk/DIR2",
    };
    static char state[6000];
    uint32_t i, k;

    sut_state(state, sizeof state);
    tell("%s%s", state, "");
    disks[0].mode = disks[1].mode = DISK_NOW;
    disks[0].fail_n = disks[1].fail_n = 0;
    for (i = 0; i < sizeof hs / sizeof hs[0]; i++) {
        serve(op_io(OP_QUERY, hs[i].who, hs[i].h, 0, 0));
        tell_answer("query", hs[i].who);
        if (answers[hs[i].who].st != OS_OK)
            continue;
        serve(op_seek(hs[i].who, hs[i].h, 0, 0));
        for (k = 0; k < 2; k++) {
            serve(op_io(OP_READ, hs[i].who, hs[i].h, 16000, 0));
            tell_answer("read", hs[i].who);
        }
    }
    for (i = 0; i < sizeof paths / sizeof paths[0]; i++)
        tell("%s %s\n", paths[i], serve(op_path(OP_STAT, OS2, paths[i], 0))->text);
    for (i = 0; i < 3; i++) {
        struct op o = op_held(OP_LIST_HOLD, i == 0 ? hold_search : i == 1 ? hold_dir : hold_other);

        for (k = 0; k < 6; k++) {
            o.size = k;
            serve(o);
            if (k > 0 && (answers[OS2].st != OS_OK || strstr(answers[OS2].text, "end=1") != 0))
                break;
            tell_answer("list", OS2);
        }
    }
    serve(op_end(OP_EXIT, now[1], 0));
    serve(op_end(OP_EXIT, now[2], 0));
    serve(op_end(OP_EXIT, now[3], 0));
    if (sut_taken() != 0 || sut_busy())
        tell("%ssomething stays taken%s\n", "", "");
}
