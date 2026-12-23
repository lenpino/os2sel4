#!/usr/bin/env python3
"""Mutants of the host test of H10d (Spec H10, H10d, section 5).

Each mutant is a named text substitution applied to a temporary copy of one
real core; the product code has no switch for it.

The three mutants of the server side of the model (section 3, «Evidence»),
on each server (stage d1):

  no_mark           a request that would wait does not look at the mark
  no_dequeue        raise answers the waiting call but leaves it in the queue
  drain_keeps_mark  the end of the thread (xfer.drain, time.drop) keeps the mark

The mutants of the os2 side, now on the signal core (stage d2): the four of
the model that d1 applied to its driver, and four from the precisions of 23
December 2026 (two types; a process that is ending):

  core-raise_first          raise before notify
  core-no_clear             signal_take does not clear
  core-held_raises          a key for a held type raises
  core-exec_interrupted     a synchronous DosExecPgm is interrupted
  core-take_no_rearm        signal_take does not notify and raise again for
                            another eligible signal
  core-return_releases_both the return of a handler releases both types
  core-ending_candidate     a process that is ending is still a candidate
  core-regain_is_new_set    a holder that gets its place back counts as a new
                            SIG_SETFOCUS
  core-birth_no_cancel      the birth of the mark does not cancel the wait of
                            thread 1 inside os2 (no CANCEL_WAIT)
  core-wait_no_cancel       a wait inside os2 that starts with an eligible
                            signal is not cancelled at once

core-regain_is_new_set is equivalent by construction, and the walk runs it
expecting no violation: the order of the focus only compares candidates, a
holder that is ending never becomes a candidate again, and a new
SIG_SETFOCUS always takes a greater order. Moving the winner after the
holders that are ending therefore never changes a target. The run names it as
equivalent; if the walk ever detects it, the run fails, because then the
argument above is wrong.

Usage: mutar.py LIST                 prints the names
       mutar.py EQUIVALENT NAME      exit status 0 if NAME is equivalent
       mutar.py APPLY NAME ROOT DIR  copies the cores of ROOT into DIR with the
                                     substitution of NAME (each must apply
                                     exactly the number of times declared)
"""

import shutil
import sys
from pathlib import Path

CORES = {
    "reads.c": "lib/consola/reads.c",
    "pipes.c": "lib/pipes/pipes.c",
    "plazos.c": "servers/time/plazos.c",
    "os2signal.c": "lib/os2signal/os2signal.c",
}

