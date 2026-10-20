# Host tests of the state machine of proc (Spec S9, R3) with ASan and UBSan,
# and the autonomy test of procesos.c.
# Usage: make -C test/proc [GEN=out/gen] [OUT=out/test-proc] run
# Relative paths are taken from the repository root.

RAIZ := $(abspath ../..)
GEN ?= $(RAIZ)/out/gen
OUT ?= $(RAIZ)/out/test-proc
CC ?= gcc
PROC := $(RAIZ)/servers/proc

SAN := -fsanitize=address,undefined -fno-sanitize-recover=all
CFLAGS := -std=c11 -Wall -Wextra -Werror -O1 -g $(SAN) -I$(PROC) -I$(GEN)/include -I$(RAIZ)/test/host
AUTONOMO := -std=c11 -Wall -Wextra -Werror -ffreestanding -nostdlib -fno-builtin \
	-fno-tree-loop-distribute-patterns -I$(GEN)/include

.PHONY: all run autonomia
all: $(OUT)/test_procesos

$(OUT)/test_procesos: test_procesos.c $(PROC)/procesos.c $(PROC)/procesos.h
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) -o $@ test_procesos.c $(PROC)/procesos.c

autonomia:
	@mkdir -p $(OUT)
	@$(CC) $(AUTONOMO) -O2 -c $(PROC)/procesos.c -o $(OUT)/procesos-autonomo.o
	@u=$$(nm -u $(OUT)/procesos-autonomo.o); \
	if [ -n "$$u" ]; then echo "autonomía (procesos.c): símbolos externos: $$u"; exit 1; fi; \
	echo "autonomía (procesos.c): nm -u vacío"

run: all autonomia
	$(OUT)/test_procesos
