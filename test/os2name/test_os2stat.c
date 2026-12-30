/*
 * Host tests of lib/os2name/os2stat.c and guest/doscalls/fileman.c (Spec SG,
 * R2 and R3; D-352): the neutral times and attributes in the formats of OS/2, against
 * the calendar of the host; and the levels, the sizes of buffer (Spec SG, 5,
 * each one with guard bytes after it) and the names of DosDelete,
 * DosQueryPathInfo, DosQueryFileInfo, DosMove, DosSetPathInfo and
 * DosSetFileInfo, over simulated stubs.
 */

#define _POSIX_C_SOURCE 200809L   /* gmtime_r */
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "gen_files_const.h"
#include "os2stat.h"
#include "prueba.h"

int prueba_fallas;
int prueba_checks;

struct file_stat {
    uint32_t attr, valid;
    uint32_t size[2], allocated[2], created[2], accessed[2], written[2];
};

struct file_change {
    uint32_t mask, attr;
    uint32_t created[2], accessed[2], written[2];
};

uint32_t dos_move(const char *from, const char *to);
uint32_t dos_set_path_info(const char *name, uint32_t level, const uint8_t *buf, uint32_t cb, uint32_t options);
uint32_t dos_set_file_info(uint32_t h, uint32_t level, const uint8_t *buf, uint32_t cb);
uint32_t dos_delete(const char *name);
uint32_t dos_create_dir(const char *name, const void *eaop2);
uint32_t dos_delete_dir(const char *name);
uint32_t dos_query_path_info(const char *name, uint32_t level, uint8_t *buf, uint32_t cb);
uint32_t dos_query_file_info(uint32_t h, uint32_t level, uint8_t *buf, uint32_t cb);

/* --- the stubs */

static uint32_t calls, answer, last_len, last_h;
static struct file_stat given;

uint32_t DOS_DELETE_FILE(const char *psz, uint32_t cb)
{
    (void)psz;
    calls++;
    last_len = cb;
    return answer;
}

uint32_t DOS_CREATE_DIR(const char *psz, uint32_t cb)
{
    (void)psz;
    calls++;
    last_len = cb;
    return answer;
}

uint32_t DOS_DELETE_DIR(const char *psz, uint32_t cb)
{
    (void)psz;
    calls++;
    last_len = cb;
    return answer;
}

uint32_t DOS_STAT_PATH(const char *psz, uint32_t cb, struct file_stat *s)
{
    (void)psz;
    calls++;
    last_len = cb;
    if (answer == 0)
        *s = given;
    return answer;
}

uint32_t DOS_STAT_FILE(uint32_t h, struct file_stat *s)
{
    calls++;
    last_h = h;
    if (answer == 0)
        *s = given;
    return answer;
}

static uint32_t set_answer, last_to;
static struct file_change changed;

uint32_t DOS_MOVE_FILE(const char *from, uint32_t cb_from, const char *to, uint32_t cb_to)
{
    (void)from;
    (void)to;
    calls++;
    last_len = cb_from;
    last_to = cb_to;
    return set_answer;
}

uint32_t DOS_SET_PATH(const char *psz, uint32_t cb, const struct file_change *c)
{
    (void)psz;
    calls++;
    last_len = cb;
    changed = *c;
    return set_answer;
}

uint32_t DOS_SET_FILE(uint32_t h, const struct file_change *c)
{
    calls++;
    last_h = h;
    changed = *c;
    return set_answer;
}

/* --- the conversion */

static uint32_t conv(uint64_t ns)
{
    return os2stat_time(1, (uint32_t)(ns >> 32), (uint32_t)ns);
}

#define NS 1000000000ull
#define START 315532800ull    /* 1 January 1980 */
#define END 4354819200ull     /* 1 January 2108 */

