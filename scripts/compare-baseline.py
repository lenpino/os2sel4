#!/usr/bin/env python3
"""Compares the serial outputs of two runs of scripts/ci.sh --run (Spec SP,
R8): a baseline taken before a change and the run after it.

Usage: scripts/compare-baseline.py BASE NEW [--only PATTERN]
  BASE, NEW  directories with <config>-<suite>.com1.log and .com2.log, as
             ci.sh --run leaves them in out/ci/serial/ (copy that directory
             elsewhere to keep it as a baseline, e.g. out/baseline-<spec>/).
  --only     compares only the files whose name contains PATTERN (for
             example «B-s6b»).
Exits with 0 if every file of BASE has its counterpart in NEW and both are
equal after the rules below; prints a unified diff of the first lines that
differ otherwise. Runs on macOS or in the container (Python 3 only).

Rules:
  - Carriage returns and blank lines are dropped in both ports.
  - COM1 (.com1.log) is compared whole: it is the output of the console
    server and must not change. The only exception are the lines of the S0
    probes («S0 <PROBE>.<case> <field>=<value>», Spec ST, R5): they get the
    rules of test/s0/<probe>/reglas.txt that scripts/s0-compare.py applies to
    an os2sel4 output, each one with its cited decision, and nothing else:
      «minimo <pattern> # D-nnn»  -> «minimo(D-nnn)» if the value is at least
                                     the «pedido» of its case;
      «desvio <pattern> <v> # D-nnn» -> «desvio(D-nnn)» if it holds <v>;
      «excluir variable <pattern>» -> «<variable>» (fields that change between
                                     two runs of os2sel4, such as the absolute
                                     QSV_MS_COUNT);
    a value that breaks its minimo or desvio keeps its raw value and differs.
    The plain «excluir» rules (variable in ArcaOS, fixed in os2sel4) are
    compared exactly. The variant of the rules is the one of the program
    that writes the lines: SYSINFQ.EXE of the image s9p is the variant Q31
    of SYSINFO (VARIANTES); TIEMPOS.EXE uses those of TIEMPO.
  - COM2 (.com2.log) is compared from the first line starting with «S1 OK»:
    before it is the kernel boot log, which depends on the machine.
  - In COM2, three fields that depend on the size and placement of the root
    task image (they change with any code change) are masked:
      «untypeds=N» of the «S1 OK» line                   -> untypeds=N
      the whole «S3 pool <n> caps <bytes> bytes (...)»   -> S3 pool (tamaño)
      addresses of the kernel warnings, «T0x<hex>» and
      «@<hex>]»                                          -> <dir>
  - S9 masks (Spec S9, «Regresión con la línea base»): the process server
    joins the boot of every image, so in COM2
      the line «S3 servidor proc listo» is dropped;
      in the «os2: estadisticas» lines, the free bytes of the root task
      Untyped («tareas=<bytes>,<n>») become the difference from the first
      «os2: estadisticas» line of the same file («tareas=Δ<diff>,<n>»; the
      number of tasks is kept). proc takes its own Untyped at boot, a fixed
      cost that this cancels, while any change of the consumption per case
      is still detected;
      the lines «proc: fin pid=<n> motivo=<m> codigo=<c>» (result of a
      process without a parent, which proc logs and drops) and «S3 eco
      memoria: proclife.exit pid=<n>» (the memory echo of S3 and S7, a
      participant of proclife) are removed from both runs, and the
      comparator prints how many it removed of each kind in each run, by
      reason and code (a base taken after S9, such as out/baseline-S9-E12,
      already has them). That they match the processes ended is checked by the tests:
      test-s3.sh (one proclife.exit per process ended) and, from R6,
      s6b_comprobar.py (one proc: fin per os2: fin).
  - ST masks (Spec ST, «Precisiones tras S9», and implementation decision of
    R2): the time server boots first in every image, so in COM2 four lines
    are dropped. Each one is compensated by scripts/time_comprobar.py, which
    every test-*.sh runs before passing (time_ok of common.sh):
      «S3 servidor time listo»: the check requires it once, after the
      other time lines;
      «time: tsc hz=<n> bootinfo_mhz=<n> invariante=<0|1>» (the values
      change between runs): required once, first, with hz > 0;
      «time: aviso: el contador no es invariante»: required if and only if
      the tsc line of the same run has invariante=0, and forbidden in B,
      whose counter must be invariant;
      «time: irq pin=<n> observada»: required once, with the pin expected
      for the configuration (2 in A and B).
    Any other line starting with «time: » fails the check.
    In the image st, the lines «ST medida …» (the waits measured by sttest)
    are dropped: test-st.sh requires the tolerances of the spec for each one
    (wait_for(10 ms) wakes up at or after 10 ms and before 30 ms; wait_until
    at or after its deadline and less than 20 ms later) and prints their
    summary.
    SM, R1 (D-218; «Regresión» of the spec admits the new lines of time for
    the alarm): in the image st, the line «ST caso 7 alarma OK» (the
    time.alarm case of sttest, with the second client stsrv) is dropped:
    test-st.sh requires it in each of the three rounds, and the line «ST
    medida alarma tras el plazo=<n> us» (dropped like the other measurements)
    must be at or after the alarm instant and less than 20 ms later.
    Also, the lines «os2: medida …» and «monitor: medida …» of the s9p image
    (OS2_MEDIDAS: the latency of the load in the loop, D-201, Spec ST, R6)
    are dropped: their values change between runs and they are reported,
    with no threshold, by scripts/latencia.py at the end of test-s9p.sh;
    s9p_comprobar.py still checks every other line of that image.
  - S10 mask (Spec S10, R1; D-83, D-211, D-212): since R1 the «os2:
    estadisticas» lines carry «tablas=<t>,<t>,<t>,<t>,<t>», every <t> being
    <active>/<retained>/<created> of one table type of memory. Tables are
    never destroyed (D-83): the retained ones stay in their free list and
    are not free frames, so the free frames depend on how many tables a run
    created at its peak. A <t> is well formed if active + retained =
    created; a malformed field keeps its raw value and differs.
      If only one of the two files has the field (the baseline out/baseline-S10
      against the instrumented run), tablas= is compared only in its format
      and dropped; vmctl=<free>,<used>,<spaces> is compared exactly.
      If both have it (out/baseline-S10-A against a later run), vmctl= becomes
      «vmctl=Σ<free + Σ retained>,<used>,<spaces>» and tablas= becomes
      «activas=<a>,<a>,<a>,<a>,<a> tablas=<formato>»: free + Σ retained,
      used, spaces and the active tables are compared exactly; retained and
      created only in their format.
    Any decrease of the free frames that the retained tables do not explain
    still differs. In COM1, the SYSINFO fields q17 (QSV_TOTPHYSMEM) and q19
    (QSV_TOTAVAILMEM), which memory derives from vmctl.stats, are compared
    only in their format (a decimal number); q18, q20 and q21 and the
    APIRET and words of the other cases are compared exactly.
  - S10 measurements (Spec S10, R3, rule added in R4; «Regresión» of the
    spec admits them): in the lines «S10P medida <name> n=<n> ns=<t>» of the
    image s10p (the cost of paging, case 7 of s10ptest) only the duration
    <t> is masked (ns=<formato>): its value changes between runs. Name, n,
    order and the number of lines (five) are compared exactly; a malformed
    line keeps its raw value and differs.
  - S10 budgets (Spec S10, R4; D-211; «Regresión» of the spec admits the new
    lines of memory with the effective budgets): memory logs once at boot
    «memoria: presupuestos pool=<p> objetos=<o> capacidad=<c> minimo=<m>
    critica=<k>,<ks> cuota=<q> resto=<r>,<rs>». The pool depends on the size
    of the root task image, like «S3 pool». The line is dropped if it is
    consistent: c = min(p, o), m <= k < c, 2 m <= ks < 2 o, q > 0, r = c - k
    and rs = 2 o - ks; otherwise it keeps its raw value and differs.
  - S10 pool of s5 (Spec S10, R5b): «S5 pool untyped=<a>/<n> bytes=<b>
    usados=<u> -> untyped=<a2> bytes=<b2> usados=<u2>» depends on the size of
    the image, like «S3 pool»; its numbers are masked if the line is well
    formed and the Untyped advances (a < a2 < n): «S5 pool untyped=<formato>
    -> untyped=<avanza>»; otherwise it keeps its raw value and differs.
  - S10 epochs (Spec S10, R5b; D-213): case 10 of s10ptest races the monitor
    against memory, so its counts change between runs. In «S10P épocas
    pid=<p> iteraciones=<n> escrituras=<a> rechazadas=<r> retenidos=<t>
    recuperados=<c> ventanas=<v>» pid and n are compared exactly and the rest
    only in their format, if a, t and c are > 0 and v >= 50; in «memoria:
    prueba de épocas pid=<p> recuperados=<c> entregados=<e> retenciones=<k>»
    (OS2_PRUEBA_EPOCA) pid exactly and the counts in their format. The late faults of DosQueryHType of that case
    («monitor: falla tardía dll=0x1 ordinal=0xe0»: X freed between the check
    and the write) are dropped; test-s10p.sh requires the rest.
  - S10 trampoline (Spec S10, R6b; recurrent): the «p0» lines of ENTRADA and
    DLLENT in COM1 hold a return address inside DOSCALLS, and every new
    remote API of DOSCALLS with a lower ordinal moves DOS_TRAMPOLINE (its
    stub comes before the trampoline; R6b: +0xC, from +0xAC to +0xB8, by the
    stub of DosQueryMem). Each one is compared as «p0 − offset of
    DOS_TRAMPOLINE in its object», the offset taken from the lxdump of
    out/guest/DOSCALLS.DLL of each run: DOSCALLS.lxdump.txt next to the
    logs, which ci.sh copies (entry 65522). The value must be equal exactly;
    it is the distance to the trampoline plus the base of the DOSCALLS object
    in that run, so a different placement of DOSCALLS also differs. If a run
    with p0 lines has no DOSCALLS.lxdump.txt or no entry 65522, the file
    differs: the rule never drops the field.
    Spec SM, R2 (D-217): the rule also covers «pila0» of «S0 HILOS.entrada»,
    the return address that DosCreateThread leaves at [ESP+0] of the new
    thread, which is DOS_THREAD_ENTRY (entry 65523) in DOSCALLS. It lies after
    the stubs like the trampoline, so every new remote API with a lower
    ordinal moves both by the same amount (R2 of SM: +0x24, from +0xE0 to
    +0x104 and from 0x1FFE0201 to 0x1FFE0225, by the stubs of DosCreateMutexSem,
    DosCloseMutexSem and DosQueryMutexSem). The same equality is required,
    and without a DOSCALLS.lxdump.txt in both runs the field differs.
  - S10 DOSCALLS offsets (Spec S10, R7; recurrent, like the p0 rule): in
    COM2, only the lines «os2: fin … eip=<x> modulo=DOSCALLS offset=<o>»
    (an exception inside DOSCALLS, for example in the stub of an API) move
    with every new remote API of DOSCALLS with a lower ordinal (R7: +0xD,
    from 0x57 to 0x64 in B-s6b, by the stub of DosResumeThread). With the
    DOSCALLS.lxdump.txt of each run, <o> (relative to the region of the
    module) becomes the object that contains it and, in that object, the
    entry with the greatest start <= <o>, the entries sorted by offset (the
    lxdump is not sorted): «offset=<ordinal>+0x<distance>», with the
    ordinals that share that start joined by commas (compared as a set),
    and eip becomes «eip=<x − o>», the base of the region, compared exactly;
    the object goes in front («offset=obj<n>:<ordinal>+0x<distance>»).
    The entry ends where the next one starts. Limitation: code that no
    entry exports, such as the trampoline after DOS_TRAMPOLINE, is
    attributed to the previous entry. The line is compared exactly, and the
    reason is printed, if a run has no lxdump, if <o> is in no object or
    after the start of the last entry of its object (its end is not known),
    and if the k-th such line of each run is in a different object.
  - S10 parallel ends (Spec S10, R9; recurrent): in the image s10w the 16
    processes of ESPERAS.EXE end at once, and the order of their ends
    depends on timing. Only in the files B-s10w*.com2.log, the pid of «os2:
    fin pid=<n> …» and of «os2: esperas liberadas pid=<n> …» is compared in
    its format (pid=<n>); the rest of those lines, their order and the
    «os2: estadisticas» lines between them are compared exactly.
    scripts/s10w_comprobar.py checks that every end is followed by the
    tokens of its own pid and that the bank goes down by 14 at every end.
  - S10 parallel probes (Spec SQ, R0): in B-s10w*.com1.log the 16 processes
    write their «S0 ESPERAS.esperas <field>=<value>» lines at once, and the
    order between processes depends on timing. Only those lines are compared
    as a multiset (sorted, at the end); every other line of COM1, and the
    values, are compared exactly and in order.
  - SM race of SEMTEST (Spec S13, R1; D-217, D-247): case carrera of
    SEMTEST.EXE (image sm) releases a mutex from 0 to 80 ms after another
    thread starts a wait of 40 ms, 200 times, so how many waits end with 0
    and how many with 640 depends on timing. Only in COM1, the values of
    «S0 SEMTEST.carrera con_0=<n>» and «… con_640=<n>» become «<variable>»
    if they are decimal numbers; a malformed value keeps its raw value and
    differs. «carrera mal=<n>» and every other line are compared exactly.
    test-sm.sh still requires con_0 + con_640 = 200, mal = 0 and both
    outcomes seen. (The same fields of SEMMTX are excluded by the rule
    «excluir variable» of test/s0/semmtx/reglas.txt.)
  - S13 lines of D-228 (Spec S13, R2; «Regresión» of the spec admits them):
    the OS/2 server logs in COM2 one line per exit routine run, «os2:
    terminacion pid=<n> modulo=<M> hmod=<h>[ interrumpida]», and «os2:
    terminacion pid=<n> rutinas=<k>» before the «os2: fin» of a process
    with exit routines. They are removed from both runs, like the S9 end
    lines, and the comparator prints how many it removed of each kind, by
    module (with interrumpida) and by count. That they are right is checked
    by the tests: s6b_comprobar.py requires the exact lines of each process
    of the image s6b (INITFAIL: its own routine after the failure, D-250, 7;
    DLLENT and DLLENTP: DLLENTA, DLLENTL and DLLENTB, the reverse of their
    initialization) and none for the others.
  - S12 (Spec S12, R6): in COM1, the lines «S0 S12ARCH.<phase>_s<k> <field>=…»
    (the segments of the writers of cases 2 and 3) are dropped: their number
    depends on the order of the chunks of the two writers (D-255, 4), and the
    rest of their values are already excluded as variables. «<phase>
    segmentos» is excluded by test/s12/s12arch/reglas.txt, and
    scripts/s12_comprobar.py checks every segment (whole chunks, positions
    and bytes). In COM2, the lines «S12N med …» of the image s12n (the
    measurement of D-256, 4) are dropped like the other measurements:
    test-s12n.sh requires the three of them and prints them, with no
    threshold. The lines «H6S med …» of the image h6s (Spec H6, R5; D-271,
    7) are dropped the same way, and so are «consola med vga …» and «H8V med
    …» of the image h8v (Spec H8, R3: per-case times in ns of the VGA
    backend; scripts/test-h8v.sh prints them, with no threshold). The lines
    «files: medida …» and «objects: medida …» of the image h9bn (Spec H9,
    «H9b», R3; D-324: the cycles of objref.open and io.read of /disk and the
    wait of objects.open) are dropped the same way; scripts/test-h9bn.sh
    prints their medians, with no threshold. The lines «time: medida tarde …»
    of the time server (I-8 of docs/incidencias.md) are dropped the same way:
    they appear only when a wait is answered late, scripts/time_comprobar.py
    checks their form and number, and scripts/ci.sh shows them as warnings.
  - H5b (Spec H5, R2; D-259, 3): in COM1 of B-h5, the values of the
    diagnostic line «hito5: esperas cero=<a> invalido=<b>» become
    «<variable>»: they depend on the scheduling (R1 gave 1/3 in its three
    runs, the close 1/3, 2/2 and 1/3). The line keeps its form: a missing
    line, a renamed field or a value that is not a number differs. a + b = 4
    is checked by scripts/h5-compare.py. The S0 rules of
    REGLAS_FUERA_DE_S0 do not cover it: they apply only to lines «S0
    <PROBE>.<case> <field>=<value>», one field per line.
  - TIEMPO in B-s6b (Spec H6b, R1; ST amendment E1, D-215; precedent of
    D-259): in COM1 of B-s6b, the values of «S0 TIEMPO.paso suma=<n>» and
    «… media_c=<n>» become «<variable>» if they are decimal numbers, as the
    single steps p01 to p20 already are by the rule «excluir variable» of
    test/s0/tiempo/reglas.txt. The dual rule excludes the sum and the mean
    since E1, because they depend on how many DosSleep(1) wake up one tick
    late, which depends on the scheduling of the host; values that depend on
    the scheduling are not compared (D-259). The median of the step is still
    compared exactly. Before H6b the sum and the mean were compared exactly
    against the baseline (Spec S10, R0: equal in three runs); in H6 and H6b
    they gave 9920, 10354 and 10416 with the same code («Temporizador en B»,
    a pending item outside H6).
  - Gate of H10d (Spec H10, H10d, section 4; D-349; approved by the user
    on 23 December 2026): only in the files B-h10dc*.com2.log, the gate
    counts what the interrupts of the host hit, so some fields change from
    run to run. The lines «monitor: compuerta progreso …» and «monitor:
    compuerta traza n=…» are removed, because their number changes too, and
    the comparator prints how many it removed from each run. In the lines
    «monitor: compuerta fin …», «H10DC caso <n> …», «monitor: compuerta
    traza inicio …», «monitor: compuerta diferencia …», «monitor: compuerta
    capturado …» and «monitor: compuerta esperado …», only the fields listed
    in COMPUERTA_VARIABLES for that kind of line become «<variable>», and
    only if their value is a decimal or a 0x hexadecimal number. A
    malformed value keeps its raw value and differs. Every other field is
    compared exactly: the error and violation counters (diferencias,
    campos, sin_pedir, ventana_activa, eip_distintos, otra_con_ventana,
    inst_dif, dif_*, campos_or, rf_ventana, rf_escrito, rf_vmcall), the
    alterations of the negative control (alteradas, rf_a), the reason of
    every trace, and the lines «H10DC caso <n> OK», «H10DC resultado igual»
    and «H10DC OK B». scripts/test-h10dc.sh and h10dctest still judge the
    counters of each run.
Any other difference, including the order of the lines, counts.
"""

