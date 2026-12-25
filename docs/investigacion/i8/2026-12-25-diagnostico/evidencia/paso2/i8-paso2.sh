#!/usr/bin/env bash
cd /Users/lenpino/os2sel4
L=out/i8-paso2-corridas.log
: > $L
for spec in "B carga 3" "B reposo 3" "A carga 1" "A reposo 1"; do
    set -- $spec
    echo "== build $1 i8 $2" >> $L
    scripts/build.sh $1 i8 $2 > out/i8-build-$1-$2-oficial.log 2>&1 || { echo "build falla $1 $2" >> $L; exit 1; }
    for i in $(seq 1 $3); do
        echo "== test-i8 $1 $2 corrida $i" >> $L
        scripts/test-i8.sh $1 $2 >> $L 2>&1; echo "rc=$?" >> $L
    done
done
echo FIN >> $L
