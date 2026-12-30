# Spec SR, R2: `files` over turns and suspension

**What is needed from the promoter:** the review of this round, when the pending checks of section 8 are done. G5 **is
not met**; the promoter approved a limited exception on 30 December 2026 (section 8.2). Three precisions
of the spec need confirmation (section 2), and one point is open for R3 (section 10).

**Summary.** `files` attends to messages and notices while a request waits for a block, and runs one
request at a time in each volume. The answers, the writes and the disks are those of before. But small requests cost
more: listing takes 13 % more in A and opening 19 % more in B, over the limit of 5 % of G5. Creating and writing
large data did not get worse.

Marks: [OBS] measured or read in code; [CALC] arithmetic; [INF] inferred; [UNK] not known. A is QEMU,
with hvf on the iMac and without acceleration (TCG) in the cloud; B is VMware Fusion.

## 1. What there is

| Part | Where |
| --- | --- |
| Request of blocks that may complete later (SR 4.1), and its view for the PFS | `lib/bloques/submit.c` |
| Requests of a server: arrival, turn, end of a process, drain, answer | `lib/requests/` (new) |
| Reception and answer apart, so a server can work between two messages | `lib/srvloop/` |
| `files` over them | `servers/files/servidor.c`, `lib/files/files.c` |
| Host tests of the whole server, over a simulated kernel and disk | `test/filesrv/` (new) |
| Comparison of times of G5 | `scripts/test-g5.sh`, `scripts/g5.py` (new) |

- `lib/files/fat16.c` did not change. FAT16 stays sequential, and does not know that its request may stop.
- **The present disk still completes at once.** So nothing waits yet on a real machine. The waits are
  tested in the host, with a disk that completes when the test decides. The delayed disk on seL4 is R4.
- The disk server, the AHCI driver and `objects` were not touched.

## 2. Precisions of the spec, to confirm

1. **`FIRST_LIMIT` is 4** in `files` (section 3.1; the reason is in section 6).
2. **`objref.add` in place of another reference takes the turn** of the volume of the old reference
   (section 3.1). It closes that object, and may do so in the middle of a request that uses it.
3. **A request that a server made for a process goes before the end of that process** (section 3.1).
   The random test found the case. The personality asks for a hold in the name of a process, and that
   process ends while the request is in line. The step of the end went first, as the class of the
   ends says, and then the hold was taken for a process that no longer existed. Nobody would free it, and
   the file stayed blocked. Now the requests of that process that are in line go before its step.

The third one does not break the bound: those requests count for the limit as steps, and a process has
at most one request in line for each server that asks for it.

## 3. Shared structures at each point of suspension

A request only stops while it waits for a block. Between two waits nobody else runs, so the points to look at
are the structures that a request reads or writes on both sides of a wait. This is the complete list that
section 3.3 of the spec asks for.

| # | Structure | What could happen | What protects it | Test |
| --- | --- | --- | --- | --- |
| 1 | Table of open objects | Two opens choose the same free object | It is marked as reserved before the first call to the PFS, and freed if the open fails | `test_interleave` |
| 2 | Reference of an unfinished `open` | Another request uses it before the end | It is refused as an invalid handle until the open ends | `test_interleave`, `test_random` |
| 3 | Holds | The size is asked for after the hold is added | The add has no wait inside, and the turn keeps the object | `test_random` |
| 4 | Drain window of the caller | A server takes back the window while a write reads it | The drain waits for the request that uses it, and removes those in line | `test_server` |
| 5 | Reserved bytes of a volume | They change in the middle of a growth | From outside the turn they can only decrease, which never promises space that does not exist | `test_random` |
| 6 | Reference replaced by `objref.add` | An object closes in the middle of its use | It takes the turn (precision 2) | `test_random` |
| 7 | Ended searches | Freed in the middle of a `list` | A search belongs to one request, and the collection takes only the ended ones | `test_random` |
| 8 | State, cache and diagnosis of FAT16 | Two requests change them at once | They belong to a volume, and the turn is of the volume | `test_interleave` |
| 9 | Message and caller | The next message overwrites them | They are copied before the first wait, and when the request enters a line | `test_server` |
| 10 | Request of a server for a process that ends | A resource of a process that no longer exists | It goes before the step of the end (precision 3) | `test_server`, `test_random` |

**How it was tested.**

- `test_interleave` runs 33 requests on the disk. At each of their 165 waits it introduces each one of
  29 other requests: on the same volume, on another one, closes, ends and drains. It repeats it with an error
  at each block. They are 12 412 cases. In all of them the answers and the final state are those of the order
  of arrival. The requests for the other volumes were answered while the disk was still waiting. [OBS]
