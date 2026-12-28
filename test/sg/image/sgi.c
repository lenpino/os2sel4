/*
 * SG.EXE (Spec SG; D-352): the guest of the contrast image sg, run once by the
 * startup list from the bootfs. It has the cases of the ArcaOS probes sgr1.c
 * and sgr3.c, unchanged, and writes their lines on COM1, so that
 * scripts/sg_contrastar.py compares them with the output of ArcaOS
 * (docs/investigacion/sg/2026-12-28-sg-r1/arcaos/).
 *
 * SGR1.EXE and SGR3.EXE do not load in os2sel4 before R3 and R4, because they
 * import DosMove and DosDeleteDir. Here both give 1, as a provisional entry.
 * DosCreateDir, DosSetPathInfo and DosSetFileInfo are provisional entries, so
 * the disk of scripts/sg.py already has the directories and the files with
 * attributes. Each round removes what it makes unnecessary.
 *
 *   SG             the groups a, b and f of sgr1.c and the cases i.ro_*, then
 *                  one process per case of sgr3.c
 *   SG kid ...     the second process of group a
 *   SG <case>      one case of sgr3.c
 */

#include "sg.h"

#define DosMove(from, to) ((void)(from), (void)(to), 1u)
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

/* open_attr() of sgr1.c over RO.TXT, which the disk has read-only. */
static void ro(const char *caso, ULONG attr, ULONG flags, ULONG mode)
{
    const char *c = cn("i.", caso);
    ULONG h, action, got = NADA;
    s0_dec(c, "open_rc", open_h(p("RO.TXT"), attr, flags, mode, &h, &action));
    s0_hex(c, "action", action);
    if (h != NADA) {
        if ((mode & 7u) != OPEN_ACCESS_READONLY)
            s0_dec(c, "write_rc", DosWrite(h, "xy", 2, &got));
        DosClose(h);
    }
    state(c, "after", p("RO.TXT"));
}

static void group_ro(void)
{
    const ULONG ex = OPEN_ACTION_OPEN_IF_EXISTS, re = OPEN_ACTION_REPLACE_IF_EXISTS;
    const ULONG r = OPEN_R_DENYNONE, w = OPEN_ACCESS_WRITEONLY | OPEN_SHARE_DENYNONE, rw = OPEN_RW_DENYNONE;
    ro("ro_read", 0, ex, r);
    ro("ro_write", 0, ex, w);
    ro("ro_rw", 0, ex, rw);
    ro("ro_replace_read", 0, re, r);
    ro("ro_replace_write", 0, re, w);
    ro("ro_replace_rw", 0, re, rw);
    ro("ro_replace_ro", FILE_READONLY, re, rw);
    ro("ro_fail_if_exists", 0, OPEN_ACTION_CREATE_IF_NEW, rw);
}

ULONG __syscall sonda(const S0_ENTRADA *e)
{
    static const char *const cases[] = {"level99", "sizes", "grown", "closed", "wronly", "devcon", "devnul",
                                        "stdout", "stdin", "piper", "pipew", "names", "level5"};
    static char w[16], fail[PC_FAIL];
    const char *a = s0_args(e->linea);
    RESULTCODES r;
    APIRET rc;
    ULONG i;

    h10_word(&a, w, sizeof w);
    if (s0_es(w, "kid"))
        return kid_main(a);
    if (w[0] != 0)
        return sgr3_sonda(e);
    self = SELF;
    group('a', group_a);
    group('b', group_b);
    group('f', group_f);
    group('i', group_ro);
    for (i = 0; i < sizeof cases / sizeof cases[0]; i++) {
        rc = pc_exec(EXEC_SYNC, SELF, cases[i], &r, fail, sizeof fail);
        if (rc != 0) {
            s0_nombre("SG");
            s0_dec(cases[i], "exec_rc", rc);
        }
    }
    s0_nombre("SG");
    s0_dec("fin", "ok", 1);
    return 0;
}
