/*
 * The files server of the host tests (Spec SR, R2): servers/files/servidor.c whole, with
 * two FAT16 disks, «disk» and «other», of the template of test/fixtures/h9/, whose
 * requests end when the test says.
 */

#pragma once

#include <stdint.h>

#include "kernel.h"

enum { DISKS = 2 };
#define DISK_SECTORS 257040u

/* When the device ends a request. */
enum disk_mode {
    DISK_NOW,        /* before submit returns, as the port driver */
    DISK_HELD,       /* with disk_complete */
    DISK_SOON        /* before the server receives again: work without a pause */
};

struct disk {
    uint8_t *d;
    enum disk_mode mode;
    unsigned count;          /* requests submitted, since disk_reset */
    unsigned fail_n;         /* the fail_n-th fails; 0: none */
    int fail_done;           /* and a write is done all the same */
    int pending;
    uint32_t log;            /* hash of the writes and flushes, in order, with their data */
    unsigned writes, flushes;
    uint8_t dirty[DISK_SECTORS / 8u + 1u];
};

extern struct disk disks[DISKS];

/* What the server did, in order, for a serial run of the same. */
enum did_kind { DID_REQUEST, DID_TARGET, DID_CLOSE, DID_EXIT, DID_ENDED, DID_DRAINED };
struct did {
    enum did_kind kind;
    enum who who;            /* DID_REQUEST and DID_TARGET */
    unsigned serial;         /* which of its requests, counted by kernel_call */
    os_procid_t proc;
    uint32_t vol, slot;
};
extern struct did did[4096];
extern unsigned n_did;

void sut_init(void);
/* One turn of the loop. */
void sut_once(void);
/* Until it sleeps with nothing in the endpoint. */
void sut_run(void);
/* 1 if something is in progress or in line. */
int sut_busy(void);
/* What did says, at once, on a server that sleeps. */
void sut_do(const struct did *x);
/* The two steps of a rename between volumes, as sut_do. */
enum os_status sut_rename_source(const char *from, int *root);
enum os_status sut_rename_target(const char *to, int root);
void sut_forget_copies(void);
void sut_first_limit(uint32_t n);
void sut_wait_on_main(void);
/* The state of the LFS and of its volumes, without the numbers of the entries; and what is still taken. */
void sut_state(char *text, unsigned size);
unsigned sut_taken(void);
unsigned sut_stale(void);
uint64_t sut_stack_used(void);

void disk_reset(void);
/* The request that waits in the disk ends. */
void disk_complete(unsigned d);
/* The same completion again, or with the identifier of the one before; nothing may change. */
void disk_complete_stale(unsigned d);
/* Hash of the sectors that are not those of the template. */
uint32_t disk_changes(unsigned d);