- `test_random` mixes several processes, volumes, failures of the disk, ends and drains. It ran 4000
  schedules with about 260 000 requests. After each one it compares the result with a serial order, and checks
  that no object, hold, reference or reservation is left. [OBS]
- Both also run with AddressSanitizer and UndefinedBehaviorSanitizer, over a smaller sample. [OBS]

## 4. Validations between volumes

Only `rename` names two volumes. It is always refused if they are different (Spec SG), but the error depends on
what is found in each one, and on the order in which it is looked for.

- The request looks for the source with the turn of its volume, leaves it, and looks for the target with the
  turn of the other one. It never has two turns, so it cannot block with another request.
- `test_rename` compares the server of R1 and that of R2 over 1444 combinations of source and target:
  missing, open, held, read-only, hidden, directory, invalid name and volume, and an error at each block.
  The answers are identical, also with a disk that completes later. [OBS]
- **One difference, only with a third party.** Between the two steps, another process can change both
  volumes. Then the error can combine the source of one moment with the target of another. It is always a
  refusal and nothing is written. It follows from the two steps approved in section 3.1.
- The end of a process is the other case. It has one step in each volume, the steps are independent,
  and the answer goes after the last one.

## 5. Attention to messages and notices

The loop receives at most one message or notice, and then does at most one piece of work. So a message
never waits for a line to empty. It waits for one piece of work, whose length is that of the
table work between two blocks, or that of a whole request if its volume never waits.

| Load, in `test_server` | Result |
| --- | --- |
| The disk completes 11 838 blocks without stop, with the lines never empty | A notice is received in the first pass, and a request for `ram` is answered in 6 passes and 4 blocks at most |
| Messages arrive without stop | A write of 40 blocks ends in 80 passes |
| Nothing to do | The server sleeps, and does not turn |

[OBS] The second row is the opposite direction: the messages do not stop the work in progress.

**With the present disk this does not shorten any wait**, because each block completes at once and the
port copies with the processor (section 2 of the spec). The gain on a real disk arrives with the disk server.

## 6. Why the limit is 4

- **What a process asks for.** Its end needs two steps in each volume: the close of its references, asked by
  `objects`, and its exit, asked by `proc`. Each one asks and waits, so today at most two steps are pending in a
  volume. [OBS]
- **What a step costs.** It waits for no block: closing and forgetting only change tables. [OBS] Its time on
  the iMac was not measured. [UNK]
- **Lower than 4.** With 1, an ordinary request would enter between the two steps of each end. It can be a
  write of 64 KB, of about 0.3 s in B with the present disk (SB4). `proc` waits meanwhile, and with it all the
  starts and ends of processes.
- **Higher than 4.** It only delays the ordinary requests. Two whole ends in a row are already more than what
  `proc` and `objects` can ask for today.
- **What it guarantees.** The request in position k of the line (from 0) begins after 5 × (k + 1) starts at
  most, whatever arrives later. [CALC, and OBS in `test/turns` and `test_server`]

The value matters when more ends can be pending at once, which begins with R3. The report of R3 will review it.

## 7. Sequence and durability of the writes

- The block layer never has two requests of a volume in progress. A write waits for its block and for its
  flush before it asks for the next one, as before. The order of D-333 and D-334 and the durability of D-323
  come from `fat16.c`, which did not change.
- `test_random` in series mode applies the same requests to the server of R1 and to that of R2, and compares
  every write: sector, content and order. In 60 schedules with about 40 000 requests they are identical. [OBS]
- **Stop with a write in progress:** a process that ends does not cut a request that runs. The step of
  its end waits, and the write ends with its order whole. [OBS, `test_server`]
- **Disks after the integration tests in the cloud** (A, TCG): the final SHA-256 is that of the version of
  before, in `h9cn` after two boots, `h9cm` and `sgn`. [OBS]

- **Disks after the integration tests on the iMac** (A with hvf, and B), against those of R1. Every disk image written
  again is identical byte by byte, except the four of `h9a`: that test writes in 64 sectors the identifier of the
  boot. In B it was checked that no other sector changed. The descriptors of VMware change only in their two
  identifiers. The host checker found nothing. [OBS]

## 8. Results

