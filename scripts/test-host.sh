#!/usr/bin/env bash
# Pruebas en el host de S2 (R8): stubgen y DLL de prueba, pruebas de Python y
# pruebas en C del código generado; desde S6a, también el parser LX; desde S5,
# las arenas y flags de memoria (desde S8, en lib/os2mem/, y las reservas del
# servidor de memoria), y desde S4, lib/guestmem y el monitor. Desde
# S8 (R1), las pruebas en C del código generado usan la IDL de ejemplo de
# test/host/ejemplo/ además de idl/ y api/.
# Termina con código 0 si todas pasan.
# Uso: scripts/test-host.sh
# Corre en el contenedor; desde macOS se reejecuta allí automáticamente.

set -euo pipefail
source "$(dirname "$0")/common.sh"
container_exec "$0" "$@"

echo "== stubgen y DOSCALLS.DLL de prueba"
"$ROOT/scripts/stubgen.sh"

echo "== pruebas de Python (tools/stubgen/tests)"
PYTHONDONTWRITEBYTECODE=1 python3 -m unittest discover -s "$ROOT/tools/stubgen/tests"

echo "== pruebas de Python (test/host): recorte de COM1 de S7"
PYTHONDONTWRITEBYTECODE=1 python3 -m unittest discover -s "$ROOT/test/host" -p 'test_*.py'

echo "== pruebas en C (test/host): IDL de ejemplo y código generado de idl/ y api/"
make -s -C "$ROOT/test/host" run

echo "== parser LX (test/lx, Spec S6a): ASan, UBSan y autonomía"
make -s -C "$ROOT/test/lx" run

echo "== reservas del servidor de memoria (test/memory, Spec S8): ASan, UBSan y autonomía"
make -s -C "$ROOT/test/memory" run

echo "== política de memoria OS/2 (test/os2mem, Specs S5 y S8): arenas, flags y DosAllocMem con ASan, UBSan y autonomía"
make -s -C "$ROOT/test/os2mem" run

echo "== referencias de un dueño (test/objref, Spec S8): ASan, UBSan y autonomía"
make -s -C "$ROOT/test/objref" run

echo "== tablas de handles de objects (test/objects, Spec S8): ASan, UBSan y autonomía"
make -s -C "$ROOT/test/objects" run

echo "== caché de rutas (test/objclient, Spec S8): ASan, UBSan y autonomía"
make -s -C "$ROOT/test/objclient" run

echo "== acceso validado a la memoria del invitado (test/guestmem, Spec S4): ASan, UBSan y autonomía"
make -s -C "$ROOT/test/guestmem" run

echo "== monitor (test/monitor, Spec S4): GDT, VMCS y salidas con ASan, UBSan y autonomía"
make -s -C "$ROOT/test/monitor" run

echo "test-host: todas las pruebas pasaron"
