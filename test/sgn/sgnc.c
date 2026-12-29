/*
 * Native client of Spec SG, R2 to R4 (D-352): files.remove, files.stat,
 * io.stat, files.rename, files.set_stat, io.set_stat, files.make_dir and
 * files.remove_dir without the facade, over the disk of scripts/sgn.py, and
 * over the volumes ram and bootfs. One boot; one line per datum on COM2, with neutral statuses
 * (os_status_name):
 *   SGN stat name="<path>" st=<st> attr=0x<8 hex> valid=<n> size=<n> allocated=<n>
 *       created=<ns> accessed=<ns> written=<ns>
 *   SGN hstat name="<path>" ...     the same, by the handle of an open file
 *   SGN open name="<path>" disp=<n> mode=0x<8 hex> st=<st>
 *   SGN remove name="<path>" users=<deny|free|none> st=<st>
 *   SGN rename name="<path>" to="<path>" users=<deny|free|none> st=<st>
 *   SGN set name="<path>" mask=0x<8 hex> attr=0x<8 hex> written=<ns> st=<st>
 *   SGN hset name="<path>" ...     the same, by handle
 *   SGN mkdir|rmdir name="<path>" st=<st>
 *   SGN hold|release|list name="<path>" st=<st>    what only the personality may do
 * The first line is «SGN inicio», the last «SGN fin lineas=<n>». scripts/sgn.py
 * checks them. At the end the client faults at H9CN_DIR_FALLO, which the
 * personality waits for (test/h9cn/h9cnper.c, built with the names of sgn).
 */

#include <sel4/sel4.h>

#include "gen_cspace.h"
#include "gen_files_client.h"
#include "gen_files_const.h"
#include "gen_io_client.h"
#include "gen_objects_client.h"
#include "gen_objref_const.h"
#include "gen_vm_client.h"
#include "h9cn.h"
#include "kal42_boot.h"
#include "objclient.h"

#define R GEN_OBJREF_MODE_READ
#define W GEN_OBJREF_MODE_WRITE
#define DENY GEN_OBJREF_MODE_DENY_REMOVE
#define OPEN GEN_OBJREF_OPEN_EXISTING
#define CREATE GEN_OBJREF_OPEN_CREATE
#define REPLACE GEN_OBJREF_OPEN_REPLACE

static uint32_t lines;

static uint32_t length(const char *s)
{
    uint32_t n = 0;

    while (s[n])
        n++;
    return n;
}

static void begin(const char *what, const char *name)
{
    kal42_puts("SGN ");
    kal42_puts(what);
    kal42_puts(" name=\"");
    kal42_puts(name);
    kal42_puts("\"");
}

static void put(const char *field, uint64_t v, int hex)
{
    kal42_puts(" ");
    kal42_puts(field);
    kal42_puts("=");
    if (hex)
        kal42_put_hex(v);
    else
        kal42_put_dec(v);
}

static void put_text(const char *field, const char *v)
{
    kal42_puts(" ");
    kal42_puts(field);
    kal42_puts("=");
    kal42_puts(v);
}

static void end(void)
{
    kal42_puts("\n");
    lines++;
}

static enum os_status open_as(const char *name, uint32_t disp, uint32_t mode, os_handle_t *h)
{
    uint32_t action = 0;

    *h = os_handle(0);
    return gen_objects_open(GEN_SERVER_FILES, disp, mode, os_size(0), 0, 0, name, length(name), h, &action);
}

/* An open that is closed at once: only its status. */
static void try_open(const char *name, uint32_t disp, uint32_t mode)
{
    os_handle_t h;
    enum os_status st = open_as(name, disp, mode, &h);

    if (st == OS_OK)
        gen_objects_close(h);
    begin("open", name);
    put("disp", disp, 0);
    put("mode", mode, 1);
    put_text("st", os_status_name(st));
    end();
}

/* The outputs of a failed call have no value: they are printed as 0. */
static void show(const char *what, const char *name, enum os_status st, uint32_t a[2], uint64_t v[5])
{
    uint32_t i;

    for (i = 0; st != OS_OK && i < 5; i++)
        v[i] = a[i & 1] = 0;
    begin(what, name);
    put_text("st", os_status_name(st));
    put("attr", a[0], 1);
    put("valid", a[1], 0);
    put("size", v[0], 0);
    put("allocated", v[1], 0);
    put("created", v[2], 0);
    put("accessed", v[3], 0);
    put("written", v[4], 0);
    end();
}

static void stat_path(const char *name)
{
    uint32_t a[2] = { 0, 0 };
    uint64_t v[5] = { 0, 0, 0, 0, 0 };
    enum os_status st = gen_files_stat(GEN_SERVER_FILES, name, length(name), &a[0], &a[1], &v[0], &v[1], &v[2], &v[3],
                                       &v[4]);

    show("stat", name, st, a, v);
}

