/*
 * Host test of the files server (Spec SR, R2; section 6, 1, 2, 4, 6 and 8): three processes
 * and three servers call at random over ram, bootfs and two disks, whose requests end or
 * fail when chance says, with ends of processes, drains and stopped threads. What the
 * server did, in the order in which it began it, is then done one by one on another
 * server from the same state: every answer, the disks with the log of their writes and
 * all that a program could see must be the same.
 *
 * Usage: test_random [first seed [number of seeds]]
 *        test_random serial: the same requests one by one, with a hash of what each
 *        schedule saw and wrote. expected/serial.txt has those of the server before Spec
 *        SR, R2: the answers and the writes of each request are the same.
 */

#include "base.h"

int prueba_fallas, prueba_checks;

#define EACH 400u        /* requests of one thread */
#define STEPS 1500u
#define HANDLES 8u       /* of each process, from 40 */

struct shared {
    struct op ops[WHO][EACH];
    unsigned from[WHO][EACH];        /* the open or the hold whose number ops uses, or 0 */
    char text[WHO][EACH][400];       /* empty: no answer, its thread was stopped */
    struct did did[4096];
    unsigned n_did, count[OP_KINDS], ends, stops, failed, blocks, meanwhile;
    char rest[TEXT];
};
static struct shared *sh;

static uint32_t rnd_state;
static int serial;             /* nothing at the same time */

static uint32_t rnd(uint32_t n)
{
    rnd_state = rnd_state * 1664525u + 1013904223u;
    return (rnd_state >> 8) % n;
}

/* ---- the callers */

enum handle_state { FREE, OPENING, OPEN_, CLOSING };
struct handle {
    enum handle_state state;
    unsigned from;                   /* the open that made its object */
    uint64_t obj;
    uint32_t gen;
};
static struct handle handles[4][HANDLES];
static enum { RUNNING, STOPPED, CLOSED } ending[4];
static struct {
    uint32_t pid, hold;
    unsigned from;
} holds[16];
static struct handle *of_objects;    /* the handle that objects works on */
static unsigned hold_of_os2;         /* the hold that OS2 asks for or releases, plus 1 */
static int draining = -1;            /* the thread that a drain waits for */

static const uint32_t pid_of[WHO] = { [P1A] = 1, [P1B] = 1, [P2A] = 2, [N3A] = 3 };

static void call(struct op o, unsigned from)
{
    unsigned n = kernel_serial[o.who] + 1u;

    if (n >= EACH)
        return;
    kernel_call(&o);
    if (serial)
        sut_run();
    sh->ops[o.who][n] = o;
    sh->from[o.who][n] = from;
    sh->count[o.kind]++;
}

static const char *path_any(void)
{
    static const char *const p[] = {
        "/disk/A.DAT", "/disk/OLD.TXT", "/disk/N1.TXT", "/disk/N2.TXT", "/disk/DIR", "/disk/DIR/X.TXT", "/disk/DIR/N.TXT",
        "/disk/EMPTY", "/disk/D2", "/disk/D2/Y", "/disk", "/other", "/other/A.DAT", "/other/N1.TXT", "/other/DIR",
        "/other/DIR/N.TXT", "/other/D2", "/ram/A.DAT", "/ram/N1.TXT", "/ram/OLD.TXT", "/ram", "/bootfs/hello.exe", "/none/X",
        "/disk/BAD*NAME", "bad", "/",
    };

    return p[rnd(sizeof p / sizeof p[0])];
}

static void path_request(enum who w)
{
    static const enum op_kind k[] = { OP_LIST, OP_REMOVE, OP_RENAME, OP_RENAME, OP_MKDIR, OP_RMDIR, OP_STAT, OP_SET,
                                      OP_EXISTS };
    struct op o = op_path(k[rnd(w == OS2 ? 9 : 8)], w, path_any(), 0);

    if (o.kind == OP_RENAME)
        o.to = path_any();
    if (o.kind == OP_LIST)
        o.size = rnd(6);
    if (o.kind == OP_SET) {
        o.mode = GEN_FILES_SET_ATTRIBUTES;
        o.disp = rnd(4);
    }
    call(o, 0);
}

