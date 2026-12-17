#!/usr/bin/env bash
# Ten boots of scripts/test-s6b.sh B with the same image (no rebuild).
# Usage: medir-s6b.sh <destination dir> <file with the expected SHA-256>
set -uo pipefail
ROOT=~/os2sel4
DEST=$1
SHA=$2
VMRUN="/Applications/VMware Fusion.app/Contents/Library/vmrun"
mkdir -p "$DEST"
cd "$ROOT"

estado() {
    echo "fecha=$(date '+%Y-%m-%dT%H:%M:%S')"
    echo "uptime=$(uptime)"
    echo "procesos (top 6 por CPU):"
    ps -Ao pid,pcpu,comm -r | sed -n 2,7p
    echo "virtualbox_runningvms=[$(VBoxManage list runningvms 2>/dev/null | tr '\n' ' ')]"
    echo "arcaos=$(VBoxManage showvminfo 'ArcaOS 5.0.8' --machinereadable 2>/dev/null | grep '^VMState=')"
    echo "vmrun_list=[$("$VMRUN" list 2>/dev/null | tr '\n' ' ')]"
}

for i in $(seq -w 1 10); do
    R="$DEST/corrida-$i"
    mkdir -p "$R"
    (cd out/B-s6b && shasum -a 256 kernel.elf kernel.elf32 roottask.elf os2sel4.iso) > "$R/sha256.txt"
    if ! diff <(grep -v lxdump "$SHA") "$R/sha256.txt" > "$R/sha256-diff.txt"; then
        echo "corrida $i: la imagen no coincide con los SHA-256 guardados" | tee "$R/ABORTADA"
        exit 3
    fi
    estado > "$R/antes.txt"
    rc=0
    scripts/test-s6b.sh B </dev/null > "$R/test-s6b.txt" 2>&1 || rc=$?
    estado > "$R/despues.txt"
    echo "$rc" > "$R/rc.txt"
    for f in com1.log serial.log com1.log.intento1 serial.log.intento1; do
        [ -f "out/B-s6b/$f" ] && cp -p "out/B-s6b/$f" "$R/$f"
    done
    rm -f out/B-s6b/*.intento1
    echo "corrida $i rc=$rc $(tr -d '\r' < "$R/com1.log" | grep -E 'S0 TIEMPO\.sleep50 (antes|despues|dif)=' | tr '\n' ' ')"
done
