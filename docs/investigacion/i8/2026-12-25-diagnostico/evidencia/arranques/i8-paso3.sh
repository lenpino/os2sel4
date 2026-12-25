#!/usr/bin/env bash
# Step 3 of the bounded diagnosis of I-8: ten boots in B of h7, s12n, h10cn and
# h10dc, each image built once, its SHA-256 checked before each boot, and the
# COM1, COM2 and vmware.log of every boot kept.
cd /Users/lenpino/os2sel4
D=out/i8-paso3
mkdir -p $D
L=$D/corridas.log
: > $L
for t in h7 s12n h10cn h10dc; do
    echo "== build B $t" >> $L
    scripts/build.sh B $t > $D/build-$t.log 2>&1 || { echo "build falla $t" >> $L; exit 1; }
    (shasum -a 256 out/B-$t/kernel.elf32 out/B-$t/roottask.elf out/B-$t/os2sel4.iso) > $D/$t-sha256.txt
    for i in $(seq 1 10); do
        B=$D/$t/arranque-$(printf %02d $i)
        mkdir -p $B
        if ! shasum -a 256 -c --quiet $D/$t-sha256.txt > $B/sha256-control.txt 2>&1; then
            echo "SHA-256 distinto antes del arranque $i de $t" >> $L; exit 1
        fi
        echo "sha256 igual" >> $B/sha256-control.txt
        date '+%Y-%m-%dT%H:%M:%S' > $B/inicio.txt
        echo "== test-$t B arranque $i" >> $L
        scripts/test-$t.sh B > $B/test.txt 2>&1 </dev/null; rc=$?
        echo "rc=$rc" | tee -a $L > $B/rc.txt
        date '+%Y-%m-%dT%H:%M:%S' > $B/fin.txt
        tr -d '\r' < out/B-$t/serial.log > $B/com2.log 2>/dev/null
        cp out/B-$t/com1.log $B/com1.log 2>/dev/null
        cp out/B-$t/vm/vmware.log $B/vmware.log 2>/dev/null || echo "sin vmware.log" >> $L
        grep -a '^time: medida tarde' $B/com2.log | sed "s|^|$t $i: |" >> $L
    done
done
echo FIN >> $L
