/*
 * Personality of the native image i8 (bounded diagnosis of I-8, step 2):
 * every image has one, and this one serves nothing. It tells task that it
 * is ready and waits in srv_loop.
 */

#include "gen_task_client.h"
#include "srvloop.h"

int main(void)
{
    gen_task_ready();
    srv_loop((const struct srv_service *)0, 0);
}
