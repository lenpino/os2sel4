#!/usr/bin/env bash
# Prepares the ArcaOS sessions of the integrated test of H10b (Spec H10,
# H10b; D-344, 7; test/h10bi/README.md), on macOS, after scripts/s0-build.sh.
#
# Usage:
#   scripts/h10bi_arcaos.sh preparar   session 1: copies H10KID.EXE of
#       out/s0/h10/ to $S0_SHARED/H10BI/ (Y:\H10BI in the VM) with
#       SHA256.TXT, and writes a fresh copy of the H9 template to
#       out/discos-h10bi/arcaos/e.img with its VMDK descriptor. It refuses an
#       existing out/discos-h10bi/arcaos.
#   scripts/h10bi_arcaos.sh chkdsk     session 2: copies the disk that
#       os2sel4 left after boot 2 (out/discos-h10bi/h10bi-B.img) to
#       out/discos-h10bi/chkdsk/e.img with its VMDK descriptor, for CHKDSK.
#       It refuses an existing out/discos-h10bi/chkdsk.
# The instructions of both sessions are in docs/investigacion/h10/
# 2026-12-20-h10b/arcaos.md.

set -euo pipefail
source "$(dirname "$0")/common.sh"
source "$(dirname "$0")/s0-env.sh"

in_container && die "h10bi_arcaos: se ejecuta en macOS, no en el contenedor"
DISCOS="$ROOT/out/discos-h10bi"
case "${1:-}" in
    preparar)
        DEST="$S0_SHARED/H10BI"
        D="$DISCOS/arcaos"
        KID="$ROOT/out/s0/h10/H10KID.EXE"
        [ -f "$KID" ] || die "h10bi_arcaos: falta $KID (scripts/s0-build.sh)"
        [ -e "$D" ] && die "h10bi_arcaos: $D ya existe; no se sobrescribe"
        rm -rf "$DEST"
        mkdir -p "$DEST" "$D"
        cp "$KID" "$DEST/"
        (cd "$DEST" && shasum -a 256 H10KID.EXE) | tee "$D/sha256-sesion.txt"
        sed 's/$/\r/' "$D/sha256-sesion.txt" > "$DEST/SHA256.TXT"
        python3 -I "$ROOT/scripts/h10bi.py" plantilla "$D/e.img"
        echo "h10bi_arcaos: archivos en $DEST; disco en $D"
        ;;
    chkdsk)
        D="$DISCOS/chkdsk"
        [ -f "$DISCOS/h10bi-B.img" ] || die "h10bi_arcaos: falta $DISCOS/h10bi-B.img (scripts/test-h10bi.sh B)"
        [ -e "$D" ] && die "h10bi_arcaos: $D ya existe; no se sobrescribe"
        mkdir -p "$D"
        cp "$DISCOS/h10bi-B.img" "$D/e.img"
        python3 -I "$ROOT/scripts/h9_imagen.py" vmdk "$D/e.img" "$D/e.vmdk" > /dev/null
        echo "h10bi_arcaos: $D/e.img sha256=$(shasum -a 256 "$D/e.img" | cut -d' ' -f1)"
        ;;
    *) die "uso: scripts/h10bi_arcaos.sh preparar|chkdsk" ;;
esac
