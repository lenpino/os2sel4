/*
 * The counter of the baseline (Spec SB, 3.3; images lbm and lbo): a boot
 * task of priority 50 that only reads the counter of the processor. It runs
 * when nobody else wants the processor, in every boot and with every probe,
 * so that the rule of the stop of I-8 can be applied to all of them.
 *   LB C <end> <readings>  a bucket of at least 100 ms: when it ended and how
 *                          many readings it made
 *   LB G <start> <length>  two consecutive readings more than 155 ms apart (the
 *                          threshold that time uses for a late wait)
 * Values in hexadecimal. Every tenth bucket it asks files for the mark that ends
 * it; it writes its lines and renames the mark.
 */

#include "gen_proc_client.h"
#include "lb.h"

#define BUCKETS 16384u
#define GAPS 4096u
#define GAP_MS 155u
#define BUCKET_MS 100u
#define ASK 10u

static struct {
    uint64_t end, readings;
} buckets[BUCKETS];
static struct {
    uint64_t start, length;
} gaps[GAPS];

int main(void)
{
    uint64_t hz = lb_hz(), gap = hz / 1000u * GAP_MS, bucket = hz / 1000u * BUCKET_MS;
    uint64_t begin = clock_arch_counter(), first = begin, last = begin, t, n = 0;
    uint32_t n_buckets = 0, n_gaps = 0, lost_buckets = 0, lost_gaps = 0, i;

    for (;;) {
        t = clock_arch_counter();
        n++;
        if (t - last > gap) {
            if (n_gaps < GAPS) {
                gaps[n_gaps].start = last;
                gaps[n_gaps++].length = t - last;
            } else {
                lost_gaps++;
            }
        }
        last = t;
        if (t - begin < bucket)
            continue;
        if (n_buckets < BUCKETS) {
            buckets[n_buckets].end = t;
            buckets[n_buckets++].readings = n;
        } else {
            lost_buckets++;
        }
        begin = t;
        n = 0;
        if (n_buckets % ASK == 0 && lb_exists(LB_STOP_COUNTER, sizeof LB_STOP_COUNTER - 1))
            break;
    }
    kal42_puts("LB C inicio");
    lb_dec("base", first);
    lb_dec("hz", hz);
    kal42_puts("\n");
    for (i = 0; i < n_buckets; i++) {
        uint64_t v[2] = { buckets[i].end, buckets[i].readings };

        lb_line("LB C", v, 2);
    }
    for (i = 0; i < n_gaps; i++) {
        uint64_t v[2] = { gaps[i].start, gaps[i].length };

        lb_line("LB G", v, 2);
    }
    kal42_puts("LB C fin");
    lb_dec("n", n_buckets);
    lb_dec("perdidos", lost_buckets);
    lb_dec("huecos", n_gaps);
    lb_dec("huecos_perdidos", lost_gaps);
    kal42_puts("\n");
    if (gen_files_rename(GEN_SERVER_FILES, LB_STOP_COUNTER, sizeof LB_STOP_COUNTER - 1, LB_COUNTER_DONE,
                         sizeof LB_COUNTER_DONE - 1) != OS_OK)
        kal42_puts("LB FALLA contador rename\n");
    gen_proc_exit(0);
    kal42_halt();
}
