# Host tests of the deadline queue of the time server (Spec ST, R3) with ASan
# and UBSan, and the autonomy test of plazos.c.
# Usage: make -C test/time [GEN=out/gen] [OUT=out/test-time] run
# Relative paths are taken from the repository root.

RAIZ := $(abspath ../..)
GEN ?= $(RAIZ)/out/gen
OUT ?= $(RAIZ)/out/test-time
CC ?= gcc
TIME := $(RAIZ)/servers/time

SAN := -fsanitize=address,undefined -fno-sanitize-recover=all
CFLAGS := -std=c11 -Wall -Wextra -Werror -O1 -g $(SAN) -I$(TIME) -I$(GEN)/include -I$(RAIZ)/test/host
AUTONOMO := -std=c11 -Wall -Wextra -Werror -ffreestanding -nostdlib -fno-builtin -fno-pic \
	-fno-tree-loop-distribute-patterns -I$(TIME) -I$(GEN)/include

.PHONY: all run autonomia
all: $(OUT)/test_plazos

$(OUT)/test_plazos: test_plazos.c $(TIME)/plazos.c $(TIME)/plazos.h
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) -o $@ test_plazos.c $(TIME)/plazos.c

autonomia:
	@mkdir -p $(OUT)
	@$(CC) $(AUTONOMO) -O2 -c $(TIME)/plazos.c -o $(OUT)/plazos-autonomo.o
	@u=$$(nm -u $(OUT)/plazos-autonomo.o); \
	if [ -n "$$u" ]; then echo "autonomía (plazos.c): símbolos externos: $$u"; exit 1; fi; \
	echo "autonomía (plazos.c): nm -u vacío"

run: all autonomia
	$(OUT)/test_plazos
