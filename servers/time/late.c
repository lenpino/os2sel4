/*
 * Diagnosis of late waits of the time server (I-8). See late.h.
 */

#include "late.h"

void late_init(struct late *l, uint64_t threshold_ns, uint64_t line_threshold_ns)
{
    l->threshold_ns = threshold_ns;
    l->line_threshold_ns = line_threshold_ns;
    l->last.at_ns = 0;
    l->last.count_ns = 0;
    l->last.overdue_ns = 0;
    l->last.count = 0;
    l->last.origin = LATE_ORIGIN_NONE;
    l->armed = 0;
    l->irq_since_load = 0;
    l->lines = 0;
    l->limit_written = 0;
    l->minor = 0;
    l->minor_max_ns = 0;
}

void late_armed(struct late *l, uint64_t now, uint32_t count, uint64_t count_ns, uint32_t origin)
{
    uint64_t overdue = 0, end;

    if (l->armed && !l->irq_since_load) {
        end = l->last.at_ns + l->last.count_ns;
        if (now > end)
            overdue = now - end;
        if (l->last.overdue_ns > overdue)
            overdue = l->last.overdue_ns;
    }
    l->last.at_ns = now;
    l->last.count_ns = count_ns;
    l->last.overdue_ns = overdue;
    l->last.count = count;
    l->last.origin = origin;
    l->armed = 1;
    l->irq_since_load = 0;
}

void late_disarmed(struct late *l)
{
    l->armed = 0;
}

void late_irq(struct late *l)
{
    l->irq_since_load = 1;
}

enum late_output late_answered(struct late *l, uint64_t deadline, uint64_t now, struct late_event *ev)
{
    uint64_t delay;

    if (now <= deadline || now - deadline <= l->threshold_ns)
        return LATE_SILENT;
    delay = now - deadline;
    if (delay <= l->line_threshold_ns) {
        l->minor++;
        if (delay > l->minor_max_ns)
            l->minor_max_ns = delay;
        return LATE_SILENT;
    }
    if (l->lines >= LATE_MAX_EVENT_LINES) {
        if (l->limit_written)
            return LATE_SILENT;
        l->limit_written = 1;
        return LATE_LIMIT;
    }
    ev->delay_ns = delay;
    ev->since_load_ns = now > l->last.at_ns ? now - l->last.at_ns : 0;
    ev->load = l->last;
    if (l->last.overdue_ns > l->threshold_ns)
        ev->cls = LATE_CLASS_LOST;
    else if (ev->since_load_ns > l->last.count_ns && ev->since_load_ns - l->last.count_ns > l->threshold_ns)
        ev->cls = LATE_CLASS_LATE_IRQ;
    else
        ev->cls = LATE_CLASS_ON_TIME;
    ev->age_ns = now;
    ev->minor = l->minor;
    ev->minor_max_ns = l->minor_max_ns;
    l->lines++;
    return LATE_LINE;
}

const char *late_class_name(enum late_class c)
{
    switch (c) {
    case LATE_CLASS_LOST:
        return "perdida";
    case LATE_CLASS_LATE_IRQ:
        return "irq_tardia";
    case LATE_CLASS_ON_TIME:
        return "a_tiempo";
    }
    return "?";
}

const char *late_origin_name(uint32_t origin)
{
    switch (origin) {
    case LATE_ORIGIN_NONE:
        return "ninguno";
    case LATE_ORIGIN_IRQ:
        return "irq";
    case LATE_ORIGIN_WAIT:
        return "wait";
    case LATE_ORIGIN_CANCEL:
        return "cancel";
    case LATE_ORIGIN_DROP:
        return "drop";
    case LATE_ORIGIN_ALARM:
        return "alarm";
    case LATE_ORIGIN_EXIT:
        return "exit";
    }
    return "?";
}
