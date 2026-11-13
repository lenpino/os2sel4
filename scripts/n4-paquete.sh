#!/usr/bin/env bash
# Copies the ArcaOS package of N4 (Spec H5, R3 of H5b; D-258) to
# $S0_SHARED/N4/ (scripts/s0-env.sh): WDUMP.EXE, EXE2BIN.EXE and WTOUCH.EXE,
# taken from $WATCOM/binp/ of the container (Open Watcom of toolchain.lock;
# they are not versioned), and test/n4/N4.CMD.
# Usage: scripts/n4-paquete.sh
# Runs on macOS; prints the SHA-256 of every program it copies.

set -euo pipefail
source "$(dirname "$0")/common.sh"
source "$(dirname "$0")/s0-env.sh"

in_container && die "n4-paquete corre en macOS, donde está la carpeta compartida"
TMP="out/tmp/n4"
rm -rf "${ROOT:?}/$TMP"
mkdir -p "$ROOT/$TMP"
# The names in uppercase, as the startup list of the n4 image uses them.
container_run sh -c "for f in wdump exe2bin wtouch; do cp \"\$WATCOM/binp/\$f.exe\" \"$TMP/\$(echo \$f | tr a-z A-Z).EXE\" || exit 1; done"
mkdir -p "$S0_SHARED/N4"
cp "$ROOT/$TMP"/WDUMP.EXE "$ROOT/$TMP"/EXE2BIN.EXE "$ROOT/$TMP"/WTOUCH.EXE "$S0_SHARED/N4/"
# CMD.EXE and REXX expect CR LF line ends.
sed 's/$/\r/' "$ROOT/test/n4/N4.CMD" > "$S0_SHARED/N4/N4.CMD"
(cd "$S0_SHARED/N4" && shasum -a 256 WDUMP.EXE EXE2BIN.EXE WTOUCH.EXE)
echo "n4-paquete: copiado en $S0_SHARED/N4/ (en ArcaOS: Y:, carpeta N4, N4.CMD)"
