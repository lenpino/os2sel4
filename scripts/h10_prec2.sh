#!/usr/bin/env bash
# Prepares the second ArcaOS session before H10c (Spec H10, «ArcaOS session
# before H10c»; docs/investigacion/h10/2026-12-21-pre-h10c-2/), on macOS,
# after scripts/guest.sh and scripts/s0-build.sh:
#   - copies the probes of out/s0/h10pc2/, with H10XD.EXE and MA/H10MA.DLL of
#     out/s0/h10pc/ (used by H10EXE3), H10KID.EXE of out/s0/h10/ and
#     H10SH.EXE of out/guest/, to $S0_SHARED/H10PC2/ (Y:\H10PC2 in the VM),
#     with SHA256.TXT (CR LF);
#   - writes a fresh copy of the H9 template (test/fixtures/h9/plantilla,
#     checked against its SHA-256) to out/discos-h10/prec2/e.img with its
#     VMDK descriptor e.vmdk. It refuses an existing out/discos-h10/prec2.
# The binaries are the existing ones: run it only after checking them.
# Usage: scripts/h10_prec2.sh

set -euo pipefail
source "$(dirname "$0")/common.sh"
source "$(dirname "$0")/s0-env.sh"

in_container && die "h10_prec2: se ejecuta en macOS, no en el contenedor"
DEST="$S0_SHARED/H10PC2"
DISK="$ROOT/out/discos-h10/prec2"
P2="$ROOT/out/s0/h10pc2"
P="$ROOT/out/s0/h10pc"
REC="$ROOT/out/h10-prec2"
for f in "$ROOT/out/guest/H10SH.EXE" "$ROOT/out/s0/h10/H10KID.EXE" "$P2/H10SIG3.EXE" "$P2/H10XW.EXE" \
    "$P/H10XD.EXE" "$P/MA/H10MA.DLL"; do
    [ -f "$f" ] || die "h10_prec2: falta $f (scripts/guest.sh y scripts/s0-build.sh)"
done
[ -e "$DISK" ] && die "h10_prec2: $DISK ya existe; no se sobrescribe"

rm -rf "$DEST"
mkdir -p "$DEST/MA" "$REC"
cp "$P2"/*.EXE "$P/H10XD.EXE" "$ROOT/out/s0/h10/H10KID.EXE" "$ROOT/out/guest/H10SH.EXE" "$DEST/"
cp "$P/MA/H10MA.DLL" "$DEST/MA/"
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
    sys.exit("h10_prec2: la plantilla no tiene el SHA-256 registrado")
(disk / "e.img").write_bytes(img)
if h9a.vmdk(disk / "e.img", disk / "e.vmdk") != 0:
    sys.exit(1)
print(f"h10_prec2: {disk / 'e.img'} sha256={got}")
PY
echo "h10_prec2: archivos en $DEST; disco en $DISK"