static void thread_request(enum who w)
{
    struct handle *h = &handles[pid_of[w]][rnd(HANDLES)];
    static const enum op_kind k[] = { OP_WRITE, OP_WRITE, OP_READ, OP_READ, OP_SEEK, OP_FLUSH, OP_QUERY, OP_IO_STAT,
                                      OP_IO_SET };
    struct op o;
    unsigned i;

    for (i = 0; i < 8 && h->state != OPEN_ && rnd(20) != 0; i++)
        h = &handles[pid_of[w]][rnd(HANDLES)];
    if (w == N3A && rnd(3) == 0) {
        path_request(w);
        return;
    }
    if (h->state == OPENING)
        return;    /* objects has not given it yet */
    o = op_io(k[rnd(9)], w, 0, rnd(4) == 0 ? rnd(16000) : rnd(600), rnd_state);
    o.h = os_handle_make(40 + (uint32_t)(h - handles[pid_of[w]]), rnd(12) == 0 ? h->gen + 1u : h->gen);
    if (h->state != OPEN_ || rnd(3) == 0) {   /* those of the base state, until the process ends */
        static const uint32_t base[4][2] = { { 0, 1 }, { DISK_A, 5 }, { P2_DISK_A, 2 }, { N3_OTHER_B, 1 } };

        o.h = H(base[pid_of[w]][0] + rnd(base[pid_of[w]][1]));
    }
    if (o.kind == OP_SEEK) {
        o.off = (int64_t)rnd(9000);
        o.mode = rnd(3) == 0 ? 2 : 0;
        o.size = 0;
    }
    if (o.kind == OP_IO_SET) {
        o.mode = GEN_FILES_SET_ATTRIBUTES;
        o.disp = rnd(4) & 2u;
        o.size = 0;
    }
    call(o, 0);
}

static void objects_request(void)
{
    uint32_t pid = 1 + rnd(3);
    struct handle *h = &handles[pid][rnd(HANDLES)], *g;
    struct op o;

    if (ending[pid] == STOPPED) {
        call(op_end(OP_DROP_ALL, now[pid], 0), 0);
        ending[pid] = CLOSED;
        for (g = handles[pid]; g < handles[pid] + HANDLES; g++)
            g->state = FREE;
        of_objects = 0;
        return;
    }
    if (ending[pid] != RUNNING || h->state == OPENING || h->state == CLOSING)
        return;
    if (h->state == OPEN_ && rnd(2))
        return;
    of_objects = h;
    if (h->state == OPEN_) {
        o = op_ref(OP_DROP, now[pid], 0);
        o.h = os_handle_make(40 + (uint32_t)(h - handles[pid]), h->gen);
        call(o, 0);
        h->state = CLOSING;
        return;
    }
    h->gen++;
    h->state = OPENING;
    g = &handles[1 + rnd(3)][rnd(HANDLES)];
    if (rnd(4) == 0 && g->state == OPEN_) {
        o = op_ref(OP_ADD, now[pid], 0);
        o.obj = g->obj;
        o.mode = rnd(2) ? R | W : R;
        h->from = g->from;
        h->obj = g->obj;
    } else {
        static const uint32_t disp[] = { REPLACE, CREATE, EXISTING, EXISTING | CREATE, REPLACE | CREATE };
        static const uint32_t mode[] = { R, W, R | W, R | W, R | GEN_OBJREF_MODE_DENY_WRITE,
                                         R | W | GEN_OBJREF_MODE_DENY_READ };

        o = op_open(now[pid], 0, path_any(), disp[2 + rnd(3) - 2 * (rnd(4) == 0)], mode[rnd(6)], rnd(3) == 0 ? rnd(9000) : 0);
        h->from = 0;
    }
    o.h = os_handle_make(40 + (uint32_t)(h - handles[pid]), h->gen);
    call(o, h->from);
}