import argparse
import difflib
import fnmatch
import importlib.util
import re
import sys
from pathlib import Path

RAIZ = Path(__file__).resolve().parents[1]
_spec = importlib.util.spec_from_file_location("s0_compare", RAIZ / "scripts" / "s0-compare.py")
s0 = importlib.util.module_from_spec(_spec)
_spec.loader.exec_module(s0)
REGLAS_S0 = RAIZ / "test" / "s0"

# Spec ST: variant of the S0 rules by file and probe (the program that writes the lines).
VARIANTES = {"B-s9p": {"SYSINFO": "Q31"}}

def latin1(texto):
    """A pattern with accents as lines() decodes the logs (UTF-8 bytes read as Latin-1)."""
    return texto.encode("utf-8").decode("latin-1")


# Lines dropped from COM2: S9, the new process server; ST, the time server
# and its boot lines (compensated by scripts/time_comprobar.py).
DROPPED = (
    re.compile(r"^S3 servidor proc listo$"),
    re.compile(r"^S3 servidor time listo$"),
    re.compile(r"^time: tsc hz=\d+ bootinfo_mhz=\d+ invariante=[01]$"),
    re.compile(r"^time: aviso: el contador no es invariante$"),
    re.compile(r"^time: irq pin=\d+ observada$"),
    # Spec H6 (decision of the stop of R2): an early interrupt that the IRQ
    # probe of time acknowledges and drops before the one that arrives on time
    # (with the µs measured since the correction of 2 December 2026).
    re.compile(r"^time: irq temprana descartada us=\d+$"),
    # I-8 (maintenance after D-342): the lines of late waits of time
    # (servers/time/late.h). time_comprobar.py checks their form and their
    # number, and scripts/ci.sh repeats them as warnings in its summary.
    re.compile(r"^time: medida tarde "),
    re.compile(r"^ST medida "),
    re.compile(r"^S12N med "),
    re.compile(r"^H6S med "),
    # Spec H8, R3: the measurements of the VGA backend and their case labels (h8v).
    re.compile(r"^consola med vga "),
    re.compile(r"^H8V med "),
    re.compile(r"^(files|objects): medida "),
    re.compile(r"^ST caso 7 alarma OK$"),
    re.compile(r"^(os2|monitor): medida "),
    re.compile(latin1(r"^monitor: falla tardía dll=0x1 ordinal=0xe0$")),
)

