#!/usr/bin/env bash
# Local verification in one step (Spec SP, R0; D-145, D-185).
#
# Usage: scripts/ci.sh [--run]
#   (no options)  in the container: host tests (including the static
#                 portability rule, the kal42 naming rule and stubgen) and
#                 the builds of every image of A and B. From macOS it re-runs
#                 itself there automatically. Required before every commit
#                 that closes a requirement.
#   --run         on macOS: the container steps (each script re-runs itself
#                 there) and then the integration tests in A (QEMU) and B
#                 (VMware Fusion). Required when closing a spec.
#
# Steps:
#   test-host   scripts/test-host.sh
#   build-A     scripts/build.sh A with the variants s1, s3, s5, s7, s8, s9, st
#               and s10n
#   build-B     scripts/build.sh B with the variants s1, s3, s4, s5, s6b, s7,
#               s8, s9, s9p, st, s10, s10n, s10p, s10a and s10w
#   run-A       test-s3, test-s5, test-s7, test-s8, test-s9, test-st and
#               test-s10n in A (--run only)
#   run-B       test-s3, test-s4, test-s5, test-s6b, test-s7, test-s8, test-s9,
#               test-s9p, test-st, test-s10, test-s10n, test-s10p,
#               test-s10a and test-s10w in B (--run only)
# Spec S9 added the native image s9 (R5) and the parallel OS/2 image s9p (R7);
# Spec ST, the native image st (R4); Spec S10, the OS/2 image s10 and the
# native image s10n (R1), the paging image s10p (R2) and the exhaustion
# image s10a (R4) and the parallel image of DosWaitThread s10w (R8).
#
# Stops at the first failure. The output of each step goes to
# out/ci/<step>.log; with --run, the COM1 and COM2 logs of every test are
# copied to out/ci/serial/<config>-<suite>.com1.log and .com2.log. At the end
# it prints one line per step («ci: <step> ok|falla|omitido <seconds>») and
# «ci: OK» or «ci: FALLA». Exits with 0 only if every step passed.

set -euo pipefail
source "$(dirname "$0")/common.sh"

RUN=0
case "${1:-}" in
    "") container_exec "$0" "$@" ;;
    --run) in_container && die "--run corre en macOS (QEMU con hvf y VMware Fusion)"; RUN=1 ;;
    *) die "opción desconocida «$1» (use --run u omítala)" ;;
esac

VARIANTS_A=(s1 s3 s5 s7 s8 s9 st s10n)
VARIANTS_B=(s1 s3 s4 s5 s6b s7 s8 s9 s9p st s10 s10n s10p s10a s10w)
TESTS_A=(s3 s5 s7 s8 s9 st s10n)
TESTS_B=(s3 s4 s5 s6b s7 s8 s9 s9p st s10 s10n s10p s10a s10w)

STEPS=(test-host build-A build-B)
[ "$RUN" = 1 ] && STEPS+=(run-A run-B)

CI_DIR="$ROOT/out/ci"
rm -rf "$CI_DIR"
mkdir -p "$CI_DIR"

# The steps run inside «if run_step», where bash ignores set -e: every command
# that can fail returns explicitly.
step_test_host() { "$ROOT/scripts/test-host.sh"; }

step_build() {
    local config=$1 variant; shift
    for variant in "$@"; do
        echo "== scripts/build.sh $config $variant"
        if [ "$variant" = s1 ]; then
            "$ROOT/scripts/build.sh" "$config" || return 1
        else
            "$ROOT/scripts/build.sh" "$config" "$variant" || return 1
        fi
    done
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
        "$ROOT/scripts/test-$suite.sh" "$config" </dev/null || {
            cp "$img/com1.log" "$CI_DIR/serial/$config-$suite.com1.log" 2>/dev/null || true
            cp "$img/serial.log" "$CI_DIR/serial/$config-$suite.com2.log" 2>/dev/null || true
            return 1
        }
        cp "$img/com1.log" "$CI_DIR/serial/$config-$suite.com1.log"
        cp "$img/serial.log" "$CI_DIR/serial/$config-$suite.com2.log"
    done
}

run_step() {
    case "$1" in
        test-host) step_test_host ;;
        build-A) step_build A "${VARIANTS_A[@]}" ;;
        build-B) step_build B "${VARIANTS_B[@]}" ;;
        run-A) step_run A "${TESTS_A[@]}" ;;
        run-B) step_run B "${TESTS_B[@]}" ;;
    esac
}

declare -a SUMMARY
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
done

printf '%s\n' "${SUMMARY[@]}" | tee "$CI_DIR/resumen.txt"
if [ "$failed" = 1 ]; then
    echo "ci: FALLA" | tee -a "$CI_DIR/resumen.txt"
    exit 1
fi
echo "ci: OK" | tee -a "$CI_DIR/resumen.txt"
