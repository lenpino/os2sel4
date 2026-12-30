#!/usr/bin/env bash
# Prepares the ArcaOS session of R3 of Spec H10SH (section 7), on macOS, after
# scripts/guest.sh and scripts/s0-build.sh:
#   - copies to $S0_SHARED/H10R3/ (Y:\H10R3 in the VM) H10SH.EXE 0.2,
#     H10KID.EXE, H10VOL.EXE, H10CB.EXE and G1\H10DA.DLL, checked against
#     test/h10/r3/binarios.sha256; the scripts SESION.TXT, S4.TXT and S5.TXT;
#     RUN1.CMD and RUN2.CMD; B.TXT; and the files of the keyboard part,
#     GRANDE.TXT (1 MB) and UNO\. Text files go with CR LF;
#   - writes a fresh copy of the H9 template (checked against its SHA-256) to
#     out/discos-h10sh/r3/e.img, with its VMDK descriptor e.vmdk.
# It refuses to replace an existing folder or disk. The instructions of the
# session are docs/investigacion/h10sh/2026-12-30-r3/arcaos.md.
# Usage: scripts/h10sh_r3.sh

set -euo pipefail
source "$(dirname "$0")/common.sh"
source "$(dirname "$0")/s0-env.sh"

in_container && die "h10sh_r3: se ejecuta en macOS, no en el contenedor"
DEST="$S0_SHARED/H10R3"
DISK="$ROOT/out/discos-h10sh/r3"
R1="$ROOT/docs/investigacion/h10/2026-12-17-r1/arcaos/salida"
[ -d "$S0_SHARED" ] || die "h10sh_r3: no existe la carpeta compartida $S0_SHARED"
[ -e "$DISK" ] && die "h10sh_r3: $DISK ya existe; no se sobrescribe"
[ -e "$DEST" ] && die "h10sh_r3: $DEST ya existe; no se sobrescribe"
(cd "$ROOT/out" && shasum -a 256 -c "$ROOT/test/h10/r3/binarios.sha256") \
    || die "h10sh_r3: un binario falta o no es el registrado (scripts/guest.sh y scripts/s0-build.sh)"

mkdir -p "$DEST/G1" "$DEST/F/SUB" "$DEST/UNO" "$DISK"
cp "$ROOT/out/guest/H10SH.EXE" "$ROOT/out/s0/h10/H10KID.EXE" "$ROOT/out/s0/h10/H10VOL.EXE" \
    "$ROOT/out/s0/h10cb/H10CB.EXE" "$DEST/"
cp "$ROOT/out/s0/h10/g1/H10DA.DLL" "$DEST/G1/"
cp "$ROOT/out/s0/h10/H10KID.EXE" "$DEST/F/SUB/"
cp "$R1/SESION.TXT" "$R1/B.TXT" "$ROOT/test/h10t/S4.TXT" "$ROOT/test/h10t/S5.TXT" "$DEST/"
for f in RUN1.CMD RUN2.CMD; do
    sed 's/$/\r/' "$ROOT/test/h10/r3/$f" > "$DEST/$f"
done

python3 - "$ROOT" "$DISK" "$DEST" <<'PY'
import hashlib
import sys
from pathlib import Path

root, disk, dest = map(Path, sys.argv[1:])
sys.path.insert(0, str(root / "scripts"))
import h10  # noqa: E402
import h9a_plantilla as h9a  # noqa: E402

(dest / "GRANDE.TXT").write_bytes(h10.grande(16384))
for ruta, datos in h10.ctrlc_archivos().items():
    if ruta.startswith("CTRLC\\UNO\\"):
        (dest / "UNO" / ruta.rsplit("\\", 1)[1]).write_bytes(datos)
img, expected = h9a.leer_plantilla(root / "test/fixtures/h9/plantilla")
got = hashlib.sha256(img).hexdigest()
if got != expected:
    sys.exit("h10sh_r3: la plantilla no tiene el SHA-256 registrado")
(disk / "e.img").write_bytes(img)
if h9a.vmdk(disk / "e.img", disk / "e.vmdk") != 0:
    sys.exit(1)
print(f"h10sh_r3: {disk / 'e.img'} sha256={got}")
PY
(cd "$DEST" && find . -type f | sed 's|^\./||' | LC_ALL=C sort | tr '\n' '\0' | xargs -0 shasum -a 256) > "$DISK/sha256-sesion.txt"
echo "h10sh_r3: $(wc -l < "$DISK/sha256-sesion.txt" | tr -d ' ') archivos en $DEST; disco en $DISK"