static uint32_t by_the_host(uint64_t s)
{
    time_t t = (time_t)s;
    struct tm m;

    gmtime_r(&t, &m);
    return (uint32_t)m.tm_hour << 27 | (uint32_t)m.tm_min << 21 | (uint32_t)(m.tm_sec / 2) << 16 |
           (uint32_t)(m.tm_year - 80) << 9 | (uint32_t)(m.tm_mon + 1) << 5 | (uint32_t)m.tm_mday;
}

static void times(void)
{
    uint64_t s;
    uint32_t bad = 0;

    /* Every day from 1980 to 2107, at a time that moves through the day. */
    for (s = START; s < END; s += 86400u + 7u)
        bad += conv(s * NS + 999999999u) != by_the_host(s);
    CHECK_EQ(bad, 0);
    for (s = START; s < END; s += 86400u)
        bad += conv(s * NS) != by_the_host(s) || (s > START && conv(s * NS - 1u) != by_the_host(s - 1u));
    CHECK_EQ(bad, 0);
    CHECK_EQ(conv(START * NS), 0x0021u);
    CHECK_EQ(conv(START * NS - 1u), 0);
    CHECK_EQ(conv(END * NS - 1u), 0xBF7DFF9Fu);
    CHECK_EQ(conv(END * NS), 0);
    CHECK_EQ(conv(0), 0);
    CHECK_EQ(conv(UINT64_MAX), 0);
    CHECK_EQ(conv(2000000000ull << 32), 0);
    CHECK_EQ(conv((2000000000ull << 32) - 1u), 0);
    CHECK_EQ(os2stat_time(0, (uint32_t)(START * NS >> 32), (uint32_t)(START * NS)), 0);   /* the volume keeps none */
}

static void attributes_and_sizes(void)
{
    uint32_t a, n;

    CHECK_EQ(os2stat_attrs(GEN_FILES_ATTR_READ_ONLY), 0x01);
    CHECK_EQ(os2stat_attrs(GEN_FILES_ATTR_HIDDEN), 0x02);
    CHECK_EQ(os2stat_attrs(GEN_FILES_ATTR_SYSTEM), 0x04);
    CHECK_EQ(os2stat_attrs(GEN_FILES_ATTR_DIRECTORY), 0x10);
    CHECK_EQ(os2stat_attrs(GEN_FILES_ATTR_ARCHIVE), 0x20);
    CHECK_EQ(os2stat_attrs(0), 0);
    for (a = 0; a < 0x200u; a++) {
        n = 0xAAAAAAAAu;
        CHECK_EQ(os2stat_neutral_attrs(a, &n), (a & ~0x37u) == 0);
        CHECK_EQ(a & ~0x37u ? n : os2stat_attrs(n), a & ~0x37u ? 0xAAAAAAAAu : a);
    }
    CHECK_EQ(os2stat_neutral_attrs(0x80000000u, &n), 0);
    CHECK_EQ(os2stat_size(0, 7), 7);
    CHECK_EQ(os2stat_size(1, 7), 0xFFFFFFFFu);
}

static uint64_t back(uint32_t date, uint32_t time)
{
    uint32_t hi = 0xAAAAAAAAu, lo = 0xBBBBBBBBu;

    if (!os2stat_neutral_time(date, time, &hi, &lo))
        return hi == 0xAAAAAAAAu && lo == 0xBBBBBBBBu ? 0 : 1;   /* a refusal writes nothing */
    return (uint64_t)hi << 32 | lo;
}

