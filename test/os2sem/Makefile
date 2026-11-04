# Host tests of lib/os2sem (Spec SM, R2; D-217 to D-219, D-246) with ASan and
# UBSan, and the autonomy test of os2sem.c.
# Usage: make -C test/os2sem [GEN=out/gen] [OUT=out/test-os2sem] run
# Relative paths are taken from the repository root.

RAIZ := $(abspath ../..)
GEN ?= $(RAIZ)/out/gen
OUT ?= $(RAIZ)/out/test-os2sem
CC ?= gcc
SEM := $(RAIZ)/lib/os2sem

SAN := -fsanitize=address,undefined -fno-sanitize-recover=all
CFLAGS := -std=c11 -Wall -Wextra -Werror -O1 -g $(SAN) -I$(SEM) -I$(GEN)/include -I$(RAIZ)/test/host
AUTONOMO := -std=c11 -Wall -Wextra -Werror -ffreestanding -nostdlib -fno-builtin -fno-pic \
	-fno-tree-loop-distribute-patterns -I$(SEM) -I$(GEN)/include

.PHONY: all run autonomia
all: $(OUT)/test_os2sem

$(OUT)/test_os2sem: test_os2sem.c $(SEM)/os2sem.c $(SEM)/os2sem.h $(GEN)/include/gen_cspace.h $(GEN)/include/gen_errors.h
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) -o $@ test_os2sem.c $(SEM)/os2sem.c

# os2sem.c has no external symbols.
autonomia:
	@mkdir -p $(OUT)
	@$(CC) $(AUTONOMO) -O2 -c $(SEM)/os2sem.c -o $(OUT)/os2sem-autonomo.o
	@u=$$(nm -u $(OUT)/os2sem-autonomo.o | awk '{print $$2}'); \
	if [ -n "$$u" ]; then echo "autonomía (os2sem.c): símbolos externos: $$u"; exit 1; fi; \
	echo "autonomía (os2sem.c): nm -u vacío"

run: all autonomia
	$(OUT)/test_os2sem
