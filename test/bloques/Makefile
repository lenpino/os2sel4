# Host tests of lib/bloques (Spec H9, «H9a», R2) with ASan and UBSan, over a
# disk in RAM with the template of test/fixtures/h9/plantilla/, and the
# autonomy test of bloques.c and particion.c.
# Usage: make -C test/bloques [OUT=out/test-bloques] run
# Relative paths are taken from the repository root.

RAIZ := $(abspath ../..)
OUT ?= $(RAIZ)/out/test-bloques
CC ?= gcc
BLQ := $(RAIZ)/lib/bloques
PLANTILLA := $(RAIZ)/test/fixtures/h9/plantilla

SAN := -fsanitize=address,undefined -fno-sanitize-recover=all
CFLAGS := -std=c11 -Wall -Wextra -Werror -O1 -g $(SAN) -I$(BLQ) -I$(RAIZ)/test/host \
	-DPLANTILLA='"$(PLANTILLA)"'
AUTONOMO := -std=c11 -Wall -Wextra -Werror -ffreestanding -nostdlib -fno-builtin -fno-pic \
	-fno-tree-loop-distribute-patterns -I$(BLQ)

FUENTES := $(BLQ)/bloques.c $(BLQ)/particion.c

.PHONY: all run autonomia
all: $(OUT)/test_bloques

$(OUT)/test_bloques: test_bloques.c $(FUENTES) $(BLQ)/bloques.h $(BLQ)/particion.h \
		$(PLANTILLA)/indice.txt $(PLANTILLA)/sectores.bin
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) -o $@ test_bloques.c $(FUENTES)

# bloques.c and particion.c have no external symbols other than each other's.
autonomia:
	@mkdir -p $(OUT)
	@$(CC) $(AUTONOMO) -O2 -c $(BLQ)/bloques.c -o $(OUT)/bloques-autonomo.o
	@$(CC) $(AUTONOMO) -O2 -c $(BLQ)/particion.c -o $(OUT)/particion-autonomo.o
	@u=$$(nm -u $(OUT)/bloques-autonomo.o | awk '{print $$2}'); \
	if [ -n "$$u" ]; then echo "autonomía (bloques.c): símbolos externos: $$u"; exit 1; fi; \
	u=$$(nm -u $(OUT)/particion-autonomo.o | awk '{print $$2}' | grep -vx blq_rango || true); \
	if [ -n "$$u" ]; then echo "autonomía (particion.c): símbolos externos: $$u"; exit 1; fi; \
	echo "autonomía (bloques.c y particion.c): nm -u vacío, salvo blq_rango en particion.c"

run: all autonomia
	$(OUT)/test_bloques