# S10, R4 (D-211): the effective budgets of memory, dropped if consistent.
PRESUPUESTOS = re.compile(r"^memoria: presupuestos pool=(\d+) objetos=(\d+) capacidad=(\d+) minimo=(\d+) "
                          r"critica=(\d+),(\d+) cuota=(\d+) resto=(\d+),(\d+)$")


# S10, R5b: the pool line of s5 and the epoch lines of case 10 of s10ptest.
S5_POOL = re.compile(r"^S5 pool untyped=(\d+)/(\d+) bytes=\d+ usados=\d+ -> untyped=(\d+) bytes=\d+ usados=\d+$")
EPOCAS = re.compile(latin1(r"^(S10P épocas pid=\d+ iteraciones=\d+) escrituras=(\d+) rechazadas=\d+ retenidos=(\d+) "
                           r"recuperados=(\d+) ventanas=(\d+)$"))
EPOCAS_MEMORIA = re.compile(latin1(r"^(memoria: prueba de épocas pid=\d+) recuperados=\d+ entregados=\d+ "
                                   r"retenciones=\d+$"))


def mascara_r5b(line):
    """S10, R5b: «S5 pool» if the Untyped advances, and the counts of the epoch lines."""
    m = S5_POOL.match(line)
    if m:
        a, n, a2 = map(int, m.groups())
        return "S5 pool untyped=<formato> -> untyped=<avanza>" if a < a2 < n else line
    m = EPOCAS.match(line)
    if m:
        bien = all(int(v) > 0 for v in m.group(2, 3, 4)) and int(m.group(5)) >= 50
        return (f"{m.group(1)} escrituras=<formato> rechazadas=<formato> retenidos=<formato> recuperados=<formato> "
                "ventanas=<formato>") if bien else line
    m = EPOCAS_MEMORIA.match(line)
    if m:
        return f"{m.group(1)} recuperados=<formato> entregados=<formato> retenciones=<formato>"
    return line


