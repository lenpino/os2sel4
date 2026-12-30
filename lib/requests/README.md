The requests of a server that may wait, from the message that arrives to its answer (Spec SR, R2; D-358). `files` uses it; `objects` will in R3. It joins three things: the turns of `lib/turns`, the bank of deferred replies of `lib/srvloop` (D-200) and the generated demultiplexers.

It is portable C, without seL4. The server gives its work in `struct requests_ops`, and the IPC is `srv_receive` and `srv_answer` of `lib/srvloop`.

**The demultiplexer may see a request twice.** On arrival, on the main stack, the handler finds which turn the request needs (`requests_need_turn`) and returns; that answer is thrown away. With the turn it runs again, on the stack of the turn, and may wait. A handler that needs no turn does its work on arrival. So nothing here knows the layout of a message, and a request that is refused before it reaches a volume is refused as in a synchronous server.

**What is kept, and when.** If the turn of a request is free, nothing else waits and it does not wait, it runs from where it was received (`turns_run_now`): it does not enter a line and nothing is copied. This is the path of almost every request today, so what it uses is together at the start of `struct requests`. Nobody runs between its arrival and its turn, so what its handler checked on arrival is still true (`requests_was_in_line`). Only when it waits, or has to stand in line, its caller is saved and its segments are copied. They come back to `gen_seg_buf` before it goes on, so the pointers that its handler holds are still good.

**The loop is bounded in both directions** (`requests_once`). It receives at most one message or notice, and then does at most one piece of work, from one wait of a request to the next. With work in the lines it does not sleep, and still asks for a message each time, with `seL4_NBRecv`. So:

- a notice is delivered in the next pass, and a message after those that were before it, with one piece of work between them;
- a volume that waits for its disk goes on although messages do not stop arriving.

**The end of a process** (`requests_end`) removes the requests of its threads in line, and enters a step in each turn that the server names. What another server asked for that process and is still in line goes before the step: if not, it could leave something of a process that has ended. **A drain** (`requests_drain`) answers when no request of the thread runs.

**Limits.** One place for each thread, `GEN_MAX_TASKS` × `GEN_MAX_THREADS`, and a slot of the bank for each place: no line and no bank can be full. The callers have one request each.

Host tests: `test/filesrv/`, with the whole `files` server over a simulated IPC and simulated disks.
