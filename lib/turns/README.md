Stacks, turns and lines of the requests of a server (Spec SR, R1; D-358). `files` uses it since R2, through `lib/requests`; `objects` will in R3.

A turn is like the counter of an office with its own desk. Whoever is at the counter may leave the papers on the desk while a file comes from the archive, and the clerk attends to the other counters meanwhile.

- **`strand.h`, `strand.c`**: a strand is a function with its own stack, which can stop in the middle (`strand_wait`) and go on later (`strand_resume`). Only the main stack resumes, and the main stack never waits: that is an error of the program, and `strand_fatal`, which the user of the library defines, stops the server.
- **`turns.h`, `turns.c`**: turns, each with its stack; the two classes of each line; the end of an owner in several turns; the identifiers of the waits. The user gives all the storage, so nothing here can fail for lack of room.
- **`arch/<arch>/`**: the change of stack and the first frame (D-143). Another architecture adds its directory with the two functions of `strand_arch.h`.

**Protection of the stacks, in three layers.** The root task maps the stacks of `request_stacks` (`servers.toml`) from `GEN_REQUEST_STACKS`, each at the end of a step of 128 KB. The rest of the step is not mapped, at least 64 KB, so an overflow is a fault of the server, which the root task reports, and does not reach the stack of another request. The last 8 words of each stack are checked each time that it gives the processor back, as in a server without that region. And the stack is filled with a pattern, so `turns_stack_used` gives the highest use.

**The short path.** `turns_run_now` gives a free turn to a request without a line, only if there is nothing else to do; then it is the same as `turns_enter` and `turns_run_one`.

**No starvation.** The steps of the end of a process go before the ordinary requests, but after `first_limit` steps in a row with an ordinary request in line, one ordinary request goes. `turns_advance` puts a request in line before those steps, for an end that must find it done; it counts in the limit as a step.

**Sanitizers.** With `-fsanitize=address` the library tells each change of stack to AddressSanitizer. In the images that code does not exist.

Host tests in `test/turns/`, with ASan and UBSan, with the detection of use after return, and with `-O2` without sanitizers. The use of the library with the IPC of seL4 is in the report of R1, `docs/investigacion/sr/2026-12-30-sr-r1/`.