| Check | Result |
| --- | --- |
| `test/filesrv`, `test/turns`, and FAT16 over a disk that completes later | 0 failures |
| Integration tests in the cloud (A, TCG) | `s3`, `s5`, `s7`, `s8`, `s9`, `s10n`, `s11n`, `s12n`, `st`, `h6s`: pass |
| Boot in the cloud (A, TCG), with every server ready | `h9a`, `h9bn`, `h9cn`, `h9cm`, `h9cms`, `sgn`, `h10bn`, `h10cn`, `h10dn`, `lbm` |
| Integration tests in A with hvf | 19 of 19 at the first attempt: those of `run-A` and `sgn` |
| Integration tests in B | 46 of 46 at the first attempt: those of `run-B`, `sg` and `sgn` |
| Boot in B of the images without a test in `run-B` | 16 of 16, with every server ready |
| `scripts/ci.sh --commit 8d686b3` on the iMac, 44 minutes | **Failed in the static analysis.** Host tests and builds of A and B passed. The Makefile of the new tests put a file in assembly in the same command, so 32 files could not be analysed. No finding in the code |
| `scripts/ci.sh --commit a36d9c7` on the iMac, with the correction | Pass, with code 0: host tests (35 of 35 sets), builds of A and B, static analysis and architecture. No new finding and no condition accepted |
| Cloud, `ec0301a`: `test/filesrv`, `test/turns`, `-fanalyzer`, architecture and portability; the ten integration tests and the ten boots of above | Pass. The disks of `h9cn`, `h9cm` and `sgn` are again those of before |
| `scripts/ci.sh --commit ec0301a` on the iMac, 44 minutes | Pass, with code 0: host tests (35 of 35 sets), builds of A and B, static analysis with 0 new findings, and architecture. No condition accepted |
| Integration tests of `ec0301a` on the iMac, A and B | **Pending** |

**Use of the stacks** on seL4, with a temporary probe over `h9cm`, `h9cn`, `sgn` and `h10bn`: 2672 bytes of
65 536 in the disk, and 1200 in `ram` and `bootfs`. It is about 4 %, far from the half that asks for a
review. [OBS]

### 8.1 G5: not met

The rule was written before the first measurement (`scripts/g5.py`; section 6 of the spec) and did not change:
ten alternating pairs of `h9cm`, the control of the old image against itself, and a limit of 5 %. It was measured
twice, once for each version of the code, on the iMac. No series was repeated because of its result.

| Phase, seen by the program | First code (`8d686b3`), A | Corrected (`ec0301a`), A | First code, B | Corrected, B |
| --- | --- | --- | --- | --- |
| List 208 entries | +14.9 %, worse | +13.2 %, worse | +12.5 %, worse | +15.9 %, inconclusive |
| Open | +8.7 %, inconclusive | +5.6 %, worse | +17.4 %, worse | +19.1 %, worse |
| Open, in the preparation | not worse | +8.3 %, worse | inconclusive | +14.0 %, inconclusive |

**The other phases.** In A none got worse, in the two measurements. In B some did, but not the same ones:

- First measurement: `prep.crea_grande` (+85 %). Its times fall in two groups, near 980 and 1890 µs, in the old
  image too. In the second one the new image was the fast one. [OBS] It is not taken as an effect of R2. [INF]
- Second measurement: `prep.escribe_pequeno` (+5.1 %), `lee160041` (+5.8 %) and `lee3037` (+21 to 26 %). None was
  worse in the first one. The machine was less quiet: the average load was 6.5 at the start, one minute after `ci.sh`,
  and a process of macOS used up to 1.7 cores at the end. [OBS] By the rule they count as worse, and they are not discarded.

**What it is.** A cost for each request, that does not depend on its size. [OBS] In the list it is 0.40 µs in A and
1.13 µs in B, over about 3 µs and 10 µs. In a write of 64 KB, of 80 to 100 ms, it cannot be seen. In a single open,
with the caches cold, it is 1 to 2 µs in A and 5 to 7 µs in B.

**Where it comes from.** Diagnostic images in A, of 4 and 6 pairs. They do not count for G5 and their code is not in
the branch.

| Image | Added to each request of the list |
| --- | --- |
| `ec0301a`, the measurement of G5 | 0.40 µs |
| Without the change of stack | 0.35 µs |
| Without the control words of the floating point in that change | No clear difference |
| With `-O2` in `lib/requests`, `lib/turns` and `lib/srvloop` only | 0.23 µs |
| Everything with `-O2`, before and after | 0.23 µs |

- **About half is that user space is built without optimization** (`CMAKE_BUILD_TYPE` is `Debug`, that is, `-O0`),
  and R2 adds code to the path of each request. [OBS]
- **The rest** does not depend on that. It fits with more pages of code and data touched after each change of
  address space, which costs more in a virtual machine. [INF]
- **With `-O2` in everything, the list takes half: from about 650 to 320 µs.** [OBS] G5 would still not be met, because
  the operation is shorter and the added cost weighs more (+13.6 %).

**What was corrected in `ec0301a`**, without changing any answer: a request that finds everything free does not go
through the line, its answer is not copied, the volume of a handle is looked for once, and the data that every request
uses are together.

### 8.2 The exception to G5, and what stays

Approved by the promoter on 30 December 2026, only for R2 and only for two operations:

