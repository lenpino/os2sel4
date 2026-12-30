/*
 * Host tests of the files server (Spec SR, R2; section 6, 5, 6 and 8): with every disk
 * request suspended the others are served; no request in line reaches another file; and the loop
 * attends to messages and notices while its lines never empty, and the reverse.
 */

#include "base.h"

int prueba_fallas, prueba_checks;

static void hold_disks(void)
{
    sut_forget_copies();
    disk_reset();
    disks[0].mode = disks[1].mode = DISK_HELD;
}

static void finish(void)
{
    unsigned n = 0;

    disks[0].mode = disks[1].mode = DISK_SOON;
    if (disks[0].pending || disks[1].pending || kernel_waiting() || sut_busy())
        sut_run();
    for (n = 0; n < WHO; n++)
        CHECK_EQ(kernel_busy((enum who)n), 0);
    CHECK_EQ(sut_busy(), 0);
    serve(op_end(OP_EXIT, now[1], 0));
    serve(op_end(OP_EXIT, now[2], 0));
    serve(op_end(OP_EXIT, now[3], 0));
    CHECK_EQ(sut_taken(), 0);
}

static void ask(struct op o)
{
    kernel_call(&o);
    sut_run();
}

/* ---- 5: both disks suspended, each with a request that runs and others in line */

static void suspended(void *arg)
{
    (void)arg;
    hold_disks();
    ask(op_io(OP_READ, P1A, DISK_A, 9000, 0));
    ask(op_io(OP_READ, N3A, N3_OTHER_B, 3000, 0));
    ask(op_io(OP_WRITE, P1B, DISK_A, 300, 1));
    CHECK_EQ(disks[0].pending && disks[1].pending, 1);
    CHECK_EQ(answers[P1A].done || answers[N3A].done || answers[P1B].done, 0);
    CHECK_EQ(serve(op_io(OP_READ, P2A, P2_RAM_A, 2000, 0))->st, OS_OK);
    CHECK_EQ(serve(op_io(OP_QUERY, P2A, P2_DISK_A, 0, 0))->st, OS_OK);
    CHECK_EQ(serve(op_path(OP_STAT, OS2, "/bootfs/hello.exe", 0))->st, OS_OK);
    CHECK_EQ(serve(op_path(OP_LIST, OS2, "/ram", 0))->st, OS_OK);
    CHECK_EQ(serve(op_open(PROC2, NEW, "/ram/NEW.TXT", CREATE, R | W, 100))->st, OS_OK);
    CHECK_EQ(serve(op_io(OP_WRITE, P2A, NEW, 5000, 1))->st, OS_OK);
    CHECK_EQ(serve(op_end(OP_DRAIN, PROC2, 1))->st, OS_OK);
    CHECK_EQ(serve(op_ref(OP_DROP, PROC2, NEW))->st, OS_OK);
    /* A process with nothing on the disks ends at once. */
    must(op_open(os_procid_make(5, 1), NEW, "/ram/P5.TXT", CREATE, R | W, 100));
    CHECK_EQ(serve(op_end(OP_DROP_ALL, os_procid_make(5, 1), 0))->done, 1);
    CHECK_EQ(serve(op_end(OP_EXIT, os_procid_make(5, 1), 0))->done, 1);
    CHECK_EQ(answers[P1A].done || answers[N3A].done || answers[P1B].done, 0);
    CHECK_EQ(disks[0].count, 1);
    finish();
    CHECK_EQ(answers[P1A].done && answers[N3A].done && answers[P1B].done, 1);
}

static void wait_on_main(void *arg)
{
    (void)arg;
    sut_wait_on_main();
}

/* ---- 6: a request in line whose handle closes, or is of another file when its turn comes */

/* P1A reads disk, P1B is in line behind it with h; then happens change, and all goes on. */
static void in_line(struct op line, const struct op *change, unsigned n, enum os_status want)
{
    unsigned i;

    hold_disks();
    ask(op_io(OP_READ, P1A, DISK_A, 9000, 0));
    ask(line);
    CHECK_EQ(answers[line.who].done, 0);
    for (i = 0; i < n; i++) {
        while (kernel_busy(change[i].who)) {   /* the server that asks waits for the one before */
            disk_complete(0);
            sut_run();
        }
        ask(change[i]);
    }
    disks[0].mode = DISK_SOON;
    sut_run();
    CHECK_EQ(answers[line.who].done, 1);
    CHECK_EQ(answers[line.who].st, want);
}

static void closed_in_line(void *arg)
{
    const struct op change[] = { op_ref(OP_DROP, PROC1, DISK_B) };

    (void)arg;
    /* The write arrived before, and it is of the same volume: it runs before the close. */
    in_line(op_io(OP_WRITE, P1B, DISK_B, 10, 1), change, 1, OS_OK);
    CHECK_EQ(serve(op_io(OP_WRITE, P1B, DISK_B, 10, 1))->st, OS_INVALID_HANDLE);
    finish();
}

