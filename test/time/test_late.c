/*
 * Host tests of the diagnosis of late waits of the time server (I-8;
 * servers/time/late.h): the threshold, the three classes, the overdue time
 * carried across loads, the reset after an interrupt, the disarm, and the
 * limit of lines per boot. The tests of the classes run with the line
 * threshold equal to the class threshold, as before the review of
 * 25 December 2026; the tests after names() run with the two thresholds of
 * time.c (62 and 155 ms): the line threshold, the class on both sides of it,
 * the minor waits and their maximum, the age, and the limit of lines.
 */

#include "late.h"
#include "prueba.h"

int prueba_fallas;
int prueba_checks;

#define MS 1000000ull
#define UMBRAL (62u * MS)
#define LINEA (155u * MS)   /* LATE_LINE_THRESHOLD_NS of time.c */

static struct late l;
static struct late_event ev;

/* A wait answered at most the threshold after its deadline writes nothing. */
static void threshold(void)
{
    late_init(&l, UMBRAL, UMBRAL);
    late_armed(&l, 0, 59659, 50 * MS, LATE_ORIGIN_WAIT);
    late_irq(&l);
    CHECK_EQ(late_answered(&l, 50 * MS, 50 * MS, &ev), LATE_SILENT);
    CHECK_EQ(late_answered(&l, 50 * MS, 50 * MS + UMBRAL, &ev), LATE_SILENT);
    /* An answer before the deadline cannot happen; it is not late either. */
    CHECK_EQ(late_answered(&l, 50 * MS, 10 * MS, &ev), LATE_SILENT);
    CHECK_EQ(l.lines, 0);
    CHECK_EQ(late_answered(&l, 50 * MS, 50 * MS + UMBRAL + 1, &ev), LATE_LINE);
    CHECK_EQ(ev.delay_ns, UMBRAL + 1);
    CHECK_EQ(l.lines, 1);
}

/*
 * Hypothesis 1 of I-8: the interrupt of a load is never delivered. A request
 * arms the timer 400 ms after the end of that count; the interrupt of the new
 * load comes on time and answers the wait.
 */
static void lost(void)
{
    late_init(&l, UMBRAL, UMBRAL);
    late_armed(&l, 0, 59659, 50 * MS, LATE_ORIGIN_WAIT);       /* deadline 50 ms */
    /* No interrupt. A wait_for of another thread at 450 ms. */
    late_armed(&l, 450 * MS, 1, 838, LATE_ORIGIN_WAIT);
    CHECK_EQ(l.last.overdue_ns, 400 * MS);
    late_irq(&l);
    CHECK_EQ(late_answered(&l, 50 * MS, 450 * MS + 1000, &ev), LATE_LINE);
    CHECK_EQ(ev.cls, LATE_CLASS_LOST);
    CHECK_EQ(ev.delay_ns, 400 * MS + 1000);
    CHECK_EQ(ev.load.origin, LATE_ORIGIN_WAIT);
    CHECK_EQ(ev.load.count, 1);
    CHECK_EQ(ev.load.count_ns, 838);
    CHECK_EQ(ev.since_load_ns, 1000);
    CHECK_EQ(ev.load.overdue_ns, 400 * MS);
}

/* Two requests before the interrupt: the overdue time of the first is kept. */
static void lost_carried(void)
{
    late_init(&l, UMBRAL, UMBRAL);
    late_armed(&l, 0, 59659, 50 * MS, LATE_ORIGIN_IRQ);
    late_armed(&l, 450 * MS, 1, 838, LATE_ORIGIN_CANCEL);
    late_armed(&l, 450 * MS + 500, 1, 838, LATE_ORIGIN_ALARM);
    CHECK_EQ(l.last.overdue_ns, 400 * MS);
    late_irq(&l);
    CHECK_EQ(late_answered(&l, 50 * MS, 451 * MS, &ev), LATE_LINE);
    CHECK_EQ(ev.cls, LATE_CLASS_LOST);
    CHECK_EQ(ev.load.origin, LATE_ORIGIN_ALARM);
}

/*
 * The normal race: a request arms the timer just after the end of a count
 * whose interrupt is pending. Its overdue time is below the threshold, so it
 * is not a lost interrupt.
 */
