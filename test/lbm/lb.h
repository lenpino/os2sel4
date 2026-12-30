/*
 * Common part of the native programs of the baseline (Spec SB, section 3;
 * test/lbm/README.md): lines on COM2, the configuration of the run and the
 * signals between the programs.
 */

#pragma once

#include <stdint.h>

#include "clock.h"
#include "gen_cspace.h"
#include "gen_files_client.h"
#include "gen_objects_client.h"
#include "gen_objref_const.h"
#include "gen_time_client.h"
#include "kal42_boot.h"

#define LB_MS 1000000ull

/* Handles that the personality installs in its clients. A console object
 * serves as the signal: only its presence is read (objects.query), so a
 * signal costs no call to files. */
#define LB_HANDLE_CONSOLE 1u     /* creates the handle table */
#define LB_HANDLE_STOP 200u      /* the probe stops */
#define LB_HANDLE_PRINT 201u     /* the client may write its records */
#define LB_FAULT 0x1000u         /* unmapped: the fault that ends a client */

/* Marks between programs of different kinds: files of ram. */
#define LB_LOAD_DONE "/ram/LFIN"
#define LB_STOP_COUNTER "/ram/FIN"
#define LB_COUNTER_DONE "/ram/FINC"

/* The configuration, a file that the host script writes: «<probe> <idle s>
 * <write calls> <read calls>». Its open is also the operation of probe d. */
#define LB_CONFIG "/disk/LB.CFG"
struct lb_config {
    char probe;
    uint32_t idle_s, writes, reads;
};

void lb_dec(const char *field, uint64_t v);
/* One line: the prefix and n values in hexadecimal. */
void lb_line(const char *prefix, const uint64_t *v, uint32_t n);
void lb_config(const char *who, struct lb_config *c);
/* Frequency of the counter (clock page). */
uint64_t lb_hz(void);
uint64_t lb_now_ns(const char *who);
/* 1 if the signal is installed in this process. */
int lb_signal(uint32_t index);
/* 1 if the file exists. */
int lb_exists(const char *path, uint32_t len);
os_handle_t lb_open(const char *who, const char *path, uint32_t disposition, uint32_t mode);
/* Writes «LB FALLA <who> <step> <value>» and stops. */
void lb_fail(const char *who, const char *step, uint64_t v) __attribute__((noreturn));
/* Waits for the signal print, 100 ms at a time. */
void lb_wait_print(void);
/* The fault that ends a client. */
void lb_end(void) __attribute__((noreturn));