/* An end passes the line: the request of a thread that was not stopped finds its handle closed. */
static void closed_by_an_end(void *arg)
{
    const struct op change[] = { op_end(OP_DROP_ALL, PROC2, 0) };
    struct op add = op_ref(OP_ADD, PROC2, P2_DISK_A);

    (void)arg;
    in_line(op_held(OP_READ_HOLD, hold_file), change, 1, OS_OK);
    CHECK_EQ(serve(op_io(OP_READ, P2A, P2_DISK_A, 10, 0))->st, OS_INVALID_HANDLE);
    /* The same index in the same volume, for the file of B: another generation of the handle. */
    must(op_open(PROC2, NEW, "/disk/B.DAT", EXISTING, R, 0));
    add.h = os_handle_make(P2_DISK_A, 2);
    add.obj = answers[OBJECTS].obj;
    add.mode = R;
    must(add);
    CHECK_EQ(serve(op_io(OP_READ, P2A, P2_DISK_A, 10, 0))->st, OS_INVALID_HANDLE);
    finish();
}

/* The index of the process is reused while a write of the old one runs: the new one has its own files. */
static void process_reused(void *arg)
{
    os_procid_t next = os_procid_make(1, 2);
    struct op o;
    uint32_t before;

    (void)arg;
    hold_disks();
    ask(op_io(OP_WRITE, P1A, DISK_A, 5000, 9));
    ask(op_io(OP_WRITE, P1B, DISK_B, 500, 9));
    kernel_stop(P1A);
    kernel_stop(P1B);
    before = disks[0].count;
    ask(op_end(OP_DROP_ALL, PROC1, 0));
    CHECK_EQ(answers[OBJECTS].done, 0);      /* it waits for the write that runs */
    disks[0].mode = disks[1].mode = DISK_SOON;
    sut_run();
    CHECK_EQ(answers[OBJECTS].done, 1);
    CHECK_EQ(disks[0].count > before, 1);
    CHECK_EQ(serve(op_end(OP_EXIT, PROC1, 0))->done, 1);
    now[1] = next;
    o = op_open(next, DISK_A, "/disk/B.DAT", EXISTING, R | W, 0);
    must(o);
    CHECK_EQ(serve(op_io(OP_READ, P1A, DISK_A, 9000, 0))->st, OS_OK);
    CHECK_EQ(strstr(answers[P1A].text, "n=3000 ") != 0, 1);        /* the write in line never ran */
    must(op_path(OP_STAT, OS2, "/disk/A.DAT", 0));
    CHECK_EQ(strstr(answers[OS2].text, "size=9000 ") != 0, 1);     /* the one that ran did, whole */
    finish();
}

/* Two threads with one position: each chunk whole, in the order of arrival. */
static void one_position(void *arg)
{
    (void)arg;
    must(op_seek(P1A, DISK_A, 0, 0));
    hold_disks();
    ask(op_io(OP_WRITE, P1A, DISK_A, 3000, 5));
    ask(op_io(OP_WRITE, P1B, DISK_A, 1000, 6));
    disks[0].mode = DISK_SOON;
    sut_run();
    CHECK_EQ(answers[P1A].st == OS_OK && answers[P1B].st == OS_OK, 1);
    must(op_seek(P1A, DISK_A, 0, 1));
    CHECK_EQ(strstr(answers[P1A].text, "pos=4000 ") != 0, 1);
    finish();
}

/* A hold that a server asks for a process that ends meanwhile: nothing of it stays (found by test_random). */
static void hold_and_end(void *arg)
{
    struct op o = op_hold(R, "/disk/OLD.TXT");

    (void)arg;
    o.proc = PROC2;
    hold_disks();
    ask(op_io(OP_READ, P1A, DISK_A, 9000, 0));
    ask(o);
    kernel_stop(P2A);
    ask(op_end(OP_EXIT, PROC2, 0));
    CHECK_EQ(answers[OS2].done || answers[PROC].done, 0);
    disks[0].mode = DISK_SOON;
    sut_run();
    CHECK_EQ(answers[OS2].done && answers[PROC].done, 1);
    CHECK_EQ(serve(op_path(OP_REMOVE, OS2, "/disk/OLD.TXT", 0))->st, OS_OK);
    now[2] = os_procid_make(2, 2);
    finish();
}

/* ---- the loop: neither the messages nor the work of the lines hold the other */

static unsigned long blocks(void)
{
    return disks[0].count + disks[1].count;
}

/*
 * Three threads keep both disks busy: every block ends at once, so the server never
 * runs out of work. A message, or a notice, must be received in the next pass, whatever is in line.
 */