static void stat_handle(const char *name, os_handle_t h)
{
    uint32_t a[2] = { 0, 0 };
    uint64_t v[5] = { 0, 0, 0, 0, 0 };
    enum os_status st = gen_io_stat(os_handle_index(h), &a[0], &a[1], &v[0], &v[1], &v[2], &v[3], &v[4]);

    show("hstat", name, st, a, v);
}

static void remove_it(const char *name, const char *users)
{
    enum os_status st = gen_files_remove(GEN_SERVER_FILES, name, length(name));

    begin("remove", name);
    put_text("users", users);
    put_text("st", os_status_name(st));
    end();
}

/* A file of 10 bytes, removed with a user that denies it, with one that does not, and without users. */
static void life(const char *name)
{
    static const char ten[] = "0123456789";
    os_size_t done = os_size(0);
    os_handle_t h;

    begin("create", name);
    put_text("st", os_status_name(open_as(name, CREATE, R | W | DENY, &h)));
    end();
    gen_io_write(os_handle_index(h), ten, 10, &done);
    stat_handle(name, h);
    stat_path(name);
    remove_it(name, "deny");
    gen_objects_close(h);
    open_as(name, OPEN, R, &h);
    remove_it(name, "free");
    gen_objects_close(h);
    remove_it(name, "none");
    stat_path(name);
}

static void rename_it(const char *name, const char *to, const char *users)
{
    enum os_status st = gen_files_rename(GEN_SERVER_FILES, name, length(name), to, length(to));

    begin("rename", name);
    kal42_puts(" to=\"");
    kal42_puts(to);
    kal42_puts("\"");
    put_text("users", users);
    put_text("st", os_status_name(st));
    end();
}

static void show_set(const char *what, const char *name, uint32_t mask, uint32_t attr, uint64_t written,
                     enum os_status st)
{
    begin(what, name);
    put("mask", mask, 1);
    put("attr", attr, 1);
    put("written", written, 0);
    put_text("st", os_status_name(st));
    end();
}

/* The other two times are the date of written, which FAT16 keeps too. */
static void set_path(const char *name, uint32_t mode, uint32_t mask, uint32_t attr, uint64_t written)
{
    show_set("set", name, mask, attr, written,
             gen_files_set_stat(GEN_SERVER_FILES, mode, mask, attr, written, written, written, name, length(name)));
}

static void set_handle(const char *name, os_handle_t h, uint32_t mask, uint32_t attr, uint64_t written)
{
    show_set("hset", name, mask, attr, written,
             gen_io_set_stat(os_handle_index(h), mask, attr, written, written, written));
}

#define ATTRS GEN_FILES_SET_ATTRIBUTES
#define WHEN GEN_FILES_VALID_WRITTEN
#define TIMES (GEN_FILES_VALID_CREATED | GEN_FILES_VALID_ACCESSED | GEN_FILES_VALID_WRITTEN)
#define ALONE (W | GEN_OBJREF_MODE_DENY_READ | GEN_OBJREF_MODE_DENY_WRITE)   /* what the personality asks for */
#define ODD 951868799987654321ull   /* 29 February 2000, 23:59:59.987654321 */

/* A file of 10 bytes, renamed and changed with a user that denies it, with one that does not, and without users. */
static void change(const char *a, const char *b)
{
    os_size_t done = os_size(0);
    os_handle_t h;

    open_as(a, CREATE, R | W | DENY, &h);
    gen_io_write(os_handle_index(h), "0123456789", 10, &done);
    rename_it(a, b, "deny");
    set_path(a, ALONE, ATTRS, 0, 0);
    set_handle(a, h, ATTRS | TIMES, GEN_FILES_ATTR_HIDDEN | GEN_FILES_ATTR_READ_ONLY, ODD);
    stat_handle(a, h);
    set_handle(a, h, ATTRS, 0, 0);
    gen_objects_close(h);
    /* A native user that did not ask for the protection: its file changes its name while it is open. */
    open_as(a, OPEN, R | W, &h);
    rename_it(a, b, "free");
    gen_io_write(os_handle_index(h), "01", 2, &done);   /* inside the size: only ARCHIVE changes */
    stat_handle(b, h);
    set_path(b, W, ATTRS, GEN_FILES_ATTR_SYSTEM, 0);    /* it asks for no exclusion */
    gen_objects_close(h);
    open_as(b, OPEN, R, &h);
    set_handle(b, h, ATTRS, 0, 0);
    gen_objects_close(h);
    rename_it(b, a, "none");
    stat_path(b);
    stat_path(a);
    remove_it(a, "none");
}