/* The inverse: every day, every time of one day, and the limits of each field. */
static void times_to_neutral(void)
{
    uint64_t s;
    uint32_t bad = 0, v, t;

    for (s = START; s < END; s += 86400u + 14u) {
        v = by_the_host(s);
        bad += back(v & 0xFFFFu, v >> 16) != s / 2u * 2u * NS;
    }
    CHECK_EQ(bad, 0);
    for (t = 0; t < 0x10000u; t++) {
        uint32_t h = t >> 11, m = t >> 5 & 63u, u = t & 31u, ok = h < 24 && m < 60 && u < 30;

        bad += back(0x285Du, t) != (ok ? (951782400ull + h * 3600u + m * 60u + u * 2u) * NS : 0);
    }
    CHECK_EQ(bad, 0);
    /* The month 0 and the day 0 are 1 (observed); 13, 14 and 15 are refused. */
    CHECK_EQ(back(0, 0x6000), (START + 43200u) * NS);
    CHECK_EQ(back(0x2A01u, 0), back(0x2A21u, 0));
    CHECK_EQ(back(0x2A20u, 0), back(0x2A21u, 0));
    for (v = 13; v < 16; v++)
        CHECK_EQ(back(42u / 2u << 9 | v << 5 | 1u, 0), 0);
    /* 31 February: 3 March, or 2 March in a leap year (Spec SG, 4.8). */
    CHECK_EQ(back(21u << 9 | 2u << 5 | 31u, 0), back(21u << 9 | 3u << 5 | 3u, 0));
    CHECK_EQ(back(20u << 9 | 2u << 5 | 31u, 0), back(20u << 9 | 3u << 5 | 2u, 0));
    CHECK_EQ(back(0xFF9Fu, 0xBF7Du), (END - 2u) * NS);
}

/* --- the calls */

static const uint8_t status3[24] = {
    0x5D, 0x28, 0x7D, 0xBF,   /* 29 February 2000, 23:59:58 */
    0x00, 0x00, 0x00, 0x00,   /* no last access */
    0x91, 0x5A, 0x00, 0x60,   /* 17 April 2025, 12:00 */
    0x05, 0x00, 0x00, 0x00, 0x00, 0x08, 0x00, 0x00, 0x21, 0x00, 0x00, 0x00,
};

static void halves(uint32_t *f, uint64_t v)
{
    f[0] = (uint32_t)v;
    f[1] = (uint32_t)(v >> 32);
}

/* Both queries with every size from 0 to 40, and the bytes after the written ones intact. */
static void buffers(void)
{
    uint8_t buf[64], same[64];
    uint32_t cb, n, k, rc;

    memset(&given, 0, sizeof given);
    given.attr = GEN_FILES_ATTR_READ_ONLY | GEN_FILES_ATTR_ARCHIVE;
    given.valid = GEN_FILES_VALID_CREATED | GEN_FILES_VALID_WRITTEN;
    halves(given.size, 5);
    halves(given.allocated, 2048);
    halves(given.created, 951868798ull * NS + 990000000u);
    halves(given.accessed, 951868798ull * NS);   /* without its flag it means nothing */
    halves(given.written, 1744891200ull * NS);
    memset(same, 0xAA, sizeof same);
    for (cb = 0; cb <= 40; cb++) {
        for (k = 0; k < 2; k++) {
            memset(buf, 0xAA, sizeof buf);
            calls = 0;
            rc = k == 0 ? dos_query_path_info("A.TXT", 1, buf, cb) : dos_query_file_info(3, 1, buf, cb);
            n = cb < 22 ? 0 : cb < 24 ? cb : 24;
            CHECK_EQ(rc, cb < 22 ? 111 : 0);
            CHECK_EQ(calls, cb >= 22);
            CHECK(memcmp(buf, status3, n) == 0);
            CHECK(memcmp(buf + n, same, sizeof buf - n) == 0);
        }
    }
}

static void checks(void)
{
    char name[300];
    uint8_t buf[24], same[24];
    uint32_t level;

    memset(buf, 0xAA, sizeof buf);
    memset(same, 0xAA, sizeof same);
    memset(name, 'a', sizeof name);
    calls = 0;
    for (level = 0; level < 8; level++) {
        if (level == 1)
            continue;
        CHECK_EQ(dos_query_path_info("A", level, buf, 0), 124);   /* the level, before the buffer */
        CHECK_EQ(dos_query_file_info(9, level, buf, 24), 124);
    }
    CHECK_EQ(dos_query_path_info(name, 1, buf, 24), 206);
    CHECK_EQ(dos_query_path_info(name, 1, buf, 21), 111);         /* the buffer, before the name */
    CHECK_EQ(dos_delete(name), 206);
    CHECK_EQ(calls, 0);
    name[259] = 0;
    CHECK_EQ(dos_delete(name), 0);
    CHECK_EQ(last_len, 259);
    CHECK_EQ(dos_delete(""), 0);   /* os2 gives the APIRET of the empty name */
    CHECK_EQ(last_len, 0);
    answer = 32;
    CHECK_EQ(dos_delete("A"), 32);
    answer = 253;
    CHECK_EQ(dos_query_path_info("*", 1, buf, 24), 253);
    CHECK_EQ(last_len, 1);
    answer = 6;
    CHECK_EQ(dos_query_file_info(9, 1, buf, 24), 6);
    CHECK_EQ(last_h, 9);
    CHECK(memcmp(buf, same, sizeof buf) == 0);   /* a failure writes nothing */
    answer = 0;
}

