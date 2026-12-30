#!/usr/bin/env bash
# Host tests of S2 (R8): stubgen and the test DLL, Python tests and C tests of
# the generated code; since S6a, also the LX parser; since S5, the memory
# arenas and flags (since S8, in lib/os2mem/, plus the memory server
# reservations), and since S4, lib/guestmem and the monitor. Since S8 (R1),
# the C tests of the generated code use the example IDL of test/host/ejemplo/
# besides idl/ and api/. Since S6b (R0), the static portability rule, and
# (R3) the OS/2 process loading of lib/os2exec/. Since SP (R1), the Python
# tests of the rule (test/host/test_portability.py). Since S9 (R3), the state
# machine of proc (test/proc/). Since ST, lib/clock (test/clock/, R1), the
# bank of deferred replies (test/srvloop/, R3) and the deadline queue of time
# (test/time/, R3); since its amendment E1, the tick grid of the OS/2
# personality (test/os2tick/, R1). Since SK (R4), the kal42 naming rule and
# its Python tests (test/host/test_kal42.py). Since SQ (R3), every test
# Makefile builds with ASan and UBSan (test/host/test_sanitizadores.py).
# Since H9a (R2), the block contract and the partition (test/bloques/); since
# H9a (R3), the ATA PIO backend over a simulated device (test/ata/); since
# H9b (R1), the SHA-256 of the H9b manifest (test/h9b/), and (R2) the FAT16
# PFS and the error path of pfs.h (test/files/test_fat16.c). Since H9c (R2),
# the FAT16 consistency checker (test/comprobador/) and the writing of the
# FAT16 PFS (test/files/test_fat16_escritura.c). Since H10d (approved by the
# user on 23 December 2026), the normalization of the gate of H10d in
# compare-baseline.py over the logs of D-349 (test/host/test_compare_baseline.py),
# and (step 2c of d1, D-348) the interruption protocol over the real cores of
# console, pipes and time with every order of the messages (test/h10d/).
# Since Spec SC (R1), the sectors that each request of the FAT16 PFS moves
# (test/files/test_fat16_sectors.c); (R2) what it keeps between requests
# (test_fat16_state.c) and that its writes are those of before
# (test_fat16_same_writes.c).
# Exits with code 0 if every test passes.
# Usage: scripts/test-host.sh
# Runs in the container; from macOS it re-runs itself there automatically.

set -euo pipefail
source "$(dirname "$0")/common.sh"
container_exec "$0" "$@"

echo "== regla de portabilidad (Spec S6b, R0; D-145)"
"$ROOT/scripts/check-portability.sh"

echo "== regla de nombres kal42 (Spec SK, R4; D-214)"
"$ROOT/scripts/check-kal42.sh"

echo "== stubgen y DOSCALLS.DLL de prueba"
"$ROOT/scripts/stubgen.sh"

echo "== pruebas de Python (tools/stubgen/tests)"
PYTHONDONTWRITEBYTECODE=1 python3 -m unittest discover -s "$ROOT/tools/stubgen/tests"

echo "== pruebas de Python (test/host): recorte de COM1 de S7, comparación de S0 y de la compuerta de H10d, regla de portabilidad y modelo de D-213"
PYTHONDONTWRITEBYTECODE=1 python3 -m unittest discover -s "$ROOT/test/host" -p 'test_*.py'

echo "== pruebas en C (test/host): IDL de ejemplo y código generado de idl/ y api/"
make -s -C "$ROOT/test/host" run

echo "== parser LX (test/lx, Spec S6a): ASan, UBSan y autonomía"
make -s -C "$ROOT/test/lx" run

echo "== reservas del servidor de memoria (test/memory, Spec S8): ASan, UBSan y autonomía"
make -s -C "$ROOT/test/memory" run

echo "== política de memoria OS/2 (test/os2mem, Specs S5 y S8): arenas, flags y DosAllocMem con ASan, UBSan y autonomía"
make -s -C "$ROOT/test/os2mem" run

echo "== carga de procesos OS/2 (test/os2exec, Spec S6b): registro, invariancia, importaciones, rechazos y mutaciones con ASan, UBSan y autonomía"
make -s -C "$ROOT/test/os2exec" run

echo "== máquina de estados de proc (test/proc, Spec S9): ASan, UBSan y autonomía"
make -s -C "$ROOT/test/proc" run

echo "== banco de respuestas diferidas (test/srvloop, Specs S9 y ST): defer.c con ASan y UBSan"
make -s -C "$ROOT/test/srvloop" run

echo "== cola de plazos de time (test/time, Spec ST): ASan, UBSan y autonomía"
make -s -C "$ROOT/test/time" run

echo "== épocas (test/epoch, Spec S10, R5a): lib/epoch con ASan y UBSan, estrés con ThreadSanitizer, control negativo y autonomía"
make -s -C "$ROOT/test/epoch" run

echo "== reloj mapeado (test/clock, Spec ST): lib/clock con ASan, UBSan y autonomía"
make -s -C "$ROOT/test/clock" run

echo "== semáforos mutex de la personalidad (test/os2sem, Spec SM): lib/os2sem con ASan, UBSan y autonomía"
make -s -C "$ROOT/test/os2sem" run

