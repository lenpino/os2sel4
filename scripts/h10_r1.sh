#!/usr/bin/env bash
# Prepares the ArcaOS session of H10 R1 (Spec H10, R1, items 3 and 4), on
# macOS, after scripts/guest.sh and scripts/s0-build.sh:
#   - copies H10SH.EXE, the probes of out/s0/h10/ and test/h10/SESION.TXT
#     (with CR LF) to $S0_SHARED/H10R1/ (Y:\H10R1 in the VM), with SHA256.TXT;
#   - writes a fresh copy of the H9 template (test/fixtures/h9/plantilla,
#     checked against its SHA-256) to out/discos-h10/r1/e.img with its VMDK
#     descriptor e.vmdk. It refuses an existing out/discos-h10/r1.
# The session instructions are docs/investigacion/h10/2026-12-17-r1/arcaos.md.
# Usage: scripts/h10_r1.sh

set -euo pipefail
source "$(dirname "$0")/common.sh"
source "$(dirname "$0")/s0-env.sh"

in_container && die "h10_r1: se ejecuta en macOS, no en el contenedor"
DEST="$S0_SHARED/H10R1"
DISK="$ROOT/out/discos-h10/r1"
P="$ROOT/out/s0/h10"
for f in "$ROOT/out/guest/H10SH.EXE" "$P/H10KID.EXE" "$P/g1/H10DA.DLL" "$P/g2/H10DA.DLL"; do
    [ -f "$f" ] || die "h10_r1: falta $f (scripts/guest.sh y scripts/s0-build.sh)"
done
[ -e "$DISK" ] && die "h10_r1: $DISK ya existe; no se sobrescribe"

rm -rf "$DEST"
mkdir -p "$DEST/G1" "$DEST/G2"
cp "$ROOT/out/guest/H10SH.EXE" "$P"/H10*.EXE "$DEST/"
cp "$P/g1/H10DA.DLL" "$DEST/G1/"
cp "$P/g2/H10DA.DLL" "$DEST/G2/"
sed 's/$/\r/' "$ROOT/test/h10/SESION.TXT" > "$DEST/SESION.TXT"
(cd "$DEST" && shasum -a 256 *.EXE G1/H10DA.DLL G2/H10DA.DLL SESION.TXT) > "$ROOT/out/h10-r1/sha256-sesion.txt"
sed 's/$/\r/' "$ROOT/out/h10-r1/sha256-sesion.txt" > "$DEST/SHA256.TXT"
cat "$ROOT/out/h10-r1/sha256-sesion.txt"

mkdir -p "$DISK"
python3 - "$ROOT" "$DISK" <<'PY'
import hashlib
import sys
from pathlib import Path

root, disk = Path(sys.argv[1]), Path(sys.argv[2])
sys.path.insert(0, str(root / "scripts"))
import h9a_plantilla as h9a  # noqa: E402

img, expected = h9a.leer_plantilla(root / "test/fixtures/h9/plantilla")
got = hashlib.sha256(img).hexdigest()
if got != expected:
    sys.exit("h10_r1: la plantilla no tiene el SHA-256 registrado")
(disk / "e.img").write_bytes(img)
if h9a.vmdk(disk / "e.img", disk / "e.vmdk") != 0:
    sys.exit(1)
print(f"h10_r1: {disk / 'e.img'} sha256={got}")
PY
echo "h10_r1: archivos en $DEST; disco en $DISK"
