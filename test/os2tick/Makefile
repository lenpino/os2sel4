# Host tests of lib/os2tick (ST amendment E1, R1; D-215) with ASan and UBSan,
# and the autonomy test of os2tick.c.
# Usage: make -C test/os2tick [GEN=out/gen] [OUT=out/test-os2tick] run
# Relative paths are taken from the repository root.

RAIZ := $(abspath ../..)
GEN ?= $(RAIZ)/out/gen
OUT ?= $(RAIZ)/out/test-os2tick
CC ?= gcc
TICK := $(RAIZ)/lib/os2tick

SAN := -fsanitize=address,undefined -fno-sanitize-recover=all
CFLAGS := -std=c11 -Wall -Wextra -Werror -O1 -g $(SAN) -I$(TICK) -I$(GEN)/include -I$(RAIZ)/test/host
AUTONOMO := -std=c11 -Wall -Wextra -Werror -ffreestanding -nostdlib -fno-builtin -fno-pic \
	-fno-tree-loop-distribute-patterns -I$(TICK) -I$(GEN)/include

.PHONY: all run autonomia
all: $(OUT)/test_os2tick

$(OUT)/test_os2tick: test_os2tick.c $(TICK)/os2tick.c $(TICK)/os2tick.h $(GEN)/include/gen_cspace.h
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) -o $@ test_os2tick.c $(TICK)/os2tick.c

# os2tick.c has no external symbols (the 64-bit division is native on the
# 64-bit targets of the host and of seL4).
autonomia:
	@mkdir -p $(OUT)
	@$(CC) $(AUTONOMO) -O2 -c $(TICK)/os2tick.c -o $(OUT)/os2tick-autonomo.o
	@u=$$(nm -u $(OUT)/os2tick-autonomo.o | awk '{print $$2}'); \
	if [ -n "$$u" ]; then echo "autonomía (os2tick.c): símbolos externos: $$u"; exit 1; fi; \
	echo "autonomía (os2tick.c): nm -u vacío"

run: all autonomia
	$(OUT)/test_os2tick
