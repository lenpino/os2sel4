/*
 * Common part of the host tests of lib/turns: stacks with memory that is not
 * mapped below them, and children that must die for one reason.
 */

#pragma once

#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/wait.h>
#include <unistd.h>

#include "prueba.h"
#include "turns.h"

#define STACK_SIZE 0x10000u         /* 64 KB, as files */
#define STACK_STRIDE 0x20000u

static char *death;                 /* shared with the children: why they died */
static uint8_t *guard_low, *guard_high;

#define EXIT_FATAL 42
#define EXIT_GUARD 43

void strand_fatal(const char *reason)
{
    if (death == 0) {
        printf("strand_fatal: %s\n", reason);
        abort();
    }
    strncpy(death, reason, 255);
    _exit(EXIT_FATAL);
}

/* n stacks at the end of each stride; the rest is not accessible. */
static uint8_t *stacks_new(uint32_t n, uint64_t size, uint64_t stride)
{
    uint8_t *p = mmap(0, n * stride, PROT_NONE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    uint32_t i;

    if (p == MAP_FAILED)
        abort();
    for (i = 0; i < n; i++) {
        if (mprotect(p + (i + 1) * stride - size, size, PROT_READ | PROT_WRITE) != 0)
            abort();
    }
    return p;
}

static void on_fault(int sig, siginfo_t *si, void *ctx)
{
    const uint8_t *a = si->si_addr;

    (void)sig;
    (void)ctx;
    _exit(a >= guard_low && a < guard_high ? EXIT_GUARD : 1);
}

/* Runs fn in a child; returns its exit code. A fault has its own stack. */
static int child(void (*fn)(void), int faults)
{
    static uint8_t alt[65536];
    int status = 0;
    pid_t pid;

    if (death == 0)
        death = mmap(0, 4096, PROT_READ | PROT_WRITE, MAP_SHARED | MAP_ANONYMOUS, -1, 0);
    death[0] = 0;
    fflush(stdout);
    pid = fork();
    if (pid == 0) {
        if (faults) {
            stack_t st = { .ss_sp = alt, .ss_size = sizeof alt };
            struct sigaction sa = { .sa_sigaction = on_fault, .sa_flags = SA_SIGINFO | SA_ONSTACK };

            sigaltstack(&st, 0);
            sigaction(SIGSEGV, &sa, 0);
            sigaction(SIGBUS, &sa, 0);
        } else if (freopen("/dev/null", "w", stderr) == 0) {
            _exit(2);
        }
        fn();
        _exit(0);
    }
    waitpid(pid, &status, 0);
    return WIFEXITED(status) ? WEXITSTATUS(status) : -1;
}

/* fn must end in strand_fatal with a reason that contains text. */
#define CHECK_DIES(fn, text)                                                 \
    do {                                                                     \
        CHECK_EQ(child(fn, 0), EXIT_FATAL);                                  \
        CHECK_EQ(strstr(death, text) != 0, 1);                               \
    } while (0)
