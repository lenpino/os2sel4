# Host tests of lib/os2name (Spec S12, R4) with ASan and UBSan, and the
# autonomy test of os2name.c.
# Usage: make -C test/os2name [GEN=out/gen] [OUT=out/test-os2name] run
# Relative paths are taken from the repository root.

RAIZ := $(abspath ../..)
GEN ?= $(RAIZ)/out/gen
OUT ?= $(RAIZ)/out/test-os2name
CC ?= gcc
LIB := $(RAIZ)/lib/os2name

SAN := -fsanitize=address,undefined -fno-sanitize-recover=all
CFLAGS := -std=c11 -Wall -Wextra -Werror -O1 -g $(SAN) -I$(LIB) -I$(GEN)/include -I$(RAIZ)/test/host
AUTONOMO := -std=c11 -Wall -Wextra -Werror -ffreestanding -nostdlib -fno-builtin -fno-pic \
	-fno-tree-loop-distribute-patterns -I$(LIB) -I$(GEN)/include

.PHONY: all run autonomia
all: $(OUT)/test_os2name

$(OUT)/test_os2name: test_os2name.c $(LIB)/os2name.c $(LIB)/os2name.h
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) -o $@ test_os2name.c $(LIB)/os2name.c

autonomia:
	@mkdir -p $(OUT)
	@$(CC) $(AUTONOMO) -O2 -c $(LIB)/os2name.c -o $(OUT)/os2name-autonomo.o
	@u=$$(nm -u $(OUT)/os2name-autonomo.o | awk '{print $$2}'); \
	if [ -n "$$u" ]; then echo "autonomía (os2name.c): símbolos externos: $$u"; exit 1; fi; \
	echo "autonomía (os2name.c): nm -u vacío"

run: all autonomia
	$(OUT)/test_os2name
