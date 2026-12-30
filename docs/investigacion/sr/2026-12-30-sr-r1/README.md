# Spec SR, R1: library of stacks, turns and lines

**What is needed from the promoter:** the review of this round, and the go-ahead for R2. Two precisions
of the spec were added and need confirmation (section 2).

**Summary.** The library `lib/turns` exists and is tested in the host and on seL4. The root task maps
the stacks of `files` and `objects`, and `files` has 8 MB. No server uses the library yet, so nothing
changes for a program. The complete local verification passed on the iMac, and so did the 65 integration
tests of A and B. Every image with `files` or `objects` boots with the new memory.

Marks: [OBS] measured or read in code; [CALC] arithmetic; [INF] inferred; [UNK] not known. A is QEMU,
with hvf on the iMac and without acceleration (TCG) in the cloud; B is VMware Fusion.

## 1. What there is

| Part | Where |
| --- | --- |
| Stacks and change of stack | `lib/turns/strand.c`, `lib/turns/arch/x86_64/` |
| Turns, lines, ends and waits | `lib/turns/turns.c` |
| Key `request_stacks` of `servers.toml` | `tools/stubgen/`, `roottask/tareas.c` |
| Values | `files`: 4 stacks of 64 KB and `untyped_bits = 23`; `objects`: 64 of 16 KB |
| Host tests | `test/turns/`, `tools/stubgen/tests/test_sr.py` |

## 2. Precisions of the spec, to confirm

1. **Bound against starvation** (section 3.1). The spec said that the ends of processes cannot starve
   the others, because each process ends once. That is not enough: new processes can start and end
   without stop. Now, after a number of steps of end in a row with an ordinary request in line, the
   first ordinary request goes. With a limit of 4, the request in position k (from 0) begins after
   5 × (k + 1) starts at most. The limit is an argument, and R2 fixes the value of `files`.
2. **Alternation in the loop** (section 3.5). If there are requests that are ready and turns that can
   begin, the loop does one of each. Without it, a disk that completes blocks without stop would hold a
   request of `ram`.

The bound counts starts and not time: one start may last as long as its operation on the disk.

## 3. The four points of the approval

**ABI in the change of stack.** The change keeps RBX, RBP, R12 to R15, the control bits of MXCSR and the
control word of the x87, and leaves the stack aligned to 16 bytes. The source is the System V ABI of AMD64,
in `docs/fuentes.md`. A test in assembly puts a known value in each register, changes the stack while
another function overwrites all of them, and compares. Another one checks the alignment on entry. [OBS]

**Overflows.** There are three layers:

- Each stack ends at the end of a step of 128 KB, and at least 64 KB below it are not mapped.
- The last 8 words are checked each time that the stack gives the processor back.
- The stack is filled with a pattern, which gives the highest use.

On seL4, a recursion without end in the turn 5 gave a fault of `objects` at `0x70000bbffc`, 4 bytes
below its stack, which begins at `0x70000bc000`. The root task named the server and halted, as with any
fault of a server. [OBS: A with TCG and with hvf, and B, with the same address]

A function with a frame of more than 64 KB could jump over the unmapped part. No function of `files`
or `objects` has one today [INF, from the measure of the frames of `objects` in section 3.4 of the spec
and the stack of 64 KB with which `files` runs].

**Sanitizers.** The library tells AddressSanitizer each change of stack. The tests run with ASan and
UBSan, also with the detection of use after return, and without them with `-O2`. One test writes past a
local of a suspended stack, and ASan must find it. [OBS]

**Resources under saturation.** The tests take the 1024 places, the 4 turns and the ends of 64
processes at the same time. Then they complete, remove or replace the requests. Every place, turn and
end returns, and no request is lost. The library asks for no memory, so nothing can fail for lack of
it. [OBS]

## 4. Results