def presupuestos_coherentes(line):
    """True if line is a consistent budgets line of memory (S10, R4)."""
    m = PRESUPUESTOS.match(line)
    if not m:
        return False
    p, o, c, mn, k, ks, q, r, rs = map(int, m.groups())
    return (c == min(p, o) and mn <= k < c and 2 * mn <= ks < 2 * o and q > 0 and r == c - k
            and rs == 2 * o - ks)


# S9: new lines of the end of a process, removed and counted by kind (the
# kind keeps reason and code).
CONTADAS = (
    (re.compile(r"^proc: fin pid=\d+ (motivo=\d+ codigo=\d+)$"), "proc: fin {}"),
    (re.compile(r"^S3 eco memoria: proclife\.exit pid=\d+$"), "S3 eco memoria: proclife.exit"),
    # S13, R2 (D-228): the exit routines run and their count.
    (re.compile(r"^os2: terminacion pid=\d+ (modulo=\S+) hmod=\d+( interrumpida)?$"), "os2: terminacion {}{}"),
    (re.compile(r"^os2: terminacion pid=\d+ (rutinas=\d+)$"), "os2: terminacion {}"),
)

# S9: free bytes of the root task in «os2: estadisticas», relative to the first one.
ESTADISTICAS = re.compile(r"^(os2: estadisticas .*tareas=)(\d+)(,.*)$")

