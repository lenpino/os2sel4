/*
 * Phases and order of the termination of a process (Spec S13, R1; D-150 and
 * its precision of 5 November 2026, D-225, D-250 and D-251). Neutral module:
 * no seL4, no 32-bit ABI and no OS/2 server state. The OS/2 server keeps one
 * struct os2term per process and drives it; the trampoline of DOSCALLS asks
 * for the routines one at a time through the private protocol (term_next,
 * term_done), and this module decides what it gets.
 *
 * Phases (explicit states, D-150 precision):
 *   NORMAL      the process runs.
 *   INICIO      phase 1: the termination started (EXIT_PROCESS, the exit of
 *               thread 1, an exception not handled or a failed
 *               initialization). A second start is ignored, so concurrent
 *               starts give a single sequence.
 *   RUTINAS     phase 2: the exit routines. Today only TERMINSTANCE (class
 *               OS2TERM_TERMINSTANCE); a DosExitList subphase would add its
 *               own class before them (D-250, 1) without changing how these
 *               are handed out.
 *   LIBERACION  phase 3: the resources of the process may be released.
 *
 * Invariants: every routine is handed out at most once, in the order of the
 * list; nothing may be released before LIBERACION; LIBERACION is reached only
 * after every routine of the list was handed out and finished (term_done), or
 * through os2term_fallo (D-251, 7: a failure of the services or of the
 * protocol goes to phase 3 with no more routines). The termination is
 * irreversible: no function returns to NORMAL.
 *
 * The list (D-250, 7, provisional): the DLLs whose initialization routine was
 * called, the one that failed included, in the reverse order of
 * initialization; the ones never called are left out. The caller gives the
 * initialization order and how many routines were called.
 */

#pragma once

#include <stdbool.h>
#include <stdint.h>

/* Routines of a list: at most one per module of a process. */
#define OS2TERM_MAX_RUTINAS 16u

enum os2term_fase {
    OS2TERM_NORMAL = 0,
    OS2TERM_INICIO = 1,
    OS2TERM_RUTINAS = 2,
    OS2TERM_LIBERACION = 3,
};

/* Class of a routine, as term_next reports it to the trampoline. */
enum os2term_clase {
    OS2TERM_NINGUNA = 0,        /* no routine left */
    OS2TERM_TERMINSTANCE = 1,   /* per-process termination of a DLL: [ESP+4] = id, [ESP+8] = 1 */
};

enum os2term_resultado {
    OS2TERM_OK = 0,             /* a routine was handed out, or the step was valid */
    OS2TERM_FIN = 1,            /* no routine left: the trampoline calls term_done */
    OS2TERM_PROTOCOLO = 2,      /* invalid in this state: an internal error of the caller (D-92) */
};

struct os2term {
    uint32_t fase;                          /* enum os2term_fase */
    uint32_t n;                             /* routines in the list */
    uint32_t sig;                           /* routines handed out: the next one is r[sig] */
    uint32_t en_curso;                      /* 1 while r[sig - 1] is handed out and not finished */
    uint32_t id[OS2TERM_MAX_RUTINAS];       /* module handle of each routine */
    uint32_t clase[OS2TERM_MAX_RUTINAS];
};

/* A process that runs (NORMAL), with no list. */
void os2term_init(struct os2term *t);

/* Starts the termination: true if it was NORMAL (it is INICIO now); false, and nothing changes, otherwise. */
bool os2term_iniciar(struct os2term *t);

/*
 * The list of phase 2 (only in INICIO; otherwise it does nothing and returns
 * 0): orden holds the module handles of the DLLs with an initialization
 * routine, in initialization order (n of them), and llamadas how many of
 * them were called, the failed one included (more than n counts as n). The
 * list is orden[llamadas - 1] down to orden[0]. A handle 0 is skipped (it is
 * never a module). Returns the length of the list.
 */
uint32_t os2term_preparar(struct os2term *t, const uint32_t *orden, uint32_t n, uint32_t llamadas);

/* The transition of phase 1 ended well: INICIO goes to RUTINAS, or to LIBERACION if the list is empty. */
void os2term_empezar(struct os2term *t);

/* D-251 (7) and D-92: from INICIO or RUTINAS straight to LIBERACION, with no more routines. */
void os2term_fallo(struct os2term *t);

/*
 * term_next of the trampoline (only in RUTINAS). hecha is the handle of the
 * routine it just ran, or 0 if it ran none since it (re)started: it must be
 * the routine in progress, or 0 if there is none. Then the next routine is
 * handed out (OS2TERM_OK with *clase and *id), or none is left (OS2TERM_FIN,
 * *clase = OS2TERM_NINGUNA and *id = 0). Anything else is OS2TERM_PROTOCOLO
 * and changes nothing.
 */
enum os2term_resultado os2term_siguiente(struct os2term *t, uint32_t hecha, uint32_t *clase, uint32_t *id);

/*
 * The routine in progress did not return (an exception inside it, D-250, 6):
 * it counts as run, and the trampoline starts again with hecha = 0 for the
 * next one. OS2TERM_PROTOCOLO if no routine is in progress.
 */
enum os2term_resultado os2term_interrumpida(struct os2term *t);

/* term_done: valid in RUTINAS with every routine handed out and none in progress; goes to LIBERACION. */
enum os2term_resultado os2term_terminar(struct os2term *t);

/* The process is terminating (any phase but NORMAL). */
bool os2term_activa(const struct os2term *t);

/* The resources of the process may be released (phase 3). */
bool os2term_liberable(const struct os2term *t);

/* Routines handed out so far (the count of the last COM2 line of D-228). */
uint32_t os2term_entregadas(const struct os2term *t);
