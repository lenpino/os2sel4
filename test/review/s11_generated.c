/* S11 regression probes against unmodified generated monitor and native stubs. */
#include <assert.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include "gen_cspace.h"
#include "gen_dispatch.h"
#include "gen_ven_client.h"

#define ARGS 0x100000u
#define DATA 0x200000u
#define COUNT 0x300000u
#define INTERNAL_RESULT 0x5000u
static unsigned mode, payload = 441, internal_errors;
static uint32_t count = 0xCAFE;
static uint8_t data[GEN_WINDOW_BYTES], segments[GEN_MSG_SEGS][GEN_MAX_BYTES];
static uint8_t native_window[GEN_WINDOW_BYTES];
static pthread_mutex_t mutex = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t cond = PTHREAD_COND_INITIALIZER;
static int paused, switched;
static uint32_t result;
static _Thread_local int original_thread;

void gen_log_unknown(uint32_t a, uint32_t b) { (void)a; (void)b; }
void gen_log_late_fault(uint32_t a, uint32_t b) { (void)a; (void)b; }
uint32_t gen_raise_exception(uint32_t a, uint32_t b, uint32_t c)
{ (void)a; (void)b; (void)c; abort(); }
uint32_t gen_internal_error(uint32_t a, uint32_t b, uint32_t c)
{ (void)a; (void)b; (void)c; internal_errors++; return INTERNAL_RESULT; }

int gen_guest_read(uint32_t addr, void *dst, uint32_t n)
{
    if (addr == ARGS) {
        uint32_t args[] = { 1, DATA, payload, COUNT };
        if (mode == 1 && !original_thread)
            args[2] = 0;
        if (mode == 2) {
            args[0] = 0; /* VenLeer: corte, destination, capacity, count. */
        }
        assert(n == sizeof args);
        memcpy(dst, args, n);
    } else {
        assert(addr == DATA && n <= sizeof data);
        memcpy(dst, data, n);
    }
    return 0;
}

int gen_guest_check(uint32_t addr, uint32_t n, int write)
{
    (void)n; (void)write;
    if (mode == 1 && original_thread && addr == DATA) {
        pthread_mutex_lock(&mutex);
        paused = 1;
        pthread_cond_broadcast(&cond);
        while (!switched)
            pthread_cond_wait(&cond, &mutex);
        pthread_mutex_unlock(&mutex);
    }
    return 0;
}

int gen_guest_write(uint32_t addr, const void *src, uint32_t n)
{
    if (addr == COUNT) {
        assert(n == sizeof count);
        memcpy(&count, src, n);
    } else {
        assert(addr == DATA && n <= sizeof data);
        memcpy(data, src, n);
    }
    return 0;
}

uint32_t gen_max_bytes(void) { return GEN_MAX_BYTES; }
uint8_t *gen_seg_buf(unsigned i) { assert(i < GEN_MSG_SEGS); return segments[i]; }
uint8_t *gen_client_window(void) { return native_window; }

void gen_call(enum gen_server server, const struct gen_msg *req, struct gen_msg *rep)
{
    (void)server;
    memset(rep, 0, sizeof *rep);
    rep->label = req->label;
    rep->nwords = mode == 3 ? 1 : 2;
    rep->w[0] = OS_OK;
    rep->w[1] = mode == 1 && !original_thread ? 0 : payload;
    /* A truncated output reply declares a count but carries no segment. */
    rep->nsegs = 0;
    rep->seg[0] = segments[0];
}

static void *thread_a(void *unused)
{
    (void)unused;
    original_thread = 1;
    struct gen_caller caller = { GEN_KIND_OS2, 7, 1 };
    result = gen_dispatch(&caller, (30u << 16) | 1, ARGS);
    return NULL;
}

int main(int argc, char **argv)
{
    assert(argc == 2);
    setvbuf(stdout, NULL, _IONBF, 0);
    memset(data, 0xA1, sizeof data);
    memset(segments, 0xEE, sizeof segments);
    if (strcmp(argv[1], "race") == 0) {
        mode = 1;
        void *mapped = mmap((void *)GEN_WINDOW_TASK_BASE, 0x200000, PROT_READ | PROT_WRITE,
                            MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0);
        assert(mapped == (void *)GEN_WINDOW_TASK_BASE);
        pthread_t a;
        assert(pthread_create(&a, NULL, thread_a, NULL) == 0);
        pthread_mutex_lock(&mutex);
        while (!paused)
            pthread_cond_wait(&cond, &mutex);
        struct gen_caller b = { GEN_KIND_OS2, 7, 2 };
        /* The other thread dispatches while A is paused before selecting its window. */
        assert(gen_dispatch(&b, (30u << 16) | 1, ARGS) == 0);
        switched = 1;
        pthread_cond_broadcast(&cond);
        pthread_mutex_unlock(&mutex);
        assert(pthread_join(a, NULL) == 0);
        uint8_t *one = (uint8_t *)GEN_WINDOW_TASK(1), *two = (uint8_t *)GEN_WINDOW_TASK(2);
        printf("return=%u slot1=%02x slot2=%02x count=%u\n", result, one[0], two[0], count);
        return result == 0 && one[0] == 0xA1 && two[0] == 0 ? 0 : 1;
    }
    if (strcmp(argv[1], "native-short") == 0) {
        mode = 3;
        os_size_t out = os_size(0xCAFE);
        enum os_status st = gen_ven_escribir(1, data, payload, &out);
        printf("status=%s count=%llu\n", os_status_name(st), (unsigned long long)os_size_v(out));
        return st == OS_INTERNAL && os_size_v(out) == 0xCAFE ? 0 : 1;
    }
    payload = 100;
    mode = 2;
    if (strcmp(argv[1], "monitor-truncated") == 0) {
        struct gen_caller caller = { GEN_KIND_OS2, 7, 1 };
        result = gen_dispatch(&caller, (30u << 16) | 2, ARGS);
        printf("return=%u count=%u data=%02x internal=%u\n", result, count, data[0], internal_errors);
        return result == INTERNAL_RESULT && data[0] == 0xA1 && count == 0xCAFE ? 0 : 1;
    }
    assert(strcmp(argv[1], "native-truncated") == 0);
    os_size_t out = os_size(0xCAFE);
    enum os_status st = gen_ven_leer(0, data, payload, &out);
    printf("status=%s count=%llu data=%02x\n", os_status_name(st), (unsigned long long)os_size_v(out), data[0]);
    return st == OS_INTERNAL && data[0] == 0xA1 && os_size_v(out) == 0xCAFE ? 0 : 1;
}
