/*
 * Time stamps of the requests of files (Spec SB, 3.3; test/lbm/README.md).
 * Only the measurement images lbm, lbo and h9cms have them, by sellos.cmake: the
 * sources of files and of its driver do not change, not even in a line, so
 * that the images of production stay identical bit by bit.
 *
 * Each request leaves one record in memory: its label, its caller, the
 * counter when files received it and when its demultiplexer ended, and the
 * three parts that the block driver adds up meanwhile (cycles waiting for the
 * device, copying through the port, and in flush) with the sectors read and
 * written. The records go to COM2, and the recording ends, with the first
 * files.remove (lbm and lbo remove a file only for that) or, with
 * SELLOS_AL_TERMINAR (h9cms), with the first end of a process.
 */

#pragma once

#include <stdint.h>

/*
 * Since Spec SR (R2) the demultiplexer sees a request twice, on arrival and with its
 * turn, and a record covers both. It is right only with a driver that completes at
 * once, as the port one: then nothing else runs between the two.
 */
int files_arriving(void);        /* the request arrives */
int files_goes_to_turn(void);    /* it arrives, and what the demultiplexer returned is not its answer */

/* The parts of the request in progress: the driver adds to them. */
struct sellos_partes {
    uint64_t espera;      /* cycles waiting for the device, commands included */
    uint64_t copia;       /* cycles copying through the port */
    uint64_t vaciado;     /* cycles in flush */
    uint32_t leidos;      /* sectors read */
    uint32_t escritos;    /* sectors written */
    uint64_t ultima;      /* the last reading of the counter, by files or its driver */
    uint64_t hueco_ini;   /* the longest interval between two readings: its start */
    uint64_t hueco;       /* and its length */
};
extern struct sellos_partes sellos_partes;

/* The driver read the counter at t: at least twice per sector, and at every
 * read of the status. The longest interval without readings tells a long
 * request from a stop of the whole machine (I-8; Spec SB, 3.3). */
static inline void sellos_lectura(uint64_t t)
{
    struct sellos_partes *p = &sellos_partes;

    if (t - p->ultima > p->hueco) {
        p->hueco_ini = p->ultima;
        p->hueco = t - p->ultima;
    }
    p->ultima = t;
}
