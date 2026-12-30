#!/usr/bin/env bash
# Local verification in one step (Spec SP, R0; D-145, D-185).
#
# Usage: scripts/ci.sh [--run] [--limpio] [--previa] [--commit REV]
#                      [--aceptar ID=REASON]...
#   (no options)  in the container: host tests (including the static
#                 portability rule, the kal42 naming rule and stubgen) and
#                 the builds of every image of A and B. From macOS it re-runs
#                 itself there automatically. Required before every commit
#                 that closes a requirement.
#   --run         on macOS: the container steps (each script re-runs itself
#                 there) and then the integration tests in A (QEMU) and B
#                 (VMware Fusion). Required when closing a spec.
#   --limpio      the builds start from scratch
#                 (scripts/build.sh --limpio). The baseline of each spec and
#                 the closing run use it (D-245); without it the builds are
#                 incremental. Before the first step it also deletes the
#                 generated code of out/gen and the build directory of every
#                 suite that scripts/test-host.sh runs (the OUT of its
#                 Makefile), so every step builds from scratch (D-245, 7).
#   --previa      only checks the conditions of the run and ends
#   --commit REV  the run is blocked if HEAD is not REV
#   --aceptar ID=REASON  runs without the condition ID, if
#                 scripts/preflight.toml allows it; the reason goes to the
#                 summary
#
# Before the first step, scripts/preflight.py checks the conditions of
# scripts/preflight.toml (sources, old builds, machine, tools): on the host
# and in the container. If one that blocks does not hold, nothing starts,
# out/ci stays as it was, the script says what was found and how to solve it,
# and it exits with 3. The reports are out/previa/*.json, copied to out/ci/.
#
# Steps:
#   test-host   scripts/test-host.sh
#   build-A     scripts/build.sh A with the variants s1, s3, s5, s7, s8, s9, st,
#               s10n, s11n, s12n, h6s, h8v, h8t, h9a, h9bn, h9cn, h10bn and
#               h10cn
#   build-B     scripts/build.sh B with the variants s1, s3, s4, s5, s6b, s7,
#               s8, s9, s9p, st, s10, s10n, s10p, s10a, s10w, sm, s13, s11,
#               s11n, s12, s12n, h5, n4, h6s, h6, h6b, h6ba, h6bm, h6bk, h7,
#               h7m, h7b, h8i, h9a, h9b, h9bn, h9c, h9cn, h10a, h10b, h10bn,
#               h10c and h10cn; then
#               scripts/check-os2-link.sh (I-7: os2 links without
#               OS2_ESTADISTICAS, in a build directory of its own)
#   analisis    scripts/check-analisis.sh (Spec SQ, R2; D-231, D-238): gcc
#               -fanalyzer and cppcheck over the own code of the images and of
#               the host tests, with an exception list each; it needs the two
#               previous steps. Prints one line per tool, in the summary too.
#   arquitectura  scripts/check-arquitectura.sh (Spec SQ, R4; D-232): the rules
#               of docs/reglas-arquitectura.toml over the CMakeLists.txt files
#               and the sources, with their exceptions inside the same file.
#               It only reads text. Prints one line, in the summary too.
#   run-A       test-s3, test-s5, test-s7, test-s8, test-s9, test-st, test-s10n,
#               test-s11n, test-s12n, test-h6s, test-h8v, test-h8t, test-h9a,
#               test-h9bn, test-h9cn, test-h10bn, test-h10cn and test-h10dn
#               in A
#               (--run only; test-h10bn and the build of h10bn: an explicit
#               exception of the maintenance after H10b; test-h10cn and the
#               build of h10cn: an explicit exception of the maintenance after
#               H10c; test-h10dn and the build of h10dn: an explicit exception
#               of the maintenance before H10e, Spec H10, «Maintenance before
#               H10e», section 2)
#   run-B       test-s3, test-s4, test-s5, test-s6b, test-s7, test-s8, test-s9,
#               test-s9p, test-st, test-s10, test-s10n, test-s10p,
#               test-s10a, test-s10w, test-sm, test-s13, test-s11, test-s11n,
#               test-s12, test-s12n, test-h5, test-h6s, test-h6, test-h6b,
#               test-h6ba, test-h6bk, test-h7, test-h7b, test-h8i, test-h9a,
#               test-h9b, test-h9bn, test-h9c, test-h9cn, test-h10a,
#               test-h10b, test-h10bn, test-h10c, test-h10cn, test-h10dc,
#               test-h10dn, test-h10de, test-h10t and test-h10 in B
#               (--run only; test-h10a and the build of h10a: an explicit
#               exception of D-343, precision of 18 December 2026; test-h10b,
#               test-h10bn and the builds of h10b and h10bn: an explicit
#               exception of the maintenance after H10b, Spec H10, closing of
#               H10b; test-h10bn runs in B after A, so that B compares the
#               manifests of both; test-h10c, test-h10cn and the builds of
#               h10c and h10cn: an explicit exception of the maintenance after
#               H10c, Spec H10, «Maintenance after H10c», item 1; their keys
#               go by QMP in A and by the VNC of the VM on 127.0.0.1 in B;
#               test-h10dc and the build of h10dc: the gate of H10d, Spec H10,
#               H10d, section 4, with its three cases, so that the three
#               rules of RF of D-349 and their negative controls run at every
#               closing of a spec, as approved by the user on 22 December
#               2026; test-h10dn, test-h10de and the builds of h10dn and
#               h10de: an explicit exception of the maintenance before H10e,
#               Spec H10, «Maintenance before H10e», section 2; test-h10t and
#               the build of h10t: an explicit exception of D-350 (5), round
#               e1 of H10e; test-h10, its automatic part only, and the
#               build of h10: an explicit exception of D-350 (5), round e2
#               of H10e; h10ds and the demonstration by hand stay out)
# Spec S9 added the native image s9 (R5) and the parallel OS/2 image s9p (R7);
# Spec ST, the native image st (R4); Spec S10, the OS/2 image s10 and the
# native image s10n (R1), the paging image s10p (R2) and the exhaustion
# image s10a (R4) and the parallel image of DosWaitThread s10w (R8); Spec SM,
# the mutex image sm (R4); Spec S13, the image of the termination of DLLs s13
# (R3); Spec S11, the image of the sink server s11 (R0) and the native image s11n (R4);
# Spec S12, the image of the files server s12 (R2, with its programs in R5) and
# the native image s12n (R5); Spec H5, the acceptance image of hito 5 h5 (H5b,
# R1) and the N4 image n4 (H5b, R3), which is only built: test-n4.sh has no
# acceptance criterion (D-258, 4) and is not part of run-B. Spec H6 added the
# text session image h6s (R5), in A and B, and the acceptance image h6 (R8), in B.
# Spec H6b added the image of the dual LDT probe h6b (R3), in B; its test
# joins run-B once the ArcaOS reference exists (stop of R3). R6 added the
# image of the test of the segmented ABI h6ba and the measurement image h6bm,
# in B. R7 added the image of the dual VIOKBD h6bk, in B. Since R8 the tests
# of h6b, h6ba and h6bk are part of run-B; h6bm is not, because it measures
# performance and depends on the environment. Spec H7 added the image of the
# dual ABREEXE h7 (R1), in B, part of run-B, and R2 the measurement image
# h7m, in B, which is not part of run-B, like h6bm (scripts/test-h7m.sh).
# Spec H7b (R1) added the image of the exceptions of DOSCALLS h7b, in B, part
# of run-B. Spec H8 added the VGA text image h8v (R3), in A, part of build-A
# and run-A since R4, and the PS/2 keyboard image h8t (R4), in A, part of
# build-A and run-A.
# R5 added the interactive image h8i, in B, built in build-B. Since the
# maintenance after H8 (pending 16), the automatic phase of its test
# (scripts/test-h8i.sh B: keys by VNC on 127.0.0.1 checked by COM2, and the
# captures) is part of run-B; the manual demonstration (--manual) is not.
# Spec H9 (H9a, R3) added the image h9a, in A and B, part of build-A,
# build-B, run-A and run-B: scripts/test-h9a.sh rebuilds the disk image from
# the template and boots h9a twice on it. H9b (R3) added the OS/2 image h9b,
# in B, and the native image h9bn, in A and B, part of the four steps:
# scripts/test-h9b.sh and scripts/test-h9bn.sh rebuild the disk image from the
# template, run the manifest of H9b, check that the image did not change and
# contrast the manifests with the ArcaOS oracle and with each other (h9b
# runs before h9bn in B, so that test-h9bn.sh B contrasts the three).
# H9c (R3) added the OS/2 image h9c, in B, and the native image h9cn, in A
# and B, part of the four steps: scripts/test-h9c.sh runs h9c over the
# template (two boots), disk W and disk X, and scripts/test-h9cn.sh h9cn over
# the template (two boots); the host checker runs on every image written
# (h9c runs before h9cn in B, so that test-h9cn.sh B contrasts the three
# manifests). Since H9c R3 files mounts disk read/write in h9b and h9bn too
# (D-334, 12).
#
# Spec SQ, R1 (D-231): all own code, including the code generated by stubgen,
# already builds with -Wall -Wextra -Werror (the seL4 build options for the
# images, the CFLAGS of every Makefile in test/), so the build and test-host
# steps double as the warnings check. The kernel, sel4runtime and Open Watcom
# are out of scope.
#
# Stops at the first failure. The output of each step goes to
# out/ci/<step>.log; with --run, the COM1 and COM2 logs of every test are
# copied to out/ci/serial/<config>-<suite>.com1.log and .com2.log. At the end
# it prints one line per step («ci: <step> ok|falla|omitido <seconds>») and
# «ci: OK» or «ci: FALLA». Exits with 0 only if every step passed,
# with 1 if a step failed and with 3 if the run was blocked before starting.
#
# I-8 (maintenance after D-342): after run-A and run-B, every line
# «time: medida tarde …» of the COM2 logs of the step (a wait of the time
# server answered late, servers/time/late.h) is repeated in the summary as
# «aviso: <config>-<suite>.com2.log: <line>». It does not make the step fail,
# and scripts/compare-baseline.py drops it.
#
# I-2 (maintenance after D-342): the tests that use scripts/h6s_puente.py
# leave its timing file, puente-tiempos.txt, in their image folder; it is
# copied to out/ci/serial/<config>-<suite>.puente-tiempos.txt, also when the
# test fails. compare-baseline.py only reads .com1.log and .com2.log.
#
# I-8: after every test of B, passed or failed, out/B-<suite>/vm/vmware.log
# is copied to out/ci/serial/B-<suite>.vmware.log. If it is missing, the
# line «aviso: falta out/B-<suite>/vm/vmware.log (I-8)» goes to the summary
# and the result of the test does not change. These logs are not versioned
# whole: only the excerpts needed, without personal paths.