static void pending_race(void)
{
    late_init(&l, UMBRAL, UMBRAL);
    late_armed(&l, 0, 59659, 50 * MS, LATE_ORIGIN_WAIT);
    late_armed(&l, 50 * MS + 20000, 59659, 50 * MS, LATE_ORIGIN_WAIT);
    CHECK_EQ(l.last.overdue_ns, 20000);
    late_irq(&l);
    CHECK_EQ(late_answered(&l, 100 * MS, 100 * MS + 20000, &ev), LATE_SILENT);
}

/* After an interrupt the chain starts again: no overdue time is carried. */
static void reset_after_irq(void)
{
    late_init(&l, UMBRAL, UMBRAL);
    late_armed(&l, 0, 59659, 50 * MS, LATE_ORIGIN_WAIT);
    late_armed(&l, 450 * MS, 1, 838, LATE_ORIGIN_WAIT);
    late_irq(&l);
    late_armed(&l, 451 * MS, 59659, 50 * MS, LATE_ORIGIN_IRQ);
    CHECK_EQ(l.last.overdue_ns, 0);
    /* A request long after the end of a load that did get its interrupt. */
    late_irq(&l);
    late_armed(&l, 900 * MS, 1, 838, LATE_ORIGIN_WAIT);
    CHECK_EQ(l.last.overdue_ns, 0);
}

/* A disarmed timer has no count that can expire. */
static void disarmed(void)
{
    late_init(&l, UMBRAL, UMBRAL);
    late_armed(&l, 0, 59659, 50 * MS, LATE_ORIGIN_WAIT);
    late_disarmed(&l);
    late_armed(&l, 900 * MS, 1, 838, LATE_ORIGIN_WAIT);
    CHECK_EQ(l.last.overdue_ns, 0);
}

/*
 * Hypothesis 2 of I-8: the VM stops for 400 ms. The interrupt of the load
 * arrives 400 ms after the end of its count, with no request in between.
 */
static void delayed_irq(void)
{
    late_init(&l, UMBRAL, UMBRAL);
    late_armed(&l, 0, 59659, 50 * MS, LATE_ORIGIN_IRQ);
    late_irq(&l);
    CHECK_EQ(late_answered(&l, 50 * MS, 450 * MS, &ev), LATE_LINE);
    CHECK_EQ(ev.cls, LATE_CLASS_LATE_IRQ);
    CHECK_EQ(ev.since_load_ns, 450 * MS);
    CHECK_EQ(ev.load.overdue_ns, 0);
    CHECK_EQ(ev.load.origin, LATE_ORIGIN_IRQ);
    /* The interrupt at the threshold after the end of the count is not late. */
    late_init(&l, UMBRAL, UMBRAL);
    late_armed(&l, 0, 1, 838, LATE_ORIGIN_WAIT);
    late_irq(&l);
    CHECK_EQ(late_answered(&l, 0, 838 + UMBRAL, &ev), LATE_LINE);
    CHECK_EQ(ev.cls, LATE_CLASS_ON_TIME);
    late_init(&l, UMBRAL, UMBRAL);
    late_armed(&l, 0, 1, 838, LATE_ORIGIN_WAIT);
    late_irq(&l);
    CHECK_EQ(late_answered(&l, 0, 838 + UMBRAL + 1, &ev), LATE_LINE);
    CHECK_EQ(ev.cls, LATE_CLASS_LATE_IRQ);
}

/*
 * The interrupt of the load comes on time, but the load ended after the
 * deadline: the delay is in what was armed, not in the interrupt.
 */
static void on_time(void)
{
    late_init(&l, UMBRAL, UMBRAL);
    late_armed(&l, 400 * MS, 59659, 50 * MS, LATE_ORIGIN_IRQ);
    late_irq(&l);
    CHECK_EQ(late_answered(&l, 50 * MS, 450 * MS, &ev), LATE_LINE);
    CHECK_EQ(ev.cls, LATE_CLASS_ON_TIME);
    CHECK_EQ(ev.since_load_ns, 50 * MS);
}

