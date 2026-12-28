#!/usr/bin/env bash
# Prepares the ArcaOS session of Spec SG, R1
# (docs/investigacion/sg/2026-12-28-sg-r1/arcaos.md), on macOS:
#   - copies out/s0/sg/SGR1.EXE, checked against the SHA-256 of
#     test/sg/SGR1.sha256, and RUN.CMD (CR LF) to $S0_SHARED/SGR1/ (Y:\SGR1);
#   - writes a fresh copy of the H9 template (test/fixtures/h9/plantilla,
#     checked against its SHA-256) to out/discos-sg/r1/e.img with its VMDK
#     descriptor e.vmdk. It refuses an existing out/discos-sg/r1.
# Usage: scripts/sg_r1.sh

set -euo pipefail
source "$(dirname "$0")/common.sh"
source "$(dirname "$0")/s0-env.sh"

in_container && die "sg_r1: se ejecuta en macOS, no en el contenedor"
EXE="$ROOT/out/s0/sg/SGR1.EXE"
DEST="$S0_SHARED/SGR1"
DISK="$ROOT/out/discos-sg/r1"
[ -f "$EXE" ] || die "sg_r1: falta $EXE (scripts/s0-build.sh)"
[ -e "$DISK" ] && die "sg_r1: $DISK ya existe; no se sobrescribe"
[ -e "$DEST" ] && die "sg_r1: $DEST ya existe; no se sobrescribe"
(cd "$(dirname "$EXE")" && shasum -a 256 -c "$ROOT/test/sg/SGR1.sha256") || die "sg_r1: SGR1.EXE no es el registrado"

mkdir -p "$DEST" "$DISK"
cp "$EXE" "$DEST/"
sed 's/$/\r/' "$ROOT/test/sg/RUN.CMD" > "$DEST/RUN.CMD"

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
    sys.exit("sg_r1: la plantilla no tiene el SHA-256 registrado")
(disk / "e.img").write_bytes(img)
if h9a.vmdk(disk / "e.img", disk / "e.vmdk") != 0:
    sys.exit(1)
print(f"sg_r1: {disk / 'e.img'} sha256={got}")
PY
echo "sg_r1: archivos en $DEST; disco en $DISK"