echo "== fases y orden de la terminación (test/os2term, Spec S13): lib/os2term con ASan, UBSan, autonomía y la propiedad contra el modelo"
make -s -C "$ROOT/test/os2term" run

echo "== cuadrícula de tics OS/2 (test/os2tick, enmienda E1 de ST): lib/os2tick con ASan, UBSan y autonomía"
make -s -C "$ROOT/test/os2tick" run

echo "== nombres de archivo de la fachada (test/os2name, Spec S12): lib/os2name con ASan, UBSan y autonomía"
make -s -C "$ROOT/test/os2name" run
echo "== bloque de DosExecPgm (test/os2bloque, Spec H7, R2): lib/os2bloque con ASan, UBSan y autonomía"
make -s -C "$ROOT/test/os2bloque" run
echo "== procesos hijos (test/os2hijos, Spec H7, R2): lib/os2hijos con ASan, UBSan y autonomía"
make -s -C "$ROOT/test/os2hijos" run

echo "== sesión de texto (test/textses, Spec H6, R4): lib/textses con ASan, UBSan y autonomía"
make -s -C "$ROOT/test/textses" run
echo "== contratos, enrutador, salida de celdas y traductor de set 1 de la consola (test/consola, Spec H8, R2 a R4): lib/consola con ASan, UBSan y autonomía"
make -s -C "$ROOT/test/consola" run
echo "== recepción del UART (test/uart, Spec H6, R6): lib/uart/uart_rx con ASan, UBSan y autonomía"
make -s -C "$ROOT/test/uart" run

echo "== referencias de un dueño (test/objref, Spec S8): ASan, UBSan y autonomía"
make -s -C "$ROOT/test/objref" run

echo "== pilas, turnos y colas de peticiones (test/turns, Spec SR, R1): ABI, desbordes, saturación e inanición con ASan y UBSan, también con -O2; autonomía"
make -s -C "$ROOT/test/turns" run

echo "== núcleo del servidor files (test/files, Spec S12): ASan, UBSan y autonomía"
make -s -C "$ROOT/test/files" run
make -s -C "$ROOT/test/filesrv" run

echo "== núcleo del servidor pipes (test/pipes, Spec H7 R4): ASan, UBSan y autonomía"
make -s -C "$ROOT/test/pipes" run

echo "== contrato de bloques y partición del disco (test/bloques, Spec H9, H9a R2): disco en RAM con la plantilla, ASan, UBSan y autonomía"
make -s -C "$ROOT/test/bloques" run

echo "== backend ATA PIO (test/ata, Spec H9, H9a R3): dispositivo simulado, ASan, UBSan y autonomía"
make -s -C "$ROOT/test/ata" run

echo "== direcciones de DMA de la sonda AHCI (test/ahci/host, Spec SB, 4.4): límites, alineación y desbordes con ASan y UBSan"
make -s -C "$ROOT/test/ahci/host" run

echo "== SHA-256 del manifiesto de H9b (test/h9b, Spec H9, H9b R1): vectores de FIPS 180-4, archivos conocidos, ASan, UBSan y autonomía"
make -s -C "$ROOT/test/h9b" run

echo "== comprobador de consistencia FAT16 (test/comprobador, Spec H9, H9c R2): plantilla y mutaciones, ASan, UBSan e independencia de lib/"
make -s -C "$ROOT/test/comprobador" run

echo "== tablas de handles de objects (test/objects, Spec S8): ASan, UBSan y autonomía"
make -s -C "$ROOT/test/objects" run

echo "== caché de rutas (test/objclient, Spec S8): ASan, UBSan, estrés con ThreadSanitizer (BUG-003) y autonomía"
make -s -C "$ROOT/test/objclient" run

echo "== acceso validado a la memoria del invitado (test/guestmem, Spec S4): ASan, UBSan y autonomía"
make -s -C "$ROOT/test/guestmem" run

echo "== monitor (test/monitor, Spec S4): GDT, VMCS y salidas con ASan, UBSan y autonomía"
make -s -C "$ROOT/test/monitor" run

echo "== contexto esperado de la compuerta de H10d (test/h10dc, Spec H10, H10d sección 4): ASan y UBSan"
make -s -C "$ROOT/test/h10dc" run

echo "== protocolo interrupt de H10d sobre los núcleos reales (test/h10d, Spec H10, H10d sección 5): todos los órdenes, UBSan; casos nombrados con ASan y UBSan; mutantes"
make -s -C "$ROOT/test/h10d" run

echo "== sanitizadores (Spec SQ, R3; D-231): todo conjunto de pruebas del host con ASan y UBSan"
total=$(ls "$ROOT"/test/*/Makefile | wc -l)
con=$(grep -l 'fsanitize=address,undefined' "$ROOT"/test/*/Makefile | wc -l)
if [ "$con" != "$total" ]; then
    echo "sanitizadores: FALLA, $con de $total conjuntos de pruebas del host con ASan y UBSan"
    exit 1
fi
echo "sanitizadores: ok, $con de $total conjuntos de pruebas del host con ASan y UBSan"

echo "test-host: todas las pruebas pasaron"