/* At most LATE_MAX_EVENT_LINES event lines, then one limit line, then nothing. */
static void line_limit(void)
{
    uint32_t i;

    late_init(&l, UMBRAL, UMBRAL);
    late_armed(&l, 0, 1, 838, LATE_ORIGIN_WAIT);
    late_irq(&l);
    for (i = 0; i < LATE_MAX_EVENT_LINES; i++)
        CHECK_EQ(late_answered(&l, 0, 100 * MS, &ev), LATE_LINE);
    CHECK_EQ(late_answered(&l, 0, 100 * MS, &ev), LATE_LIMIT);
    for (i = 0; i < 100; i++)
        CHECK_EQ(late_answered(&l, 0, 100 * MS, &ev), LATE_SILENT);
    /* Waits on time never count. */
    late_init(&l, UMBRAL, UMBRAL);
    for (i = 0; i < 1000; i++)
        CHECK_EQ(late_answered(&l, 0, UMBRAL, &ev), LATE_SILENT);
    CHECK_EQ(late_answered(&l, 0, 100 * MS, &ev), LATE_LINE);
}

static void names(void)
{
    CHECK(late_class_name(LATE_CLASS_LOST)[0] == 'p');
    CHECK(late_class_name(LATE_CLASS_LATE_IRQ)[0] == 'i');
    CHECK(late_class_name(LATE_CLASS_ON_TIME)[0] == 'a');
    CHECK(late_origin_name(LATE_ORIGIN_IRQ)[0] == 'i');
    CHECK(late_origin_name(LATE_ORIGIN_EXIT)[0] == 'e');
    CHECK(late_origin_name(99)[0] == '?');
}

/* The two thresholds: 62 ms and one unit more, 155 ms and one unit more. */
static void line_threshold(void)
{
    late_init(&l, UMBRAL, LINEA);
    late_armed(&l, 0, 1, 838, LATE_ORIGIN_WAIT);
    late_irq(&l);
    CHECK_EQ(late_answered(&l, 0, UMBRAL, &ev), LATE_SILENT);
    CHECK_EQ(l.minor, 0);
    CHECK_EQ(late_answered(&l, 0, UMBRAL + 1, &ev), LATE_SILENT);
    CHECK_EQ(l.minor, 1);
    CHECK_EQ(l.minor_max_ns, UMBRAL + 1);
    CHECK_EQ(late_answered(&l, 0, LINEA, &ev), LATE_SILENT);
    CHECK_EQ(l.minor, 2);
    CHECK_EQ(l.minor_max_ns, LINEA);
    CHECK_EQ(l.lines, 0);
    CHECK_EQ(late_answered(&l, 0, LINEA + 1, &ev), LATE_LINE);
    CHECK_EQ(ev.delay_ns, LINEA + 1);
    CHECK_EQ(ev.minor, 2);
    CHECK_EQ(ev.minor_max_ns, LINEA);
    CHECK_EQ(l.minor, 2);
    CHECK_EQ(l.lines, 1);
}

/*
 * The class does not depend on the line threshold: with a delay above 155 ms
 * it is the class that the 62 ms of before give, for parts of the delay on
 * both sides of 155 ms.
 */
static void class_both_sides(void)
{
    static const uint64_t partes[] = { 100 * MS, LINEA, LINEA + 1, 400 * MS };
    uint32_t i;

    for (i = 0; i < sizeof partes / sizeof partes[0]; i++) {
        /* A late interrupt: the load, made 200 ms after the deadline, ended
         * partes[i] before the answer. */
        late_init(&l, UMBRAL, LINEA);
        late_armed(&l, 200 * MS, 1, 838, LATE_ORIGIN_IRQ);
        late_irq(&l);
        CHECK_EQ(late_answered(&l, 0, 200 * MS + 838 + partes[i], &ev), LATE_LINE);
        CHECK_EQ(ev.cls, LATE_CLASS_LATE_IRQ);
        /* A lost interrupt: the earlier load expired partes[i] before the
         * request that armed again. */
        late_init(&l, UMBRAL, LINEA);
        late_armed(&l, 0, 1, 838, LATE_ORIGIN_WAIT);
        late_armed(&l, 838 + partes[i], 1, 838, LATE_ORIGIN_WAIT);
        late_irq(&l);
        CHECK_EQ(late_answered(&l, 0, 838 + partes[i] + 200 * MS, &ev), LATE_LINE);
        CHECK_EQ(ev.cls, LATE_CLASS_LOST);
        /* On time: the load ended after the deadline, its interrupt on time. */
        late_init(&l, UMBRAL, LINEA);
        late_armed(&l, partes[i] + 200 * MS, 1, 838, LATE_ORIGIN_IRQ);
        late_irq(&l);
        CHECK_EQ(late_answered(&l, 0, partes[i] + 200 * MS + 1000, &ev), LATE_LINE);
        CHECK_EQ(ev.cls, LATE_CLASS_ON_TIME);
    }
    /* Between 62 and 155 ms of delay nothing is written, whatever the class. */
    late_init(&l, UMBRAL, LINEA);
    late_armed(&l, 0, 1, 838, LATE_ORIGIN_IRQ);
    late_irq(&l);
    CHECK_EQ(late_answered(&l, 0, 838 + 100 * MS, &ev), LATE_SILENT);
}