/* What rename and set refuse, or do without a trace in the image. */
static void refusals(void)
{
    static const char *const pairs[][2] = {
        { "/disk", "/disk/X" }, { "/disk/SUB", "/disk/SUB2" }, { "/disk/SUB2", "/disk/SUB" }, { "/disk/SUB/EA.TXT", "/disk/SUB/EA2.TXT" },
        { "/disk/SUB/LONGNA~1.TXT", "/disk/SUB/X" }, { "/disk/SUB/NO.TXT", "/disk/SUB/X" },
        { "/disk/NO/A.TXT", "/disk/NO/B.TXT" }, { "/disk/SUB/RO.TXT", "/disk/NO/B.TXT" },
        { "/disk/SUB/RO.TXT", "/disk/SUB/EA.TXT" }, { "/disk/SUB/RO.TXT", "/disk/RO.TXT" },
        { "/disk/SUB/RO.TXT", "/ram/RO.TXT" }, { "/disk/SUB/RO.TXT", "/disk/SUB/A|B" },
        { "/bootfs/sgnc", "/bootfs/x" }, { "/disk/SUB/RO.TXT", "/disk/SUB/ro.txt" },
        { "/disk/SUB/RO.TXT", "/disk/SUB/RO2.TXT" }, { "/disk/SUB/RO2.TXT", "/disk/SUB/RO.TXT" },
    };
    static const char *const names[] = { "/disk", "/bootfs/sgnc", "/none/A.TXT", "/disk/SUB/NO.TXT", "/disk/NO/A.TXT" };
    const char *const ro = "/disk/SUB/RO.TXT", *const sub = "/disk/SUB";
    uint32_t i;

    for (i = 0; i < sizeof pairs / sizeof pairs[0]; i++)
        rename_it(pairs[i][0], pairs[i][1], "none");
    for (i = 0; i < sizeof names / sizeof names[0]; i++)
        set_path(names[i], ALONE, ATTRS, 0, 0);
    set_path(ro, ALONE, ATTRS, GEN_FILES_ATTR_DIRECTORY, 0);
    set_path(ro, ALONE, ATTRS, 0x40, 0);
    set_path(ro, ALONE, 0x10, 0, 0);
    set_path(ro, R, ATTRS, 0, 0);
    set_path(ro, ALONE, WHEN, 0, 0);                       /* 1970: before the first date of FAT */
    set_path(ro, ALONE, 0, 0, 0);
    set_path(sub, ALONE, ATTRS, GEN_FILES_ATTR_HIDDEN, 0);
    stat_path(sub);
    set_path(sub, ALONE, ATTRS, GEN_FILES_ATTR_DIRECTORY, 0);
}

static void named(const char *what, const char *name, enum os_status st)
{
    begin(what, name);
    put_text("st", os_status_name(st));
    end();
}

static void mkdir_it(const char *name)
{
    named("mkdir", name, gen_files_make_dir(GEN_SERVER_FILES, name, length(name)));
}

static void rmdir_it(const char *name)
{
    named("rmdir", name, gen_files_remove_dir(GEN_SERVER_FILES, name, length(name)));
}

/*
 * R4. The personality holds /disk/DIRS/HELD, as the current directory of a
 * process, and a search of /disk/DIRS/GONE (test/h9cn/h9cnper.c).
 */
static void directories(void)
{
    static const char *const made[] = { "/disk", "/disk/DIRS", "/disk/SUB/RO.TXT", "/disk/NO/D", "/disk/SUB/RO.TXT/D",
                                        "/disk/A|B", "/ram/D", "/bootfs/D", "/none/D", "/disk/DIRS/NEW",
                                        "/disk/DIRS/new", "/disk/DIRS/NEW/IN" };
    static const char *const removed[] = { "/disk", "/disk/SUB/RO.TXT", "/disk/DIRS/NO", "/disk/NO/D", "/bootfs/sgnc",
                                           "/none/D", "/disk/DIRS", "/disk/DIRS/HELD", "/disk/DIRS/NEW" };
    char entry[16];
    uint32_t h = 0, next = 0, last = 0, attr = 0, valid = 0, n = 0, i;
    uint64_t file = 0, size = 0, allocated = 0, written = 0;
    const char *const gone = "/disk/DIRS/GONE";

    for (i = 0; i < sizeof made / sizeof made[0]; i++)
        mkdir_it(made[i]);
    for (i = 0; i < sizeof removed / sizeof removed[0]; i++)
        rmdir_it(removed[i]);
    rename_it("/disk/DIRS/HELD", "/disk/DIRS/X", "deny");
    rename_it("/disk/DIRS", "/disk/X", "deny");             /* above a protected directory */
    rename_it("/disk/DIRS/NEW", "/disk/DIRS/NEW/IN/X", "none");
    rename_it("/disk/DIRS/NEW", "/disk/X", "none");
    rename_it("/disk/DIRS/NEW", "/disk/DIRS/NEW2", "none");
    stat_path("/disk/DIRS/NEW2/IN");
    rmdir_it("/disk/DIRS/NEW2/IN");
    rmdir_it("/disk/DIRS/NEW2");
    stat_path("/disk/DIRS/NEW2");
    /* The holds of the processes are of the personality: 1 may be a number of one. */
    named("hold", gone, gen_files_hold(GEN_SERVER_FILES, os_procid(1), GEN_FILES_HOLD_DIRECTORY, gone, length(gone),
                                       &h, &file, &size));
    named("release", gone, gen_files_release(GEN_SERVER_FILES, os_procid(1), 1));
    named("list", gone, gen_files_list(GEN_SERVER_FILES, os_procid(1), 1, 0, 0, 0, &next, &last, &attr, &size,
                                       &allocated, &valid, &written, entry, sizeof entry, &n));
    /* A search protects nothing. The new directory takes the name, the entry and the cluster of the old one. */
    rmdir_it(gone);
    mkdir_it(gone);
    mkdir_it("/disk/DIRS/GONE/WRONG");
}

