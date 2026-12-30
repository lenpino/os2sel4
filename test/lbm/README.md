# lbm: baseline of concurrency and performance, native programs

Spec SB, section 3. Measurement image, in A and B, built by `scripts/build.sh
A|B lbm`. Like `h9cm`, it is not part of `scripts/ci.sh`: it measures
performance and depends on the machine.

- **Servers:** those of `h9cn`, with the time stamps of `files`
  (`servers/files/sellos.h`): one record in memory for each request.
- **`lbmper`:** the personality. It starts the load and the probe (priority
  100) and ends the run in order, so that no two programs write at once.
- **`lbcarga`:** the load. Idle time, one growing write apart, writes of
  65 536 bytes in new files of 1 MB, and reads of 16 384 bytes of a file of
  4 MB. It keeps the counter before and after each call.
- **`lbsonda`:** the probe. One short operation at each start of a schedule of
  20 ms. One probe for each boot, chosen by `LB.CFG` of the disk: `s` sleep, `t`
  pipe, `r` read of `ram`, `d` open and close on `disk`, `q` empty call
  (`io.query` of a file of `ram`, which touches no volume) and `n` none.
- **`lbcont`:** the counter, a boot task of priority 50. It runs in every boot,
  so that the rule of the stop of I-8 can be applied to all of them.

The three phases (idle, writes, reads) happen in the same boot. The value without
load is therefore that of the same boot, as section 3.3 asks for the sleep.

## Lines (COM2)

Everything stays in memory and is written after both have measured. Values are
hexadecimal cycles of the counter unless a field is named.

| Line | Fields |
| --- | --- |
| `LB C` | end of a bucket of at least 100 ms, readings in it |
| `LB G` | start and length of a gap of the counter over 155 ms |
| `LB L` | operation, bytes, start, end of a call of the load |
| `LB P` | number of the start, before and after the operation |
| `files: sello` | label, caller, arrival, service time, wait, copy, flush, sectors read, sectors written, start of the longest interval without a reading, its length |

`LB … fin n=<n> perdidos=<n>` closes each group and `LB OK <config>` the run. A
program that fails writes `LB FALLA …`.

## How to run it

```
scripts/test-lb.sh A|B lbm s|t|r|d|q|n [RUNS]
scripts/test-lb.sh --tcg A lbm s|t|r|d|q|n [RUNS]     # in the container: function only
scripts/test-lb-perturba.sh [PAIRS]                   # criterion 2, A
```

`scripts/lb.py` builds the disk and calculates; its host tests are in
`test/host/test_lb.py`.

## Limits of the instrument

- **Queue time.** It is exact for the first chunk of a call. Between two chunks,
  the return of one and the queue of the next cannot be told apart, and are
  reported together as `between`.
- **Counter.** It never lets the processor halt. The idle phase is therefore not
  the idle system of a user: it is the same for every probe.
- **Copy** counts the loop of a sector whole, with its system calls: with the
  port, that is where the processor goes.
