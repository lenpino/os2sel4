/*
 * Host tests of the files server (Spec SR, R2; section 6, 1 to 3): for every request
 * that waits for the disk, and at each block for which it waits, another request
 * arrives. The answers, the disks and all that programs see later must be those of a
 * serial order, and in one volume those of the order of arrival. The same with a failure of
 * the disk at each block, with the volumes whose requests end in any order, and with
 * completions that come late or twice.
 *
 * Usage: test_interleave [part parts]: only the cases of one of several parts.
 */

#include "base.h"

int prueba_fallas, prueba_checks;

#define MAX_OPS 80
static struct op first[MAX_OPS], second[MAX_OPS];
static unsigned n_first, n_second;

static void menu(void)
{
    struct op *a = first, *b = second;
    struct op o;

    /* The requests that wait: on disk. */
    *a++ = op_open(PROC1, NEW, "/disk/A.DAT", EXISTING, R, 0);
    *a++ = op_open(PROC1, NEW, "/disk/NEW.TXT", CREATE, R | W, 0);
    *a++ = op_open(PROC1, NEW, "/disk/NEW.TXT", CREATE, R | W, 5000);
    *a++ = op_open(PROC1, NEW, "/disk/OLD.TXT", REPLACE, R | W, 0);
    *a++ = op_open(PROC1, NEW, "/disk/OLD.TXT", REPLACE, R | W, 9000);
    *a++ = op_open(PROC1, NEW, "/disk/NONE.TXT", EXISTING, R, 0);
    *a++ = op_io(OP_WRITE, P1A, DISK_A, 300, 21);
    *a++ = op_io(OP_WRITE, P1A, DISK_A, 12000, 22);
    *a++ = op_io(OP_READ, P1A, DISK_A, 400, 0);
    *a++ = op_io(OP_READ, P1A, DISK_A, 9000, 0);
    *a++ = op_io(OP_FLUSH, P1A, DISK_A, 0, 0);
    *a++ = op_seek(P1A, DISK_A, -10, 2);
    *a++ = op_io(OP_IO_STAT, P1A, DISK_A, 0, 0);
    o = op_io(OP_IO_SET, P1A, DISK_B, 0, 0);
    o.mode = GEN_FILES_SET_ATTRIBUTES;
    o.disp = GEN_FILES_ATTR_HIDDEN;
    *a++ = o;
    *a++ = op_ref(OP_DROP, PROC1, DISK_A);
    *a++ = op_ref(OP_ADD, PROC1, DISK_A);
    a[-1].obj = 3;   /* the file of ram: the reference to disk closes */
    a[-1].mode = R;
    *a++ = op_end(OP_DROP_ALL, PROC1, 0);
    *a++ = op_end(OP_EXIT, PROC1, 0);
    *a++ = op_hold(R, "/disk/OLD.TXT");
    *a++ = op_hold(GEN_FILES_HOLD_SEARCH, "/disk/EMPTY");
    *a++ = op_held(OP_READ_HOLD, hold_file);
    *a++ = op_held(OP_LIST_HOLD, hold_search);
    *a++ = op_held(OP_RELEASE, hold_dir);
    *a++ = op_path(OP_EXISTS, OS2, "/disk/OLD.TXT", 0);
    *a++ = op_path(OP_LIST, OS2, "/disk", 0);
    *a++ = op_path(OP_REMOVE, OS2, "/disk/OLD.TXT", 0);
    *a++ = op_path(OP_RENAME, OS2, "/disk/OLD.TXT", "/disk/NEW2.TXT");
    *a++ = op_path(OP_RENAME, OS2, "/disk/OLD.TXT", "/other/NEW.TXT");
    *a++ = op_path(OP_RENAME, N3A, "/disk/OLD.TXT", "/ram/NEW.TXT");
    *a++ = op_path(OP_MKDIR, OS2, "/disk/DIR2", 0);
    *a++ = op_path(OP_RMDIR, OS2, "/disk/EMPTY", 0);
    *a++ = op_path(OP_STAT, OS2, "/disk/DIR/X.TXT", 0);
    o = op_path(OP_SET, OS2, "/disk/OLD.TXT", 0);
    o.mode = GEN_FILES_SET_ATTRIBUTES;
    o.disp = GEN_FILES_ATTR_READ_ONLY;
    *a++ = o;
    n_first = (unsigned)(a - first);

    /* What arrives meanwhile: ram and bootfs, the other disk, the same volume, and the ends. */
    *b++ = op_io(OP_WRITE, P1B, RAM_A, 700, 31);
    *b++ = op_io(OP_READ, P2A, P2_RAM_A, 9000, 0);
    *b++ = op_path(OP_REMOVE, N3A, "/ram/OLD.TXT", 0);
    *b++ = op_path(OP_STAT, N3A, "/bootfs/hello.exe", 0);
    *b++ = op_open(PROC1, NEW + 1, "/ram/NEW.TXT", CREATE, R | W, 300);
    *b++ = op_open(PROC2, NEW + 2, "/other/NEW.TXT", CREATE, R | W, 3000);
    *b++ = op_open(PROC2, NEW + 2, "/other/NONE/X", EXISTING, R, 0);
    *b++ = op_io(OP_WRITE, N3A, N3_OTHER_B, 9000, 32);
    *b++ = op_io(OP_READ, P1B, OTHER_A, 5000, 0);
    *b++ = op_io(OP_WRITE, P1B, DISK_A, 500, 33);
    *b++ = op_io(OP_READ, P2A, P2_DISK_A, 5000, 0);
    *b++ = op_seek(P1B, DISK_A, 50, 0);
    *b++ = op_path(OP_REMOVE, N3A, "/disk/OLD.TXT", 0);
    *b++ = op_path(OP_RENAME, N3A, "/disk/OLD.TXT", "/disk/NEW.TXT");
    *b++ = op_path(OP_RENAME, N3A, "/other/B.DAT", "/disk/NEW.TXT");
    *b++ = op_open(PROC2, NEW + 2, "/disk/NEW.TXT", CREATE, R | W, 100);
    *b++ = op_io(OP_QUERY, P1B, DISK_B, 0, 0);
    *b++ = op_io(OP_QUERY, P2A, 63, 0, 0);
    *b++ = op_io(OP_READ, P2A, P2_DISK_A, 100, 0);
    b[-1].h = os_handle_make(P2_DISK_A, 9);   /* another generation */
    *b++ = op_ref(OP_DROP, PROC1, DISK_A);
    *b++ = op_ref(OP_DROP, PROC1, RAM_A);
    *b++ = op_ref(OP_DROP, PROC1, OTHER_A);
    *b++ = op_ref(OP_ADD, PROC2, NEW + 2);
    b[-1].obj = 3;
    b[-1].mode = R;
    *b++ = op_end(OP_DROP_ALL, PROC1, 0);
    *b++ = op_end(OP_EXIT, PROC1, 0);
    *b++ = op_end(OP_EXIT, PROC2, 0);
    *b++ = op_end(OP_DRAIN, PROC1, 1);
    *b++ = op_held(OP_RELEASE, hold_other);
    *b++ = op_hold(R, "/ram/OLD.TXT");
    n_second = (unsigned)(b - second);
}