static void work_without_end(void *arg)
{
    unsigned pass, most_blocks = 0, most_passes = 0, asked = 0;
    int waiting = -1;
    unsigned long since = 0;

    (void)arg;
    hold_disks();
    disks[0].mode = disks[1].mode = DISK_SOON;
    for (pass = 0; pass < 20000; pass++) {
        if (!kernel_busy(P1A))
            kernel_call(&(struct op){ .kind = OP_SEEK, .who = P1A, .h = H(DISK_A) });
        if (!kernel_busy(P1B)) {
            struct op o = op_io(OP_WRITE, P1B, pass % 3 == 0 ? OTHER_A : DISK_A, 9000, pass);

            kernel_call(&o);
        }
        if (!kernel_busy(N3A)) {
            struct op o = op_path(OP_LIST, N3A, pass % 2 ? "/disk" : "/other", 0);

            kernel_call(&o);
        }
        sut_forget_copies();   /* so the reads go to the disk */
        if (waiting < 0 && pass % 7 == 0) {
            struct op o = op_io(OP_READ, P2A, P2_RAM_A, 100, 0);

            waiting = (int)pass;
            since = blocks();
            asked++;
            kernel_told = 0;
            kernel_signal(0x4);
            kernel_call(&o);
        }
        sut_once();
        if (waiting >= 0 && (int)pass == waiting)
            CHECK_EQ(kernel_told, 0x4);                 /* the notice, in the first pass */
        if (waiting >= 0 && !kernel_busy(P2A)) {
            unsigned long b = blocks() - since;

            most_blocks = b > most_blocks ? (unsigned)b : most_blocks;
            most_passes = pass - (unsigned)waiting + 1u > most_passes ? pass - (unsigned)waiting + 1u : most_passes;
            waiting = -1;
        }
    }
    printf("work without end: %lu blocks, %u requests of ram and notices; at most %u passes and %u blocks until the answer\n",
           blocks(), asked, most_passes, most_blocks);
    /* One pass for the notice, one for each of the three messages that may be before, its own and, if ram's
     * turn is not the next to begin, one for each other turn. */
    CHECK_EQ(most_passes <= 9, 1);
    finish();
}

/* The reverse: a message in every pass, and notices, and the request of disk goes on one block in each. */
static void messages_without_end(void *arg)
{
    unsigned pass, waits;

    (void)arg;
    hold_disks();
    disks[0].mode = DISK_SOON;
    kernel_call(&(struct op){ .kind = OP_WRITE, .who = P1A, .h = H(DISK_A), .size = 12000 });
    for (pass = 0; kernel_busy(P1A) && pass < 1000; pass++) {
        if (!kernel_busy(P2A))
            kernel_call(&(struct op){ .kind = OP_READ, .who = P2A, .h = H(P2_RAM_A), .size = 100 });
        if (!kernel_busy(OS2)) {
            struct op o = op_path(OP_STAT, OS2, "/ram/A.DAT", 0);

            kernel_call(&o);
        }
        if (pass % 2)
            kernel_signal(0x4);
        sut_once();
    }
    waits = disks[0].count;
    printf("messages without end: a write of %u blocks ends in %u passes\n", waits, pass);
    CHECK_EQ(kernel_busy(P1A), 0);
    CHECK_EQ(pass <= 3 * waits + 4, 1);
    finish();
}

/* It sleeps when all waits for the disks, and never with something that can go on. */
static void sleeps(void *arg)
{
    unsigned n = 0;

    (void)arg;
    hold_disks();
    ask(op_io(OP_READ, P1A, DISK_A, 9000, 0));
    while (disks[0].pending) {
        kernel_slept = 0;
        sut_once();
        CHECK_EQ(kernel_slept, 1);
        disk_complete(0);
        kernel_slept = 0;
        sut_once();
        CHECK_EQ(kernel_slept, 0);
        n++;
    }
    CHECK_EQ(n > 10, 1);
    CHECK_EQ(answers[P1A].done, 1);
    finish();
}

static void run(const char *name, void (*fn)(void *))
{
    child_run(fn, 0);
    prueba_checks++;
    if (text[0] != 0) {
        prueba_fallas++;
        printf("%s: %s", name, text);
    }
    printf("%-24s %s\n", name, text[0] == 0 ? "ok" : "FAILED");
}

int main(void)
{
    setvbuf(stdout, 0, _IOLBF, 0);
    text_new();
    base_state();
    run("suspended", suspended);
    run("closed_in_line", closed_in_line);
    run("closed_by_an_end", closed_by_an_end);
    run("process_reused", process_reused);
    run("one_position", one_position);
    run("hold_and_end", hold_and_end);
    run("work_without_end", work_without_end);
    run("messages_without_end", messages_without_end);
    run("sleeps", sleeps);
    child_run(wait_on_main, 0);
    CHECK_EQ(strcmp(text, "DIED 42\n"), 0);
    printf("%d checks, %d failures\n", prueba_checks, prueba_fallas);
    return prueba_fallas != 0;
}
