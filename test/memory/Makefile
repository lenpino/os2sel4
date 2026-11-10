# Host tests of the memory server (Spec S8, R4): space reservations with ASan
# and UBSan, and the autonomy test of reservas.c. The S5 arena and flags tests
# moved to test/os2mem/. Since Spec S10 (R1), test_centinela: memory.c,
# mapeo.c and reservas.c over the simulated backend of sim/ (D-212), with
# UBSan only: the page map of mapeo.c is at a fixed address that falls in the
# shadow memory of ASan. Since R4, test_presupuesto (D-211) over the same
# backend, now in sim/sim.c, with presupuesto.c.
# Usage: make -C test/memory [GEN=out/gen] [OUT=out/test-memory] run
# Relative paths are taken from the repository root.

RAIZ := $(abspath ../..)
GEN ?= $(RAIZ)/out/gen
OUT ?= $(RAIZ)/out/test-memory
CC ?= gcc
MEM := $(RAIZ)/servers/memory

SAN := -fsanitize=address,undefined -fno-sanitize-recover=all
CFLAGS := -std=c11 -Wall -Wextra -Werror -O1 -g $(SAN) -I$(MEM) -I$(GEN)/include -I$(RAIZ)/test/host
AUTONOMO := -std=c11 -Wall -Wextra -Werror -ffreestanding -nostdlib -fno-builtin \
	-fno-tree-loop-distribute-patterns -I$(GEN)/include

# Simulated backend: sim/ goes first, so <sel4/sel4.h> and sel4arch_arch.h are
# the simulated ones; the rest are the real headers and the generated code.
SIM := -std=gnu11 -Wall -Wextra -Werror -O1 -g -fsanitize=undefined -fno-sanitize-recover=all \
	-I$(RAIZ)/test/memory/sim -I$(MEM) -I$(GEN)/include -I$(GEN)/client -I$(GEN)/servers/memory \
	-I$(RAIZ)/lib/srvloop -I$(RAIZ)/lib/boot -I$(RAIZ)/lib/sel4arch -I$(RAIZ)/lib/os2exec -I$(RAIZ)/lib/epoch
SIM_FUENTES := $(MEM)/memory.c $(MEM)/mapeo.c $(MEM)/presupuesto.c $(MEM)/reservas.c $(wildcard $(MEM)/*.h) \
	sim/sim.c $(wildcard sim/*.h sim/sel4/*.h) $(RAIZ)/lib/os2exec/internas.h \
	$(RAIZ)/lib/epoch/epoch.c $(RAIZ)/lib/epoch/epoch.h
SIM_OBJ := $(OUT)/sim/memory.o $(OUT)/sim/mapeo.o $(OUT)/sim/presupuesto.o $(OUT)/sim/reservas.o $(OUT)/sim/sim.o \
	$(OUT)/sim/epoch.o

.PHONY: all run autonomia ventana_n2
all: $(OUT)/test_reservas $(OUT)/test_centinela $(OUT)/test_presupuesto $(OUT)/test_liberacion $(OUT)/test_ventana

$(OUT)/test_reservas: test_reservas.c $(MEM)/reservas.c $(MEM)/reservas.h
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) -o $@ test_reservas.c $(MEM)/reservas.c

$(SIM_OBJ): $(SIM_FUENTES)
	@mkdir -p $(OUT)/sim
	$(CC) $(SIM) -Dmain=memoria_main -c $(MEM)/memory.c -o $(OUT)/sim/memory.o
	$(CC) $(SIM) -c $(MEM)/mapeo.c -o $(OUT)/sim/mapeo.o
	$(CC) $(SIM) -c $(MEM)/presupuesto.c -o $(OUT)/sim/presupuesto.o
	$(CC) $(SIM) -c $(MEM)/reservas.c -o $(OUT)/sim/reservas.o
	$(CC) $(SIM) -c sim/sim.c -o $(OUT)/sim/sim.o
	$(CC) $(SIM) -c $(RAIZ)/lib/epoch/epoch.c -o $(OUT)/sim/epoch.o

$(OUT)/test_centinela: test_centinela.c $(SIM_OBJ)
	$(CC) $(SIM) -o $@ test_centinela.c $(SIM_OBJ)

# Spec S10, R4 (D-211): budgets, accounting and the minimum of the critical reserve.
$(OUT)/test_presupuesto: test_presupuesto.c $(SIM_OBJ)
	$(CC) $(SIM) -o $@ test_presupuesto.c $(SIM_OBJ)

# Spec SQ, R6 (D-240): release and limits, with the model of seL4 and the error injection of sim/.
$(OUT)/test_liberacion: test_liberacion.c $(SIM_OBJ)
	$(CC) $(SIM) -o $@ test_liberacion.c $(SIM_OBJ)

# Spec S11, R1: transfer windows, with the servers of idl/servers.toml.
$(OUT)/test_ventana: test_ventana.c $(SIM_OBJ)
	$(CC) $(SIM) -o $@ test_ventana.c $(SIM_OBJ)

# Spec S11, R1: the same test with the generated code of test/s11/servers.toml:
# two servers with window, the extra copies of a frame.
ventana_n2:
	@mkdir -p $(OUT)/n2
	@python3 $(RAIZ)/tools/stubgen/stubgen.py --idl $(RAIZ)/idl --api $(RAIZ)/api \
		--servers $(RAIZ)/test/s11/servers.toml --out $(OUT)/n2/gen
	@$(MAKE) -s GEN=$(OUT)/n2/gen OUT=$(OUT)/n2 $(OUT)/n2/test_ventana
	$(OUT)/n2/test_ventana

# BUG-007: the same test with 8 thread slots, so the windows of two PIDs share a
# 2 MB region of the server. The servers are those of test/s11/servers.toml and
# the limits those of idl/servers.toml with max_threads = 8.
ventana_t8:
	@mkdir -p $(OUT)/t8
	@{ cat $(RAIZ)/test/s11/servers.toml; echo; \
	   sed -n '/^\[limits\]/,/^$$/p' $(RAIZ)/idl/servers.toml | sed 's/^max_threads = [0-9]*/max_threads = 8/'; \
	 } > $(OUT)/t8/servers.toml
	@grep -q '^max_threads = 8' $(OUT)/t8/servers.toml
	@python3 $(RAIZ)/tools/stubgen/stubgen.py --idl $(RAIZ)/idl --api $(RAIZ)/api \
		--servers $(OUT)/t8/servers.toml --out $(OUT)/t8/gen
	@$(MAKE) -s GEN=$(OUT)/t8/gen OUT=$(OUT)/t8 $(OUT)/t8/test_ventana
	$(OUT)/t8/test_ventana

autonomia:
	@mkdir -p $(OUT)
	@$(CC) $(AUTONOMO) -O2 -c $(MEM)/reservas.c -o $(OUT)/reservas-autonomo.o
	@u=$$(nm -u $(OUT)/reservas-autonomo.o); \
	if [ -n "$$u" ]; then echo "autonomía (reservas.c): símbolos externos: $$u"; exit 1; fi; \
	echo "autonomía (reservas.c): nm -u vacío"

run: all autonomia ventana_n2 ventana_t8
	$(OUT)/test_reservas
	$(OUT)/test_centinela
	$(OUT)/test_presupuesto
	$(OUT)/test_liberacion
	$(OUT)/test_ventana