static void os2_request(void)
{
    uint32_t pid = 1 + rnd(3), i = rnd(16);
    struct op o;

    hold_of_os2 = 0;
    if (rnd(8) == 0 && draining < 0 && ending[1] == RUNNING) {
        enum who w = rnd(2) ? P1A : P1B;

        kernel_stop(w);
        draining = (int)w;
        sh->stops++;
        call(op_end(OP_DRAIN, now[1], w == P1A ? 1 : 2), 0);
        return;
    }
    if (rnd(2) == 0) {
        path_request(OS2);
        return;
    }
    if (holds[i].from == 0) {
        static const uint32_t mode[] = { R, R | GEN_OBJREF_MODE_DENY_WRITE, GEN_FILES_HOLD_DIRECTORY,
                                         GEN_FILES_HOLD_SEARCH };

        if (ending[pid] != RUNNING)
            return;
        o = op_hold(mode[rnd(4)], path_any());
        o.proc = now[pid];
        holds[i].pid = pid;
        hold_of_os2 = i + 1;
        call(o, 0);
        return;
    }
    if (ending[holds[i].pid] != RUNNING)
        return;
    o = op_held(rnd(4) == 0 ? OP_RELEASE : rnd(2) ? OP_READ_HOLD : OP_LIST_HOLD, holds[i].hold);
    o.proc = now[holds[i].pid];
    o.size = rnd(5);
    call(o, holds[i].from);
    if (o.kind == OP_RELEASE)
        holds[i].from = 0;
}

static void end_begin(uint32_t pid)
{
    enum who w;

    if (ending[pid] != RUNNING || (pid == 1 && draining >= 0))
        return;
    for (w = P1A; w <= N3A; w++) {
        if (pid_of[w] == pid)
            kernel_stop(w);
    }
    ending[pid] = STOPPED;
    sh->ends++;
}

static uint32_t exiting;

static void proc_request(void)
{
    uint32_t pid = 1 + rnd(3);

    if (ending[pid] != CLOSED || kernel_busy(OBJECTS))
        return;
    exiting = pid;
    call(op_end(OP_EXIT, now[pid], 0), 0);
}

/* An answer arrived: what its thread knows now. */
static void learn(enum who w)
{
    unsigned n = kernel_serial[w], i;
    const struct op *o = &sh->ops[w][n];
    const struct answer *a = &answers[w];

    if (!a->done || n == 0 || sh->text[w][n][0] != 0)
        return;
    snprintf(sh->text[w][n], sizeof sh->text[w][n], "%s", a->text);
    if (a->st != OS_OK)
        sh->failed++;
    if (w == OBJECTS && of_objects != 0) {
        if (of_objects->state == CLOSING) {
            of_objects->state = FREE;
        } else if (of_objects->state == OPENING) {
            of_objects->state = a->st == OS_OK ? OPEN_ : FREE;
            if (o->kind == OP_OPEN) {
                of_objects->from = n;
                of_objects->obj = a->obj;
            }
        }
        of_objects = 0;
    }
    if (o->kind == OP_HOLD && a->st == OS_OK && hold_of_os2 != 0) {
        holds[hold_of_os2 - 1].from = n;
        holds[hold_of_os2 - 1].hold = a->hold;
    }
    if (o->kind == OP_DRAIN)
        draining = -1;
    if (o->kind == OP_EXIT) {
        for (i = 0; i < 16; i++) {
            if (holds[i].from != 0 && holds[i].pid == exiting)
                holds[i].from = 0;
        }
        now[exiting] = os_procid_make(exiting, os_procid_gen(now[exiting]) + 1u);
        ending[exiting] = RUNNING;
    }
}

/* A hold for a process that has ended meanwhile is gone too. */
static void learn_all(void)
{
    enum who w;

    for (w = 0; w < WHO; w++)
        learn(w);
}

/* In half of the schedules a block of one disk fails. */
static void fail_at_random(void)
{
    if (rnd(2)) {
        unsigned d = rnd(2);

        disks[d].fail_n = 1 + rnd(300);
    }
}

