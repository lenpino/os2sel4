# Host tests of lib/pipes/ (Spec H7, R4; D-295, D-296): the core of the pipes
# server with ASan and UBSan, and its autonomy test.
# Usage: make -C test/pipes [GEN=out/gen] [OUT=out/test-pipes] run

RAIZ := $(abspath ../..)
GEN ?= $(RAIZ)/out/gen
OUT ?= $(RAIZ)/out/test-pipes
CC ?= gcc
LIB := $(RAIZ)/lib/pipes
MARKS := $(RAIZ)/lib/marks

SAN := -fsanitize=address,undefined -fno-sanitize-recover=all
CFLAGS := -std=c11 -Wall -Wextra -Werror -O1 -g $(SAN) -I$(LIB) -I$(MARKS) -I$(GEN)/include -I$(RAIZ)/test/host
AUTONOMO := -std=c11 -Wall -Wextra -Werror -ffreestanding -nostdlib -fno-builtin \
	-fno-tree-loop-distribute-patterns -I$(LIB) -I$(MARKS) -I$(GEN)/include

.PHONY: all run autonomia
all: $(OUT)/test_pipes

$(OUT)/test_pipes: test_pipes.c $(LIB)/pipes.c $(LIB)/pipes.h $(MARKS)/marks.c $(MARKS)/marks.h
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) -o $@ test_pipes.c $(LIB)/pipes.c $(MARKS)/marks.c

autonomia:
	@mkdir -p $(OUT)
	@$(CC) $(AUTONOMO) -O2 -c $(LIB)/pipes.c -o $(OUT)/pipes-solo.o
	@$(CC) $(AUTONOMO) -O2 -c $(MARKS)/marks.c -o $(OUT)/marks-autonomo.o
	@ld -r -o $(OUT)/pipes-autonomo.o $(OUT)/pipes-solo.o $(OUT)/marks-autonomo.o
	@u=$$(nm -u $(OUT)/pipes-autonomo.o); \
	if [ -n "$$u" ]; then echo "autonomía (pipes.c): símbolos externos: $$u"; exit 1; fi; \
	echo "autonomía (pipes.c): nm -u vacío"

run: all autonomia
	$(OUT)/test_pipes
