# h10dn: the break key and `interrupt` by the generated code

Spec H10, H10d, d2, part 1c; D-348 (4). A and B.

The image runs, by the generated clients and the real servers, the calls of
H10d that d1 only ran in the host:

- `text.break_subscribe` (on and off);
- `text.break_take`, after the notification of the key (`KAL42_NOTIFY_BREAK`);
- `interrupt.raise` and `interrupt.clear` of console, pipes and time.

There is no guest and no signal. The test personality `h10dnper` drives the
neutral protocol on thread 1 of the native client `h10dnc`, one fixed step
per break key. The client waits in each server and writes what it gets.

| File | Content |
| --- | --- |
| `h10dnper.c` | The personality: it creates the client, subscribes, and attends the key and the final fault with `srv_loop` |
| `h10dnc.c` | The native client: thread 1 waits in console, pipes and time; thread 2 writes one byte to the pipe in step 5 |
| `h10dn.h` | Constants shared by both |
| `servers.toml` | The servers of h10cn, with `h10dnper` as the personality |
| `CMakeLists.txt` | The image |

## Steps

Each case writes its marker `H10DN <case> wait=1` on COM2 before its call.
The test sends the keys of the case after the marker. One Ctrl+C is one step
of the personality.

| Case | Keys | Personality | Expected in the client |
| --- | --- | --- | --- |
| p1.console | Ctrl+C | raise in console | `INTERRUPTED` |
| p2.pipes | Ctrl+C | raise in pipes, then clear in console | `INTERRUPTED` |
| p3.time | Ctrl+C | raise in time, then clear in pipes | `INTERRUPTED` (a wait of 30 s) |
| p4.console | Ctrl+C, `ok`, Enter | clear in time | `OK`, `ok` CR LF |
| p4.time | none | none | `OK` (a wait of 10 ms) |
| p5.pipes | Ctrl+C | `break_subscribe(0)`, then thread 2 | `OK`, the byte `x` |
| p6.console | Ctrl+C, Enter | none | `OK`, 03 CR LF (no subscriber: console delivers the key 0x03) |

Each step sets the mark of the next server before it clears the mark of the
previous one. So the client gets `INTERRUPTED` whether its call was already
waiting when raise came, or arrives after it and finds the mark.

The cases after the clears show that the marks died:

- p4.console reads a line in console, cleared in step 2.
- p4.time waits in time, cleared in step 4. Step 4 comes from the Ctrl+C
  that precedes `ok` Enter. The personality (priority 190) attends that
  notification before the client (priority 100) gets its line, so the clear
  comes before p4.time. If it did not, p4.time would give `INTERRUPTED` and
  the check would fail.
- p5.pipes waits in pipes, cleared in step 3, until thread 2 writes. Thread 2
  only exists after the key of p5, which comes after the marker. If the
  read has not started to wait yet, it finds the byte and gives `OK` as
  well, so this case does not tell a cleared mark from a read that never
  waited. It does show that no mark answers a read that can finish.

`scripts/h10c.py comprobar h10dn` checks the lines of the client, the 14
lines of the personality in their order, `H10DN OK <config>`, the absence of
`H10DN FALLA`, and the echo on COM1. Only the Ctrl+C of p6 enters the
keyboard queue, so COM1 has exactly one `^C`.

## Run

```
scripts/build.sh A h10dn && scripts/test-h10dn.sh A
scripts/build.sh B h10dn && scripts/test-h10dn.sh B
```

The keys go by QMP in A and by the VNC of the VM on 127.0.0.1 in B
(`scripts/h10c_correr.sh`). The run is kept in `out/corridas/h10dn/`.
`scripts/ci.sh --run` runs this image in A and B, an explicit exception of
the maintenance before H10e (Spec H10, «Maintenance before H10e», section 2).
