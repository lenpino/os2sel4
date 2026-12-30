/* Search handles of DosFindFirst, DosFindNext and DosFindClose (Spec H10, H10b). See os2find.h. */

#include "gen_files_const.h"
#include "os2find.h"
#include "os2stat.h"

static char upper(char c)
{
    return c >= 'a' && c <= 'z' ? (char)(c - 'a' + 'A') : c;
}

/* 1 if every byte of p (n bytes) is a wildcard or a dot. */
static int only_wild(const char *p, uint32_t n)
{
    uint32_t i;

    for (i = 0; i < n; i++) {
        if (p[i] != '*' && p[i] != '?' && p[i] != '.')
            return 0;
    }
    return 1;
}

/*
 * The rule: «*» matches any run of bytes, «?» one byte, or none at the end
 * of the name or before a dot of it; a dot of the pattern matches a dot of
 * the name, or the end of a name without a dot when the rest of the
 * pattern is only wildcards (so «*.*» matches «SUB» and «.», and «*.» only
 * names without a dot). Observed in H10 R1: «*»,
 * «*.*», «*.TXT», «A?.TXT», «NADA.*», exact names in any case. The other
 * cases are inferred.
 */
static int match(const char *pat, uint32_t plen, const char *name, uint32_t nlen, int dotless)
{
    uint32_t i = 0, k = 0, j;

    while (i < plen) {
        char c = pat[i];

        if (c == '*') {
            for (j = k; j <= nlen; j++) {
                if (match(pat + i + 1, plen - i - 1, name + j, nlen - j, dotless))
                    return 1;
            }
            return 0;
        }
        if (c == '?') {
            if (k < nlen && name[k] != '.')
                k++;
            i++;
            continue;
        }
        if (c == '.' && k == nlen && dotless)
            return only_wild(pat + i + 1, plen - i - 1);
        if (k == nlen || upper(c) != upper(name[k]))
            return 0;
        i++;
        k++;
    }
    return k == nlen;
}

int os2find_match(const char *pat, uint32_t plen, const char *name, uint32_t nlen)
{
    uint32_t i;

    for (i = 0; i < nlen && name[i] != '.'; i++)
        ;
    return match(pat, plen, name, nlen, i == nlen);
}

int os2find_attrs(uint32_t asked, uint32_t attr)
{
    uint32_t may = asked & OS2FIND_ATTRS, must = (asked >> 8) & OS2FIND_ATTRS;

    return (attr & OS2FIND_ASKED & ~may) == 0 && (attr & must) == must;
}

void os2find_init(struct os2find_table *t)
{
    uint32_t i;

    for (i = 0; i < OS2FIND_HANDLES; i++)
        t->s[i].used = 0;
}

uint32_t os2find_open_count(const struct os2find_table *t)
{
    uint32_t i, n = 0;

    for (i = 0; i < OS2FIND_HANDLES; i++)
        n += t->s[i].used != 0;
    return n;
}

static void put32(uint8_t *b, uint32_t v)
{
    b[0] = (uint8_t)v;
    b[1] = (uint8_t)(v >> 8);
    b[2] = (uint8_t)(v >> 16);
    b[3] = (uint8_t)(v >> 24);
}

/* The FILEFINDBUF3 record of e at b: its size, a multiple of 4 bytes. */
static uint32_t record_size(const struct os2find_entry *e)
{
    return (OS2FIND_RECORD_NAME + e->name_len + 1u + 3u) & ~3u;
}

static void record(uint8_t *b, uint32_t size, const struct os2find_entry *e)
{
    uint32_t i;

    for (i = 0; i < size; i++)
        b[i] = 0;
    put32(b, size);   /* oNextEntryOffset; the last one is set to 0 by fill */
    /* Creation and last access: 0, because files gives only the last write (inferred). */
    put32(b + 12, os2stat_time(e->valid & GEN_FILES_VALID_WRITTEN, (uint32_t)(e->written >> 32), (uint32_t)e->written));
    put32(b + 16, os2stat_size((uint32_t)(e->size >> 32), (uint32_t)e->size));
    put32(b + 20, os2stat_size((uint32_t)(e->allocated >> 32), (uint32_t)e->allocated));
    put32(b + 24, os2stat_attrs(e->attr));
    b[28] = (uint8_t)e->name_len;
    for (i = 0; i < e->name_len; i++)
        b[OS2FIND_RECORD_NAME + i] = (uint8_t)e->name[i];
}

/*
 * Fills the records of s: 0 with *count records (0 at the end, *end = 1),
 * 111 if the next entry does not fit in room and no record was written, or
 * the failure of list. An entry that does not fit stays for the next call.
 */
