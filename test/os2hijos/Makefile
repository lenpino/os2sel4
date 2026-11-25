# Host tests of lib/os2hijos (Spec H7, R2; D-286) with ASan and
# UBSan, and the autonomy test of os2hijos.c.
# Usage: make -C test/os2hijos [OUT=out/test-os2hijos] run
# Relative paths are taken from the repository root.

RAIZ := $(abspath ../..)
OUT ?= $(RAIZ)/out/test-os2hijos
CC ?= gcc
LIB := $(RAIZ)/lib/os2hijos

SAN := -fsanitize=address,undefined -fno-sanitize-recover=all
CFLAGS := -std=c11 -Wall -Wextra -Werror -O1 -g $(SAN) -I$(LIB) -I$(RAIZ)/test/host
AUTONOMO := -std=c11 -Wall -Wextra -Werror -ffreestanding -nostdlib -fno-builtin -fno-pic \
	-fno-tree-loop-distribute-patterns -I$(LIB)

.PHONY: all run autonomia
all: $(OUT)/test_os2hijos

$(OUT)/test_os2hijos: test_os2hijos.c $(LIB)/os2hijos.c $(LIB)/os2hijos.h
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) -o $@ test_os2hijos.c $(LIB)/os2hijos.c

autonomia:
	@mkdir -p $(OUT)
	@$(CC) $(AUTONOMO) -O2 -c $(LIB)/os2hijos.c -o $(OUT)/os2hijos-autonomo.o
	@u=$$(nm -u $(OUT)/os2hijos-autonomo.o | awk '{print $$2}'); \
	if [ -n "$$u" ]; then echo "autonomía (os2hijos.c): símbolos externos: $$u"; exit 1; fi; \
	echo "autonomía (os2hijos.c): nm -u vacío"

run: all autonomia
	$(OUT)/test_os2hijos
