#!/usr/bin/env bash
# The native client of Spec SG (R2 and R3; D-352; D-101): remove, stat, rename and set through
# files and io, without the facade, in A and B (test/sgn/README.md).
#
# Usage: scripts/test-sgn.sh A|B
# Requires the image of scripts/build.sh A|B sgn. Run A before B, so that B
# compares both manifests.

set -euo pipefail
source "$(dirname "$0")/common.sh"

CONFIG=${1:-}
case "$CONFIG" in A|B) ;; *) die "uso: scripts/test-sgn.sh A|B" ;; esac
exec "$ROOT/scripts/sgn_correr.sh" "$CONFIG"
