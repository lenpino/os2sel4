#!/usr/bin/env bash
# Line input of the console with io.read of the native client (Spec H10,
# H10c, criterion 4; D-347, 9; D-101), by the message and by the window, in
# A and B (test/h10cn/README.md). Keys by QMP in A and by the VNC of the VM
# on 127.0.0.1 in B.
#
# Usage: scripts/test-h10cn.sh A|B
# Requires scripts/build.sh A|B h10cn. Run by scripts/ci.sh --run in A and B
# since the maintenance after H10c (an explicit exception, Spec H10,
# «Maintenance after H10c», item 1).

set -euo pipefail
source "$(dirname "$0")/common.sh"

CONFIG=${1:-}
case "$CONFIG" in A|B) ;; *) die "uso: scripts/test-h10cn.sh A|B" ;; esac
exec "$ROOT/scripts/h10c_correr.sh" h10cn "$CONFIG"