| Operation | Added time allowed, A | Added time allowed, B | Observed with `ec0301a`, A and B |
| --- | --- | --- | --- |
| List, for each request | 0.5 µs | 1.2 µs | 0.40 and 1.13 µs |
| One open | 2 µs | 7 µs | 1.4 to 1.5 µs, and 4.7 to 6.6 µs |

The added time is the difference of the medians outside the part measured in `files`. The general goal of 5 % does
not change, and any other operation keeps it. When the disk server with AHCI is integrated, the cost of the small
operations is measured again against the images of before SR, those of the baseline of SB4 (`5371eba`). They are kept on the iMac, with those of R1
(`df630b0`), which are the ones that G5 used here as «before». In SR no global
option of the compiler changes and no further optimization is added.

### 8.3 Review of the other regressions seen in B

They are not covered by the exception: `prep.crea_grande`, `prep.escribe_pequeno`, `lee160041`, `lee3037`, and the time in
`files` of the list. The method is written here before measuring:

1. The rounds of the two measurements are looked at one by one, with the control, for groups of times and for the load.
2. One more whole series in B, of ten pairs with the control, with the same code, images and rule. It begins after ten
   minutes with a load under 3, and with nothing else of the project running.
3. The three measurements are reported. A regression that is «worse» again in the third one is confirmed, and stays
   open for a decision of the promoter. One that is not is recorded as not reproduced, without deleting it. An inconclusive
   one stays inconclusive. There is no fourth series.

**Result of step 1.** The old image shows the same jumps, so these regressions probably do not come from R2. [INF]
There are 20 boots of the two new images and 60 of the old one, the control included. [OBS]

| Phase | What the rounds show |
| --- | --- |
| `prep.crea_grande` | Two groups, near 975 and 1890 µs. The slow one has 11 of 20 new boots and 34 of 60 old ones |
| `prep.escribe_pequeno` | Four levels, near 19.7, 20.6, 21.7 and 22.6 ms. The two slow ones have 9 of 20 new boots and 19 of 60 old ones. A small effect cannot be ruled out |
| `lee160041`, `lee3037` | In the second measurement, rounds 1 to 4 were slow in the four series, about 1007 µs for a request. In round 5 it stopped in all of them. The cause is not known. [UNK] The first measurement has no clear groups |
| List, total in `files` | No groups in either measurement |

The added time of the list seen by the program does stay: in the second measurement the new image was slower in 9 of
10 rounds.

**Results of steps 2 and 3: pending.**


## 9. What this round did not run

- **`scripts/ci.sh --run` was not run.** D-293 asks for it to close a round. Criterion 9 of SR, approved on 30
  December 2026, asks for `ci.sh` in each round and for `--run` at the close of the spec. So R2 follows SR, and
  the same exception was used in R1. **It is for the promoter to say whether it holds for R2.** Today `--run` would
  also be blocked: it needs 30 GB free on the iMac, and about 15 GB are left.
- **What replaces it.** The same tests were run one by one, without stopping at the first failure. Then their serial
  logs were compared with those of R1 (`df630b0`) with `compare-baseline.py`: 123 of 130 files are equal. The other
  seven change in measured times, in the time of the keys, in the identifier of the boot, and in the amount of
  text drawn again by `h6s` in A. No line of a result changed. That the last one follows the pace of the
  drawing is inferred. [OBS, INF]
- **Three commits.** The images and the integration tests are of `8d686b3`. `a36d9c7` changes
  only `test/filesrv/Makefile` and `test/filesrv/test_random.c`. It was checked that the 87
  images of A and B are identical in the two. After them, `ec0301a` changes the server for G5; its checks
  are the last rows of the table of section 8. They do not replace the ones of before: both are kept.

## 10. Notes for the review

- **Open point for R3: full table of objects.** While an open waits, its object is reserved. If the table is
  full and that open then fails, another open in another volume could receive `QUOTA_EXCEEDED` although an object
  was about to be free. It cannot happen in R2, because `objects` opens one at a time. R3 changes that, so it must
  decide this case.
- **The control of a full bank of deferred replies.** `files` now asks for 1024 places, one for each thread and
  server, so it cannot be full. It adds no error.
- **OS/2 PPC:** no new difference. That of D-358 is already approved. This round used no record and fixed no
  compatibility value.
- **Other architectures:** nothing of this round knows the processor. Only `lib/turns/arch/` does.
- `s7` in A took 115 s in total, although its result came in 3 s. It passed. The reason of the delay is not known. [UNK]
- **What it does not prove:** progress of others with a real disk that waits (R4, with the delayed disk), and G2b
  and G4, which wait for the definitive driver.

## 11. How to repeat it

- Host: `make -C test/filesrv run`, `make -C test/turns run`, `make -C test/files run`.
- Images: `scripts/ci.sh --commit <commit>` and the integration tests, on the iMac.
- G5: `scripts/test-g5.sh A|B <folder of the image of before>`.