static struct objclient_ent routes[GEN_MAX_HANDLES];

int main(void)
{
    static const char *const stats[] = { "/disk", "/disk/SUB", "/disk/SUB/RO.TXT", "/disk/SUB/DATES.TXT",
                                         "/disk/SUB/NODATE.TXT", "/disk/SUB/NO.TXT", "/disk/NO/A.TXT",
                                         "/bootfs/sgnc", "/none/A.TXT" };
    static const char *const kept[] = { "/disk", "/disk/SUB", "/disk/SUB/RO.TXT", "/disk/SUB/EA.TXT",
                                        "/disk/SUB/LONGNA~1.TXT", "/disk/SUB/NO.TXT", "/disk/NO/A.TXT",
                                        "/bootfs/sgnc" };
    static const uint32_t access[3] = { R, W, R | W };
    static const uint32_t actions[5] = { OPEN, REPLACE, CREATE, OPEN | CREATE, REPLACE | CREATE };
    os_vaddr_t base = os_vaddr(0);
    os_handle_t hr = os_handle(0), hw = os_handle(0);
    enum os_status st;
    uint32_t i, k;

    objclient_init(routes, GEN_MAX_HANDLES, gen_objects_query);
    st = gen_vm_reserve(os_vaddr(H9CN_BUF), os_size(H9CN_BUF_TAM), os_size(0x1000), H9CN_PROT_RW,
                        H9CN_EXACT | H9CN_COMMIT, &base);
    if (st != OS_OK) {
        kal42_puts("SGN FALLA vm.reserve\n");
    } else {
        kal42_puts("SGN inicio\n");
        lines = 1;
        for (i = 0; i < sizeof stats / sizeof stats[0]; i++)
            stat_path(stats[i]);
        for (i = 0; i < 3; i++)
            for (k = 0; k < 5; k++)
                try_open("/disk/SUB/RO.TXT", actions[k], access[i]);
        for (k = 0; k < 5; k++)
            if (actions[k] != (OPEN | CREATE))
                try_open("/disk/SUB/DATES.TXT", actions[k], R);   /* a normal file: a replacement needs W (I-16) */
        for (i = 0; i < sizeof kept / sizeof kept[0]; i++)
            remove_it(kept[i], "none");
        life("/disk/SUB/LIFE.TXT");
        life("/ram/LIFE.TXT");
        remove_it("/disk/SUB/BIG.DAT", "none");
        stat_handle("console", os_handle_make(H9CN_HANDLE_CONSOLA, 0));
        if (gen_objects_create_pair(GEN_SERVER_PIPES, os_size(512), 0, 0, &hr, &hw) == OS_OK)
            stat_handle("pipe", hr);
        stat_handle("closed", os_handle_make(77, 0));
        refusals();
        change("/disk/SUB/LIFE.TXT", "/disk/SUB/OTHER.TXT");
        change("/ram/LIFE.TXT", "/ram/OTHER.TXT");
        set_handle("console", os_handle_make(H9CN_HANDLE_CONSOLA, 0), ATTRS, 0, 0);
        set_handle("pipe", hw, ATTRS, 0, 0);
        set_handle("closed", os_handle_make(77, 0), ATTRS, 0, 0);
        directories();
        kal42_puts("SGN fin lineas=");
        kal42_put_dec(lines + 1);
        kal42_puts("\n");
    }
    *(volatile uint32_t *)H9CN_DIR_FALLO = 0;   /* ends the client: the fault the personality waits for */
    return 0;
}