/* DosMove: the two lengths, and 206 for a name without its end. */
static void moves(void)
{
    char name[300];

    memset(name, 'a', sizeof name);
    calls = 0;
    CHECK_EQ(dos_move(name, "B"), 206);
    CHECK_EQ(dos_move("A", name), 206);
    CHECK_EQ(calls, 0);
    CHECK_EQ(dos_move("A.TXT", ""), 0);
    CHECK_EQ(last_len, 5);
    CHECK_EQ(last_to, 0);
    set_answer = 17;
    CHECK_EQ(dos_move("A.TXT", "C:B"), 17);
    set_answer = 0;
}

/* DosCreateDir and DosDeleteDir (Spec SG, R4): the length, 206 without an end, and 87 with extended attributes. */
static void directories(void)
{
    char name[300];
    uint32_t eaop2[3] = { 0, 0, 0 };

    memset(name, 'a', sizeof name);
    calls = 0;
    answer = 0;
    CHECK_EQ(dos_create_dir(name, 0), 206);
    CHECK_EQ(dos_delete_dir(name), 206);
    CHECK_EQ(dos_create_dir("D", eaop2), 87);
    CHECK_EQ(calls, 0);
    CHECK_EQ(dos_create_dir("E:\\D", 0), 0);
    CHECK_EQ(last_len, 4);
    CHECK_EQ(dos_delete_dir(""), 0);
    CHECK_EQ(last_len, 0);
    CHECK_EQ(calls, 2);
    answer = 16;
    CHECK_EQ(dos_delete_dir("D"), 16);
    answer = 82;
    CHECK_EQ(dos_create_dir("D", 0), 82);
    answer = 0;
}

static uint32_t set_both(const uint8_t *buf, uint32_t cb, uint32_t k)
{
    memset(&changed, 0xAA, sizeof changed);
    calls = 0;
    return k == 0 ? dos_set_path_info("A.TXT", 1, buf, cb, 0) : dos_set_file_info(3, 1, buf, cb);
}