# S10: the table counters of memory in «os2: estadisticas» (D-83, D-212).
TABLAS = re.compile(r"^(os2: estadisticas vmctl=)(\d+),(\d+),(\d+) tablas=(\S+)( .*)$")


def tablas_s10(out, ambos):
    """S10 mask of «os2: estadisticas»: ambos = 1 if both files carry tablas=."""
    res = []
    for line in out:
        m = TABLAS.match(line)
        if m:
            libres, usados, espacios = (int(v) for v in m.group(2, 3, 4))
            try:
                t = [tuple(int(x) for x in g.split("/")) for g in m.group(5).split(",")]
                bien = len(t) == 5 and all(len(g) == 3 and g[0] + g[1] == g[2] for g in t)
            except ValueError:
                bien = False
            if bien and not ambos:
                line = f"{m.group(1)}{libres},{usados},{espacios}{m.group(6)}"
            elif bien:
                activas = ",".join(str(g[0]) for g in t)
                line = (f"{m.group(1)}Σ{libres + sum(g[1] for g in t)},{usados},{espacios} activas={activas} "
                        f"tablas=<formato>{m.group(6)}")
        res.append(line)
    return res


MASKS = (
    (re.compile(r"untypeds=\d+"), "untypeds=N"),
    (re.compile(r"^S3 pool .*"), "S3 pool (tamaño)"),
    (re.compile(r"T0x[0-9a-f]+|@[0-9a-f]+\]"), "<dir>"),
    # S10, R3 (rule added in R4): the duration of «S10P medida», in its format.
    (re.compile(r"^(S10P medida \S+ n=\d+ ns=)\d+$"), r"\1<formato>"),
)


def relativas(out):
    """«tareas=<bytes>» of «os2: estadisticas» as a difference from the first one (S9 mask)."""
    base = None
    res = []
    for line in out:
        m = ESTADISTICAS.match(line)
        if m:
            v = int(m.group(2))
            if base is None:
                base = v
            line = f"{m.group(1)}Δ{v - base}{m.group(3)}"
        res.append(line)
    return res


# Gate of H10d: the fields that depend on where the interrupts of the host
# fall, by kind of line (the six runs of D-349 and the run of 22 December
# 2026). Case 2 (mode 0) runs without interrupts: only the leftover rounds of
# case 1 and n_a change. In case 3 (mode 2), d16 does not change.
_RECORRIDO = ("notif", "salidas7", "notif_en_ventana", "comprobadas_a", "fuera", "medio_b", "medio_c",
              "pulsos", "rondas_a", "rondas_b", "rondas_c", "rondas_d", "ppc7", "rf_b", "rf_c", "rf_d",
              "estrictas", "rf_dentro", "rf_fuera", "rf_notif")
_RONDAS = ("rondas_a", "rondas_b", "rondas_c", "rondas_d")
_REGISTROS = ("eax", "ebx", "ecx", "edx", "esi", "edi", "ebp", "esp", "eflags", "eip")
COMPUERTA_VARIABLES = (
    (re.compile(r"^monitor: compuerta fin modo=0 "), _RONDAS),
    (re.compile(r"^monitor: compuerta fin modo=1 "), _RECORRIDO + ("d16",)),
    (re.compile(r"^monitor: compuerta fin modo=2 "), _RECORRIDO),
    (re.compile(r"^H10DC caso 1 notif="), _RECORRIDO + ("d16", "n_a")),
    (re.compile(r"^H10DC caso 2 notif="), _RONDAS + ("n_a",)),
    (re.compile(r"^H10DC caso 3 notif="), _RECORRIDO + ("n_a",)),
    (re.compile(r"^monitor: compuerta traza inicio "), ("eip", "eventos")),
    (re.compile(r"^monitor: compuerta diferencia "), ("ventana_eip", "ventana_eflags", "seguidas")),
    (re.compile(r"^monitor: compuerta (capturado|esperado) "), _REGISTROS),
)
COMPUERTA_QUITADAS = (
    (re.compile(r"^monitor: compuerta progreso "), "monitor: compuerta progreso"),
    (re.compile(r"^monitor: compuerta traza n="), "monitor: compuerta traza n="),
)


def compuerta_h10dc(out, cuenta):
    """Gate of H10d: removes the progress and trace event lines (counted in cuenta) and masks the
    fields of COMPUERTA_VARIABLES of every kind of line."""
    res = []
    for line in out:
        quitada = next((clave for patron, clave in COMPUERTA_QUITADAS if patron.match(line)), None)
        if quitada:
            cuenta[quitada] = cuenta.get(quitada, 0) + 1
            continue
        campos = next((c for patron, c in COMPUERTA_VARIABLES if patron.match(line)), ())
        if campos:
            line = re.sub(r"(?<=\s)(" + "|".join(campos) + r")=(?:0x[0-9a-f]+|\d+)(?=\s|$)",
                          r"\1=<variable>", line)
        res.append(line)
    return res


def contar(out, cuenta):
    """Removes the S9 end lines from out and adds them to cuenta by kind."""
    res = []
    for line in out:
        for patron, clave in CONTADAS:
            m = patron.match(line)
            if m:
                clave = clave.format(*(g or "" for g in m.groups()))
                cuenta[clave] = cuenta.get(clave, 0) + 1
                break
        else:
            res.append(line)
    return res


