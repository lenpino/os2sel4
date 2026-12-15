#!/usr/bin/env bash
# Link check of the os2 server without OS2_ESTADISTICAS (maintenance after
# H9, I-7 of docs/incidencias.md). Every image that builds os2 defines that
# macro today; without it, os2 did not link, because the generated client
# stubs call objclient_forget of kal42_objclient. This script configures the
# image h9b of B in a build directory of its own, out/build-check-os2-link,
# with KAL42_NO_STATS_CHECK=ON (CMakeLists.txt), and builds only the
# target os2. It builds no product image. It needs the generated code of
# out/gen-h9b (scripts/build.sh B h9b). Exits with 0 if os2 links.
#
# Usage: scripts/check-os2-link.sh
# Runs in the container; from macOS it re-runs itself there.

set -euo pipefail
source "$(dirname "$0")/common.sh"
container_exec "$0" "$@"

GEN="$ROOT/out/gen-h9b"
[ -d "$GEN/client" ] || die "falta out/gen-h9b; ejecute scripts/build.sh B h9b"
BUILD_DIR="$ROOT/out/build-check-os2-link"
rm -rf "$BUILD_DIR"
cmake -S "$ROOT" -B "$BUILD_DIR" -G Ninja \
    -DCMAKE_TOOLCHAIN_FILE="$ROOT/kernel/seL4/gcc.cmake" \
    -DCROSS_COMPILER_PREFIX= \
    -DOS2SEL4_IMAGE=h9b \
    -DOS2SEL4_GEN="$GEN" \
    -DKAL42_NO_STATS_CHECK=ON \
    -C "$ROOT/configs/B.cmake" > "$BUILD_DIR.log" 2>&1
# The compile command of servers/os2/os2.c must not define the macro.
# Without a pipe into grep -q (BUG-015): the commands go to a variable first.
comandos=$(ninja -C "$BUILD_DIR" -t commands os2)
case "$(printf '%s\n' "$comandos" | grep 'servers/os2/os2\.c' || true)" in
    *OS2_ESTADISTICAS*) die "os2 conserva OS2_ESTADISTICAS en ${BUILD_DIR#"$ROOT"/}" ;;
esac
if ninja -C "$BUILD_DIR" os2 >> "$BUILD_DIR.log" 2>&1; then
    echo "enlace de os2 sin OS2_ESTADISTICAS: ok (imagen h9b, B)"
else
    grep -m3 "undefined reference\|error:" "$BUILD_DIR.log" || true
    echo "enlace de os2 sin OS2_ESTADISTICAS: FALLA (salida en ${BUILD_DIR#"$ROOT"/}.log)"
    exit 1
fi