set -euo pipefail
source "$(dirname "$0")/common.sh"

RUN=0
LIMPIO=()
SOLO_PREVIA=0
PREVIA=()   # the options that scripts/preflight.py also takes
ARGS=("$@")
while [ $# -gt 0 ]; do
    case "$1" in
        --run) in_container && die "--run corre en macOS (QEMU con hvf y VMware Fusion)"; RUN=1; PREVIA+=(--run) ;;
        --limpio) LIMPIO=(--limpio); PREVIA+=(--limpio) ;;
        --previa) SOLO_PREVIA=1 ;;
        --commit | --aceptar)
            [ $# -ge 2 ] || die "$1 requiere un valor"
            PREVIA+=("$1" "$2"); shift ;;
        *) die "opción desconocida «$1» (use --run, --limpio, --previa, --commit, --aceptar u omítalas)" ;;
    esac
    shift
done
set -- ${ARGS[@]+"${ARGS[@]}"}

# The conditions of a valid run (scripts/preflight.toml). Outside the container
# the ones of the container are checked too, before anything else runs: with
# --run here; without it, by this same script when it runs again in there.
PREVIA=(python3 -I scripts/preflight.py ${PREVIA[@]+"${PREVIA[@]}"})
(cd "$ROOT" && "${PREVIA[@]}") || exit $?
if [ "$RUN" = 1 ]; then
    container_run "${PREVIA[@]}" || exit $?