# Spec S12, R1: programs that write S0 lines but are not probes of test/s0/
# keep their rules next to their source, in <dir>/<program>/reglas.txt, with
# the same syntax. S12, R5: S12ARCH and S12VER of the s12 image.
REGLAS_FUERA_DE_S0 = {"SINKMED": RAIZ / "test" / "s11", "S12ARCH": RAIZ / "test" / "s12",
                      "S12VER": RAIZ / "test" / "s12"}


def reglas_s0(sonda, variante, cache={}):
    """(minimos, desvios, variables) of a probe, or None if it has no rules (Spec ST)."""
    clave = (sonda, variante)
    if clave not in cache:
        raiz = REGLAS_FUERA_DE_S0.get(sonda, REGLAS_S0)
        if not (raiz / sonda.lower() / "reglas.txt").is_file():
            cache[clave] = None
        else:
            cache[clave] = (s0.leer_desvios(raiz, sonda, variante, "minimo"),
                            s0.leer_desvios(raiz, sonda, variante),
                            s0.leer_variables(raiz, sonda, variante))
    return cache[clave]


# Spec S11 (R4; precision of D-221): the differences against out/baseline-S11 that
# the transfer windows cause, declared line by line with their measured value
# (test/s11/reglas-comparacion.txt). A base line that is listed is replaced by
# its declared new line; any other line must still match exactly.
REGLAS_EXACTAS = Path(__file__).resolve().parents[1] / "test" / "s11" / "reglas-comparacion.txt"


def reglas_exactas():
    """{log: {base line: new line}} of the declared differences (Spec S11)."""
    tabla = {}
    for linea in REGLAS_EXACTAS.read_text().splitlines():
        if not linea.strip() or linea.startswith("#"):
            continue
        log, resto = linea.split(" | ", 1)
        vieja, nueva = resto.split(" => ", 1)
        tabla.setdefault(log, {})[vieja] = nueva
    return tabla


# S10: SYSINFO fields compared only in their format (free memory, D-212).
SYSINFO_FORMATO = ("todo.q17", "todo.q19", "q17.valor", "q19.valor")


def sondas_com1(out, nombre):
    """COM1 with the S0 rules of minimo, desvio and excluir variable (Spec ST)."""
    variantes = VARIANTES.get(nombre.split(".")[0], {})
    pedidos = {}
    res = []
    for line in out:
        m = s0.LINEA.match(line)
        reglas = reglas_s0(m.group(1), variantes.get(m.group(1))) if m else None
        if reglas is None:
            res.append(line)
            continue
        sonda, caso, campo, valor = m.groups()
        if caso == "cabecera":
            pedidos = {}
        if campo == "pedido":
            pedidos[caso] = s0.entero(valor)
        minimos, desvios, variables = reglas
        clave = f"{caso}.{campo}"
        mn = next((r for r in minimos if fnmatch.fnmatchcase(clave, r[0])), None)
        d = next((r for r in desvios if fnmatch.fnmatchcase(clave, r[0])), None)
        v = s0.entero(valor)
        if mn is not None:
            if v is not None and pedidos.get(caso) is not None and v >= pedidos[caso]:
                valor = f"minimo({mn[2]})"
        elif d is not None:
            if valor in d[1].split("|"):
                valor = f"desvio({d[2]})"
        elif any(fnmatch.fnmatchcase(clave, p) for p in variables):
            valor = "<variable>"
        elif sonda == "SYSINFO" and clave in SYSINFO_FORMATO and valor.isdigit():
            valor = "<formato>"
        res.append(f"S0 {sonda}.{caso} {campo}={valor}")
    return res


# S10, R6b: p0 of ENTRADA and DLLENT relative to DOS_TRAMPOLINE (entry 65522 of DOSCALLS).
# Spec SM, R2: also pila0 of HILOS.entrada, the return address of a thread that
# DosCreateThread starts, which is in DOSCALLS after the stubs, like the trampoline.
P0 = re.compile(r"^(S0 (?:(?:ENTRADA|DLLENT)\.\S+ p0|HILOS\.entrada pila0)=)0x([0-9A-Fa-f]+)$")
TRAMPOLIN = re.compile(r"^entrada 65522 obj=\d+ off=([0-9A-Fa-f]+) ")


def trampolin(directorio):
    """Offset of DOS_TRAMPOLINE in its object, from DOSCALLS.lxdump.txt of a run, or None."""
    ruta = directorio / "DOSCALLS.lxdump.txt"
    if not ruta.is_file():
        return None
    for l in ruta.read_text(encoding="latin-1").split("\n"):
        m = TRAMPOLIN.match(l)
        if m:
            return int(m.group(1), 16)
    return None


def con_p0(out):
    """True if a COM1 log has p0 lines of ENTRADA or DLLENT, or the pila0 line of HILOS."""
    return any(P0.match(l) for l in out)


def p0_relativo(out, off):
    """p0 and pila0 as «value − offset of DOS_TRAMPOLINE» (S10, R6b; SM, R2)."""
    res = []
    for line in out:
        m = P0.match(line)
        if m:
            line = f"{m.group(1)}0x{int(m.group(2), 16) - off:08X}-trampolin"
        res.append(line)
    return res


# S10, R7: offsets inside DOSCALLS of «os2: fin» relative to the entry that contains them.
FIN_DOSCALLS = re.compile(r"^(os2: fin .* )eip=0x([0-9A-Fa-f]+)( modulo=DOSCALLS offset=)0x([0-9A-Fa-f]+)$")
LX_OBJETO = re.compile(r"^objeto (\d+) base=([0-9A-Fa-f]+) tamano=([0-9A-Fa-f]+) ")
LX_ENTRADA = re.compile(r"^entrada (\d+) obj=(\d+) off=([0-9A-Fa-f]+) ")


