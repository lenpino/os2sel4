/*
 * Diagnosis of late waits of the time server (incident I-8 of
 * docs/incidencias.md, maintenance after D-342). Neutral C without seL4,
 * tested on the host (test/time/test_late.c).
 *
 * It only records: it changes neither when a wait is answered nor how the
 * timer is armed. time.c tells it every load of the timer (late_armed), every
 * disarm, every interrupt it processes (late_irq) and every wait it answers
 * (late_answered). In memory it keeps the last load: when, its count, who
 * armed it, and for how long an earlier load had expired without an
 * interrupt when a request armed the timer again.
 *
 * Two thresholds, apart (I-8, review of 25 December 2026):
 *   threshold_ns       decides the class of an event, as before;
 *   line_threshold_ns  decides only whether a line is written: a wait answered
 *                      more than line_threshold_ns after its deadline produces
 *                      output, at most LATE_MAX_EVENT_LINES event lines plus
 *                      one limit line per boot. A wait late by more than
 *                      threshold_ns but not more than line_threshold_ns writes
 *                      nothing; it is counted in minor and minor_max_ns, which
 *                      every later event line shows. In a boot without an event
 *                      line these two values are not seen.
 *
 * Classes (README.md of servers/time, «Late waits»), by threshold_ns:
 *   LATE_CLASS_LOST     an earlier load expired more than threshold_ns before
 *                       a request armed the timer again, with no interrupt in
 *                       between: the interrupt of that load was not delivered;
 *   LATE_CLASS_LATE_IRQ the last load's interrupt was handled over threshold_ns
 *                       after its count ended: VM stopped, interrupt delayed,
 *                       or the time server did not get the processor;
 *   LATE_CLASS_ON_TIME  the interrupt of the last load arrived on time: the
 *                       load itself ended after the deadline.
 */

#pragma once

#include <stdint.h>

/* Who armed the timer: the chain of interrupts or a request. */
enum late_origin {
    LATE_ORIGIN_NONE = 0,   /* nothing armed since the boot probe */
    LATE_ORIGIN_IRQ,        /* despertar, after an interrupt */
    LATE_ORIGIN_WAIT,       /* wait_until or wait_for */
    LATE_ORIGIN_CANCEL,
    LATE_ORIGIN_DROP,
    LATE_ORIGIN_ALARM,
    LATE_ORIGIN_EXIT,       /* proclife.exit */
};

enum late_class {
    LATE_CLASS_LOST = 0,
    LATE_CLASS_LATE_IRQ,
    LATE_CLASS_ON_TIME,
};

/* What late_answered asks time.c to write. */
enum late_output {
    LATE_SILENT = 0,   /* on time, or the limit was already written */
    LATE_LINE,         /* one event line from *ev */
    LATE_LIMIT,        /* the limit line, once per boot */
};

#define LATE_MAX_EVENT_LINES 4u

/* A load of the timer. */
struct late_load {
    uint64_t at_ns;        /* instant of the load */
    uint64_t count_ns;     /* the count loaded, in ns */
    uint64_t overdue_ns;   /* see late_armed */
    uint32_t count;        /* the count loaded, in ticks of the timer */
    uint32_t origin;       /* enum late_origin */
};

struct late {
    uint64_t threshold_ns;        /* decides the class */
    uint64_t line_threshold_ns;   /* decides whether a line is written */
    struct late_load last;
    int armed;             /* the last load has not been disarmed */
    int irq_since_load;    /* an interrupt was processed after the last load */
    uint32_t lines;        /* event lines written in this boot */
    int limit_written;
    uint32_t minor;        /* waits late by (threshold_ns, line_threshold_ns] */
    uint64_t minor_max_ns; /* the largest delay of those */
};

/* One late answer: its delay, the time from the last load and the class. */
struct late_event {
    uint64_t delay_ns;       /* answer − deadline */
    uint64_t since_load_ns;  /* answer − last.at_ns */
    struct late_load load;   /* the last load */
    enum late_class cls;
    uint64_t age_ns;         /* now: the clock of time, from its calibration */
    uint32_t minor;          /* struct late minor, at this answer */
    uint64_t minor_max_ns;   /* struct late minor_max_ns, at this answer */
};

/* line_threshold_ns must not be below threshold_ns. */
void late_init(struct late *l, uint64_t threshold_ns, uint64_t line_threshold_ns);

/*
 * The timer was loaded at now with count ticks (count_ns), by origin. If the
 * previous load is still armed, received no interrupt and its count ended
 * before now, the new load keeps in overdue_ns the larger of the time since
 * that end and the overdue_ns of the previous load; after an interrupt it
 * starts again at 0.
 */
void late_armed(struct late *l, uint64_t now, uint32_t count, uint64_t count_ns, uint32_t origin);

/* The timer was disarmed. */
void late_disarmed(struct late *l);

/* An interrupt of the timer was processed (before its waits are answered). */
void late_irq(struct late *l);

/*
 * A deferred wait with deadline was answered at now. If now − deadline is at
 * most threshold_ns: LATE_SILENT, *ev untouched. If it is above threshold_ns
 * but at most line_threshold_ns: LATE_SILENT, *ev untouched, and the wait is
 * counted in minor and minor_max_ns. Otherwise *ev is filled and the result
 * is LATE_LINE for the first LATE_MAX_EVENT_LINES events, then LATE_LIMIT
 * once, then LATE_SILENT; the minor waits never count for that limit.
 */
enum late_output late_answered(struct late *l, uint64_t deadline, uint64_t now, struct late_event *ev);

/* Names written on COM2. */
const char *late_class_name(enum late_class c);
const char *late_origin_name(uint32_t origin);