else
    container_exec "$0" "$@"
fi
[ "$SOLO_PREVIA" = 0 ] || exit 0

VARIANTS_A=(s1 s3 s5 s7 s8 s9 st s10n s11n s12n h6s h8v h8t h9a h9bn h9cn h10bn h10cn h10dn)
VARIANTS_B=(s1 s3 s4 s5 s6b s7 s8 s9 s9p st s10 s10n s10p s10a s10w sm s13 s11 s11n s12 s12n h5 n4 h6s h6 h6b h6ba h6bm h6bk h7 h7m h7b h8i h9a h9b h9bn h9c h9cn h10a h10b h10bn h10c h10cn h10dc h10dn h10de h10t h10)
TESTS_A=(s3 s5 s7 s8 s9 st s10n s11n s12n h6s h8v h8t h9a h9bn h9cn h10bn h10cn h10dn)
TESTS_B=(s3 s4 s5 s6b s7 s8 s9 s9p st s10 s10n s10p s10a s10w sm s13 s11 s11n s12 s12n h5 h6s h6 h6b h6ba h6bk h7 h7b h8i h9a h9b h9bn h9c h9cn h10a h10b h10bn h10c h10cn h10dc h10dn h10de h10t h10)

STEPS=(test-host build-A build-B analisis arquitectura)
[ "$RUN" = 1 ] && STEPS+=(run-A run-B)

