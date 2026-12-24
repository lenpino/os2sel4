#!/usr/bin/env bash
# The break key and the protocol interrupt by the generated code (Spec H10,
# H10d, d2, part 1c; D-348): text.break_subscribe, text.break_take with the
# notification of the key, and interrupt.raise and interrupt.clear of
# console, pipes and time, driven by the test personality h10dnper on the
# native client h10dnc (test/h10dn/README.md). Keys by QMP in A and by the
# VNC of the VM on 127.0.0.1 in B.
#
# Usage: scripts/test-h10dn.sh A|B
# Requires scripts/build.sh <config> h10dn. scripts/ci.sh --run runs it in A
# and B, an explicit exception of the maintenance before H10e (Spec H10, «Maintenance before H10e», section 2).

set -euo pipefail
source "$(dirname "$0")/common.sh"

case "${1:-}" in A|B) ;; *) die "uso: scripts/test-h10dn.sh A|B" ;; esac
exec "$ROOT/scripts/h10c_correr.sh" h10dn "$1"
