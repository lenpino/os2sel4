#!/usr/bin/env bash
# Prepares an ArcaOS session of Spec SG, R1, on macOS. The first session
# (docs/investigacion/sg/2026-12-28-sg-r1/arcaos.md) has no argument; the
# second one (arcaos2.md) has the argument 2, and uses SGR2.EXE, RUN2.CMD,
# Y:\SGR2 and out/discos-sg/r1b instead of the names below; the third one
# (arcaos3.md) has the argument 3, no program, RUN3.CMD, Y:\SGR3 and
# out/discos-sg/r1c, whose image scripts/sg_marca.py changes:
#   - copies out/s0/sg/SGR1.EXE, checked against the SHA-256 of
#     test/sg/SGR1.sha256, and RUN.CMD (CR LF) to $S0_SHARED/SGR1/ (Y:\SGR1);
#   - writes a fresh copy of the H9 template (test/fixtures/h9/plantilla,
#     checked against its SHA-256) to out/discos-sg/r1/e.img with its VMDK
#     descriptor e.vmdk. It refuses an existing out/discos-sg/r1.
# Usage: scripts/sg_r1.sh [2|3]

set -euo pipefail
source "$(dirname "$0")/common.sh"
source "$(dirname "$0")/s0-env.sh"

in_container && die "sg_r1: se ejecuta en macOS, no en el contenedor"
case "${1:-1}" in
1) P=SGR1 RUN=RUN.CMD DISK="$ROOT/out/discos-sg/r1" ;;
2) P=SGR2 RUN=RUN2.CMD DISK="$ROOT/out/discos-sg/r1b" ;;
3) P=SGR3 RUN=RUN3.CMD DISK="$ROOT/out/discos-sg/r1c" ;;
*) die "sg_r1: uso: scripts/sg_r1.sh [2|3]" ;;
esac
EXE="$ROOT/out/s0/sg/$P.EXE"
DEST="$S0_SHARED/$P"
[ "$P" = SGR3 ] || [ -f "$EXE" ] || die "sg_r1: falta $EXE (scripts/s0-build.sh)"
[ -e "$DISK" ] && die "sg_r1: $DISK ya existe; no se sobrescribe"
[ -e "$DEST" ] && die "sg_r1: $DEST ya existe; no se sobrescribe"
[ "$P" = SGR3 ] || (cd "$(dirname "$EXE")" && shasum -a 256 -c "$ROOT/test/sg/$P.sha256") || die "sg_r1: $P.EXE no es el registrado"

mkdir -p "$DEST" "$DISK"
[ "$P" = SGR3 ] || cp "$EXE" "$DEST/"
sed 's/$/\r/' "$ROOT/test/sg/$RUN" > "$DEST/$RUN"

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
[ "$P" != SGR3 ] || python3 "$ROOT/scripts/sg_marca.py" "$DISK/e.img"
echo "sg_r1: archivos en $DEST; disco en $DISK"
