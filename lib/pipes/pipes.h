/*
 * Core of the pipes server (Spec H7, R4; D-285, D-295, D-296): anonymous
 * pipes, each one an object with two ends, a read end and a write end.
 * Standalone C, without seL4: tested in the host (test/pipes/). The caller
 * provides the storage and the functions that defer, answer and drop a reply
 * (struct pipes_fn); the core never touches a transport.
 *
 * Ownership (D-285): objects keeps the handles; this core keeps the
 * references the owner registers (objref), the buffers and the operations in
 * progress. A reference is (process, handle) towards one end; the end
 * follows from its rights (READ: read end, WRITE: write end).
 *
 * Ends (D-295, 4). Every end counts its references and its operations in
 * progress: a read in progress keeps the read end even if another thread
 * closes the handle (D-295, 5). When the count of the write end reaches 0,
 * the waiting reads get what is left and then OK with 0 bytes (end of
 * data); when the count of the read end reaches 0, the buffer is emptied and
 * the waiting writes get OS_PEER_CLOSED (D-296, 1). The pipe is freed when
 * both counts are 0.
 *
 * Operations (D-295, 2). A read on an empty pipe and a write that does not
 * fit wait as deferred operations, in two FIFO queues per pipe. Each one is
 * answered (fn.responder_*) or dropped (fn.descartar) exactly once, and its
 * record is freed at that moment. A read copies to its destination only when
 * it completes, so no consumed byte is lost. A write copies what fits and
 * waits for the rest (provisional, D-295, 5); the bytes it already copied
 * stay in the pipe if it is dropped. pipes_drenar and pipes_salir drop the
 * operations of a thread or of a process without answering (D-200, D-223):
 * after them the core never writes into their window again.
 *
 * Interruption (Spec H10, H10d, section 3; D-348, 4), with the marks of
 * lib/marks/. pipes_raise marks the thread and answers its waiting operation,
 * if any, with INTERRUPTED (fn.interrumpida): a read with 0 bytes, a write
 * with the bytes it already copied, which stay in the pipe. A request that
 * can finish at once gives its result; one that would wait and finds the
 * mark answers OS_INTERRUPTED at once, with nothing read and nothing
 * written. The mark dies with pipes_clear, pipes_drenar and pipes_salir.
 */

#pragma once

#include <stdint.h>

#include "marks.h"
#include "os_tipos.h"

/* Neutral rights of objects (idl/core/objects.toml): READ, WRITE and QUERY. */
#define PIPES_DERECHO_LEER 0x1u
#define PIPES_DERECHO_ESCRIBIR 0x2u
#define PIPES_DERECHO_CONSULTAR 0x8u
#define PIPES_DERECHOS_LECTURA (PIPES_DERECHO_LEER | PIPES_DERECHO_CONSULTAR)
#define PIPES_DERECHOS_ESCRITURA (PIPES_DERECHO_ESCRIBIR | PIPES_DERECHO_CONSULTAR)

#define PIPES_LECTURA 0u
#define PIPES_ESCRITURA 1u

/* io.query: class 3 (pipe) and the neutral properties of D-60: input for the
 * read end, output for the write end (the console uses 1 characters and 2
 * output). */
#define PIPES_CLASE 3u
#define PIPES_FLAG_SALIDA 0x2u
#define PIPES_FLAG_ENTRADA 0x4u

/* Buffers are made of blocks of this size (D-295, 5: pipes_space). */
#define PIPES_BLOQUE 512u

/* Bytes of a message field (GEN_WINDOW_THRESHOLD): the part of a write that
 * came in the message and must wait, and the bytes of a read that leaves by
 * the message, are kept in the record of the operation. */
#define PIPES_EN_LINEA 440u

/* Operation queues: 0 = none; otherwise index + 1 of the record. */
struct pipes_pipe {
    uint32_t gen;            /* grows when the pipe is freed; never 0 once used */
    uint32_t usado;
    uint32_t cap, ini, n;    /* capacity, start and bytes of the ring */
    uint32_t bloque, bloques;
    uint32_t cuenta[2];      /* references and operations of each end */
    uint32_t cola[2], fin[2];
};

struct pipes_ref {
    uint32_t usada;
    uint32_t pipe, lado;
    uint32_t rights;
    os_procid_t proc;
    os_handle_t h;
};

struct pipes_op {
    uint32_t usada;
    uint32_t pipe, lado;
    uint32_t pid, tid;       /* PID index and thread slot of the caller */
    uint32_t largo, hecho;   /* bytes asked for; bytes written so far (write) */
    uint32_t sig;            /* next in the queue (index + 1) */
    uint64_t ficha;          /* token of the deferred reply */
    uint8_t *ventana;        /* window of the caller, or 0 if the bytes go in the message */
    uint8_t datos[PIPES_EN_LINEA];
};

struct pipes_fn {
    void *ctx;
    /* Saves the caller of the request in progress; 0 if the bank is full. */
    uint64_t (*diferir)(void *ctx);
    /* Answers a deferred write: status and bytes written. */
    void (*responder_escritura)(void *ctx, uint64_t ficha, enum os_status st, uint32_t escritos);
    /* Answers a deferred read with n bytes; datos is 0 when they are already
     * in the window of the caller, or the bytes that go in the message. */
    void (*responder_lectura)(void *ctx, uint64_t ficha, const uint8_t *datos, uint32_t n);
    /* Frees the token without answering (gen_defer_drop, D-200). */
    void (*descartar)(void *ctx, uint64_t ficha);
    /* Answers a waiting operation of end lado with INTERRUPTED (Spec H10,
     * H10d): escritos are the bytes a write already copied (0 for a read). */
    void (*interrumpida)(void *ctx, uint64_t ficha, uint32_t lado, uint32_t escritos);
};