def lxdump(directorio):
    """(objects {n: (base, size)}, entries [(obj, off, ordinal)]) of DOSCALLS.lxdump.txt, or None."""
    ruta = directorio / "DOSCALLS.lxdump.txt"
    if not ruta.is_file():
        return None
    objetos, entradas = {}, []
    for l in ruta.read_text(encoding="latin-1").split("\n"):
        m = LX_OBJETO.match(l)
        if m:
            objetos[int(m.group(1))] = (int(m.group(2), 16), int(m.group(3), 16))
        m = LX_ENTRADA.match(l)
        if m and int(m.group(2)) != 0:
            entradas.append((int(m.group(2)), int(m.group(3), 16), int(m.group(1))))
    return objetos, entradas


def entrada_de(lx, off):
    """(«<ordinals>+0x<distance>», None) for the region offset off, or (None, reason)."""
    if lx is None:
        return None, "falta DOSCALLS.lxdump.txt"
    objetos, entradas = lx
    if not objetos:
        return None, "el lxdump no tiene objetos"
    piso = min(b for b, _ in objetos.values())
    obj = next((n for n, (b, t) in objetos.items() if b - piso <= off < b - piso + t), None)
    if obj is None:
        return None, f"el offset 0x{off:x} no está en ningún objeto"
    rel = off - (objetos[obj][0] - piso)
    inicios = sorted({o for n, o, _ in entradas if n == obj})
    previos = [o for o in inicios if o <= rel]
    if not previos:
        return None, f"el offset 0x{off:x} está antes de la primera entrada del objeto {obj}"
    if previos[-1] == inicios[-1]:
        return None, f"el offset 0x{off:x} está después del inicio de la última entrada del objeto {obj}"
    ordinales = sorted(o for n, i, o in entradas if n == obj and i == previos[-1])
    return f"obj{obj}:{','.join(str(o) for o in ordinales)}+0x{rel - previos[-1]:x}", None


def doscalls_relativo(out, lx, motivos):
    """«os2: fin … modulo=DOSCALLS» with eip and offset relative to their entry (S10, R7)."""
    res = []
    for line in out:
        m = FIN_DOSCALLS.match(line)
        if m:
            eip, off = int(m.group(2), 16), int(m.group(4), 16)
            ent, motivo = entrada_de(lx, off)
            if ent is None:
                motivos.append(motivo)
            else:
                line = f"{m.group(1)}eip=0x{eip - off:x}{m.group(3)}{ent}"
        res.append(line)
    return res


OBJ_DOSCALLS = re.compile(r" modulo=DOSCALLS offset=obj(\d+):")


def mismo_objeto(nombre, a, b, a_crudo, b_crudo):
    """The k-th DOSCALLS line of each run back to its raw form if their objects differ (S10, R7)."""
    ia = [i for i, l in enumerate(a_crudo) if FIN_DOSCALLS.match(l)]
    ib = [i for i, l in enumerate(b_crudo) if FIN_DOSCALLS.match(l)]
    a, b = list(a), list(b)
    for i, j in zip(ia, ib):
        oa, ob = OBJ_DOSCALLS.search(a[i]), OBJ_DOSCALLS.search(b[j])
        if oa and ob and oa.group(1) != ob.group(1):
            print(f"{nombre}: offset en DOSCALLS sin normalizar: objeto {oa.group(1)} en la base y {ob.group(1)} "
                  "en la nueva")
            a[i], b[j] = a_crudo[i], b_crudo[j]
    return a, b


# S10, R9: the pid of the ends of the parallel processes of s10w, in its format.
PID_PARALELO = re.compile(r"^(os2: (?:fin|esperas liberadas) pid=)\d+( .*)$")
PARALELOS = ("B-s10w",)
# SQ, R0: the probe lines that the 16 parallel processes of s10w write in any order.
ESPERAS_S0 = "S0 ESPERAS.esperas "


# Spec S13, R1 (D-217, D-247): the counts of carrera of SEMTEST depend on timing.
CARRERA_SEMTEST = re.compile(r"^(S0 SEMTEST\.carrera con_(?:0|640)=)(\d+)$")


# Spec S12, R6: the segments of the phases of S12ARCH, one line per field and
# segment; how many there are depends on the order of the chunks (D-255, 4).
SEGMENTO_S12 = re.compile(r"^S0 S12ARCH\.\w+_s\d+ ")


# Spec H5, R2 (D-259, 3): the values of the diagnostic line of hito5 in COM1 of B-h5.
ESPERAS_H5 = re.compile(r"^hito5: esperas cero=\d+ invalido=\d+$")
ESPERAS_H5_VARIABLE = "hito5: esperas cero=<variable> invalido=<variable>"
ARCHIVOS_H5 = ("B-h5.",)


# Spec H6b, R1 (D-215, D-259): the sum and the mean of the steps of TIEMPO in COM1 of B-s6b.
PASO_TIEMPO = re.compile(r"^(S0 TIEMPO\.paso (?:suma|media_c)=)\d+$")
ARCHIVOS_TIEMPO = ("B-s6b.",)


def paso_tiempo(out, nombre):
    """out with the values of the sum and the mean of the steps of TIEMPO as
    <variable>, if they are numbers, only in the logs of ARCHIVOS_TIEMPO."""
    if not nombre.startswith(ARCHIVOS_TIEMPO):
        return out
    return [PASO_TIEMPO.sub(r"\1<variable>", line) for line in out]


def esperas_h5(out, nombre):
    """out with the values of the well-formed diagnostic lines of hito5 as
    <variable>, only in the logs of ARCHIVOS_H5."""
    if not nombre.startswith(ARCHIVOS_H5):
        return out
    return [ESPERAS_H5_VARIABLE if ESPERAS_H5.match(line) else line for line in out]


def sin_segmentos_s12(out):
    """out without the segment lines of S12ARCH."""
    return [line for line in out if not SEGMENTO_S12.match(line)]


def carrera_semtest(out):
    """The values of con_0 and con_640 of SEMTEST.carrera as <variable>, if they are numbers."""
    return [CARRERA_SEMTEST.sub(r"\1<variable>", line) for line in out]


