/*
 * Client route cache (Spec S8, R7; D-123): handle index → (owner server,
 * full handle), filled with objects.query on a miss. It is a hint, never an
 * authority: the owner validates every operation (D-122) and, on
 * INVALID_HANDLE, gen_call_route (generated code) drops the entry, queries
 * again and retries only once. Implements objclient_route and
 * objclient_forget of gen_route.h. Standalone C, without seL4: tested in the
 * host (test/objclient/). Used by the monitor and the native processes.
 */

#pragma once

#include <stdint.h>

#include "os_tipos.h"

/* objects.query, provided by the caller (gen_objects_query in the tasks). */
typedef enum os_status (*objclient_query_fn)(uint32_t index, os_handle_t *h, uint32_t *owner, uint32_t *rights,
                                             uint32_t *attrs);

struct objclient_ent {
    int valida;
    uint32_t owner;
    os_handle_t h;
};

/*
 * Prepares the cache with n entries of caller storage (one per index,
 * max_handles). The threads of the process share it, with a spinlock; the
 * objects query is made outside the lock.
 */
void objclient_init(struct objclient_ent *e, uint32_t n, objclient_query_fn query);

/*
 * Owner and full handle of the index, from the cache or from objects.query.
 * Returns OS_OK, OS_INVALID_HANDLE (index outside the cache or unknown to
 * objects: INVALID_HANDLE, INVALID_ARGUMENT or NOT_FOUND from query) or the
 * query status that prevents routing (OS_INTERNAL).
 */
enum os_status objclient_route(uint32_t index, uint32_t *server, os_handle_t *h);

/* Drops the entry of the index (after close or on INVALID_HANDLE). */
void objclient_forget(uint32_t index);

/* objects queries made since objclient_init (for the tests). */
uint32_t objclient_queries(void);