struct pipes {
    struct pipes_pipe *pipes;
    uint32_t max_pipes;
    struct pipes_ref *refs;
    uint32_t max_refs;
    struct pipes_op *ops;
    uint32_t max_ops;
    uint8_t *espacio;        /* n_bloques × PIPES_BLOQUE bytes */
    uint8_t *bloque_usado;   /* n_bloques flags */
    uint32_t n_bloques;
    struct pipes_fn fn;
    struct marks *marks;     /* interruption marks of the server (Spec H10, H10d) */
};

void pipes_init(struct pipes *p, struct pipes_pipe *pipes, uint32_t max_pipes, struct pipes_ref *refs,
                uint32_t max_refs, struct pipes_op *ops, uint32_t max_ops, uint8_t *espacio, uint8_t *bloque_usado,
                uint32_t n_bloques, const struct pipes_fn *fn, struct marks *marks);

/*
 * objref.create_pair (D-295, 1): a pipe of size bytes with the references
 * (proc, h_r) to its read end and (proc, h_w) to its write end. All or
 * nothing: on any status other than OS_OK nothing is kept. OS_INVALID_ARGUMENT
 * (size 0), OS_NO_MEMORY (no free pipe or no room for the buffer) or
 * OS_QUOTA_EXCEEDED (no room for the two references).
 */
enum os_status pipes_crear(struct pipes *p, os_procid_t proc, os_handle_t h_r, os_handle_t h_w, uint32_t size,
                           os_objid_t *obj, uint32_t *rights_r, uint32_t *rights_w);

/*
 * objref.add (D-122): a new reference (proc, h) to the end of obj that its
 * rights name. OS_NOT_FOUND (no such pipe, or an end already closed),
 * OS_ACCESS_DENIED (rights of both ends, of none, or beyond those of the
 * end) or OS_QUOTA_EXCEEDED (no room).
 */
enum os_status pipes_agregar(struct pipes *p, os_procid_t proc, os_handle_t h, os_objid_t obj, uint32_t rights);

/* objref.drop and objref.drop_all: unknown references change nothing. */
void pipes_soltar(struct pipes *p, os_procid_t proc, os_handle_t h);
void pipes_soltar_todo(struct pipes *p, os_procid_t proc);

/*
 * io.write of a chunk of len bytes from buf (the window if ventana, else the
 * message) on the reference (pid, h) of the calling thread tid. OS_OK with
 * *escritos if it completed; *diferida = 1 if it waits (the reply comes from
 * fn.responder_escritura). OS_INVALID_HANDLE, OS_ACCESS_DENIED (no WRITE),
 * OS_PEER_CLOSED (no reader; *escritos = 0), OS_INTERRUPTED (it would wait
 * and the thread is marked; nothing written) or OS_IO_ERROR (no free record
 * or token: cannot happen with the bank sized for every thread).
 */
enum os_status pipes_escribir(struct pipes *p, uint32_t pid, uint32_t tid, os_handle_t h, const uint8_t *buf,
                              uint32_t len, int ventana, uint32_t *escritos, int *diferida);

/*
 * io.read of a chunk of at most len bytes into buf (the window if ventana,
 * else the message). continuacion: the chunk is not the first of the call
 * (D-296, 2): it never waits. OS_OK with *n (0: end of data, or nothing
 * more for a continuation); *diferida = 1 if it waits. OS_INVALID_HANDLE,
 * OS_ACCESS_DENIED (no READ), OS_INTERRUPTED or OS_IO_ERROR as
 * pipes_escribir.
 */
enum os_status pipes_leer(struct pipes *p, uint32_t pid, uint32_t tid, os_handle_t h, uint8_t *buf, uint32_t len,
                          int ventana, int continuacion, uint32_t *n, int *diferida);

/* io.query and the other operations by reference: OS_INVALID_HANDLE or the
 * rights and the end of (pid, h). */
enum os_status pipes_ref_de(const struct pipes *p, uint32_t pid, os_handle_t h, uint32_t *rights, uint32_t *lado);

/* xfer.drain (D-223, 2): drops without answering the operations of (pid, tid)
 * and clears its mark. */
void pipes_drenar(struct pipes *p, uint32_t pid, uint32_t tid);

/* proclife.exit (D-295, 3): drops the operations of proc, then its
 * references, and clears its marks. */
void pipes_salir(struct pipes *p, os_procid_t proc);

/* interrupt.raise: marks (pid, tid) and answers its waiting operation, if
 * any, with INTERRUPTED. */
void pipes_raise(struct pipes *p, uint32_t pid, uint32_t tid);

/* interrupt.clear: clears the mark of (pid, tid). */
void pipes_clear(struct pipes *p, uint32_t pid, uint32_t tid);

/* Counters for the tests: live pipes, references, operations and used blocks. */
void pipes_cuentas(const struct pipes *p, uint32_t *pipes, uint32_t *refs, uint32_t *ops, uint32_t *bloques);