def sin_orden_paralelo(out):
    """The ESPERAS_S0 lines of out, sorted and moved to the end (multiset comparison)."""
    return [l for l in out if not l.startswith(ESPERAS_S0)] + sorted(l for l in out if l.startswith(ESPERAS_S0))


def lines(path, com2, tablas_ambos=False, tramp=None, lx=None, motivos=None):
    text = path.read_bytes().decode("latin-1").replace("\r", "")
    out = [line for line in text.split("\n") if line.strip()]
    if not com2:
        if tramp is not None:
            out = p0_relativo(out, tramp)
        out = sondas_com1(out, path.name)
        out = carrera_semtest(out)
        out = sin_segmentos_s12(out)
        out = esperas_h5(out, path.name)
        out = paso_tiempo(out, path.name)
        return sin_orden_paralelo(out) if path.name.startswith(PARALELOS) else out
    if com2:
        start = next((i for i, line in enumerate(out) if line.startswith("S1 OK")), 0)
        out = out[start:]
        for pattern, repl in MASKS:
            out = [pattern.sub(repl, line) for line in out]
        out = [mascara_r5b(line) for line in out]
        if path.name.startswith(PARALELOS):
            out = [PID_PARALELO.sub(r"\1<n>\2", line) for line in out]
        out = [line for line in out if not any(p.match(line) for p in DROPPED)]
        out = [line for line in out if not presupuestos_coherentes(line)]
        out = relativas(out)
        out = tablas_s10(out, tablas_ambos)
        out = doscalls_relativo(out, lx, motivos if motivos is not None else [])
    return out


def con_tablas(path):
    """True if a COM2 log has «os2: estadisticas» lines with tablas= (S10)."""
    return any(TABLAS.match(l) for l in path.read_bytes().decode("latin-1").replace("\r", "").split("\n"))


def main():
    ap = argparse.ArgumentParser(description="Compara las salidas serie de dos corridas de ci.sh --run.")
    ap.add_argument("base", type=Path)
    ap.add_argument("new", type=Path)
    ap.add_argument("--only", default="")
    args = ap.parse_args()

    files = sorted(f for f in args.base.glob("*.com[12].log") if args.only in f.name)
    if not files:
        print(f"compare-baseline: no hay archivos en {args.base} que contengan «{args.only}»")
        return 1
    differ = 0
    declaradas = reglas_exactas()
    for f in files:
        g = args.new / f.name
        if not g.exists():
            print(f"{f.name}: falta en {args.new}")
            differ += 1
            continue
        com2 = f.name.endswith(".com2.log")
        ambos = com2 and con_tablas(f) and con_tablas(g)
        if not com2 and (con_p0(lines(f, False)) or con_p0(lines(g, False))):
            ta, tb = trampolin(args.base), trampolin(args.new)
            if ta is None or tb is None:
                faltan = [str(d) for d, t in ((args.base, ta), (args.new, tb)) if t is None]
                print(f"{f.name}: líneas p0 sin DOS_TRAMPOLINE (falta DOSCALLS.lxdump.txt o su entrada 65522 en "
                      f"{', '.join(faltan)}): DIFIEREN")
                differ += 1
                continue
            a, b = lines(f, com2, ambos, ta), lines(g, com2, ambos, tb)
        elif com2:
            ma, mb = [], []
            a = lines(f, com2, ambos, lx=lxdump(args.base), motivos=ma)
            b = lines(g, com2, ambos, lx=lxdump(args.new), motivos=mb)
            for d, ms in ((args.base, ma), (args.new, mb)):
                for motivo in sorted(set(ms)):
                    print(f"{f.name}: offset en DOSCALLS sin normalizar en {d}: {motivo}")
            a, b = mismo_objeto(f.name, a, b, lines(f, com2, ambos, motivos=[]), lines(g, com2, ambos, motivos=[]))
        else:
            a, b = lines(f, com2, ambos), lines(g, com2, ambos)
        if com2:
            cuenta_a, cuenta_b = {}, {}
            a, b = contar(a, cuenta_a), contar(b, cuenta_b)
            for clave in sorted(set(cuenta_a) | set(cuenta_b)):
                regla = "líneas de D-228, S13" if clave.startswith("os2: terminacion") else "máscara de S9"
                print(f"{f.name}: quitadas «{clave}»: base {cuenta_a.get(clave, 0)}, nueva {cuenta_b.get(clave, 0)}"
                      f" ({regla})")
        if f.name.startswith("B-h10dc"):
            cuenta_a, cuenta_b = {}, {}
            a, b = compuerta_h10dc(a, cuenta_a), compuerta_h10dc(b, cuenta_b)
            for clave in sorted(set(cuenta_a) | set(cuenta_b)):
                print(f"{f.name}: quitadas «{clave}»: base {cuenta_a.get(clave, 0)}, nueva {cuenta_b.get(clave, 0)}"
                      f" (compuerta de H10d)")
        reemplazos = declaradas.get(f.name, {})
        a2 = [reemplazos.get(x, x) for x in a]
        if a2 != a:
            print(f"{f.name}: {sum(x != y for x, y in zip(a, a2))} líneas declaradas (test/s11/reglas-comparacion.txt)")
        a = a2
        # «excluir variable» (Spec ST; S12, R1): how many lines each side had replaced.
        va, vb = sum("=<variable>" in x for x in a), sum("=<variable>" in x for x in b)
        if va or vb:
            origen = "compuerta de H10d" if f.name.startswith("B-h10dc") else "reglas de las sondas"
            print(f"{f.name}: excluidas como variables: base {va}, nueva {vb} ({origen})")
        diff = list(difflib.unified_diff(a, b, f"base/{f.name}", f"nueva/{f.name}", lineterm="", n=0))
        print(f"{f.name}: {len(a)} líneas, {'iguales' if not diff else 'DIFIEREN'}")
        if diff:
            differ += 1
            print("\n".join(diff[:40]))
    print(f"compare-baseline: {len(files)} archivos, {differ} con diferencias")
    return 1 if differ else 0


if __name__ == "__main__":
    sys.exit(main())
