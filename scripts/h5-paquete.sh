#!/usr/bin/env bash
# Copies the ArcaOS package of hito 5 (Spec H5, R2) to $S0_SHARED/H5/
# (scripts/s0-env.sh): HITO5.EXE and HITO5.DLL of out/guest/ and HITO5.CMD.
# Usage: scripts/h5-paquete.sh
# Runs on macOS; needs the guest built (scripts/guest.sh, or scripts/ci.sh).

set -euo pipefail
source "$(dirname "$0")/common.sh"
source "$(dirname "$0")/s0-env.sh"

in_container && die "h5-paquete corre en macOS, donde está la carpeta compartida"
for f in HITO5.EXE HITO5.DLL; do
    [ -f "$ROOT/out/guest/$f" ] || die "falta out/guest/$f (ejecute scripts/guest.sh)"
done
mkdir -p "$S0_SHARED/H5"
cp "$ROOT/out/guest/HITO5.EXE" "$ROOT/out/guest/HITO5.DLL" "$S0_SHARED/H5/"
# CMD.EXE and REXX expect CR LF line ends.
sed 's/$/\r/' "$ROOT/guest/hito5/HITO5.CMD" > "$S0_SHARED/H5/HITO5.CMD"
echo "h5-paquete: copiado en $S0_SHARED/H5/ (en ArcaOS: Y:, carpeta H5, HITO5.CMD)"