/* The threads that must be stopped before b is asked for, as proc and the personality do. */
static int stops(const struct op *b, enum who w)
{
    if (b->kind == OP_DRAIN)
        return w == P1A;
    if (b->kind != OP_EXIT && b->kind != OP_DROP_ALL)
        return 0;
    return os_procid_index(b->proc) == 1 ? w == P1A || w == P1B : w == P2A;
}

static int on_disk(const struct op *o)
{
    return o->path == 0 ? !((o->kind == OP_WRITE || o->kind == OP_READ || o->kind == OP_DROP || o->kind == OP_QUERY ||
                             o->kind == OP_SEEK) && os_handle_index(o->h) != DISK_A && os_handle_index(o->h) != P2_DISK_A &&
                            os_handle_index(o->h) != DISK_B) && o->kind != OP_ADD
                        : strncmp(o->path, "/disk", 5) == 0 || (o->to != 0 && strncmp(o->to, "/disk", 5) == 0);
}

static int on_other(const struct op *o)
{
    return o->path == 0 ? os_handle_index(o->h) == OTHER_A || os_handle_index(o->h) == N3_OTHER_B
                        : strncmp(o->path, "/other", 6) == 0;
}

static int stops_any(const struct op *b)
{
    return b->kind == OP_DRAIN || b->kind == OP_EXIT || b->kind == OP_DROP_ALL;
}

struct how {
    const struct op *a, *b;
    unsigned wait;          /* b arrives at this wait of a, from 1; 0: serial */
    int b_first;            /* serial: b, then a */
    unsigned fail;          /* the block of disk that fails; 0: none */
    int done;               /* it was done all the same */
    int other_first;        /* the disk other ends its requests before disk */
    int waits;              /* only counts the waits of a */
};

static void stop_for(const struct op *b)
{
    enum who w;

    for (w = 0; w < WHO; w++) {
        if (stops(b, w))
            kernel_stop(w);
    }
}