# name: (file, old text, new text, occurrences)
MUTANTS = {
    "no_mark-console": ("reads.c", ") == MARKS_INTERRUPTED)", ") == MARKS_INTERRUPTED && 0)", 2),
    "no_mark-pipes": ("pipes.c", ") == MARKS_INTERRUPTED)", ") == MARKS_INTERRUPTED && 0)", 2),
    "no_mark-time": ("plazos.c", "    return marks_decide(k, pid, tid, 0);",
                     "    (void)k;\n    (void)pid;\n    (void)tid;\n    return MARKS_WAIT;", 1),
    "no_dequeue-console": ("reads.c", "        if (!out)\n            *op_at(r, kept++) = op;",
                           "        if (!out || interrupted)\n            *op_at(r, kept++) = op;", 1),
    "no_dequeue-pipes": ("pipes.c", "            p->fn.descartar(p->fn.ctx, op->ficha);\n        cerrar_op(p, k);",
                         "            p->fn.descartar(p->fn.ctx, op->ficha);\n        if (!interrumpir)\n"
                         "            cerrar_op(p, k);", 1),
    "no_dequeue-time": ("plazos.c", "    marks_set(k, pid, tid);\n    return plazos_quitar_hilo(q, kind_servidor, pid, tid, p);",
                        "    marks_set(k, pid, tid);\n    for (uint32_t i = 0; i < q->n; i++)\n"
                        "        if (q->e[i].kind != kind_servidor && q->e[i].pid == pid && q->e[i].tid == tid) {\n"
                        "            *p = q->e[i];\n            return 1;\n        }\n    return 0;", 1),
    "drain_keeps_mark-console": ("reads.c", "    marks_clear(r->marks, pid, tid);\n    cancel(r, pid, tid, 0, 0);",
                                 "    cancel(r, pid, tid, 0, 0);", 1),
    "drain_keeps_mark-pipes": ("pipes.c", "    marks_clear(p->marks, pid, tid);\n    descartar_ops(p, pid, tid, 0, 0);",
                               "    descartar_ops(p, pid, tid, 0, 0);", 1),
    "drain_keeps_mark-time": ("plazos.c", "    marks_clear(k, pid, tid);\n    /* Out of the queue first",
                              "    (void)k;\n    /* Out of the queue first", 1),
    "core-raise_first": ("os2signal.c",
                         "    put(o, OS2SIGNAL_NOTIFY, slot, 0, 0);\n    put(o, OS2SIGNAL_RAISE, slot, 0, 0);\n    if (",
                         "    put(o, OS2SIGNAL_RAISE, slot, 0, 0);\n    put(o, OS2SIGNAL_NOTIFY, slot, 0, 0);\n    if (", 1),
    "core-no_clear": ("os2signal.c", "    put(&o, OS2SIGNAL_CLEAR, slot, 0, 0);\n", "", 1),
    "core-held_raises": ("os2signal.c", "    if (!before && eligible_any(p))\n        birth(o, p, slot);",
                         "    if ((!before && eligible_any(p)) || p->held[t])\n        birth(o, p, slot);", 1),
    "core-exec_interrupted": ("os2signal.c", "    return wait == OS2SIGNAL_WAIT_INTERRUPTIBLE;",
                              "    return wait != OS2SIGNAL_WAIT_NONE;", 1),
    "core-take_no_rearm": ("os2signal.c",
                           "    if (eligible_any(p)) {\n        put(&o, OS2SIGNAL_NOTIFY, slot, 0, 0);\n"
                           "        put(&o, OS2SIGNAL_RAISE, slot, 0, 0);\n    }\n", "", 1),
    "core-return_releases_both": ("os2signal.c", "        p->held[sig] = 0;\n",
                                  "        p->held[sig] = 0;\n    if (ret)\n        p->held[0] = p->held[1] = 0;\n", 1),
    "core-ending_candidate": ("os2signal.c", "    return p->live && !p->ending;", "    return p->live;", 1),
    "core-regain_is_new_set": ("os2signal.c",
                               "    if (best != 0) {\n        signal_one(",
                               "    for (i = 0; best != 0 && i < s->nslots; i++)\n"
                               "        if (s->p[i].live && s->p[i].focus_count > 0 && s->p[i].focus_order > best->focus_order)\n"
                               "            best->focus_order = ++s->order;   /* it got its place back */\n"
                               "    if (best != 0) {\n        signal_one(", 1),
    "core-birth_no_cancel": ("os2signal.c", "        put(o, OS2SIGNAL_CANCEL_WAIT, slot, 0, 0);\n",
                             "        (void)0;   /* no CANCEL_WAIT */\n", 1),
    "core-wait_no_cancel": ("os2signal.c", "    if (interruptible(kind) && eligible_any(p))\n",
                            "    if (0 && interruptible(kind) && eligible_any(p))\n", 1),
}

# Mutants that no observation can detect (see above).
EQUIVALENT = {"core-regain_is_new_set"}


def apply(name, root, out):
    file, old, new, count = MUTANTS[name]
    out.mkdir(parents=True, exist_ok=True)
    for base, rel in CORES.items():
        shutil.copyfile(root / rel, out / base)
    path = out / file
    text = path.read_text()
    found = text.count(old)
    if found != count:
        sys.exit(f"mutar.py: {name}: el texto aparece {found} veces en {CORES[file]}, se esperaban {count}")
    path.write_text(text.replace(old, new))


def main():
    if len(sys.argv) == 3 and sys.argv[1] == "EQUIVALENT":
        return 0 if sys.argv[2] in EQUIVALENT else 1
    if len(sys.argv) == 2 and sys.argv[1] == "LIST":
        print(" ".join(MUTANTS))
        return 0
    if len(sys.argv) == 5 and sys.argv[1] == "APPLY" and sys.argv[2] in MUTANTS:
        apply(sys.argv[2], Path(sys.argv[3]), Path(sys.argv[4]))
        return 0
    sys.exit(__doc__)


if __name__ == "__main__":
    sys.exit(main())
