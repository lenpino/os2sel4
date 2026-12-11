# Host test of the SHA-256 of the H9b manifest (Spec H9, «H9b», R1) with
# ASan and UBSan, and the autonomy test of h9bsha.c (H9BOS2.EXE links it
# without a runtime).
# Usage: make -C test/h9b [OUT=out/test-h9b] run
# Relative paths are taken from the repository root.

RAIZ := $(abspath ../..)
OUT ?= $(RAIZ)/out/test-h9b
CC ?= gcc
CONOCIDOS := $(RAIZ)/test/fixtures/h9/conocidos

SAN := -fsanitize=address,undefined -fno-sanitize-recover=all
CFLAGS := -std=c11 -Wall -Wextra -Werror -O1 -g $(SAN)
AUTONOMO := -std=c89 -pedantic -Wall -Wextra -Werror -ffreestanding -nostdlib -fno-builtin -fno-pic \
	-fno-tree-loop-distribute-patterns

.PHONY: all run autonomia
all: $(OUT)/test_h9bsha

$(OUT)/test_h9bsha: test_h9bsha.c h9bsha.c h9bsha.h
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) -o $@ test_h9bsha.c h9bsha.c

autonomia:
	@mkdir -p $(OUT)
	@$(CC) $(AUTONOMO) -O2 -c h9bsha.c -o $(OUT)/h9bsha-autonomo.o
	@u=$$(nm -u $(OUT)/h9bsha-autonomo.o | awk '{print $$2}'); \
	if [ -n "$$u" ]; then echo "autonomía (h9bsha.c): símbolos externos: $$u"; exit 1; fi; \
	echo "autonomía (h9bsha.c): nm -u vacío"

run: all autonomia
	$(OUT)/test_h9bsha $(CONOCIDOS)
