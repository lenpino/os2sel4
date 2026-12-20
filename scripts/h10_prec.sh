#!/usr/bin/env bash
# Prepares the ArcaOS session before H10c (Spec H10, «ArcaOS session before
# H10c (consolidated list)»), on macOS, after scripts/guest.sh and
# scripts/s0-build.sh:
#   - copies the probes of out/s0/h10pc/ (with their DLL directories),
#     H10KID.EXE of out/s0/h10/ (the child of H10PIPE2 and of H10SH) and
#     H10SH.EXE of out/guest/ to $S0_SHARED/H10PC/ (Y:\H10PC in the VM), with
#     SHA256.TXT (CR LF);
#   - writes a fresh copy of the H9 template (test/fixtures/h9/plantilla,
#     checked against its SHA-256) to out/discos-h10/prec/e.img with its VMDK
#     descriptor e.vmdk. It refuses an existing out/discos-h10/prec.
# The binaries are the existing ones: run it only after checking them.
# The session instructions are docs/investigacion/h10/2026-12-20-pre-h10c/arcaos.md.
# Usage: scripts/h10_prec.sh

set -euo pipefail
source "$(dirname "$0")/common.sh"
source "$(dirname "$0")/s0-env.sh"

in_container && die "h10_prec: se ejecuta en macOS, no en el contenedor"
DEST="$S0_SHARED/H10PC"
DISK="$ROOT/out/discos-h10/prec"
P="$ROOT/out/s0/h10pc"
REC="$ROOT/out/h10-prec"
DIRS="MA MB1 MB2 MC1 MC2 MD ME ME2 MF MS"
for f in "$ROOT/out/guest/H10SH.EXE" "$ROOT/out/s0/h10/H10KID.EXE" "$P/H10SIG2.EXE" "$P/MS/H10MS.DLL"; do
    [ -f "$f" ] || die "h10_prec: falta $f (scripts/guest.sh y scripts/s0-build.sh)"
done
[ -e "$DISK" ] && die "h10_prec: $DISK ya existe; no se sobrescribe"

rm -rf "$DEST"
mkdir -p "$DEST" "$REC"
cp "$P"/*.EXE "$ROOT/out/s0/h10/H10KID.EXE" "$ROOT/out/guest/H10SH.EXE" "$DEST/"
for d in $DIRS; do
    mkdir -p "$DEST/$d"
    cp "$P/$d"/*.DLL "$DEST/$d/"
done
(cd "$DEST" && shasum -a 256 *.EXE */*.DLL) > "$REC/sha256-sesion.txt"
sed 's/$/\r/' "$REC/sha256-sesion.txt" > "$DEST/SHA256.TXT"
cat "$REC/sha256-sesion.txt"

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
    sys.exit("h10_prec: la plantilla no tiene el SHA-256 registrado")
(disk / "e.img").write_bytes(img)
if h9a.vmdk(disk / "e.img", disk / "e.vmdk") != 0:
    sys.exit(1)
print(f"h10_prec: {disk / 'e.img'} sha256={got}")
PY
echo "h10_prec: archivos en $DEST; disco en $DISK"