CI_DIR="$ROOT/out/ci"
rm -rf "$CI_DIR"
mkdir -p "$CI_DIR"
for f in "$ROOT"/out/previa/*.json; do cp "$f" "$CI_DIR/previa-$(basename "$f")"; done

# D-245, 7: --limpio also starts the host tests from scratch. Their build
# directories are the OUT of the Makefile of every suite of test-host.sh; the
# test DLL, out/guest and out/tools are already rebuilt from scratch every time.
if [ ${#LIMPIO[@]} -gt 0 ]; then
    suites=$(sed -n 's|^make -s -C "\$ROOT/\(test/[a-z0-9]*\)" run$|\1|p' "$ROOT/scripts/test-host.sh")
    [ -n "$suites" ] || die "no se encontraron los conjuntos de scripts/test-host.sh"
    for suite in $suites; do
        dir=$(sed -n 's|^OUT ?= \$(RAIZ)/\(out/[A-Za-z0-9_-]*\)$|\1|p' "$ROOT/$suite/Makefile")
        [ -n "$dir" ] || die "$suite/Makefile no declara «OUT ?= \$(RAIZ)/out/...»"
        rm -rf "${ROOT:?}/$dir"
    done
    rm -rf "$ROOT/out/gen"
fi

# The steps run inside «if run_step», where bash ignores set -e: every command
# that can fail returns explicitly.
step_test_host() { "$ROOT/scripts/test-host.sh"; }

step_analisis() { "$ROOT/scripts/check-analisis.sh"; }
step_arquitectura() { "$ROOT/scripts/check-arquitectura.sh"; }

step_build() {
    local config=$1 variant; shift
    for variant in "$@"; do
        echo "== scripts/build.sh $config $variant"
        if [ "$variant" = s1 ]; then
            "$ROOT/scripts/build.sh" ${LIMPIO[@]+"${LIMPIO[@]}"} "$config" || return 1
        else
            "$ROOT/scripts/build.sh" ${LIMPIO[@]+"${LIMPIO[@]}"} "$config" "$variant" || return 1
        fi
    done
    # Maintenance after H9 (I-7): os2 links without OS2_ESTADISTICAS.
    if [ "$config" = B ]; then
        "$ROOT/scripts/check-os2-link.sh" || return 1
    fi
}

# I-2: the timing file of scripts/h6s_puente.py, in the tests that use the
# bridge (h6s, h6 and h6bk), whether the test passed or failed.
copiar_tiempos() {
    [ -f "$1/puente-tiempos.txt" ] && cp "$1/puente-tiempos.txt" "$CI_DIR/serial/$2.puente-tiempos.txt"
    return 0
}

# I-8: the log of VMware Fusion of a test of B, whether it passed or failed,
# because every build of the image deletes out/B-<suite> with its vm folder.
# Without the file it prints a warning and the result of the test stays.
copiar_vmware() {
    [ "$1" = B ] || return 0
    if [ -f "$2/vm/vmware.log" ]; then
        cp "$2/vm/vmware.log" "$CI_DIR/serial/B-$3.vmware.log"
    else
        echo "aviso: falta out/B-$3/vm/vmware.log (I-8)"
    fi
    return 0
}

# Runs the integration tests of a configuration and keeps their serial logs.
step_run() {
    local config=$1 suite img; shift
    mkdir -p "$CI_DIR/serial"
    # Spec S10, R6b: the entries of DOSCALLS of this run, for compare-baseline.py.
    cp "$ROOT/out/guest/DOSCALLS.lxdump.txt" "$CI_DIR/serial/DOSCALLS.lxdump.txt"
    for suite in "$@"; do
        echo "== scripts/test-$suite.sh $config"
        img="$ROOT/out/$config-$suite"
        rm -f "$img"/*.intento1 "$img/puente-tiempos.txt"
        "$ROOT/scripts/test-$suite.sh" "$config" </dev/null || {
            # The first failed attempt of a checker that was run again (conservar_intento).
            for f in "$img"/*.intento1; do
                [ -f "$f" ] && cp "$f" "$CI_DIR/serial/$config-$suite.$(basename "$f")"
            done
            cp "$img/com1.log" "$CI_DIR/serial/$config-$suite.com1.log" 2>/dev/null || true
            cp "$img/serial.log" "$CI_DIR/serial/$config-$suite.com2.log" 2>/dev/null || true
            copiar_tiempos "$img" "$config-$suite"
            copiar_vmware "$config" "$img" "$suite"
            return 1
        }
        cp "$img/com1.log" "$CI_DIR/serial/$config-$suite.com1.log"
        cp "$img/serial.log" "$CI_DIR/serial/$config-$suite.com2.log"
        copiar_tiempos "$img" "$config-$suite"
        copiar_vmware "$config" "$img" "$suite"
    done
}

# I-8: the lines of late waits in the COM2 logs of a configuration.
avisos_tarde() {
    local f
    for f in "$CI_DIR/serial/$1"-*.com2.log; do
        [ -f "$f" ] || continue
        { tr -d '\r' < "$f" | grep -a '^time: medida tarde ' || true; } | sed "s|^|aviso: $(basename "$f"): |"
    done
}

run_step() {
    case "$1" in
        test-host) step_test_host ;;
        build-A) step_build A "${VARIANTS_A[@]}" ;;
        build-B) step_build B "${VARIANTS_B[@]}" ;;
        analisis) step_analisis ;;
        arquitectura) step_arquitectura ;;
        run-A) step_run A "${TESTS_A[@]}" ;;
        run-B) step_run B "${TESTS_B[@]}" ;;
    esac
}

declare -a SUMMARY
while IFS= read -r line; do
    SUMMARY+=("$line")
done < <(cat "$ROOT"/out/previa/*.resumen)
failed=0
for step in "${STEPS[@]}"; do
    if [ "$failed" = 1 ]; then
        SUMMARY+=("ci: $step omitido 0")
        continue
    fi
    echo "== ci: $step (salida en out/ci/$step.log)"
    start=$SECONDS
    if run_step "$step" > "$CI_DIR/$step.log" 2>&1; then
        SUMMARY+=("ci: $step ok $((SECONDS - start))")
    else
        SUMMARY+=("ci: $step falla $((SECONDS - start))")
        failed=1
        echo "--- últimas líneas de out/ci/$step.log"
        tail -n 30 "$CI_DIR/$step.log"
    fi
    # The one-line result of each checker of the step (Spec SQ).
    while IFS= read -r line; do
        SUMMARY+=("$line")
    done < <(grep -E '^(fanalyzer|cppcheck|sanitizadores|arquitectura): (ok|FALLA)' "$CI_DIR/$step.log" || true)
    case "$step" in
        run-A | run-B)
            while IFS= read -r line; do
                SUMMARY+=("$line")
            done < <(avisos_tarde "${step#run-}")
            while IFS= read -r line; do
                SUMMARY+=("$line")
            done < <(grep -a '^aviso: falta out/B-.*/vm/vmware.log' "$CI_DIR/$step.log" || true)
            ;;
    esac
done

printf '%s\n' "${SUMMARY[@]}" | tee "$CI_DIR/resumen.txt"
if [ "$failed" = 1 ]; then
    echo "ci: FALLA" | tee -a "$CI_DIR/resumen.txt"
    echo "Si la causa no es el producto (equipo, fuentes, caché, dependencia), agregue a"
    echo "scripts/preflight.toml la condición que la habría detectado antes de empezar."
    exit 1
fi
echo "ci: OK" | tee -a "$CI_DIR/resumen.txt"