/* The two changes with every size: what is under it is read, and nothing after it (ASan watches the block). */
static void changes(void)
{
    static const uint8_t whole[24] = {
        0x5D, 0x28, 0x7D, 0xBF, 0x5D, 0x28, 0x7D, 0xBF,   /* creation and last access: no effect */
        0x91, 0x5A, 0x00, 0x60,                           /* 17 April 2025, 12:00 */
        0x05, 0x00, 0x00, 0x00, 0x00, 0x08, 0x00, 0x00,   /* the sizes: no effect */
        0x03, 0x00, 0x00, 0x00,
    };
    uint8_t b[24];
    uint32_t cb, k;

    for (cb = 0; cb <= 30; cb++) {
        for (k = 0; k < 2; k++) {
            uint8_t *exact = malloc(cb != 0 ? cb : 1);
            uint32_t i;

            CHECK(exact != NULL);
            for (i = 0; exact != NULL && i < cb; i++)
                exact[i] = i < 24 ? whole[i] : 0xFF;
            CHECK_EQ(set_both(exact, cb, k), cb < 22 ? 122 : 0);
            free(exact);
            CHECK_EQ(calls, cb >= 22);
            if (cb < 22)
                continue;
            CHECK_EQ(changed.mask, GEN_FILES_SET_ATTRIBUTES | GEN_FILES_VALID_WRITTEN);
            CHECK_EQ(changed.attr, GEN_FILES_ATTR_READ_ONLY | GEN_FILES_ATTR_HIDDEN | (k ? GEN_FILES_ATTR_ARCHIVE : 0));
            CHECK_EQ((uint64_t)changed.written[1] << 32 | changed.written[0], 1744891200ull * NS);
            CHECK_EQ(changed.created[0] | changed.created[1] | changed.accessed[0] | changed.accessed[1], 0);
        }
    }
    CHECK_EQ(dos_set_path_info("A", 1, NULL, 21, 0), 122);   /* nothing is read */
    for (k = 0; k < 2; k++) {
        memset(b, 0, sizeof b);
        CHECK_EQ(set_both(b, 24, k), 0);                     /* date and time 0: only the attributes */
        CHECK_EQ(changed.mask, GEN_FILES_SET_ATTRIBUTES);
        CHECK_EQ(changed.attr, k ? GEN_FILES_ATTR_ARCHIVE : 0);
        b[10] = 0x3E;                                        /* 60 s */
        CHECK_EQ(set_both(b, 24, k), 87);
        b[10] = 0;
        b[8] = 0xA1;                                         /* the month 13 */
        b[9] = 0x01;
        CHECK_EQ(set_both(b, 24, k), 87);
        b[8] = b[9] = 0;
        b[20] = 0x08;
        CHECK_EQ(set_both(b, 24, k), 87);
        b[20] = 0;
        b[23] = 0x01;                                        /* a high byte of attrFile */
        CHECK_EQ(set_both(b, 24, k), 87);
        CHECK_EQ(calls, 0);
        CHECK_EQ(set_both(b, 23, k), 0);                     /* and the same one, out of the size given */
    }
}

static void change_checks(void)
{
    char name[300];
    uint8_t b[24] = { 0 };
    uint32_t k;

    memset(name, 'a', sizeof name);
    calls = 0;
    for (k = 0; k < 8; k++) {
        if (k == 1)
            continue;
        CHECK_EQ(dos_set_path_info("A", k, b, 0, 1), 124);   /* the level, before the rest */
        CHECK_EQ(dos_set_file_info(3, k, b, 24), 124);
    }
    CHECK_EQ(dos_set_path_info("A", 1, b, 24, 1), 87);
    CHECK_EQ(dos_set_path_info("A", 1, b, 24, 0x20), 87);
    CHECK_EQ(dos_set_path_info("A", 1, b, 24, 0xFFFFFFFFu), 87);
    CHECK_EQ(dos_set_path_info(name, 1, b, 24, 0), 206);
    CHECK_EQ(calls, 0);
    CHECK_EQ(dos_set_path_info("A", 1, b, 24, 0x10), 0);
    CHECK_EQ(calls, 1);
    set_answer = 32;
    CHECK_EQ(dos_set_path_info("A", 1, b, 24, 0), 32);
    set_answer = 5;
    CHECK_EQ(dos_set_file_info(3, 1, b, 24), 5);
    /* Not supported: a device, whose query gives 6, and a volume without metadata, which has a query. */
    set_answer = 1;
    answer = 6;
    CHECK_EQ(dos_set_file_info(3, 1, b, 24), 6);
    answer = 0;
    CHECK_EQ(dos_set_file_info(3, 1, b, 24), 1);
    CHECK_EQ(dos_set_path_info("C:A", 1, b, 24, 0), 1);
    set_answer = 0;
}

int main(void)
{
    PRUEBA(times);
    PRUEBA(times_to_neutral);
    PRUEBA(moves);
    PRUEBA(directories);
    PRUEBA(changes);
    PRUEBA(change_checks);
    PRUEBA(attributes_and_sizes);
    PRUEBA(buffers);
    PRUEBA(checks);
    return PRUEBA_FIN();
}
