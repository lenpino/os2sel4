#!/bin/sh
# Runs the programs of this directory. Usage: run.sh <directory of the programs>
OUT=$1
RC=0
for p in 0 1 2 3; do
    ("$OUT/test_interleave-O2" $p 4 || echo FAILED) > "$OUT/part-$p.log" 2>&1 &
done
wait
for p in 0 1 2 3; do
    ("$OUT/test_random-O2" $((p * 500 + 1)) 500 || echo FAILED) > "$OUT/part-$((p + 4)).log" 2>&1 &
done
wait
("$OUT/test_interleave" 3 11 || echo FAILED) > "$OUT/part-8.log" 2>&1 &
("$OUT/test_random" 5000 60 || echo FAILED) > "$OUT/part-9.log" 2>&1 &
wait
for p in 0 1 2 3 4 5 6 7 8 9; do
    cat "$OUT/part-$p.log"
    grep -q FAILED "$OUT/part-$p.log" && RC=1
done
"$OUT/test_server" || RC=1
"$OUT/test_server-O2" > /dev/null || RC=1
"$OUT/test_random-O2" serial | diff expected/serial.txt - || RC=1
"$OUT/test_rename-O2" | diff expected/rename.txt - || RC=1
"$OUT/test_rename-O2" held | diff expected/rename.txt - || RC=1
[ $RC = 0 ] && echo "filesrv: the answers and the writes are those of before Spec SR, R2"
exit $RC