static void run_random(void *arg)
{
    unsigned s;
    enum who w;

    rnd_state = *(const uint32_t *)arg * 7919u + 11u;
    memset(kernel_serial, 0, sizeof kernel_serial);
    n_did = 0;
    disk_reset();
    sut_forget_copies();
    disks[0].mode = disks[1].mode = serial ? DISK_NOW : DISK_HELD;
    fail_at_random();
    for (s = 0; s < STEPS; s++) {
        uint32_t r = rnd(100), d = rnd(2);

        if (r < 35) {
            w = (enum who)rnd(4);
            if (!kernel_busy(w) && ending[pid_of[w]] == RUNNING && draining != (int)w)
                thread_request(w);
        } else if (r < 45) {
            if (!kernel_busy(OBJECTS))
                objects_request();
        } else if (r < 52) {
            if (!kernel_busy(OS2))
                os2_request();
        } else if (r < 54) {
            if (!kernel_busy(PROC))
                proc_request();
        } else if (r == 54 && rnd(3) == 0) {
            /* os2 holds nothing new for a process that ends */
            end_begin(1 + rnd(3));
        } else if (r < 78) {
            if (disks[d].pending) {
                disk_complete_stale(d);
                disk_complete(d);
            }
        } else {
            if (!serial)
                sut_once();
        }
        for (w = 0; w < WHO; w++) {
            if (!answers[w].done || kernel_serial[w] == 0 || sh->text[w][kernel_serial[w]][0] != 0)
                continue;
            sh->meanwhile += disks[0].pending || disks[1].pending;
        }
        learn_all();
    }
    if (!serial)
        disks[0].mode = disks[1].mode = DISK_SOON;
    sut_run();
    learn_all();
    for (w = 0; w < WHO; w++) {
        if (kernel_busy(w))
            tell("%sa request had no answer%s\n", "", "");
    }
    if (sut_busy())
        tell("%sthe server is busy with nothing to do%s\n", "", "");
    sh->blocks = disks[0].count + disks[1].count;
    memcpy(sh->did, did, n_did * sizeof did[0]);
    sh->n_did = n_did;
    now[0].v = 0;
    memcpy(sh->rest, now, sizeof now);      /* for the serial run */
    tell_rest();
}

/* ---- the same, one by one */

static uint64_t objs[EACH];
static uint32_t held_ids[EACH];

static void compare(enum who w, unsigned n, const char *got)
{
    if (sh->text[w][n][0] != 0 && strcmp(got, sh->text[w][n]) != 0) {
        printf("%s number %u: got %s, serial %s\n", op_text(&sh->ops[w][n]), n, sh->text[w][n], got);
        tell("%san answer differs%s\n", "", "");
    }
}

static int is_target(unsigned i, enum who w, unsigned n)
{
    for (; i < sh->n_did; i++) {
        if (sh->did[i].kind == DID_TARGET && sh->did[i].who == w && sh->did[i].serial == n)
            return 1;
    }
    return 0;
}

static void run_serial(void *arg)
{
    unsigned i;
    static int roots[WHO];
    char t[32];

    /* The same failure of the device: it counts the blocks of its disk. */
    rnd_state = *(const uint32_t *)arg * 7919u + 11u;
    disk_reset();
    sut_forget_copies();
    fail_at_random();
    memcpy(now, sh->rest, sizeof now);
    for (i = 0; i < sh->n_did; i++) {
        const struct did *x = &sh->did[i];
        struct op o;

        if (x->kind != DID_REQUEST && x->kind != DID_TARGET) {
            sut_do(x);
            continue;
        }
        o = sh->ops[x->who][x->serial];
        if (o.kind == OP_DRAIN || o.kind == OP_EXIT || o.kind == OP_DROP_ALL)
            continue;   /* its work has its own records */
        if (x->kind == DID_TARGET) {
            snprintf(t, sizeof t, " status=%u", (unsigned)sut_rename_target(o.to, roots[x->who]));
            compare(x->who, x->serial, t);
            continue;
        }
        if (o.kind == OP_RENAME && is_target(i, x->who, x->serial)) {
            if (sut_rename_source(o.path, &roots[x->who]) != OS_OK)
                tell("%sthe source of a rename differs%s\n", "", "");
            continue;
        }
        if (o.kind == OP_ADD)
            o.obj = objs[sh->from[x->who][x->serial]];
        else if (sh->from[x->who][x->serial] != 0)
            o.hold = held_ids[sh->from[x->who][x->serial]];
        serve(o);
        compare(x->who, x->serial, answers[x->who].text);
        if (o.kind == OP_OPEN)
            objs[x->serial] = answers[x->who].obj;
        if (o.kind == OP_HOLD)
            held_ids[x->serial] = answers[x->who].hold;
    }
    tell_rest();
}

