/*
 * Host test of the files server (Spec SR, R2; section 6, 8): the answer of a rename for
 * every combination of source and target, in one volume and between two, also when a
 * block of either disk fails. It writes the table; expected/rename.txt has that of the
 * server before Spec SR, R2, when both paths were looked for in one go.
 *
 * Usage: test_rename [held]: with the disks that end at once, or later.
 */

#include "base.h"

int prueba_fallas, prueba_checks;

static int held;

/* Roots, files, directories, holds and opens that keep them, missing names and parents, and bad names. */
static const char *const paths[] = {
    "/disk", "/disk/OLD.TXT", "/disk/A.DAT", "/disk/DIR", "/disk/EMPTY", "/disk/DIR/X.TXT", "/disk/NONE", "/disk/NONE/X",
    "/disk/OLD.TXT/X", "/disk/BAD*NAME", "/disk/NAME-TOO-LONG.TEXT", "/disk/old.txt", "/disk/H9A.TXT", "/disk/EA DATA. SF",
    "/other", "/other/B.DAT", "/other/DIR", "/other/NONE", "/other/NONE/X", "/other/B.DAT/X", "/other/BAD*NAME",
    "/ram", "/ram/OLD.TXT", "/ram/A.DAT", "/ram/NONE", "/ram/X/Y", "/bootfs", "/bootfs/hello.exe", "/bootfs/NONE",
    "/none", "/none/X", "/", "", "disk/OLD.TXT", "/disk/", "/disk//X", "/disk/./X", "/disk/../X",
};
#define PATHS (sizeof paths / sizeof paths[0])

struct pick {
    unsigned from, to, disk, fail;
};

static void run_rename(void *arg)
{
    const struct pick *p = arg;
    char t[32];

    sut_forget_copies();
    disk_reset();
    disks[p->disk].fail_n = p->fail;
    disks[0].mode = disks[1].mode = held ? DISK_SOON : DISK_NOW;
    serve(op_path(OP_RENAME, OS2, paths[p->from], paths[p->to]));
    snprintf(t, sizeof t, "%u %u %u ", (unsigned)answers[OS2].st, disks[0].count, disks[1].count);
    tell("%s%s", t, "");
}

int main(int argc, char **argv)
{
    struct pick p;
    unsigned a, b, st, fail_max;

    held = argc > 1 && strcmp(argv[1], "held") == 0;
    setvbuf(stdout, 0, _IOLBF, 0);
    text_new();
    base_state();
    for (p.from = 0; p.from < PATHS; p.from++) {
        for (p.to = 0; p.to < PATHS; p.to++) {
            unsigned blocks[2] = { 0, 0 };

            p.disk = p.fail = 0;
            child_run(run_rename, &p);
            if (sscanf(text, "%u %u %u", &st, &blocks[0], &blocks[1]) != 3)
                printf("%s", text);
            printf("%s -> %s: %u, blocks %u %u", paths[p.from], paths[p.to], st, blocks[0], blocks[1]);
            for (p.disk = 0; p.disk < 2; p.disk++) {
                fail_max = blocks[p.disk];
                for (p.fail = 1; p.fail <= fail_max; p.fail++) {
                    child_run(run_rename, &p);
                    if (sscanf(text, "%u %u %u", &st, &a, &b) != 3)
                        printf("%s", text);
                    printf(" %c%u:%u", p.disk == 0 ? 'd' : 'o', p.fail, st);
                }
            }
            printf("\n");
        }
    }
    return prueba_fallas != 0;
}
