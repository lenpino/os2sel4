#!/usr/bin/env python3
"""Exhaustive model of the interruption protocol of H10d (evidence of D-348, not product code).

Actors: T (thread 1 with its monitor), O (os2, single loop, synchronous calls),
S (one neutral server with deferred reads). Every atomic step of every actor is
explored in every order, with no assumption on priorities or on the number of
cores. Scripts of T: S read in the server, W wait inside os2, X synchronous
DosExecPgm. Handler script: S read, A acknowledge.
"""
import sys
from collections import deque, namedtuple

St = namedtuple("St", "keys data childs kill "      # events of the world still to come
                "gen stack tw notif early "         # T: process, frames, what it waits for
                "ob owork pend held act owait "     # O: inbox, work in course, signals, wait
                "sin sp mark q got "                # S: inbox, pending read, mark, items, items given
                "ndel nkey")

SEEN = {}

def note(k):
    SEEN[k] = SEEN.get(k, 0) + 1

class Bad(Exception):
    pass

def explore(main, handler, exitp, keys, data, childs, kill, bug=""):
    s0 = St(keys, data, childs, kill, 0, ((main, 0, 0),), None, 0, 0,
            (), (), 0, 0, 0, None, (), None, 0, 0, 0, 0, 0)
    seen, todo, ends = {s0: None}, deque([s0]), 0

    def raise_work(s):
        # the order «notify, then raise» is part of the protocol
        w = ("raise", "notify") if bug == "raise_first" else ("notify", "raise")
        return s.owork + w

    def free(s):
        """a pending signal becomes deliverable?"""
        return s.pend and not s.act

    def release(s):
        if not free(s):
            return s
        s = s._replace(owork=raise_work(s))
        if s.owait == "W" or (s.owait == "X" and bug == "exec_interrupted"):   # a wait of os2 itself
            s = s._replace(owait=None, owork=s.owork + (("replyT", "INTR"),))
        return s

    def give(s, r):
        """a reply reaches T"""
        if "restart" in s.owork:
            return s                             # a stopped thread: seL4 drops the reply (D-200)
        if s.tw is None:
            raise Bad("reply with no call waiting (double reply)")
        kind = s.tw
        s = s._replace(tw=None)
        if kind in "SWX":
            if r == "INTR":
                if kind == "X":
                    raise Bad("a synchronous DosExecPgm was interrupted")
                s = s._replace(early=1)          # the signal must come before the next instruction
            if kind == "S" and r == "OK":
                s = s._replace(got=s.got + 1)
        elif kind == "take" and r == "DELIVER":
            s = s._replace(stack=s.stack + ((handler, 0, 1),), ndel=s.ndel + 1, early=0)
        return s

    def serve(s, i):
        m = s.sin[i]
        s = s._replace(sin=s.sin[:i] + s.sin[i + 1:])
        if m == "read":
            if s.q:
                return give(s._replace(q=s.q - 1), "OK")
            if s.mark and bug != "no_mark":
                note("request that arrived after the raise")
                return give(s, "INTR")
            if s.sp:
                raise Bad("two pending reads")
            return s._replace(sp=1)
        if m == "raise":
            s = s._replace(mark=1, owork=s.owork[1:])
            if s.sp:
                note("pending request interrupted")
                s = give(s if bug == "no_dequeue" else s._replace(sp=None), "INTR")
            return s
        if m == "clear":
            return s._replace(mark=0, owork=s.owork[1:])
        if m == "drain":
            keep = bug == "drain_keeps_mark"
            return s._replace(sp=None, mark=s.mark if keep else 0, owork=s.owork[1:])

    def succ(s):
        out = []
        # the world
        if s.keys:
            out.append(("key", s._replace(keys=s.keys - 1, nkey=s.nkey + 1, ob=s.ob + ("key",))))
        if s.data:
            n = s._replace(data=s.data - 1)
            n = give(n._replace(sp=None), "OK") if n.sp else n._replace(q=n.q + 1)
            out.append(("data", n))
        if s.childs:
            out.append(("child", s._replace(childs=s.childs - 1, ob=s.ob + ("child",))))
        if s.kill:
            out.append(("kill", s._replace(kill=0, ob=s.ob + ("kill",))))
        # T
        if s.tw is None and s.stack:
            if s.notif:
                out.append(("T notif", s._replace(notif=0, tw="take", ob=s.ob + ("take",))))
            else:
                if s.early:
                    raise Bad("a call was interrupted and the program goes on without its signal")
                prog, pc, h = s.stack[-1]
                if pc < len(prog):
                    op = prog[pc]
                    n = s._replace(stack=s.stack[:-1] + ((prog, pc + 1, h),))
                    if op == "S":
                        n = n._replace(tw="S", sin=n.sin + ("read",))
                    else:
                        n = n._replace(tw=op, ob=n.ob + (op,))
                    out.append(("T " + op, n))
                elif h:
                    out.append(("T return", s._replace(stack=s.stack[:-1], tw="done", ob=s.ob + ("done",))))
                else:
                    out.append(("T end", s._replace(stack=())))
        # S: any waiting request may be first
        for i in range(len(s.sin)):
            out.append(("S " + s.sin[i], serve(s, i)))
        # O
        if s.owork:
            w = s.owork[0]
            if w == "notify":
                out.append(("O notify", s._replace(notif=1, owork=s.owork[1:])))
            elif w in ("raise", "clear", "drain"):
                if w not in s.sin:
                    out.append(("O call " + w, s._replace(sin=s.sin + (w,))))
            elif w == "restart":
                out.append(("O restart", s._replace(stack=((exitp, 0, 0),), gen=1, owork=s.owork[1:])))
            else:
                out.append(("O reply", give(s._replace(owork=s.owork[1:]), w[1])))
        else:
            for i in range(len(s.ob)):
                m, n = s.ob[i], s._replace(ob=s.ob[:i] + s.ob[i + 1:])
                if m == "key":
                    if not s.gen:                # a process that ends receives no signal
                        dup = n.pend and not n.act
                        if n.pend:
                            note("key merged with one not delivered yet")
                        if n.act:
                            note("key held during a handler")
                        n = n._replace(pend=1)
                        if bug == "held_raises" and n.act:
                            n = n._replace(owork=raise_work(n))
                        elif not dup:
                            n = release(n)
                elif m == "take":
                    d = bool(free(n))
                    if d:
                        n = n._replace(pend=0, act=1)
                    w = () if bug == "no_clear" else ("clear",)
                    n = n._replace(owork=w + (("replyT", "DELIVER" if d else "NONE"),))
                elif m in ("done", "A"):
                    n = release(n._replace(act=0))
                    n = n._replace(owork=n.owork + (("replyT", "OK"),))
                elif m == "W":
                    if n.childs == 0 and "child" not in n.ob and n.held:
                        n = n._replace(held=n.held - 1, owork=(("replyT", "OK"),))
                    elif n.held:
                        n = n._replace(held=n.held - 1, owork=(("replyT", "OK"),))
                    elif free(n):
                        n = n._replace(owork=(("replyT", "INTR"),))
                    else:
                        n = n._replace(owait="W")
                elif m == "X":
                    if n.held:
                        n = n._replace(held=n.held - 1, owork=(("replyT", "OK"),))
                    else:
                        n = n._replace(owait="X")
                elif m == "child":
                    if n.owait:
                        n = release(n._replace(owait=None))
                        n = n._replace(owork=n.owork + (("replyT", "OK"),))
                    else:
                        n = n._replace(held=n.held + 1)
                elif m == "kill":
                    # stop T: its queued request is cancelled, its notification emptied
                    n = n._replace(stack=(), tw=None, notif=0, early=0, pend=0, act=0, owait=None,
                                   sin=tuple(x for x in n.sin if x != "read"),
                                   ob=tuple(x for x in n.ob if x in ("key", "child")),
                                   owork=("drain", "restart"))
                out.append(("O " + m, n))
        return out

    def path(s, last):
        r = [last]
        while seen[s]:
            s, a = seen[s]
            r.append(a)
        return " > ".join(reversed(r))

    while todo:
        s = todo.popleft()
        try:
            nx = succ(s)
            if s.ndel > s.nkey:
                raise Bad("more deliveries than keys")
            if not nx:
                ends += 1
                if s.pend and not s.act and s.stack:
                    raise Bad("a signal is pending, deliverable, and the thread is blocked")
                if s.mark and not s.pend:
                    raise Bad("a mark survives")
                if not s.gen and s.got + s.q != data:
                    raise Bad("an item was lost")
        except Bad as e:
            return len(seen), ends, "%s: %s" % (e, path(s, "?"))
        if not bug:
            if len(s.stack) > 2:
                note("states with a nested handler")
            if s.mark and s.q:
                note("states with data and a mark at once")
            if s.gen and s.mark:
                note("states with a mark after the restart (must be 0)")
        for a, n in nx:
            if n not in seen:
                seen[n] = (s, a)
                todo.append(n)
    return len(seen), ends, None

def main():
    cases = []
    for m in ("S", "SS", "W", "X", "XS", "SW", "WS"):
        for h in ("", "S", "A", "SA", "AS", "SAS"):
            for k in (1, 2, 3):
                for kill in (0, 1):
                    for d in (0, 1, 2):
                        cases.append((m, h, "S", k, d, 1 if set(m) & set("WX") else 0, kill))
    tot = ends = 0
    for c in cases:
        n, e, bad = explore(*c)
        tot, ends = tot + n, ends + e
        if bad:
            print("VIOLATION", c, bad)
            return 1
    print("protocol: %d scripts, %d states, %d final states, 0 violations" % (len(cases), tot, ends))
    for k in sorted(SEEN):
        print("    %8d  %s" % (SEEN[k], k))
    rc = 0
    for b in ("no_mark", "raise_first", "no_clear", "drain_keeps_mark", "no_dequeue", "held_raises", "exec_interrupted"):
        for c in cases:
            n, e, bad = explore(*c, bug=b)
            if bad:
                print("mutant %-17s detected, %s\n    %s" % (b, c, bad))
                break
        else:
            print("mutant %-17s NOT detected" % b)
            rc = 1
    return rc

if __name__ == "__main__":
    sys.exit(main())
