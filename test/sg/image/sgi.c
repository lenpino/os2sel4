/*
 * SG.EXE (Spec SG; D-352): the guest of the contrast image sg, run once by the
 * startup list from the bootfs. It has the cases of the ArcaOS probes sgr1.c
 * and sgr3.c, unchanged, and writes their lines on COM1, so that
 * scripts/sg_contrastar.py compares them with the output of ArcaOS
 * (docs/investigacion/sg/2026-12-28-sg-r1/arcaos/).
 *
 * SGR1.EXE and SGR3.EXE do not load in os2sel4 before R4, because they import
 * DosDeleteDir. Here it gives 1, as a provisional entry. DosCreateDir is a
 * provisional entry too, so the disk of scripts/sg.py already has the
 * directories. R4 removes both.
 *
 *   SG             one process per group of sgr1.c, as in ArcaOS (RUN.CMD), then
 *                  one process per case of sgr3.c
 *   SG <letter>    one group of sgr1.c
 *   SG kid ...     the second process of groups a and e
 *   SG <case>      one case of sgr3.c
 *
 * One process per group matters: a DosOpen that fails leaves 0 in the handle,
 * and the probes then write on it and close it. It is the standard input of
 * the process, so a group would change the handles of the next one
 * (docs/investigacion/sg/2026-12-28-sg-r2/review.md, 1.2 and 1.3).
 */

#include "sg.h"

#define DosDeleteDir(name) ((void)(name), 1u)

#include "../sgr3.c"
#undef sonda

#define SELF "D:\\SG.EXE"

/* The lines that SGR1.EXE writes around a group. */
static void group(char g, void (*run)(void))
{
    static char name[2], top[] = "E:\\SGx";

    name[0] = g;
    top[5] = base[5] = (char)(g - 'a' + 'A');
    s0_ini("SGR1");
    s0_dec("prep", "top_rc", DosCreateDir(top, 0));
    run();
    s0_texto("fin", "group", name, sizeof name);
    s0_dec("fin", "ok", 1);
}

static const struct {
    char g;
    void (*run)(void);
} groups[] = {{'a', group_a}, {'b', group_b}, {'e', group_e}, {'f', group_f},
              {'g', group_g}, {'h', group_h}, {'i', group_i}};

/* One process of this program, to its end. This one opens and closes nothing. */
static void run_self(const char *args)
{
    static char fail[PC_FAIL];
    RESULTCODES r;
    APIRET rc = pc_exec(EXEC_SYNC, SELF, args, &r, fail, sizeof fail);
    if (rc != 0) {
        s0_nombre("SG");
        s0_dec(args, "exec_rc", rc);
    }
}

ULONG __syscall sonda(const S0_ENTRADA *e)
{
    static const char *const cases[] = {"level99", "sizes", "grown", "closed", "wronly", "devcon", "devnul",
                                        "stdout", "stdin", "piper", "pipew", "names", "level5"};
    static char w[16];
    const char *a = s0_args(e->linea);
    ULONG i;

    h10_word(&a, w, sizeof w);
    self = SELF;
    if (s0_es(w, "kid"))
        return kid_main(a);
    if (w[0] != 0 && w[1] == 0) {
        for (i = 0; i < sizeof groups / sizeof groups[0]; i++)
            if (groups[i].g == w[0])
                group(w[0], groups[i].run);
        return 0;
    }
    if (w[0] != 0)
        return sgr3_sonda(e);
    for (i = 0; i < sizeof groups / sizeof groups[0]; i++) {
        w[0] = groups[i].g;
        w[1] = 0;
        run_self(w);
    }
    for (i = 0; i < sizeof cases / sizeof cases[0]; i++)
        run_self(cases[i]);
    s0_nombre("SG");
    s0_dec("fin", "ok", 1);
    return 0;
}