/* The minor waits, their maximum and the age, carried by each event line. */
static void minor_waits(void)
{
    late_init(&l, UMBRAL, LINEA);
    late_armed(&l, 0, 1, 838, LATE_ORIGIN_WAIT);
    late_irq(&l);
    CHECK_EQ(late_answered(&l, 1000 * MS, 1080 * MS, &ev), LATE_SILENT);   /* 80 ms */
    CHECK_EQ(late_answered(&l, 2000 * MS, 2150 * MS, &ev), LATE_SILENT);   /* 150 ms */
    CHECK_EQ(late_answered(&l, 3000 * MS, 3070 * MS, &ev), LATE_SILENT);   /* 70 ms */
    CHECK_EQ(l.minor, 3);
    CHECK_EQ(l.minor_max_ns, 150 * MS);
    CHECK_EQ(late_answered(&l, 4000 * MS, 4500 * MS, &ev), LATE_LINE);
    CHECK_EQ(ev.age_ns, 4500 * MS);
    CHECK_EQ(ev.minor, 3);
    CHECK_EQ(ev.minor_max_ns, 150 * MS);
    /* A later minor wait shows in the next line. */
    CHECK_EQ(late_answered(&l, 5000 * MS, 5100 * MS, &ev), LATE_SILENT);
    CHECK_EQ(late_answered(&l, 6000 * MS, 6300 * MS, &ev), LATE_LINE);
    CHECK_EQ(ev.age_ns, 6300 * MS);
    CHECK_EQ(ev.minor, 4);
    CHECK_EQ(ev.minor_max_ns, 150 * MS);
    /* No minor wait: 0 and 0. */
    late_init(&l, UMBRAL, LINEA);
    CHECK_EQ(late_answered(&l, 0, 200 * MS, &ev), LATE_LINE);
    CHECK_EQ(ev.minor, 0);
    CHECK_EQ(ev.minor_max_ns, 0);
}

/* The limit of four lines does not count the minor waits, which go on being
 * counted after it. */
static void limit_without_minor(void)
{
    uint32_t i;

    late_init(&l, UMBRAL, LINEA);
    late_armed(&l, 0, 1, 838, LATE_ORIGIN_WAIT);
    late_irq(&l);
    for (i = 0; i < 1000; i++)
        CHECK_EQ(late_answered(&l, 0, 100 * MS, &ev), LATE_SILENT);
    CHECK_EQ(l.lines, 0);
    for (i = 0; i < LATE_MAX_EVENT_LINES; i++)
        CHECK_EQ(late_answered(&l, 0, 200 * MS, &ev), LATE_LINE);
    CHECK_EQ(ev.minor, 1000);
    CHECK_EQ(late_answered(&l, 0, 100 * MS, &ev), LATE_SILENT);
    CHECK_EQ(late_answered(&l, 0, 200 * MS, &ev), LATE_LIMIT);
    CHECK_EQ(late_answered(&l, 0, 200 * MS, &ev), LATE_SILENT);
    CHECK_EQ(late_answered(&l, 0, 120 * MS, &ev), LATE_SILENT);
    CHECK_EQ(l.minor, 1002);
    CHECK_EQ(l.minor_max_ns, 120 * MS);
}

int main(void)
{
    PRUEBA(threshold);
    PRUEBA(lost);
    PRUEBA(lost_carried);
    PRUEBA(pending_race);
    PRUEBA(reset_after_irq);
    PRUEBA(disarmed);
    PRUEBA(delayed_irq);
    PRUEBA(on_time);
    PRUEBA(line_limit);
    PRUEBA(names);
    PRUEBA(line_threshold);
    PRUEBA(class_both_sides);
    PRUEBA(minor_waits);
    PRUEBA(limit_without_minor);
    return PRUEBA_FIN();
}
