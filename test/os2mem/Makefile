# Host tests of lib/os2mem/ (Spec S5, R3; moved and extended by Spec S8, R4):
# arenas, flags and DosAllocMem/DosFreeMem, with ASan and UBSan; and the
# autonomy test of those modules.
# Usage: make -C test/os2mem [GEN=out/gen] [OUT=out/test-os2mem] run
# Relative paths are taken from the repository root.

RAIZ := $(abspath ../..)
GEN ?= $(RAIZ)/out/gen
OUT ?= $(RAIZ)/out/test-os2mem
CC ?= gcc
LIB := $(RAIZ)/lib/os2mem
MODULOS := arena flags os2mem

SAN := -fsanitize=address,undefined -fno-sanitize-recover=all
CFLAGS := -std=c11 -Wall -Wextra -Werror -O1 -g $(SAN) -I$(LIB) -I$(GEN)/include -I$(RAIZ)/test/host

# The modules compile freestanding and without external symbols (standalone C).
AUTONOMO := -std=c11 -Wall -Wextra -Werror -ffreestanding -nostdlib -fno-builtin \
	-fno-tree-loop-distribute-patterns -I$(LIB) -I$(GEN)/include

.PHONY: all run autonomia
all: $(OUT)/test_arena $(OUT)/test_os2mem

$(OUT)/test_arena: test_arena.c $(LIB)/arena.c $(LIB)/arena.h $(LIB)/flags.c $(LIB)/flags.h
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) -o $@ test_arena.c $(LIB)/arena.c $(LIB)/flags.c

$(OUT)/test_os2mem: test_os2mem.c $(MODULOS:%=$(LIB)/%.c) $(MODULOS:%=$(LIB)/%.h)
	@mkdir -p $(OUT)
	$(CC) $(CFLAGS) -o $@ test_os2mem.c $(MODULOS:%=$(LIB)/%.c)

# arena.c and flags.c on their own; os2mem.c uses them, so the library is
# checked linked together (ld -r).
autonomia:
	@mkdir -p $(OUT)
	@for f in $(MODULOS); do \
		$(CC) $(AUTONOMO) -O2 -c $(LIB)/$$f.c -o $(OUT)/$$f-autonomo.o || exit 1; \
	done
	@for f in arena flags; do \
		u=$$(nm -u $(OUT)/$$f-autonomo.o); \
		if [ -n "$$u" ]; then echo "autonomía ($$f.c): símbolos externos: $$u"; exit 1; fi; \
		echo "autonomía ($$f.c): nm -u vacío"; \
	done
	@$(LD) -r -o $(OUT)/os2mem-lib.o $(MODULOS:%=$(OUT)/%-autonomo.o)
	@u=$$(nm -u $(OUT)/os2mem-lib.o); \
	if [ -n "$$u" ]; then echo "autonomía (lib/os2mem): símbolos externos: $$u"; exit 1; fi; \
	echo "autonomía (lib/os2mem: arena, flags y os2mem): nm -u vacío"

run: all autonomia
	$(OUT)/test_arena
	$(OUT)/test_os2mem