static void run_case(void *arg)
{
    const struct how *h = arg;
    int stopped = h->b != 0 && stops(h->b, h->a->who);
    unsigned n = 0, d;

    sut_forget_copies();
    disk_reset();
    disks[0].fail_n = h->fail;
    disks[0].fail_done = h->done;
    if (h->waits || h->wait != 0)
        disks[0].mode = disks[1].mode = DISK_HELD;
    if (h->b_first) {
        serve(*h->b);
        serve(*h->a);
    } else if (h->wait == 0 && !h->waits) {
        serve(*h->a);
        stop_for(h->b);
        serve(*h->b);
    } else {
        kernel_call(h->a);
        sut_run();
        while (disks[0].pending || disks[1].pending) {
            if (++n == h->wait) {
                if (h->b->who == h->a->who)
                    abort();
                stop_for(h->b);
                kernel_call(h->b);
                sut_run();
                if (h->b->kind == OP_DRAIN && stopped && disks[0].pending && answers[h->b->who].done)
                    tell("%sthe drain did not wait%s\n", "", "");
                /* A request of another volume does not wait for disk. */
                while (h->other_first && disks[1].pending) {
                    disk_complete(1);
                    sut_run();
                }
                if (!on_disk(h->b) && !stops_any(h->b) && (h->other_first || !on_other(h->b)) &&
                    !answers[h->b->who].done)
                    tell("%sthe other volume waited for disk%s\n", "", "");
            }
            if (!disks[0].pending && !disks[1].pending)
                break;
            d = h->other_first ? (disks[1].pending ? 1 : 0) : (disks[0].pending ? 0 : 1);
            disk_complete_stale(d);
            disk_complete(d);
            disk_complete_stale(d);
            sut_run();
        }
        if (h->waits) {
            char t[16];

            snprintf(t, sizeof t, "%u", n);
            tell("%s%s", t, "");
            return;
        }
    }
    tell("a: %s%s\n", stopped ? "stopped" : answers[h->a->who].done ? answers[h->a->who].text : "no answer", "");
    if (stopped && h->wait != 0 && answers[h->a->who].done)
        tell("%sa stopped thread had an answer%s\n", "", "");
    tell_answer("b", h->b->who);
    tell_rest();
}

static unsigned waits_of(const struct op *a, unsigned fail, int done)
{
    struct how h = { .a = a, .fail = fail, .done = done, .waits = 1 };

    child_run(run_case, &h);
    if (strstr(text, "DIED") != 0) {
        printf("%s: %s", op_text(a), text);
        return 0;
    }
    return (unsigned)atoi(text);
}

static void differ(const char *want, const char *got)
{
    while (*want != 0 || *got != 0) {
        size_t n = strcspn(want, "\n"), m = strcspn(got, "\n");

        if (n != m || memcmp(want, got, n) != 0) {
            printf("  serial: %.*s\n  got:    %.*s\n", (int)n, want, (int)m, got);
            return;
        }
        want += n + (want[n] != 0);
        got += m + (got[m] != 0);
    }
}

static unsigned cases, as_ab, as_ba, waits_total;

/* Every wait of a with b in the middle, against the two serial orders. */
static void pair(const struct op *a, const struct op *b, unsigned waits, unsigned fail, int done, unsigned step)
{
    static char ab[TEXT], ba[TEXT];
    struct how h = { .a = a, .b = b, .fail = fail, .done = done };
    int other;
    unsigned k;

    child_run(run_case, &h);
    strcpy(ab, text);
    h.b_first = 1;
    child_run(run_case, &h);
    strcpy(ba, text);
    h.b_first = 0;
    for (k = 1; k <= waits; k += step) {
        for (other = 0; other < 2; other++) {
            h.wait = k;
            h.other_first = other;
            child_run(run_case, &h);
            cases++;
            prueba_checks++;
            if (strcmp(text, ab) == 0) {
                as_ab++;
                continue;
            }
            /* In the same volume, or of the same process, only the order of arrival. */
            if (!on_disk(b) && !stops(b, a->who) && strcmp(text, ba) == 0) {
                as_ba++;
                continue;
            }
            prueba_fallas++;
            if (prueba_fallas < 40) {
                printf("%s, wait %u (fail %u): %s\n", op_text(a), k, fail, op_text(b));
                differ(ab, text);
            }
        }
    }
}

int main(int argc, char **argv)
{
    unsigned part = argc > 2 ? (unsigned)atoi(argv[1]) : 0, parts = argc > 2 ? (unsigned)atoi(argv[2]) : 1;
    unsigned i, k, f, job = 0;

    setvbuf(stdout, 0, _IOLBF, 0);
    text_new();
    base_state();
    CHECK_EQ(sut_busy(), 0);
    menu();
    for (i = 0; i < n_first; i++) {
        unsigned waits;

        if (job++ % parts != part)
            continue;
        waits = waits_of(&first[i], 0, 0);
        if (getenv("SHOW") != 0)
            printf("%-60s %u waits\n", op_text(&first[i]), waits);
        waits_total += waits;
        /* The step of an end asks nothing of a disk: what FIRST_LIMIT of servidor.c rests on. */
        if (first[i].kind == OP_DROP || first[i].kind == OP_DROP_ALL || first[i].kind == OP_EXIT)
            CHECK_EQ(waits, 0);
        for (k = 0; k < n_second; k++) {
            if (second[k].who != first[i].who)
                pair(&first[i], &second[k], waits, 0, 0, 1);
        }
        /* A failure at each block, with one request of each kind in the middle. */
        for (f = 1; f <= waits; f++) {
            static const unsigned some[] = { 0, 7, 10, 24 };
            unsigned w = waits_of(&first[i], f, (int)(f & 1u));

            for (k = 0; k < sizeof some / sizeof some[0]; k++) {
                if (second[some[k]].who != first[i].who)
                    pair(&first[i], &second[some[k]], w, f, (int)(f & 1u), w > 4 ? w / 3u : 1u);
            }
        }
    }
    printf("interleave: %u cases of %u waits, %u as the order of arrival and %u as the other; %d checks, %d failures\n", cases,
           waits_total, as_ab, as_ba, prueba_checks, prueba_fallas);
    return prueba_fallas != 0;
}