| Check | Result |
| --- | --- |
| `test_strand`, three ways | 43, 43 and 42 checks, 0 failures |
| `test_turns`, three ways | 176 814 checks each, 0 failures |
| Run against a model, 40 seeds of 3000 steps | Same order of admission as the model |
| Endless ends, limit 4 | The request in position k began after 5 × (k + 1) starts, k from 0 to 4 |
| Control, limit never reached | It did not begin in 30 starts, so the test does detect starvation |
| Integration tests in the cloud (A, TCG) | `s3`, `s5`, `s7`, `s8`, `s9`, `st`, `s10n`, `s11n`, `s12n`, `h6s`: pass |
| Boot in the cloud (A, TCG): all servers ready | `h8v`, `h8t`, `h9a`, `h9bn`, `h9cn`, `h9cm`, `h9cms`, `h10bn`, `h10cn`, `h10dn`, `sgn`, `lbm`, `i8` |
| `scripts/ci.sh --commit df630b0` on the iMac | «ci: OK», 39 minutes, no accepted conditions, 0 new findings of analysis |
| Integration tests in A with hvf | 19 of 19 at the first attempt: those of `run-A` and `sgn` |
| Integration tests in B | 46 of 46 at the first attempt: those of `run-B`, `sg` and `sgn` |
| Boot in B of the images without a test in `run-B` | 16 of 16, with every server ready: `h6bm`, `h7m`, `h9cm`, `h9cms`, `lbm`, `lbo`, `h10am`, `h10amd`, `h10bi`, `h10ds`, `h10mx`, `sgm`, `n4`, `h8v`, `h8t`, `i8` |

**The probe on seL4** (`probe.c`) runs 64 requests, one in each stack of `objects`. Each one waits 40
times, with a call by IPC to `console` between the waits, and at the end checks its own integers and
doubles. Result in A, with TCG and with hvf, and in B: `PROBE ended=64 bad=0 idle=1 stale=0 stack=752`. The highest use of a stack
was 752 bytes of 16 384. It is the use of the probe and not that of the real `objects`, which is
measured in R3.

## 5. What R1 does not prove

- Tests 5 and 8 of the spec name `ram`, a pipe and `rename` between volumes. Here they are tested with
  the turns and lines of the library. With the real servers, they belong to R2 and R3.
- The use of the stacks by `files` and `objects` is measured when they run on them, in R2 and R3.
- The disk does not gain yet, as section 2 of the spec says.
- The semantic equivalence of the validations of operations between volumes is part of R2, as the
  promoter asked.

## 6. Notes for the review

- **Delays in B.** Four tests of B (`s6b`, `s12n`, `h10cn`, `h10dc`) logged five late measures of 452 to
  500 ms, all between 11.5 and 12.7 s after the boot. The tests passed. It looks like the pause of Fusion of
  I-8 [INF]; it was not checked. There was none in A.
- `h8v` and `h8t` only have a boot check in B, and `h10bi` used a simulated disk.
- The checks were done with `df630b0`. The later commits only change documents.
- The contrast with OS/2 PPC is in `../2026-12-30-sr-ppc-contrast/`.
- `scripts/kal42-exceptions.txt` has one more build variable, `OS2SEL4_TURNS_ARCH`, equal in kind to those
  of the other libraries with a directory for each architecture.
- **Other architectures:** only `arch/x86_64/` knows registers. Another architecture adds two
  functions. The 32 or 64 bits of the OS/2 API do not appear in the library.
- **OS/2 PPC:** no new difference. That of D-358 (one thread with suspended requests) is already approved.
- Memory: `files` takes 4 MB more of each machine, from the part of the root task. The pool of `memory`
  does not shrink: `S3 pool` gives 18 caps and 266.2 MB in `h9cm`, and gave the same in `h9cms` before R1.

## 7. How to repeat it

- Host: `make -C test/turns run`.
- Probe: copy `probe.c` to `servers/objects/`, add it to its `CMakeLists.txt` together with
  `target_link_libraries(objects kal42_turns)`, and call `probe()` after `gen_task_ready()` in `objects.c`.
  Build the image `s8` and run `scripts/test-s8.sh`. With `PROBE_OVERFLOW` defined, the server must fail.