static void serial_hashes(void)
{
    uint32_t seed;

    serial = 1;
    for (seed = 1; seed <= 60; seed++) {
        uint32_t h = 2166136261u;
        const char *p;
        unsigned w, i, n = 0;

        memset(sh, 0, sizeof *sh);
        child_run(run_random, &seed);
        for (w = 0; w < WHO; w++) {
            for (i = 0; i < EACH; i++) {
                n += sh->text[w][i][0] != 0;
                for (p = sh->text[w][i]; *p != 0; p++)
                    h = (h ^ (uint8_t)*p) * 16777619u;
            }
        }
        for (p = text; *p != 0; p++)
            h = (h ^ (uint8_t)*p) * 16777619u;
        printf("%u requests %u refused %u blocks %u hash %08x\n", seed, n, sh->failed, sh->blocks, h);
        if (strstr(text, "DIED") != 0 || strstr(text, "had no answer") != 0)
            printf("%s", text);
    }
}

int main(int argc, char **argv)
{
    uint32_t seed = argc > 1 ? (uint32_t)atoi(argv[1]) : 1, n = argc > 2 ? (uint32_t)atoi(argv[2]) : 100, last = seed + n;
    static char got[TEXT];
    unsigned long requests = 0, did_all = 0, ends = 0, stops = 0, failed = 0, blocks = 0, meanwhile = 0;
    unsigned k, schedules = 0;

    setvbuf(stdout, 0, _IOLBF, 0);
    text_new();
    sh = mmap(0, sizeof *sh, PROT_READ | PROT_WRITE, MAP_SHARED | MAP_ANONYMOUS, -1, 0);
    if (sh == MAP_FAILED)
        abort();
    base_state();
    if (argc > 1 && strcmp(argv[1], "serial") == 0) {
        serial_hashes();
        return prueba_fallas != 0;
    }
    for (; seed < last && prueba_fallas < 5; seed++) {
        memset(sh, 0, sizeof *sh);
        child_run(run_random, &seed);
        strcpy(got, text);
        for (k = 0; k < OP_KINDS; k++)
            requests += sh->count[k];
        did_all += sh->n_did;
        ends += sh->ends;
        stops += sh->stops;
        failed += sh->failed;
        blocks += sh->blocks;
        meanwhile += sh->meanwhile;
        child_run(run_serial, &seed);
        schedules++;
        if (strcmp(got, text) != 0 || strstr(got, "DIED") != 0 || strstr(got, "answer") != 0 ||
            strstr(got, "stays taken") != 0) {
            const char *a = got, *b = text;

            while (*a != 0 && *a == *b)
                a++, b++;
            while (a > got && a[-1] != '\n')
                a--, b--;
            prueba_fallas++;
            printf("seed %u differs: got %.200s\n--- serial %.200s\n", seed, a, b);
        }
    }
    printf("random: %u schedules, %lu requests (%lu refused, %lu answered while a disk worked), %lu blocks, %lu "
           "parts done, %lu ends of processes, %lu drains; %d failures\n",
           schedules, requests, failed, meanwhile, blocks, did_all, ends, stops, prueba_fallas);
    return prueba_fallas != 0;
}
