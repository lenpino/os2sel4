/*
 * Minimal personality of the h9a image (Spec H9, «H9a», R3). The image has
 * no monitor (VT-x is missing in A), so the personality of production
 * cannot run; this one only tells the root task that it is ready and stays
 * idle. The integrated test runs in files (test/h9a/h9a.c), before this
 * personality boots, and writes «H9A personalidad lista» last.
 */

#include "gen_task_client.h"
#include "kal42_boot.h"

int main(void)
{
    gen_task_ready();
    kal42_puts("H9A personalidad lista\n");
    kal42_halt();
}
