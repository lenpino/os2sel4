# Spec SR: suspended requests in `files` and `objects`

- Status: **approved** by the promoter on 30 December 2026, with its decision, D-358. Only round R1
  is authorized. R2, R3 and R4 wait for the review and approval of the previous one.
- Origin: the approved design [os2sel4: concurrency and performance
  design](https://claude.ai/artifact/LmgmPCR9L82wzj8PPcJ5jJ), section 3 and stage 3, which goes
  before the disk server by decision of the promoter (30 December 2026, after SB2).
- Depends on: Spec SG closed. It does not depend on AHCI nor on any driver, and H10SH 0.2 does
  not depend on it.
- Applicable decisions: D-99, D-143, D-186, D-200, D-201, D-222, D-223, D-255, D-256, D-287,
  D-293, D-296, D-320, D-323, D-324, D-331, D-334, D-351, D-352, D-353, D-356.
- Recorded decision: D-358 (section 10).

**Summary.** Today `files` does not attend to anybody while it waits for the disk. With this spec
a request that has to wait is set aside, and `files` goes on with the requests of other volumes.
`objects` does the same while it waits for `files`. Inside one volume nothing changes: its
requests still run one after another. No OS/2 program changes.

**The real disk does not gain by this spec alone** (section 2). It prepares the way of waiting that
the disk server will use, and proves it with a delayed disk. The promoter accepted it so, without a
provisional thread for the port driver.

**Where the five precisions are**

| Precision | Section | Answer in one line |
| --- | --- | --- |
| 1. Stacks | 3.4 | Each turn owns its stack, so there is no common pool that the disk can use up |
| 2. Handles | 3.6 | A handle is checked on arrival and again on admission, always with its generation; it never means another file |
| 3. Tickets | 4.2 | Every ticket ends once and is always collected, also if nobody wants the result |
| 4. Lines | 3.1 | No request holds two volumes; the end of a process goes in steps, one for each volume, and first in line |
| 5. G2b | 3.7 | It stays as a goal, not met and not given up, until it is measured with DMA |

**Marks.** [OBS] measured or read in code; [CALC] arithmetic; [INF] inferred; [UNK] not known. A is
QEMU with hvf; B is VMware Fusion. Code is that of `ed5ba4e`.

## 1. Scope

**Included**

- A small library that suspends and resumes a request, with its own stack.
- A turn for each volume in `files`, and one for each process in `objects`.
- The interface with which a PFS waits for a block, without saying who gives the block.
- A way for `files` to tell `objects` «not yet», so that `objects` is not blocked.
- What happens to the suspended requests of a thread or of a process that ends.

**Excluded**

- The disk server, AHCI, DMA buffers, resets, and time limits of a device. They are the next spec.
- Any change in the order, the number or the durability of the writes (D-323, D-334).
- Several requests at the same time in one volume, several threads, and several cores.
- `os2` and `proc`, which go on waiting for `files` as today (section 7).
- The atomicity of a whole `DosWrite`: D-255 stays, each chunk is atomic.

## 2. What it gives and what it does not

| Fact | Source |
| --- | --- |
| `files` has priority 200 and the programs 100, on one core | `idl/servers.toml`; `servers/os2/os2.c` [OBS] |
| While one program uses the disk, another one does not run at all, even if it only sleeps | SB4, section 1 [OBS] |
| The port driver copies each word with the processor, inside `files` | H9 R1, section 10 [OBS] |
| By DMA the device copies, and `files` can sleep until the interrupt | SB2, sections 2 and 3 [OBS] in the probe |

**With the port driver, a suspended request gives nothing back to the programs.** Even if `files`
paused after each sector, it would still be the thread of highest priority with work to do. A
program of priority 100 would not run, not even to send its request. [INF] from the first two rows.

**This corrects the report of SB2 and its decision card**, which said that this stage would attack
the wait of the other programs before there is a new driver. The order is still good, for another
reason: the disk server needs somebody who knows how to wait. The gain arrives when both exist.

So the current disk keeps its behaviour and its times (criterion 6), and the mechanism is proved
with a disk that answers late (section 6). G1, G2 and G4 are not declared met by this spec.

## 3. Model

### 3.1 Turns

**Each volume has one turn. A request runs only with the turn of its volume, and keeps it until it
answers.** The others of that volume wait in order of arrival. Requests of different volumes do not
wait for each other.

This is stricter than the approved design, where the requests that only read enter together. The
reasons are three:

1. **`fat16.c` does not change its logic.** Its sector buffers, its two FAT copies and its cache
   belong to the volume (`struct files_fat16`) [OBS]. With one request at a time they are still
   safe.
2. **The semantics inside a volume are those of today**, for reads, writes, sharing, positions and
   the free space.
3. **There is one disk.** With DMA a command takes 0.05 to 0.1 ms (SB2), so the possible gain of
   several readers is small [INF]. It is measured before it is added.

The turn is a rule of `files` and not of the contract with the PFS. Several readers can come later
without a change for the clients.

**Which turn a request needs**

| Request | Turn |
| --- | --- |
| With a path: `open`, `hold`, `exists`, `list`, `remove`, `make_dir`, `remove_dir`, `stat`, `set_stat` | The volume of the path |
| With a handle or a hold: `read`, `write`, `seek`, `flush`, `io.stat`, `io.set_stat`, `release`, `drop` | The volume of the object |
| `rename` | That of the first path; if the second one names another volume, then that one (below) |
| `drop_all`, `proclife.exit` | Each volume where the process has something, one step in each (below) |
| `io.query`, `objref.add` of a new reference, `objref.collect`, `xfer.drain` | None: they only read or count in tables of the LFS |
| `objref.add` in place of another reference (R2) | The volume of the reference that it replaces, which closes |
| Refused on arrival, by an invalid path or handle | None: it answers at once |

`flush` reaches no PFS today [OBS], but takes the turn. So it still answers after the writes that
arrived before it.

**One turn at a time.** No request of `files` holds a turn while it holds or waits for another. A
request that concerns several volumes is made of steps, and each step has only one turn:

- **`rename` between two volumes** is always refused today (Spec SG, R3b) [OBS]. The first step looks
  for the source, returns its identity and leaves the turn. The second step goes to the end of the
  line of the other volume, looks for the target and gives the refusal of today, with the same
  precedence of errors. As nothing is written, the two steps need no common moment.
- **`drop_all` and `exit`** enter one step in the line of each volume, all at the same time. The
  steps are independent and can end in any order. The answer goes when the last one ends. So the
  objects of `ram` of a process are freed although the disk is busy.
- **No deadlock is possible in `files`**, because nobody waits with something held. Between servers
  the order is that of the calls: `os2` and `proc`, then `objects`, then `files`. `files` calls nobody.
- **A future operation that needs two volumes at the same moment**, for example an atomic move, is
  not covered. It needs its own decision, with its order of acquisition.

**The line of a volume has two classes.** First the steps of `drop_all` and `exit`, in order of
arrival. Then the rest, in order of arrival. A step that enters never stops the running request.

- **Why the end goes first.** `proc` waits for it without attending to anybody (section 7), so the
  start and the end of every process wait too.
- **It is a legal order.** The requests that it passes have not been answered, so they are concurrent
  with it. Their result may be that of before or after the end, as today.
- **It cannot starve the others.** A process ends once, with at most two steps in each volume. But
  new processes can start and end without stop, so the class alone gives no bound. *Precision of R1,
  asked by the promoter on 30 December 2026:* after a number of steps in a row with an ordinary request
  in line, the first ordinary request goes. With a limit of 4, the request in position k of the line
  (from 0) begins after 5 × (k + 1) starts at most, whatever arrives later. The limit is an argument
  of the library (`first_limit`), and R2 fixes the value of `files`.
- **The value for `files` is 4** (R2). The end of a process has two steps in a volume, so 4 are two
  whole ends. The figures are in the report of R2.
- **Its places are reserved**: one for each process and volume. `proc` asks for `drop_all` and `exit`
  of a process one after the other [OBS], so they never coincide.

### 3.2 A suspended request

A request runs on its own stack. When the PFS asks for a block that is not ready, the request
stops there, and `files` returns to its loop. When the block is ready, it continues at the same
point. The code of the LFS and of the PFS stays sequential.

- **Only the waits for a block suspend.** Between two of them nobody else runs in `files`. The rest
  of the code does not need locks.
- **A request that never waits costs two changes of stack.** It answers as today, without saving
  its caller. The caller is saved (D-200) at the first wait.
- **The message is copied on suspension.** The IPC buffer belongs to the thread, and the next
  message overwrites it. The data of the window stays in its place: it belongs to the caller until
  the answer (D-222, D-223).

### 3.3 Rules for the common tables

The tables of open objects, holds, references and reservations are of all the volumes. A request
of `ram` may now run in the middle of an `open` of the disk. Therefore:

1. **What was found before a wait is not used after it**, unless it was marked as taken before.
2. **An unfinished entry is not visible** for any other request, and is freed if the request fails.

[OBS] One case is known today. `open_in` in `lib/files/files.c` chooses a free object, calls the PFS,
and marks the object as used only at the end. With this spec it marks it as reserved before the
first call. R2 begins with the complete list of these points, and each one has a test. The list is in the
report of R2, `docs/investigacion/sr/2026-12-30-sr-r2/`.

### 3.4 Stacks and limits

**The stack belongs to the turn.** Whoever has a turn has its stack. There is no pool from which a
request takes one, and so no request can find it empty.

| Who runs | Stack | Can it wait? |
| --- | --- | --- |
| A request with the turn of a volume, in `files` | That of the volume. One for each mounted volume, also `ram` and `bootfs`: 4 of 64 KB | Yes, for a block |
| A request with the turn of a process, in `objects` | That of the process: 64 of 16 KB | Yes, for `files` |
| All the rest | The main one, that of the server today | **Never** |

«All the rest» is: receiving and refusing, entering in line, completions, `io.query`, `objref.add`,
`objref.collect`, drains, and the arrival of an end of process.

**What this guarantees when every disk request is suspended:**

1. A request of `ram` or `bootfs` runs, because its volume has its own stack and turn.
2. A request that needs no turn runs, because the main stack is always free when the loop turns.
3. A completion, a drain or an end is received, and its place is reserved beforehand.
4. In `objects`, a process whose opens wait for the disk does not take the stack of another. The
   other one opens and closes in `ram`, pipes and console.

**A wait on the main stack is an error of the program**, not a state: the library stops the server
with a message. The host tests try it from every entry of the table above.

*It changes the previous version of this section*, which gave stacks only to the volumes with a
device, and 8 in common to `objects`. Eight opens on the disk would have stopped the ninth process,
also for `ram`.

**Sizes**

- `files` has 64 KB today, and its longest path is the same. [INF] 64 KB are enough.
- In `objects`, the frames of all its functions together add up to less than 8 KB, in the image
  `h9cms` [OBS]. So 16 KB are enough while there is no recursion [INF].
- The real use is measured with the stack filled with a pattern. If more than half is used, the size
  is reviewed before going on.
- A new key of `servers.toml`, `request_stacks`, gives number and size. The root task maps them in a
  region of their own, each with memory not mapped below. An overflow faults and touches no data.

**Lines.** A thread has at most one call in progress. So the lines have one place for each thread and
one for each server: at most 1024, the size of the present bank of deferred replies [OBS]. They cannot
overflow, and no `QUOTA_EXCEEDED` is added. If a request arrives from a thread that still has another
one in line, the old one belongs to a stopped thread: it is removed and counted.

**Memory** [CALC]

| Server | Today | Lines | Stacks | Total | Own memory today |
| --- | --- | --- | --- | --- | --- |
| `files`, with `ram` and disk (`h9cms`) | 2.7 MB | 1 MB | 0.25 MB | 4 MB | 4 MB, less the CNode, the main stack and the tables |
| `objects` | 0.5 MB | 1 MB | 1 MB | 2.5 MB | The same |

`files` does not fit. It asks for 8 MB with `untyped_bits = 23`, a key that `memory` already uses. R1
checks that every image boots with it; if one does not, R1 stops and asks.

### 3.5 The loop

One thread, as today. For each turn of the loop:

1. Requests whose block is ready continue, in the order in which it was ready.
2. Requests that got their turn begin. *Precision of R1:* with work of both kinds, the loop alternates
   one of each, so a disk that completes without stop does not hold a volume that can begin.
3. If there is nothing to do, the server sleeps until a message or a notice arrives.

A notice is not lost if the server is busy: the notification of seL4 keeps it.

### 3.6 Identity of a handle during a wait

**What identifies.** A handle has an index and a generation, and the generation grows when it is
closed (`servers/objects/tabla.h`) [OBS]. `files` compares both, and the generation of the process
(`lib/objref/objref.c`) [OBS]. Nothing new is needed; what is new is when it is compared.

| Moment | What is done |
| --- | --- |
| Arrival | The three checks of today: reference, operation and right. If one fails, it answers at once with the same status. If they pass, the request keeps the complete process, the complete handle and the volume |
| In line | Nothing is reserved. The handle can still be closed |
| Admission | The three checks again, with the values kept. A closed handle gives `INVALID_HANDLE` |
| Running, also suspended | The object cannot be closed or reused: whoever would do it needs the same turn |

**What follows from it:**

1. **A request never acts on another file.** If the handle was closed and its index has a new file,
   the generation is different, and the answer is `INVALID_HANDLE`.
2. **It never changes line.** While its handle is valid, its object is the same one, and an object
   never changes volume. *It corrects the previous version*, which moved the request to the line of
   the new file.
3. **Only two things invalidate it in line**: a close that arrived before it, or the end of the
   process. A close that arrives later goes behind it.
4. **The position of the file** is read on admission and advanced before the turn is left, with the
   turn all the time. Two threads with the same handle never read the same position.
5. **A path has no identity while it waits.** It is looked up on admission, as if it arrived then.
6. **A hold** follows the rule of the handle, with its own generation [OBS]. If its directory was
   removed, its status is that of today.
7. **A new handle** is reserved in `objects` during the wait and nobody sees it. It is published when
   the open ends well. If it fails, the index returns. The value cannot be given to another open
   before, because the process keeps its turn.
8. **The object that `objects` keeps** (`objid`) has no generation [OBS]. It is not reused while an
   entry names it: `files` frees it with the last reference, and until `objects` knows it no other
   request of that process runs. `objref.add` always starts from a live reference of the process that
   has the turn.
9. **The index of a process** is not reused until `files` and `objects` answered its end. So the badge,
   which has no generation [OBS], is enough to remove its requests.

### 3.7 Initial strategy, and G2b

**One thread for each server and one request for each volume are a first step, not a limit of the
architecture.** The next table says what would change with evidence, and what would not.

| If the evidence shows | What can change | What does not change |
| --- | --- | --- |
| Reads of one volume wait for each other too long | Readers enter together | Clients, handles, tickets, block interface |
| A long write delays the short requests | The write leaves the turn between steps that keep the volume consistent | The same |
| The device gains with several commands | Several requests for each volume, if the PFS declares it | The same: the interface already admits several in flight |
| `objects` delays the threads of one process | Turns by handle, and tickets by request | Clients and handles |
| One thread does not suffice | Several threads or cores, with a specific decision | The contracts |

For this, the rule of who enters is in one function of each server, and no contract says «one».

**G2b** is the delay of an open and close on the same volume as the load: at most 5 ms with DMA
(D-356). It stays as a goal **pending validation with DMA**: this spec does not declare it met, nor
gives it up, nor changes its limit.

- **What helps.** A `DosWrite` of 64 KB is four requests of 16 KB (`window_bits`) [OBS], and the turn
  is free between them. The probe waits for a chunk, not for the whole write.
- **What is at risk.** The write of 64 KB moves 268 sectors, about 21 ms in A with one command each
  (report of SB2). A chunk takes about 5 ms, and an open and close ask for the turn at least twice
  [CALC]. **With one command for each sector, G2b would probably not be met** [INF]. The spec of the
  disk server must join sectors.
- **How it is decided.** The stage of the disk server measures it with the load of the baseline. If
  it is not met with the sectors joined, its report brings the first two rows of the table to the
  promoter, with figures.
- **What this spec gives.** With the delayed disk, the time in line and the time with the turn, apart,
  as information.

## 4. Interfaces

### 4.1 Waiting for a block

The PFS keeps the view of today (`leer`, `escribir`, `vaciar` of `lib/bloques/bloques.h`). Below it
there is a new neutral interface with two parts:

- **Submit** a request: read, write or flush; first block and count, the block in 64 bits; the
  buffer; and an identifier with generation.
- **Complete** it: the identifier, the result of today and its diagnostic record.

| Rule | Reason |
| --- | --- |
| Each request submitted completes exactly once, also with an error, and in a finite time | Without it a volume would stop for ever. How a time is limited is a matter of who gives the block |
| It may be complete when `submit` returns | Then the request is not suspended. It is the case of the port driver |
| The completions may arrive in any order | Two volumes may wait at the same time |
| The buffer does not change owner until the completion | «No buffer is reused while the device can reach it», of the approved design |
| An identifier of another generation is ignored and counted | A late completion never matches a newer request |
| The interface names neither ports, nor AHCI, nor DMA, nor a process | Independence from the driver, asked by the promoter |

**Two implementations here:** the present port driver, complete on return; and the delayed disk of
section 6. The disk server is the third one, in its spec, which also decides whether the interface
needs more, for example for resets.

### 4.2 `objects` does not wait for `files`

Today `objects` waits inside `objref.open`, `drop` and `drop_all`. If `files` only suspended the
request, `objects` would still be stopped, and with it every open and close of the system, also
those of pipes. The proposal, without cycles between servers (D-201):

1. `objects` calls with a **ticket**: the process and a number that grows with each call.
2. `files` answers at once if it can. It is the common case, and the ticket is not used.
3. If not, it answers «in progress», and `objects` suspends the request of its client.
4. At the end, `files` keeps the result and signals the notification of `objects`.
5. `objects` asks with `objref.collect` (new), which gives the ticket and its result.

- **Only `files` may answer «in progress»**, by a key in `servers.toml`. `console` and `pipes` never
  do. `os2` and `proc` do not call these operations.
- **`objects` has a turn for each process**, also for `query` and `set_attrs`. The requests of a
  process run one after another, as today, with the end of the process first (section 3.1).
- **`inherit` has two turns**, and is the only one. It takes that of the parent, and then creates the
  table of the child. The child has not started, so its line is empty and nobody is waited for. If
  the table already exists, it answers `ALREADY_EXISTS`, as today.
- **Nothing changes in the identity of a handle** nor in D-256: a failed open publishes no handle.

**States of a ticket**

| State | Goes to | When |
| --- | --- | --- |
| Free | In progress | `files` answers «in progress» |
| In progress | Ready | The request ends, well or badly, or is removed from the line |
| Ready | Free | `objects` collects it |

**Rules**

1. **There is one place for each process, reserved beforehand.** A process has one request at a time in
   `objects`, and so at most one ticket. The places cannot run out.
2. **Every ticket ends exactly once and has a result.** If a request were removed from the line, its
   ticket would end with a failure, never in silence.
3. **`objects` collects every ticket, even if its client is no longer there.** An abandoned client
   does not abandon the ticket. The result still says what `objects` must do with its table.
4. **Notices are grouped, results are not.** A notification of seL4 is one word; several notices
   become one. So the notice only means «there is something». `objects` asks until the answer is that
   there is nothing.
5. **No result is lost between the last question and the sleep.** `files` keeps the result before it
   signals. If one arrives after the last question, its notice is pending, and `objects` wakes again.
6. **A notice with nothing ready is harmless**: one question, and it goes on.
7. **A ticket that does not match** its request is counted, logged and ignored. It never touches the
   table. In a test it is a failure.

| What happens | What is done with the result |
| --- | --- |
| The client is alive | It is the answer |
| The thread was stopped, open went well | The handle is published. The process keeps it, and its end closes it, as today |
| The thread was stopped, open failed | The reserved index returns |
| The thread was stopped, close | The entry is freed |
| The process ends | Its end waits in `objects` for the running request, and so for its ticket. Then it asks for `drop_all`, with its own ticket |

So when `files` receives the end of a process, no ticket of it is left: `objects` goes before `files` in
the order of exit [OBS]. A test checks it.

## 5. When the caller ends

| Case | What `files` does |
| --- | --- |
| The request is in line | It is removed and never runs. Today it would not have been received either [INF] |
| The request is running | It goes on to its end: to stop in the middle would break the order of the writes. The answer is dropped without sending it (`gen_defer_drop`, D-252) |
| `xfer.drain` of a thread | Its request in line is removed. It answers when none of that thread is running |
| `drop_all`, `proclife.exit` | The order below |

**Order of the end of a process**, in `files`:

1. On arrival, and without waiting: all its requests in line are removed, and their callers dropped.
   *Precision of R2:* what a server asked for the process, as a hold of the personality, is not removed,
   because that server waits for the answer. It goes before the step of its volume, so the step finds
   what it took. Behind the step it would leave a hold of a process that has ended.
2. A step enters in the first class of each volume where the process has an object, a hold, a
   reservation **or a running request**. With the last one, an open that ends now is also closed.
3. If there is no step, it answers at once.
4. Each step, with its turn, frees what the process has in that volume **at that moment**.
5. The last step answers.

- **The end of a process waits, in each volume, for the running request and the ends before it.** The
  volumes go on at the same time.
- **The window is not touched after the drain or the exit answers** (D-223). The memory of the
  process is freed later, because `memory` is the last one in the order of exit [OBS].
- **The reservation of space** is freed by the three ways of today (D-255, 3). The notice of an
  abandoned call, of the design, is not needed: a turn is never kept between two chunks. It stays
  as a possible improvement.

**`objects` does the same**, with the turn of the process: it removes what is in line, waits for the
running request, and then drops all.

**The drain has to reach more places.** A thread can be stopped while its process goes on: at the end
of a process the personality stops all its threads, and thread 1 then runs its exit list
(`os2exec_detener` and `os2exec_reiniciar_uno`, `lib/os2exec/proceso.c`) [OBS]. A request of the others
that is still in line must not run later (D-252, 5). So:

1. `objects` implements `xfer.drain`. The list of servers to drain becomes that of those that
   implement it, and not only those with a window.
2. The personality drains `objects` and `files` for **every** thread that it stops there. Today it
   drains only thread 1 [OBS], which is enough while these servers are synchronous.

## 6. Tests

**In the host.** The stacks and the turns are plain C over the same interface, so the host runs them.

1. **Every point of interleaving.** For each operation on the disk, and at each block for which it
   waits, a second request enters: on `ram`, on another disk, on the same volume, a close, an end of
   process and a drain. The answers and the volumes must be those of some serial order. In the same
   volume, those of the order of arrival.
2. **Orders and failures of the disk.** Completions in any order, an error at each block, and late or
   repeated completions. Late or repeated ones change nothing.
3. **Same writes.** For each operation, the sequence of writes and flushes is that of before this
   spec. The present tests of FAT16 (`test/files/`) run without change over the new interface.
4. **Saturation.** Every line and every turn taken; then completions, ends and drains. All the
   resources return, and no request is lost.
5. **Stacks.** With every disk request suspended, in `files` and in `objects`: `ram`, `bootfs`, a query,
   a drain, a pipe of another process and an end of process are served. A wait on the main stack
   stops the test.
6. **Handles.** With a request in line: close of its handle; close and new open with the same index,
   in the same volume and in another; two threads with one position; end of the process and reuse of
   its index. No request touches another file.
7. **Tickets.** Two and more results with one notice; a result between the last question and the sleep;
   a notice with nothing; a client stopped in each state, for open, close and `drop_all`; a ticket that
   does not match. At the end every place is free.
8. **Lines.** An end with requests of its process and of others in line, in two volumes; several ends
   together; `rename` between volumes with each combination of errors. The order is that of 3.1.

**In A and B: the delayed disk.** The image `sr` has the servers and the disk of `h9cn`. Its block
interface uses the port driver, but gives the completion some ms later, with the alarm of the
time server. In that time `files` sleeps, as it will do with an interrupt. The loads and the probes
are those of the baseline. Another image, `sro`, does it with OS/2 programs in B.

- The alarm of `time` is only for the personality today (`idl/core/time.toml`) [OBS]. A key of
  `servers.toml`, only in the test images, gives it to `files`. Production does not get it.
- It is not a model of a real disk. It shows that the others progress, and not how much a disk
  gains.

## 7. Known limits after this spec

1. **`os2` still waits for `files`** in the search of files, the metadata, the rename, the
   directories and the load of programs. While it waits, its services stop for all the OS/2
   processes, as today. It can use the same ticket later, in its own spec (stage 4 of the design).
2. **`proc` waits** in the end of a process, at most what section 5 says.
3. **A long request keeps its volume.** The delete of a very fragmented file may take tens of
   seconds (I-19). Now it stops only its volume, when the device works alone.
4. **A device that never answers** would stop its volume and the end of the processes that use it.
   The next spec must limit that time.

## 8. Rounds and acceptance

| Round | What it does |
| --- | --- |
| R1 | Library of stacks, turns and lines, with `arch/x86_64/` for the change of stack; `request_stacks`; memory check; host tests 4, 5 and 8 |
| R2 | List of points of section 3.3; `files` over the library and the block interface, with the port driver; host tests 1 to 3, 5, 6 and 8; comparison of times |
| R3 | `objects`, its drain and those of the personality, the ticket and the notice; host tests 5 to 8 |
| R4 | Images `sr` and `sro`, end of threads and processes, measurements and close |

Each round ends with a report and waits for the review of the promoter.

**Criteria**

1. The host tests of section 6 pass, with the sanitizers.
2. **Same writes and same images.** The disks written in A and B by the tests of H9, H10 and SG are
   identical to those of before, and the host checker finds nothing.
3. **Nothing visible changes.** The integration tests pass with their present baselines.
4. **Others progress, with the delayed disk, in A.** With the loads of the baseline, the 95th
   percentile is at most 10 ms for the sleep and the pipe, and 5 ms for a read in `ram` and for an
   open and close in `ram`. They are the limits of D-356 for the port driver, because the delayed
   disk also copies by the port. In B it is informative.
5. **End of a process** in the middle of a write and with requests in line: it ends, the resources
   return, and the volume passes the checker.
6. **No regression (G5)** with the present disk: ten alternating pairs of `h9cm` and the control of
   the same image against itself (D-356). No median more than 5 % worse. If the variability does not
   allow to tell, the result is inconclusive and goes to the promoter.
   How it is judged, fixed before the first measurement (`scripts/g5.py`, `scripts/test-g5.sh`): in
   each round, a pair and a pair of control. For each phase, three quantities are compared by the
   median of the ten boots: the request, the phase in `files`, and the phase seen by the client. A
   quantity whose control differs by more than 5 % is inconclusive. Otherwise it is worse if it is
   more than 5 % slower.
   **Exception for R2** (promoter, 30 December 2026): listing may add up to 0.5 µs for each request in
   A and 1.2 µs in B, and one open up to 2 µs in A and 7 µs in B. It covers no other operation. The goal
   of 5 % stays, and the small operations are measured again, against the images of before SR (SB4, `5371eba`), when
   the disk server with AHCI is integrated.
7. **G4 is not evaluated as met.** The report gives the free processor and the processor for each
   64 KB with the delayed disk, as information. G4 needs the definitive driver, by decision of the
   promoter.
8. **G2b is not evaluated as met or failed** (section 3.7). The report gives the time in line and the
   time with the turn, with the delayed disk.
9. `scripts/ci.sh` in each round, and `scripts/ci.sh --run` at the close.

**It stops and asks** if a point of section 3.3 cannot be solved without changing what a program
sees, if the memory of section 3.4 does not fit, or if a PFS needs another wait than a block.

## 9. Answers of the promoter

On 30 December 2026 the promoter approved the direction of this spec, and answered its two questions:

1. **The real disk gains only with the disk server.** Accepted. No provisional thread for the port
   driver is added.
2. **One request at a time in each volume, also for reads.** Accepted as an initial decision, open to
   review by evidence (section 3.7).

On the same day the promoter gave the definitive approval, and accepted the 8 MB of own memory of
`files` (section 3.4) and the drain in `objects` and for every stopped thread (section 5). It adds:

- **In R1**: special attention to the ABI in the change of stack, the protection against overflow, the
  sanitizers and the recovery of resources under saturation. The tests of the lines consider that an
  endless series of ends of processes could starve the rest.
- **In R2**: check that the validations of an operation between two volumes stay equivalent.

## 10. Text of the decision

> **D-358.** Suspended requests in `files` and `objects` (Spec SR; replaces the synchrony of `files` of
> D-255 (4), D-256 (3) and D-324, and D-296 (3) in what it says of `files`; precises D-223 and D-252 (5)
> for `objects`; applies D-200 and D-201). (1) Each server keeps one thread. A request that waits for a
> block, in `files`, or for the owner, in `objects`, is suspended with its own stack, and the server
> goes on. (2) `files` runs one request at a time in each volume, and `objects` in each process.
> Different volumes, and different processes, do not wait for each other. (3) Points 1 and 2 are an
> initial strategy, open to review by evidence. They are not a permanent limit, and no contract
> depends on them. (4) The stack belongs to the turn. What needs no turn runs on the main stack and
> never waits. So the suspended requests of a disk leave nobody else without a stack. (5) A request is
> checked on arrival and on admission, with the generations of the process and of the handle. A handle
> closed in between gives `INVALID_HANDLE`, and never reaches another file. (6) No request of `files`
> holds two turns. The end of a process enters one step in each volume, before the ordinary requests
> and after the running one. An operation that needs two volumes at the same moment needs its own
> decision. (7) A PFS waits only through a neutral block interface, which does not name the driver;
> each request completes once and in a finite time. (8) `files` may answer «in progress» to `objects`.
> Each ticket ends once and is always collected, also without a client. The notice only says that
> there is something to collect. There are no calls upwards. (9) A request in line of a thread or
> process that ends does not run; one that is running goes on to its end. `objects` implements
> `xfer.drain`, and the personality drains every thread that it stops. (10) No limit of these resources is visible for a program. The guarantees of D-255 for
> each chunk, and the order and durability of the writes (D-323, D-334), do not change. (11) G2b stays
> as a goal pending validation with DMA; this strategy does not give it up. Relation with OS/2 PPC:
> File Services of PPC serves several requests with several threads (*A First Look*, SG24-4630-00,
> printed p. 43, deduced); this uses one thread with suspended requests. It is an architectural
> difference, already in the approved design, that no program can observe by itself.

## 11. Extension and OS/2 PPC

- **Other processors.** Only the change of stack depends on the processor. It has one file for each
  architecture (D-143): AMD64 now, ARM and RISC-V later. Turns, lines and tickets are portable C.
- **64 bits.** Blocks, sizes and positions are of 64 bits in every new interface. The limits of the
  32-bit API stay in its border.
- **HPFS, JFS and other devices.** The turn belongs to `files`, and each PFS keeps its order of
  writes. A PFS that admits several requests could declare it later. The size of a block belongs to
  the device.
- **OS/2 PPC.** The separation between the common part, the file systems and the driver is kept. The
  only difference is that of section 10. There is no other new one.

**Not checked.** Nothing of this spec was executed. The cost of the change of stack, the use of the
stacks, the memory of the images and the delays with the delayed disk are open until their rounds.
