# Host tests of lib/textses (Spec H6, R4) with ASan and UBSan, and the
# autonomy test of textses.c.
# Usage: make -C test/textses [OUT=out/test-textses] run
# Relative paths are taken from the repository root.

RAIZ := $(abspath ../..)
OUT ?= $(RAIZ)/out/test-textses
CC ?= gcc
LIB := $(RAIZ)/lib/textses

SAN := -fsanitize=address,undefined -fno-sanitize-recover=all
CFLAGS := -std=c11 -Wall -Wextra -Werror -O1 -g $(SAN) -I$(LIB) -I$(RAIZ)/test/host
AUTONOMO := -std=c11 -Wall -Wextra -Werror -ffreestanding -nostdlib -fno-builtin -fno-pic \
	-fno-tree-loop-distribute-patterns -I$(LIB)

.PHONY: all run autonomia
all: $(OUT)/test_textses

$(OUT)/test_textses: test_textses.c $(LIB)/textses.c $(LIB)/textses.h
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) -o $@ test_textses.c $(LIB)/textses.c

autonomia:
	@mkdir -p $(OUT)
	@$(CC) $(AUTONOMO) -O2 -c $(LIB)/textses.c -o $(OUT)/textses-autonomo.o
	@u=$$(nm -u $(OUT)/textses-autonomo.o | awk '{print $$2}'); \
	if [ -n "$$u" ]; then echo "autonomía (textses.c): símbolos externos: $$u"; exit 1; fi; \
	echo "autonomía (textses.c): nm -u vacío"

run: all autonomia
	$(OUT)/test_textses