static uint32_t fill(struct os2find_search *s, const struct os2find_ops *ops, uint32_t room, uint32_t max,
                     uint8_t *out, uint32_t cap, uint32_t *out_len, uint32_t *count, uint32_t *end)
{
    struct os2find_entry e;
    uint32_t n = 0, last = 0, r, size, next;

    *out_len = 0;
    *count = 0;
    *end = 0;
    if (room > cap)
        room = cap;
    while (*count < max) {
        next = s->cursor;
        if ((r = ops->list(ops->ctx, s->hold, &next, &e, end)) != 0) {
            if (*count == 0)
                return r;
            *end = 0;
            break;   /* the records already written come first; the failure comes in the next call */
        }
        if (*end)
            break;
        if (e.name_len > OS2FIND_NAME_MAX)
            e.name_len = OS2FIND_NAME_MAX;   /* not reached: files gives at most 255 bytes */
        if (!os2find_attrs(s->attr, os2stat_attrs(e.attr)) || !os2find_match(s->pat, s->plen, e.name, e.name_len)) {
            s->cursor = next;
            continue;
        }
        size = record_size(&e);
        if (n + size > room) {
            if (*count == 0)
                return OS2FIND_ERROR_BUFFER_OVERFLOW;
            break;
        }
        record(out + n, size, &e);
        last = n;
        n += size;
        (*count)++;
        s->cursor = next;
    }
    if (*count > 0)
        put32(out + last, 0);
    *out_len = n;
    return 0;
}

uint32_t os2find_first(struct os2find_table *t, const struct os2find_ops *ops, const char *dir, uint32_t dlen,
                       const char *pat, uint32_t plen, uint32_t attr, uint32_t hdir_in, uint32_t room, uint32_t max,
                       uint8_t *out, uint32_t cap, uint32_t *out_len, uint32_t *count, uint32_t *hdir)
{
    struct os2find_search *s;
    uint32_t k, i, r, end = 0;

    *out_len = 0;
    *count = 0;
    if (hdir_in == OS2FIND_HDIR_SYSTEM) {
        k = 0;   /* a search open there is replaced (observed: the second HDIR_SYSTEM works) */
    } else if (hdir_in == OS2FIND_HDIR_CREATE) {
        for (k = 1; k < OS2FIND_HANDLES && t->s[k].used; k++)
            ;
        if (k == OS2FIND_HANDLES)
            return OS2FIND_ERROR_NO_MORE_SEARCH_HANDLES;
    } else {
        return OS2FIND_ERROR_INVALID_HANDLE;   /* inferred: a handle of the program is not reused */
    }
    if (plen > OS2FIND_NAME_MAX)
        return OS2FIND_ERROR_NO_MORE_FILES;    /* not reached: the resolver bounds it */
    s = &t->s[k];
    if (s->used)
        ops->release(ops->ctx, s->hold);
    s->used = 0;
    if ((r = ops->hold(ops->ctx, dir, dlen, &s->hold)) != 0)
        return r;
    s->attr = attr;
    s->cursor = 0;
    s->plen = plen;
    for (i = 0; i < plen; i++)
        s->pat[i] = pat[i];
    r = fill(s, ops, room, max, out, cap, out_len, count, &end);
    if (r == 0 && *count == 0)
        r = OS2FIND_ERROR_NO_MORE_FILES;
    if (r != 0) {
        ops->release(ops->ctx, s->hold);
        return r;   /* cp1.inf, toc:507 to toc:517: no handle after a failure */
    }
    s->used = 1;
    *hdir = k + 1u;
    return 0;
}

static struct os2find_search *search(struct os2find_table *t, uint32_t hdir)
{
    return hdir >= 1 && hdir <= OS2FIND_HANDLES && t->s[hdir - 1u].used ? &t->s[hdir - 1u] : 0;
}

uint32_t os2find_next(struct os2find_table *t, const struct os2find_ops *ops, uint32_t hdir, uint32_t room,
                      uint32_t max, uint8_t *out, uint32_t cap, uint32_t *out_len, uint32_t *count)
{
    struct os2find_search *s = search(t, hdir);
    uint32_t r, end = 0;

    *out_len = 0;
    *count = 0;
    if (s == 0)
        return OS2FIND_ERROR_INVALID_HANDLE;
    r = fill(s, ops, room, max, out, cap, out_len, count, &end);
    return r == 0 && *count == 0 ? OS2FIND_ERROR_NO_MORE_FILES : r;
}

uint32_t os2find_close(struct os2find_table *t, const struct os2find_ops *ops, uint32_t hdir)
{
    struct os2find_search *s = search(t, hdir);

    if (s == 0)
        return OS2FIND_ERROR_INVALID_HANDLE;
    ops->release(ops->ctx, s->hold);
    s->used = 0;
    return 0;
}
