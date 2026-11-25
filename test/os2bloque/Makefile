# Host tests of lib/os2bloque (Spec H7, R2; D-290, D-291) with ASan and
# UBSan, and the autonomy test of os2bloque.c.
# Usage: make -C test/os2bloque [OUT=out/test-os2bloque] run
# Relative paths are taken from the repository root.

RAIZ := $(abspath ../..)
OUT ?= $(RAIZ)/out/test-os2bloque
CC ?= gcc
LIB := $(RAIZ)/lib/os2bloque

SAN := -fsanitize=address,undefined -fno-sanitize-recover=all
CFLAGS := -std=c11 -Wall -Wextra -Werror -O1 -g $(SAN) -I$(LIB) -I$(RAIZ)/test/host
AUTONOMO := -std=c11 -Wall -Wextra -Werror -ffreestanding -nostdlib -fno-builtin -fno-pic \
	-fno-tree-loop-distribute-patterns -I$(LIB)

.PHONY: all run autonomia
all: $(OUT)/test_os2bloque

$(OUT)/test_os2bloque: test_os2bloque.c $(LIB)/os2bloque.c $(LIB)/os2bloque.h
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) -o $@ test_os2bloque.c $(LIB)/os2bloque.c

autonomia:
	@mkdir -p $(OUT)
	@$(CC) $(AUTONOMO) -O2 -c $(LIB)/os2bloque.c -o $(OUT)/os2bloque-autonomo.o
	@u=$$(nm -u $(OUT)/os2bloque-autonomo.o | awk '{print $$2}'); \
	if [ -n "$$u" ]; then echo "autonomía (os2bloque.c): símbolos externos: $$u"; exit 1; fi; \
	echo "autonomía (os2bloque.c): nm -u vacío"

run: all autonomia
	$(OUT)/test_os2bloque
