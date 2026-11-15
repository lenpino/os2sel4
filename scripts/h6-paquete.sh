#!/usr/bin/env bash
# Copies the ArcaOS package of hito 6 (Spec H6, R8; D-270) to the shared
# folder (scripts/s0-env.sh): H6ARCA.EXE of out/guest/ as H6.EXE, H6.CMD,
# H6-LEEME.TXT and os2char2.dll in $S0_SHARED/H6/; the S0 probes, VIOKBD32
# among them, with scripts/s0-build.sh, and os2char2.dll next to them in
# $S0_SHARED/S0/. os2char2.dll comes from out/textmode/zip/ (textmode.zip,
# checked in R1) and is copied only after its SHA-256 matches the one of the
# R1 record; it is never copied into the repository (D-270, 2).
# Usage: scripts/h6-paquete.sh
# Runs on macOS; needs the guest built (scripts/guest.sh, or scripts/ci.sh).

set -euo pipefail
source "$(dirname "$0")/common.sh"
source "$(dirname "$0")/s0-env.sh"

# docs/investigacion/s0/2026-11-14b/README.md (D-270, 1).
DLL_SHA256=855cb0d5db4eb36c20037b1878de5b54aeb9e126907d2510d718db8f8b2dc957
DLL="$ROOT/out/textmode/zip/os2char2.dll"

in_container && die "h6-paquete corre en macOS, donde está la carpeta compartida"
[ -f "$ROOT/out/guest/H6ARCA.EXE" ] || die "falta out/guest/H6ARCA.EXE (ejecute scripts/guest.sh)"
[ -f "$DLL" ] || die "falta $DLL (textmode.zip, D-270)"
[ "$(shasum -a 256 "$DLL" | cut -d' ' -f1)" = "$DLL_SHA256" ] || die "el SHA-256 de os2char2.dll no es el registrado en R1"

"$ROOT/scripts/s0-build.sh"
cp "$DLL" "$S0_SHARED/S0/os2char2.dll"
mkdir -p "$S0_SHARED/H6"
cp "$ROOT/out/guest/H6ARCA.EXE" "$S0_SHARED/H6/H6.EXE"
cp "$DLL" "$S0_SHARED/H6/os2char2.dll"
# CMD.EXE and REXX expect CR LF line ends.
sed 's/$/\r/' "$ROOT/guest/h6/H6.CMD" > "$S0_SHARED/H6/H6.CMD"
sed 's/$/\r/' "$ROOT/guest/h6/H6-LEEME.TXT" > "$S0_SHARED/H6/H6-LEEME.TXT"
rm -f "$S0_SHARED/H6/RESULTADO.TXT" "$S0_SHARED/H6/VERSION.TXT" "$S0_SHARED/H6/INFORME.TXT"
echo "h6-paquete: copiado en $S0_SHARED/H6/ y $S0_SHARED/S0/ (en ArcaOS: Y:\\H6\\H6-LEEME.TXT)"
