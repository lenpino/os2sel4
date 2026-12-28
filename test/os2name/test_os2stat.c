/*
 * Host tests of lib/os2name/os2stat.c and guest/doscalls/fileman.c (Spec SG,
 * R2; D-352): the neutral times and attributes in the formats of OS/2, against
 * the calendar of the host; and the levels, the sizes of buffer (Spec SG, 5,
 * each one with guard bytes after it) and the names of DosDelete,
 * DosQueryPathInfo and DosQueryFileInfo, over simulated stubs.
 */

#define _POSIX_C_SOURCE 200809L   /* gmtime_r */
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

uint32_t dos_delete(const char *name);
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
    CHECK_EQ(os2stat_attrs(GEN_FILES_ATTR_READ_ONLY), 0x01);
    CHECK_EQ(os2stat_attrs(GEN_FILES_ATTR_HIDDEN), 0x02);
    CHECK_EQ(os2stat_attrs(GEN_FILES_ATTR_SYSTEM), 0x04);
    CHECK_EQ(os2stat_attrs(GEN_FILES_ATTR_DIRECTORY), 0x10);
    CHECK_EQ(os2stat_attrs(GEN_FILES_ATTR_ARCHIVE), 0x20);
    CHECK_EQ(os2stat_attrs(0), 0);
    CHECK_EQ(os2stat_size(0, 7), 7);
    CHECK_EQ(os2stat_size(1, 7), 0xFFFFFFFFu);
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

int main(void)
{
    PRUEBA(times);
    PRUEBA(attributes_and_sizes);
    PRUEBA(buffers);
    PRUEBA(checks);
    return PRUEBA_FIN();
}
