#!/usr/bin/env python3
"""Server-side mutants of the host test of H10d, d1 (Spec H10, H10d, section 5).

Each mutant is a named text substitution applied to a temporary copy of one
real core; the product code has no switch for it. The three mutants of the
server side of the model (section 3, «Evidence»), on each server:

  no_mark           a request that would wait does not look at the mark
  no_dequeue        raise answers the waiting call but leaves it in the queue
  drain_keeps_mark  the end of the thread (xfer.drain, time.drop) keeps the mark

Usage: mutar.py LIST                 prints the names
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
}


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
    if len(sys.argv) == 2 and sys.argv[1] == "LIST":
        print(" ".join(MUTANTS))
        return 0
    if len(sys.argv) == 5 and sys.argv[1] == "APPLY" and sys.argv[2] in MUTANTS:
        apply(sys.argv[2], Path(sys.argv[3]), Path(sys.argv[4]))
        return 0
    sys.exit(__doc__)


if __name__ == "__main__":
    sys.exit(main())
