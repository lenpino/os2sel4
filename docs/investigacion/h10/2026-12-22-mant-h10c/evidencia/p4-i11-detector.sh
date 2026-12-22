#!/usr/bin/env bash
# I-11 (maintenance after H10c): runs the failure detector of
# scripts/test-s10p.sh, as it is at the commit REV, on a COM2 log whose last
# line was cut on purpose before its LF. The functions «completas» (if REV
# has it) and «fallo» are taken from that version of the script, and
# «sin_presupuestos» from scripts/common.sh of the same commit; nothing boots.
#
# Usage: i11-detector.sh REV
# Prints «detector: falla: <line>» if the detector reports a failure, or
# «detector: sin falla»; exits with 1 in the first case.

set -euo pipefail
REV=${1:?uso: i11-detector.sh REV}
ROOT=$(git rev-parse --show-toplevel)
TMP=$(mktemp -d)
trap 'rm -rf "$TMP"' EXIT

funciones() {
    # Every top-level function «name() {» ... «}» named in $2 of the file $1.
    awk -v nombres="$2" '
        BEGIN { n = split(nombres, v, " "); for (i = 1; i <= n; i++) quiero[v[i]] = 1 }
        /^[a-z_]+\(\) \{/ { f = $1; sub(/\(\)/, "", f); dentro = (f in quiero) }
        dentro { print }
        dentro && /^}/ { dentro = 0 }
    ' "$1"
}

git -C "$ROOT" show "$REV:scripts/test-s10p.sh" > "$TMP/test-s10p.sh"
git -C "$ROOT" show "$REV:scripts/common.sh" > "$TMP/common.sh"
{
    funciones "$TMP/common.sh" "sin_presupuestos"
    funciones "$TMP/test-s10p.sh" "completas fallo"
} > "$TMP/detector.sh"

# The log: the six servers ready and the first cases, with CR LF as COM2
# writes them, and the line «monitor: paginación tid=2 ...» cut after
# «monitor: p», as in the first attempt of the closing run of the
# maintenance after H10b (docs/incidencias.md, I-11).
printf 'S3 servidor time listo\r\nS3 servidor memory listo\r\nS3 servidor objects listo\r\nS3 servidor proc listo\r\nS3 servidor console listo\r\nS3 servidor os2 listo\r\nS10P caso 1 OK\r\nmonitor: p' > "$TMP/serial.log"

# shellcheck source=/dev/null
source "$TMP/detector.sh"
f=$(fallo "$TMP/serial.log")
if [ -n "$f" ]; then
    echo "detector: falla: $f"
    exit 1
fi
echo "detector: sin falla"

# Control: the cut line, once complete, is excluded as before, and a complete
# «monitor: x» line after it is still reported.
printf 'aginación tid=2 cr0=0x80000011 cr3=0xf4008000 cr4=0x10\r\nmonitor: x\r\n' >> "$TMP/serial.log"
f=$(fallo "$TMP/serial.log")
[ "$f" = "monitor: x" ] || { echo "detector: no detecta la línea completa «monitor: x» (obtuvo «$f»)"; exit 1; }
echo "detector: detecta la línea completa «monitor: x»"
